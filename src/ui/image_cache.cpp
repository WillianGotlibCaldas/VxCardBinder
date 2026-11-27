#include "ui/image_cache.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QUrl>

namespace vx::ui {

namespace {

constexpr int kMaxParallelDownloads = 6;
constexpr int kMemoryBudgetKb = 200 * 1024;
const QString kQualitySuffix = QStringLiteral("/low.webp");

int costInKb(const QPixmap &pixmap)
{
    return qMax(1, pixmap.width() * pixmap.height() * pixmap.depth() / 8 / 1024);
}

} // namespace

ImageCache::ImageCache(QNetworkAccessManager *network, QString cacheDir, QString fallbackLanguage, QObject *parent)
    : QObject(parent)
    , m_network(network)
    , m_cacheDir(std::move(cacheDir))
    , m_fallbackLanguage(std::move(fallbackLanguage))
{
    m_memory.setMaxCost(kMemoryBudgetKb);
}

QString ImageCache::fallbackUrl(const QString &baseUrl, const QString &fallbackLanguage)
{
    if (fallbackLanguage.isEmpty())
        return {};
    QUrl url(baseUrl);
    // O primeiro trecho do caminho é o idioma: /pt/xy/xy6/1
    QStringList segments = url.path().split(u'/', Qt::SkipEmptyParts);
    if (segments.size() < 2 || segments.first() == fallbackLanguage)
        return {};
    segments.first() = fallbackLanguage;
    url.setPath(u'/' + segments.join(u'/'));
    return url.toString();
}

QString ImageCache::filePathFor(const QString &baseUrl) const
{
    // Espelha o caminho da URL: pt-br/tcgp/A1/001/low.webp
    QString path = QUrl(baseUrl).path();
    path.remove(QStringLiteral(".."));
    return QDir::cleanPath(m_cacheDir + u'/' + path + kQualitySuffix);
}

QPixmap ImageCache::pixmap(const QString &baseUrl, State *state)
{
    auto setState = [state](State value) {
        if (state)
            *state = value;
    };

    if (baseUrl.isEmpty() || m_failed.contains(baseUrl)) {
        setState(State::Unavailable);
        return {};
    }

    if (const QPixmap *cached = m_memory.object(baseUrl)) {
        setState(State::Ready);
        return *cached;
    }

    const QString file = filePathFor(baseUrl);
    if (QFileInfo::exists(file)) {
        QPixmap loaded;
        if (loaded.load(file)) {
            m_memory.insert(baseUrl, new QPixmap(loaded), costInKb(loaded));
            setState(State::Ready);
            return loaded;
        }
        QFile::remove(file); // arquivo corrompido: baixa de novo
    }

    enqueue(baseUrl);
    setState(State::Loading);
    return {};
}

void ImageCache::enqueue(const QString &baseUrl)
{
    if (m_pending.contains(baseUrl)) {
        // Já na fila: sobe para o topo, pois voltou a ficar visível.
        if (m_queue.removeOne(baseUrl))
            m_queue.append(baseUrl);
        return;
    }
    m_pending.insert(baseUrl);
    m_queue.append(baseUrl);
    pump();
}

void ImageCache::pump()
{
    while (m_inFlight < kMaxParallelDownloads && !m_queue.isEmpty()) {
        const QString baseUrl = m_queue.takeLast();
        ++m_inFlight;

        // O arquivo em disco fica sempre com o nome da URL original
        const QString sourceUrl = m_usingFallback.contains(baseUrl)
            ? fallbackUrl(baseUrl, m_fallbackLanguage)
            : baseUrl;
        QNetworkRequest request(QUrl(sourceUrl + kQualitySuffix));
        request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("VxCardBinder"));
        request.setTransferTimeout(30'000);
        QNetworkReply *reply = m_network->get(request);

        connect(reply, &QNetworkReply::finished, this, [this, reply, baseUrl] {
            reply->deleteLater();
            --m_inFlight;

            const QByteArray bytes = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();
            QImage probe;
            const bool ok = !bytes.isEmpty() && probe.loadFromData(bytes);
            if (!ok && !m_usingFallback.contains(baseUrl)
                && !fallbackUrl(baseUrl, m_fallbackLanguage).isEmpty()) {
                // Regra R1: imagem que não abre no idioma original vem do idioma de reserva
                m_usingFallback.insert(baseUrl);
                m_queue.append(baseUrl);
                pump();
                return;
            }

            m_pending.remove(baseUrl);
            if (!ok) {
                m_failed.insert(baseUrl);
            } else {
                const QString file = filePathFor(baseUrl);
                QDir().mkpath(QFileInfo(file).absolutePath());
                QSaveFile out(file);
                if (out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size())
                    out.commit();
                const QPixmap pixmap = QPixmap::fromImage(probe);
                m_memory.insert(baseUrl, new QPixmap(pixmap), costInKb(pixmap));
            }
            emit imageReady(baseUrl);
            pump();
        });
    }
}

} // namespace vx::ui
