#include "services/pocket_image_pack_service.h"

#include "storage/catalog_repository.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QUrl>

Q_LOGGING_CATEGORY(lcPocketPack, "vx.pocketpack")

namespace vx::services {

namespace {

const QString kReleaseApi =
    QStringLiteral("https://api.github.com/repos/flibustier/pokemon-tcg-pocket-database/releases/latest");
const QString kAssetName = QStringLiteral("dist.zip");
const QString kImagesInZip = QStringLiteral("dist/images/cards-by-set");

// Registro em source_documents (regra R2)
const QString kDocSource = QStringLiteral("pocketdb-images");
const QString kDocLanguage = QStringLiteral("en");
const QString kDocRelease = QStringLiteral("releases/latest");
const QString kDocInstalled = QStringLiteral("installed");

constexpr int kProgressStep = 5; // em %

// Só letras, números e hífen: o nome da pasta vira parte do caminho
bool isSafeSegment(const QString &segment)
{
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9-]+$"));
    return pattern.match(segment).hasMatch();
}

QString tarProgram()
{
    // O tar.exe do Windows (bsdtar) abre .zip; um tar GNU no PATH não abre
    const QString system = QDir(qEnvironmentVariable("SystemRoot", QStringLiteral("C:/Windows")))
                               .filePath(QStringLiteral("System32/tar.exe"));
    return QFileInfo::exists(system) ? system : QStringLiteral("tar");
}

QString installedTag(const storage::CatalogRepository *repository)
{
    const QByteArray json = repository->sourceDocument(kDocSource, kDocLanguage, kDocInstalled, {});
    return QJsonDocument::fromJson(json).object().value(u"tag").toString();
}

} // namespace

PocketImagePackService::PocketImagePackService(QNetworkAccessManager *network,
                                               storage::CatalogRepository *repository,
                                               QString libraryDir,
                                               QString workDir,
                                               QObject *parent)
    : QObject(parent)
    , m_network(network)
    , m_repository(repository)
    , m_libraryDir(std::move(libraryDir))
    , m_workDir(std::move(workDir))
{
}

PocketImagePackService::~PocketImagePackService()
{
    // Fechando o app no meio: para sem emitir sinais
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
    }
    if (m_tar) {
        m_tar->disconnect(this);
        m_tar->kill();
        m_tar->waitForFinished(2'000);
    }
    if (m_zip)
        m_zip->close();
}

QString PocketImagePackService::libraryPathFor(const QString &packSetCode, const QString &number)
{
    return QStringLiteral("pocketdb/en/tcgp/") + packSetCode + u'/' + number + QStringLiteral("/low.webp");
}

int PocketImagePackService::installImages(const QString &cardsBySetDir, const QString &libraryDir)
{
    int installed = 0;
    const QFileInfoList sets = QDir(cardsBySetDir).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &setDir : sets) {
        const QString setCode = setDir.fileName();
        if (!isSafeSegment(setCode))
            continue;
        const QFileInfoList files = QDir(setDir.absoluteFilePath())
                                        .entryInfoList({QStringLiteral("*.webp")}, QDir::Files);
        for (const QFileInfo &file : files) {
            bool numeric = false;
            const int number = file.completeBaseName().toInt(&numeric);
            if (!numeric || number <= 0 || file.size() == 0)
                continue;
            const QString target = libraryDir + u'/' + libraryPathFor(setCode, QString::number(number));
            QDir().mkpath(QFileInfo(target).absolutePath());
            // Versão nova do pacote substitui a imagem anterior
            QFile::remove(target);
            if (QFile::rename(file.absoluteFilePath(), target) || QFile::copy(file.absoluteFilePath(), target))
                ++installed;
            else
                qCWarning(lcPocketPack) << "falha ao instalar" << target;
        }
    }
    return installed;
}

void PocketImagePackService::start()
{
    if (m_running)
        return;
    m_running = true;
    checkLatestRelease();
}

void PocketImagePackService::checkLatestRelease()
{
    QNetworkRequest request{QUrl(kReleaseApi)};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("VxCardBinder"));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setTransferTimeout(30'000);
    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            fail(tr("versão não consultada (%1)").arg(reply->errorString()));
            return;
        }
        const QByteArray body = reply->readAll();
        const QJsonObject release = QJsonDocument::fromJson(body).object();
        const QString tag = release.value(u"tag_name").toString();
        QString url;
        for (const QJsonValue &asset : release.value(u"assets").toArray()) {
            if (asset.toObject().value(u"name").toString() == kAssetName)
                url = asset.toObject().value(u"browser_download_url").toString();
        }
        if (tag.isEmpty() || url.isEmpty()) {
            fail(tr("versão sem o arquivo %1").arg(kAssetName));
            return;
        }
        m_repository->saveSourceDocument(kDocSource, kDocLanguage, kDocRelease, {}, body);

        if (installedTag(m_repository) == tag) {
            qCInfo(lcPocketPack) << "pacote" << tag << "já instalado";
            m_running = false;
            emit finished(true);
            return;
        }
        download(tag, url);
    });
}

void PocketImagePackService::download(const QString &tag, const QString &url)
{
    cleanWorkDir();
    QDir().mkpath(m_workDir);
    m_zip = new QFile(m_workDir + u'/' + kAssetName, this);
    if (!m_zip->open(QIODevice::WriteOnly)) {
        fail(tr("não foi possível gravar em %1").arg(m_workDir));
        return;
    }
    emit statusChanged(tr("Imagens do TCG Pocket: baixando o pacote %1...").arg(tag));
    m_lastProgress = -1;

    QNetworkRequest request{QUrl(url)};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("VxCardBinder"));
    request.setTransferTimeout(120'000); // sem dados por 2 min: desiste
    m_reply = m_network->get(request);

    connect(m_reply, &QNetworkReply::readyRead, this, [this] {
        // Grava conforme chega: o pacote não cabe bem na memória
        m_zip->write(m_reply->readAll());
    });
    connect(m_reply, &QNetworkReply::downloadProgress, this, [this, tag](qint64 received, qint64 total) {
        if (total <= 0)
            return;
        const int percent = int(received * 100 / total);
        if (percent / kProgressStep == m_lastProgress / kProgressStep)
            return;
        m_lastProgress = percent;
        emit statusChanged(tr("Imagens do TCG Pocket: baixando o pacote %1... %2% de %3 MB")
                               .arg(tag)
                               .arg(percent)
                               .arg(total / (1024 * 1024)));
    });
    connect(m_reply, &QNetworkReply::finished, this, [this, tag] {
        QNetworkReply *reply = m_reply;
        m_reply = nullptr;
        reply->deleteLater();
        m_zip->write(reply->readAll());
        m_zip->close();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || status != 200) {
            fail(tr("download interrompido (%1)").arg(reply->errorString()));
            return;
        }
        extract(tag);
    });
}

void PocketImagePackService::extract(const QString &tag)
{
    emit statusChanged(tr("Imagens do TCG Pocket: extraindo as imagens..."));
    const QString target = m_workDir + QStringLiteral("/x");
    QDir().mkpath(target);

    m_tar = new QProcess(this);
    m_tar->setProgram(tarProgram());
    m_tar->setArguments({QStringLiteral("-xf"), m_zip->fileName(), QStringLiteral("-C"), target, kImagesInZip});
    connect(m_tar, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return; // demais erros chegam também em finished
        m_tar->deleteLater();
        m_tar = nullptr;
        fail(tr("tar.exe não encontrado"));
    });
    connect(m_tar, &QProcess::finished, this, [this, tag](int exitCode, QProcess::ExitStatus status) {
        const QString output = QString::fromLocal8Bit(m_tar->readAllStandardError()).trimmed();
        m_tar->deleteLater();
        m_tar = nullptr;
        if (status != QProcess::NormalExit || exitCode != 0) {
            fail(tr("falha ao extrair (%1)").arg(output));
            return;
        }
        install(tag);
    });
    m_tar->start();
}

void PocketImagePackService::install(const QString &tag)
{
    const int count = installImages(m_workDir + QStringLiteral("/x/") + kImagesInZip, m_libraryDir);
    if (count == 0) {
        fail(tr("o pacote não trouxe imagens"));
        return;
    }
    const QJsonObject installed{{QStringLiteral("tag"), tag}, {QStringLiteral("images"), count}};
    m_repository->saveSourceDocument(kDocSource, kDocLanguage, kDocInstalled, {},
                                     QJsonDocument(installed).toJson(QJsonDocument::Compact));
    cleanWorkDir();
    qCInfo(lcPocketPack) << "pacote" << tag << "instalado:" << count << "imagens";
    emit statusChanged(tr("Imagens do TCG Pocket: %1 imagens instaladas (pacote %2).").arg(count).arg(tag));
    emit imagesInstalled(count);
    m_running = false;
    emit finished(true);
}

void PocketImagePackService::fail(const QString &message)
{
    qCWarning(lcPocketPack) << message;
    cleanWorkDir();
    emit statusChanged(tr("Imagens do TCG Pocket: %1. Tenta de novo na próxima abertura.").arg(message));
    m_running = false;
    emit finished(false);
}

void PocketImagePackService::cleanWorkDir()
{
    if (m_zip) {
        m_zip->close();
        m_zip->deleteLater();
        m_zip = nullptr;
    }
    if (!m_workDir.isEmpty())
        QDir(m_workDir).removeRecursively();
}

} // namespace vx::services
