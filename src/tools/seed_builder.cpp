// VxSeedBuilder: gera a semente do instalador de cada biblioteca (jogo):
//   <saída>\<jogo>\catalog.db   catálogo compacto (JSON enxuto e comprimido,
//                               acabamentos calculados, sem registro de
//                               imagens locais) com a data da semente
//   <saída>\<jogo>\images.pack  imagens exibidas na grade: cartas em WebP de
//                               366 px (qualidade 70; Magic: 300 px,
//                               qualidade 40), logos e símbolos
//
// O catálogo vem da biblioteca deste computador (catalog.db ou o
// collection.db antigo). As imagens vêm da biblioteca de imagens local; as
// que faltam são baixadas das mesmas fontes do programa. O pacote é retomado
// de onde parou se a ferramenta for interrompida.
//
// Uso: VxSeedBuilder <pasta de saída> [jogo ...] [--paralelo N] [--sem-download]
//      sem jogo: todos (pokemon, magic)

#include "game_services.h"
#include "library_database.h"

#include "foundation/app_paths.h"
#include "foundation/libraries.h"
#include "services/image_library.h"
#include "storage/catalog_repository.h"
#include "storage/database.h"
#include "storage/image_pack.h"
#include "storage/image_repository.h"
#include "storage/library_files.h"

#include <QBuffer>
#include <QCommandLineParser>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QImageWriter>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTextStream>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>

#include <memory>

namespace {

// Conversão das cartas no pacote: largura máxima e qualidade WebP
struct CardEncoding
{
    int width;
    int quality;

    // Gravado em pack_info ("card_encoding"), para saber se o pacote precisa
    // ser reconvertido
    QString tag() const { return QStringLiteral("%1/q%2").arg(width).arg(quality); }
};

// Carta na grade: 180 px de largura; 366 px fica nítido em telas de até 200%.
// Magic tem cerca de 100 mil imagens: com 300 px q40 o pacote fica em
// ~1,2 GB e o instalador cabe no limite de 2 GiB por arquivo das releases do
// GitHub, ainda nítido em telas de até 150%.
constexpr CardEncoding kDefaultCards{366, 70};
constexpr CardEncoding kMagicCards{300, 40};
// Pacotes gerados antes de existir "card_encoding" usavam o padrão
constexpr CardEncoding kLegacyCards{366, 70};
constexpr int kLogoQuality = 90;

CardEncoding cardEncodingFor(const QString &libraryId)
{
    return libraryId == u"magic" ? kMagicCards : kDefaultCards;
}
constexpr int kMaxRetries = 4;

QTextStream &out()
{
    static QTextStream stream(stdout);
    return stream;
}

void say(const QString &text)
{
    out() << text << Qt::endl;
}

QString megabytes(qint64 bytes)
{
    return QString::number(double(bytes) / (1024.0 * 1024.0), 'f', 1) + QStringLiteral(" MB");
}

bool isSvg(const QByteArray &bytes)
{
    const QByteArray head = bytes.left(256).trimmed();
    return head.startsWith("<svg") || ((head.startsWith("<?xml") || head.startsWith("<!--")) && bytes.contains("<svg"));
}

QByteArray encodeWebp(const QImage &image, int quality)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    QImageWriter writer(&buffer, "webp");
    writer.setQuality(quality);
    return writer.write(image) ? bytes : QByteArray();
}

// Imagem como vai no pacote. Cartas: no máximo `card.width` px de largura,
// WebP na qualidade `card.quality`. Logos e símbolos: WebP (mantém a
// transparência) ou o original, o menor. SVG fica como está. Vazio: não é uma
// imagem.
QByteArray convertForPack(const QByteArray &original, const QString &quality, const CardEncoding &card)
{
    if (isSvg(original))
        return original;
    QImage image = QImage::fromData(original);
    if (image.isNull())
        return {};
    const bool isWebp = original.startsWith("RIFF") && original.mid(8, 4) == "WEBP";
    if (quality == u"low" || quality == u"high") {
        const bool resized = image.width() > card.width;
        if (resized)
            image = image.scaledToWidth(card.width, Qt::SmoothTransformation);
        const QByteArray encoded = encodeWebp(image, card.quality);
        if (!resized && isWebp && original.size() <= encoded.size())
            return original;
        return encoded.isEmpty() ? original : encoded;
    }
    const QByteArray encoded = encodeWebp(image, kLogoQuality);
    if (encoded.isEmpty() || (isWebp && original.size() <= encoded.size()))
        return original;
    return encoded.size() < original.size() ? encoded : original;
}

struct Wanted
{
    QString baseUrl;
    QString quality;
};

// Monta o pacote de uma biblioteca
class PackBuilder : public QObject
{
public:
    PackBuilder(vx::storage::ImagePackWriter *writer, QString libraryDir, QHash<QString, QString> localFiles,
                int parallel, bool download, CardEncoding card)
        : m_writer(writer)
        , m_card(card)
        , m_libraryDir(std::move(libraryDir))
        , m_localFiles(std::move(localFiles))
        , m_parallel(parallel)
        , m_download(download)
    {
        m_network.setTransferTimeout(60'000);
    }

    void run(const QList<Wanted> &wanted)
    {
        m_timer.start();
        m_total = int(wanted.size());
        int fromLibrary = 0;
        for (const Wanted &item : wanted) {
            if (m_writer->contains(item.baseUrl, item.quality)) {
                ++m_already;
                continue;
            }
            const QByteArray local = readLocal(item);
            if (!local.isEmpty()) {
                ++fromLibrary;
                convert(item, local);
                continue;
            }
            if (!m_download || item.baseUrl.startsWith(u"vxpack:")) {
                ++m_missing;
                continue;
            }
            m_queue.append({item, 0, false});
        }
        say(QStringLiteral("  %1 imagens: %2 já no pacote, %3 da biblioteca local, %4 a baixar")
                .arg(m_total)
                .arg(m_already)
                .arg(fromLibrary)
                .arg(m_queue.size()));

        QEventLoop loop;
        m_loop = &loop;
        pump();
        if (!isDone())
            loop.exec();
        m_loop = nullptr;
        QThreadPool::globalInstance()->waitForDone();
        QCoreApplication::processEvents(); // últimas conversões
        say(QStringLiteral("  pacote: %1 novas, %2 sem imagem na fonte, %3 no total, %4 s")
                .arg(m_added)
                .arg(m_missing)
                .arg(megabytes(m_writer->totalBytes()))
                .arg(m_timer.elapsed() / 1000));
    }

private:
    struct Job
    {
        Wanted item;
        int attempt = 0;
        bool fallback = false; // idioma de reserva (TCGdex) ou PNG (logos)
    };

    QByteArray readLocal(const Wanted &item) const
    {
        QString relative = m_localFiles.value(item.quality + u'|' + item.baseUrl);
        if (relative.isEmpty())
            relative = vx::services::ImageLibrary::relativePathFor(item.baseUrl, item.quality);
        QFile file(m_libraryDir + u'/' + relative);
        if (!file.open(QIODevice::ReadOnly))
            return {};
        return file.readAll();
    }

    // Conversão em outra thread; a gravação no pacote, nesta
    void convert(const Wanted &item, const QByteArray &bytes)
    {
        ++m_converting;
        QPointer<PackBuilder> self(this);
        QThreadPool::globalInstance()->start([self, item, bytes, card = m_card] {
            const QByteArray packed = convertForPack(bytes, item.quality, card);
            QMetaObject::invokeMethod(
                QCoreApplication::instance(),
                [self, item, packed] {
                    if (self)
                        self->store(item, packed);
                },
                Qt::QueuedConnection);
        });
    }

    void store(const Wanted &item, const QByteArray &packed)
    {
        --m_converting;
        if (packed.isEmpty()) {
            ++m_missing;
        } else {
            QString error;
            if (m_writer->add(item.baseUrl, item.quality, packed, &error))
                ++m_added;
            else
                say(QStringLiteral("  erro ao gravar %1: %2").arg(item.baseUrl, error));
        }
        const int done = m_added + m_missing;
        if (done > 0 && done % 1000 == 0) {
            say(QStringLiteral("  %1 de %2 (%3 s)")
                    .arg(done + m_already)
                    .arg(m_total)
                    .arg(m_timer.elapsed() / 1000));
        }
        finishIfDone();
    }

    static QString urlFor(const Job &job)
    {
        if (!job.fallback)
            return vx::services::ImageLibrary::downloadUrlFor(job.item.baseUrl, job.item.quality);
        const QString fallback = vx::services::ImageLibrary::fallbackUrl(job.item.baseUrl, QStringLiteral("en"));
        if (!fallback.isEmpty())
            return vx::services::ImageLibrary::downloadUrlFor(fallback, job.item.quality);
        // Logos e símbolos que só existem em PNG
        return vx::services::ImageLibrary::downloadUrlFor(job.item.baseUrl, job.item.quality, QStringLiteral("png"));
    }

    void pump()
    {
        while (m_inFlight < m_parallel && !m_queue.isEmpty())
            start(m_queue.takeFirst());
        finishIfDone();
    }

    void start(const Job &job)
    {
        ++m_inFlight;
        QNetworkRequest request{QUrl(urlFor(job))};
        request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("VxCardBinder-SeedBuilder/1.0"));
        request.setRawHeader("Accept", "image/*,*/*;q=0.8");
        QNetworkReply *reply = m_network.get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply, job] {
            reply->deleteLater();
            --m_inFlight;
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QByteArray bytes = reply->readAll();
            if (reply->error() == QNetworkReply::NoError && !bytes.isEmpty()) {
                convert(job.item, bytes);
            } else if ((status == 429 || status == 503 || status == 0) && job.attempt < kMaxRetries) {
                // Fonte pedindo calma (ou rede instável): espera e tenta de novo
                Job retry = job;
                ++retry.attempt;
                ++m_waiting;
                QTimer::singleShot(5'000 * (1 << job.attempt), this, [this, retry] {
                    --m_waiting;
                    m_queue.prepend(retry);
                    pump();
                });
            } else if (!job.fallback) {
                Job fallback = job;
                fallback.fallback = true;
                fallback.attempt = 0;
                m_queue.prepend(fallback);
            } else {
                ++m_missing;
            }
            pump();
        });
    }

    bool isDone() const { return m_queue.isEmpty() && m_inFlight == 0 && m_waiting == 0 && m_converting == 0; }

    void finishIfDone()
    {
        if (m_loop && isDone())
            m_loop->quit();
    }

    vx::storage::ImagePackWriter *m_writer;
    CardEncoding m_card;
    QString m_libraryDir;
    QHash<QString, QString> m_localFiles; // qualidade|url -> arquivo relativo
    int m_parallel;
    bool m_download;
    QNetworkAccessManager m_network;
    QList<Job> m_queue;
    QEventLoop *m_loop = nullptr;
    QElapsedTimer m_timer;
    int m_total = 0;
    int m_already = 0;
    int m_added = 0;
    int m_missing = 0;
    int m_inFlight = 0;
    int m_waiting = 0;
    int m_converting = 0;
};

bool execSql(const QSqlDatabase &db, const QString &sql, QString *error)
{
    QSqlQuery query(db);
    if (query.exec(sql))
        return true;
    *error = query.lastError().text();
    return false;
}

// Cópia compacta do catálogo local em `target`
bool copyCatalog(const QString &libraryId, const QString &target, QString *error)
{
    const vx::storage::LibraryFiles files = libraryFiles(libraryId);
    QFile::remove(target);
    if (QFileInfo::exists(files.catalog)) {
        bool ok = false;
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("seed_source"));
            db.setDatabaseName(files.catalog);
            db.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=10000"));
            if (db.open()) {
                QSqlQuery query(db);
                query.prepare(QStringLiteral("VACUUM INTO ?"));
                query.addBindValue(target);
                ok = query.exec();
                if (!ok)
                    *error = query.lastError().text();
                query.finish();
                db.close();
            } else {
                *error = db.lastError().text();
            }
        }
        QSqlDatabase::removeDatabase(QStringLiteral("seed_source"));
        return ok;
    }
    if (QFileInfo::exists(files.legacy)) {
        say(QStringLiteral("  convertendo %1").arg(QDir::toNativeSeparators(files.legacy)));
        return vx::storage::Database::migrateLegacy(files.legacy, error)
               && vx::storage::convertLegacyCatalog(files.legacy, target, error);
    }
    *error = QStringLiteral("biblioteca sem catálogo neste computador (abra o VxCardBinder e atualize)");
    return false;
}

// Pacote gerado com outra conversão das cartas: reconverte as imagens que já
// estão nele a partir delas mesmas, sem baixar de novo. Só reduz (largura
// menor ou qualidade mais baixa); para aumentar, apague o pacote.
bool reencodeCards(vx::storage::ImagePackWriter *writer, const CardEncoding &card, QString *error)
{
    QString current = writer->info(QStringLiteral("card_encoding"));
    if (current.isEmpty() && writer->count() > 0)
        current = kLegacyCards.tag();
    if (current == card.tag())
        return true;
    if (!current.isEmpty()) {
        say(QStringLiteral("  reconvertendo cartas do pacote: %1 -> %2").arg(current, card.tag()));
        QElapsedTimer timer;
        timer.start();
        qint64 afterRow = 0;
        int done = 0;
        for (;;) {
            const QList<vx::storage::ImagePackWriter::Entry> batch =
                writer->entries(QStringLiteral("low"), &afterRow, 1000);
            if (batch.isEmpty())
                break;
            QList<QByteArray> converted(batch.size());
            for (qsizetype i = 0; i < batch.size(); ++i) {
                QThreadPool::globalInstance()->start([&batch, &converted, &card, i] {
                    converted[i] = convertForPack(batch[i].data, batch[i].quality, card);
                });
            }
            QThreadPool::globalInstance()->waitForDone();
            for (qsizetype i = 0; i < batch.size(); ++i) {
                if (!converted[i].isEmpty() && converted[i] != batch[i].data
                    && !writer->add(batch[i].baseUrl, batch[i].quality, converted[i], error))
                    return false;
            }
            done += int(batch.size());
            say(QStringLiteral("    %1 cartas, %2 s").arg(done).arg(timer.elapsed() / 1000));
        }
    }
    return writer->setInfo(QStringLiteral("card_encoding"), card.tag(), error);
}

bool buildLibrary(const vx::foundation::LibraryInfo &info, const QString &outRoot, int parallel, bool download)
{
    say(QStringLiteral("== %1").arg(info.name));
    const QString outDir = outRoot + u'/' + info.id;
    QDir().mkpath(outDir);
    const QString builtAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    const QString building = outDir + QStringLiteral("/catalog.db.building");
    QString error;

    if (!copyCatalog(info.id, building, &error)) {
        say(QStringLiteral("  falhou: %1").arg(error));
        return false;
    }

    QList<Wanted> wanted;
    QHash<QString, QString> localFiles;
    {
        vx::storage::Database database(QStringLiteral("seed_catalog"));
        if (!database.open(building, QStringLiteral(":memory:"), &error)) {
            say(QStringLiteral("  falhou: %1").arg(error));
            return false;
        }
        const QSqlDatabase db = database.connection();
        QNetworkAccessManager network;
        vx::storage::CatalogRepository catalog(db);
        vx::storage::ImageRepository records(db);
        vx::services::ImageLibrary unused(&network, &records, &catalog, vx::foundation::imageLibraryDir(info.id), {});
        LibraryResources resources;
        resources.info = info;
        resources.network = &network;
        resources.catalog = &catalog;
        resources.imageRecords = &records;
        resources.imageLibrary = &unused;
        const std::unique_ptr<GameServices> game = createGameServices(resources);
        game->configureCatalog(&catalog);

        // Acabamentos ainda não calculados: a semente vai pronta
        while (catalog.fillMissingVariants(5000) > 0) {
        }

        // Imagens da grade: as mesmas que o programa baixaria em segundo plano
        for (const vx::domain::CardSet &set : catalog.loadDisplaySets()) {
            if (!set.logoUrl.isEmpty())
                wanted.append({set.logoUrl, QStringLiteral("logo")});
            if (!set.symbolUrl.isEmpty())
                wanted.append({set.symbolUrl, QStringLiteral("symbol")});
        }
        QSet<QString> seen;
        for (const vx::domain::CatalogEntry &entry : catalog.loadCatalog()) {
            if (!entry.card.imageUrl.isEmpty() && !seen.contains(entry.card.imageUrl)) {
                seen.insert(entry.card.imageUrl);
                wanted.append({entry.card.imageUrl, QStringLiteral("low")});
            }
        }

        // Arquivos já baixados aqui; o registro não vai na semente (os
        // arquivos não vão junto)
        {
            QSqlQuery query(db);
            query.exec(QStringLiteral("SELECT quality, source_url, file_path FROM images WHERE status = 'ok'"));
            while (query.next())
                localFiles.insert(query.value(0).toString() + u'|' + query.value(1).toString(),
                                  query.value(2).toString());
        }

        QSqlQuery seedInfo(db);
        seedInfo.prepare(QStringLiteral("INSERT OR REPLACE INTO catalog_info (key, value) VALUES ('seed_built_at', ?)"));
        seedInfo.addBindValue(builtAt);
        if (!execSql(db, QStringLiteral("DELETE FROM images"), &error) || !seedInfo.exec()) {
            say(QStringLiteral("  falhou: %1").arg(error.isEmpty() ? seedInfo.lastError().text() : error));
            return false;
        }
        seedInfo.finish();
        // Sem WAL: o arquivo é copiado da pasta do programa
        execSql(db, QStringLiteral("PRAGMA journal_mode = DELETE"), &error);
        execSql(db, QStringLiteral("VACUUM"), &error);
    }

    const QString catalogPath = outDir + QStringLiteral("/catalog.db");
    QFile::remove(catalogPath);
    if (!QFile::rename(building, catalogPath)) {
        say(QStringLiteral("  falhou: não foi possível gravar %1").arg(catalogPath));
        return false;
    }
    say(QStringLiteral("  catálogo: %1").arg(megabytes(QFileInfo(catalogPath).size())));

    const QString packPath = outDir + QStringLiteral("/images.pack");
    {
        vx::storage::ImagePackWriter writer(QStringLiteral("seed_pack_") + info.id);
        if (!writer.open(packPath, &error)) {
            say(QStringLiteral("  falhou: %1").arg(error));
            return false;
        }
        const CardEncoding card = cardEncodingFor(info.id);
        if (!reencodeCards(&writer, card, &error)) {
            say(QStringLiteral("  falhou: %1").arg(error));
            return false;
        }
        PackBuilder builder(&writer, vx::foundation::imageLibraryDir(info.id), localFiles, parallel, download, card);
        builder.run(wanted);
        if (!writer.finish(builtAt, &error)) {
            say(QStringLiteral("  falhou: %1").arg(error));
            return false;
        }
        say(QStringLiteral("  images.pack: %1 (%2 imagens)")
                .arg(megabytes(QFileInfo(packPath).size()))
                .arg(writer.count()));
    }
    return true;
}

} // namespace

int main(int argc, char **argv)
{
    // Codificar WebP precisa do módulo de imagens; sem janela
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("VxSeedBuilder"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Gera a semente do instalador (catálogo e pacote de imagens)."));
    parser.addHelpOption();
    parser.addPositionalArgument(QStringLiteral("saida"),
                                 QStringLiteral("Pasta de saída (ex.: ci\\win\\installer_contents\\seed)"));
    parser.addPositionalArgument(QStringLiteral("jogos"), QStringLiteral("Bibliotecas (padrão: todas)"),
                                 QStringLiteral("[jogo...]"));
    const QCommandLineOption parallelOption(QStringLiteral("paralelo"),
                                            QStringLiteral("Downloads simultâneos (padrão 8)."), QStringLiteral("N"),
                                            QStringLiteral("8"));
    const QCommandLineOption offlineOption(QStringLiteral("sem-download"),
                                           QStringLiteral("Só usa as imagens já baixadas neste computador."));
    parser.addOption(parallelOption);
    parser.addOption(offlineOption);
    parser.process(app);

    const QStringList args = parser.positionalArguments();
    if (args.isEmpty())
        parser.showHelp(1);
    const QString outRoot = QDir(args.first()).absolutePath();
    QStringList ids = args.mid(1);
    if (ids.isEmpty()) {
        for (const vx::foundation::LibraryInfo &info : vx::foundation::libraries())
            ids << info.id;
    }

    QThreadPool::globalInstance()->setMaxThreadCount(qMax(2, QThread::idealThreadCount() - 1));
    bool ok = true;
    for (const QString &id : std::as_const(ids)) {
        ok = buildLibrary(vx::foundation::libraryOrDefault(id), outRoot,
                          qMax(1, parser.value(parallelOption).toInt()), !parser.isSet(offlineOption))
             && ok;
    }
    return ok ? 0 : 1;
}
