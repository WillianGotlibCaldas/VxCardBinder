#include "image_thread.h"

#include "game_services.h"

#include "foundation/app_paths.h"
#include "services/image_library.h"
#include "storage/catalog_repository.h"
#include "storage/database.h"
#include "storage/image_repository.h"
#include "ui/image_cache.h"

#include <QHash>
#include <QNetworkAccessManager>
#include <QSet>

ImageThread::ImageThread(const GameServices *game, vx::foundation::LibraryInfo info, QObject *parent)
    : QThread(parent)
    , m_game(game)
    , m_info(std::move(info))
{
}

ImageThread::~ImageThread()
{
    quit();
    wait();
}

void ImageThread::request(const QString &baseUrl, const QString &quality)
{
    if (!m_ready) {
        m_early.append({baseUrl, quality});
        return;
    }
    emit requested(baseUrl, quality, QPrivateSignal());
}

void ImageThread::onReady()
{
    m_ready = true;
    const QList<QPair<QString, QString>> early = std::exchange(m_early, {});
    for (const auto &[baseUrl, quality] : early)
        emit requested(baseUrl, quality, QPrivateSignal());
}

void ImageThread::run()
{
    // Tudo criado, usado e destruído nesta thread
    vx::storage::Database database(QStringLiteral("vx_%1_images").arg(m_info.id));
    if (!database.open(vx::foundation::databaseFilePath(m_info.id)))
        return; // sem base, a janela mostra "Carregando..." nas imagens

    {
        QNetworkAccessManager network;
        vx::storage::CatalogRepository catalog(database.connection());
        vx::storage::ImageRepository imageRecords(database.connection());
        m_game->configureCatalog(&catalog);
        vx::services::ImageLibrary library(&network, &imageRecords, &catalog,
                                           vx::foundation::imageLibraryDir(m_info.id), QStringLiteral("en"));

        // Pedidos que esperam download, por chave qualidade|url
        QSet<QString> waiting;
        auto key = [](const QString &baseUrl, const QString &quality) { return quality + u'|' + baseUrl; };

        // Responde se o arquivo já existe ou se não há imagem; senão espera
        auto answer = [&](const QString &baseUrl, const QString &quality) {
            vx::services::ImageLibrary::State state = vx::services::ImageLibrary::State::Unavailable;
            const QString file = library.fileFor(baseUrl, quality, &state);
            if (state == vx::services::ImageLibrary::State::Loading) {
                waiting.insert(key(baseUrl, quality));
                return;
            }
            waiting.remove(key(baseUrl, quality));
            emit delivered(baseUrl, quality, vx::ui::ImageCache::decodeFile(file));
        };

        QObject receiver; // contexto nesta thread
        connect(this, &ImageThread::requested, &receiver, answer);
        connect(&library, &vx::services::ImageLibrary::imageReady, &receiver,
                [&](const QString &baseUrl, const QString &quality) {
                    if (waiting.contains(key(baseUrl, quality)))
                        answer(baseUrl, quality);
                });

        QMetaObject::invokeMethod(this, &ImageThread::onReady, Qt::QueuedConnection);
        exec();
    }
}
