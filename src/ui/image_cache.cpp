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

ImageCache::ImageCache(QNetworkAccessManager *network, QString cacheDir, QObject *parent)
    : QObject(parent)
    , m_network(network)
    , m_cacheDir(std::move(cacheDir))
{
    m_memory.setMaxCost(kMemoryBudgetKb);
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

        QNetworkRequest request(QUrl(baseUrl + kQualitySuffix));
        request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("VxCardBinder"));
        request.setTransferTimeout(30'000);
        QNetworkReply *reply = m_network->get(request);

        connect(reply, &QNetworkReply::finished, this, [this, reply, baseUrl] {
            reply->deleteLater();
            --m_inFlight;
            m_pending.remove(baseUrl);

            const QByteArray bytes = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();
            QImage probe;
            if (bytes.isEmpty() || !probe.loadFromData(bytes)) {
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
