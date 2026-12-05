#include "download_thread.h"

#include "download_pipeline.h"
#include "game_services.h"

#include "foundation/app_paths.h"
#include "library_database.h"
#include "services/image_library.h"
#include "storage/catalog_repository.h"
#include "storage/database.h"
#include "storage/image_pack.h"
#include "storage/image_repository.h"

#include <QNetworkAccessManager>
#include <QTimer>

#include <memory>

namespace {

// Cálculo dos acabamentos: espera as gravações assentarem, depois lotes
// seguidos com uma pausa curta para os eventos da sequência
constexpr int kVariantsDelayMs = 3000;
constexpr int kVariantsBatchGapMs = 20;

} // namespace

DownloadThread::DownloadThread(const GameServices *game, vx::foundation::LibraryInfo info, QObject *parent)
    : QThread(parent)
    , m_game(game)
    , m_info(std::move(info))
{
}

DownloadThread::~DownloadThread()
{
    // Downloads em andamento são abandonados; o que já foi gravado fica.
    quit();
    wait();
}

void DownloadThread::requestUpdate()
{
    // Antes de a sequência existir não há o que pedir: ela começa sozinha.
    if (m_ready)
        emit updateRequested(QPrivateSignal());
}

void DownloadThread::prioritize(const QStringList &cardIds)
{
    // Guardado para a sequência que ainda está sendo montada
    m_priority = cardIds;
    if (m_ready)
        emit priorityRequested(cardIds, QPrivateSignal());
}

void DownloadThread::onPipelineReady()
{
    m_ready = true;
    if (!m_priority.isEmpty())
        emit priorityRequested(m_priority, QPrivateSignal());
}

void DownloadThread::run()
{
    // Tudo abaixo é criado, usado e destruído nesta thread (a conexão SQLite
    // e a rede só podem ser usadas na thread que as criou). A ordem de
    // declaração é a de criação; a destruição é a inversa.
    vx::storage::Database database(QStringLiteral("vx_%1_downloads").arg(m_info.id));
    QString error;
    // O atualizador pode abrir antes da janela: prepara também (com trava)
    if (!prepareLibrary(m_info.id, &error) || !openLibraryDatabase(database, m_info.id, &error)) {
        emit statusChanged(stages::catalog(), tr("Downloads parados: %1").arg(error));
        emit finished();
        return;
    }

    {
        QNetworkAccessManager network;
        vx::storage::CatalogRepository catalog(database.connection());
        vx::storage::ImageRepository imageRecords(database.connection());
        m_game->configureCatalog(&catalog);
        // Só o download em segundo plano (regra R3). As imagens que a janela
        // pede vêm da biblioteca de imagens da própria janela.
        // Imagens que já vieram no instalador não são baixadas
        vx::storage::ImagePack pack(QStringLiteral("vx_%1_downloads_pack").arg(m_info.id));
        pack.open(vx::foundation::seedImagePackPath(m_info.id));
        vx::services::ImageLibrary imageLibrary(&network, &imageRecords, &catalog,
                                                vx::foundation::imageLibraryDir(m_info.id),
                                                QStringLiteral("en"));
        imageLibrary.setImagePack(&pack);

        LibraryResources resources;
        resources.info = m_info;
        resources.network = &network;
        resources.catalog = &catalog;
        resources.imageRecords = &imageRecords;
        resources.imageLibrary = &imageLibrary;

        const std::unique_ptr<DownloadPipeline> pipeline = m_game->createDownloads(resources);
        if (!pipeline) {
            emit finished();
            return;
        }

        // Sinais da sequência -> sinais deste objeto, entregues na thread da janela
        DownloadPipeline *source = pipeline.get();
        connect(source, &DownloadPipeline::statusChanged, this, &DownloadThread::statusChanged);
        connect(source, &DownloadPipeline::catalogChanged, this, &DownloadThread::catalogChanged);
        connect(source, &DownloadPipeline::raritiesUpdated, this, &DownloadThread::raritiesUpdated);
        connect(source, &DownloadPipeline::raritiesChecked, this, &DownloadThread::raritiesChecked);
        connect(source, &DownloadPipeline::cardDetailsSaved, this, &DownloadThread::cardDetailsSaved);
        connect(source, &DownloadPipeline::finished, this, &DownloadThread::finished);
        connect(&imageLibrary, &vx::services::ImageLibrary::statusChanged, this,
                [this](const QString &message) { emit statusChanged(stages::images(), message); });
        // Pedidos da janela -> sequência, entregues nesta thread
        connect(this, &DownloadThread::updateRequested, source, &DownloadPipeline::start);
        connect(this, &DownloadThread::priorityRequested, source, &DownloadPipeline::prioritize);

        // Acabamentos calculados do JSON (coluna variants): a leitura do
        // catálogo na janela não precisa abrir os JSONs. Em lotes curtos, para
        // não segurar a sequência; recomeça quando cartas novas são gravadas.
        QTimer variantsTimer;
        variantsTimer.setSingleShot(true);
        connect(&variantsTimer, &QTimer::timeout, &variantsTimer, [&catalog, &variantsTimer] {
            if (catalog.fillMissingVariants() > 0)
                variantsTimer.start(kVariantsBatchGapMs);
        });
        const auto scheduleVariants = [&variantsTimer] {
            if (!variantsTimer.isActive())
                variantsTimer.start(kVariantsDelayMs);
        };
        connect(source, &DownloadPipeline::catalogChanged, &variantsTimer, scheduleVariants);
        connect(source, &DownloadPipeline::cardDetailsSaved, &variantsTimer, scheduleVariants);
        variantsTimer.start(0);

        QMetaObject::invokeMethod(this, &DownloadThread::onPipelineReady, Qt::QueuedConnection);
        source->start();
        exec();
    }
}
