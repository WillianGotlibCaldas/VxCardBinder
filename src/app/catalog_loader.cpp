#include "catalog_loader.h"

#include "game_services.h"

#include "foundation/app_paths.h"
#include "library_database.h"
#include "storage/catalog_repository.h"
#include "storage/database.h"
#include "storage/deck_repository.h"
#include "storage/image_repository.h"

namespace {

// Tudo o que a janela mostra do catálogo e do menu lateral
size_t catalogFingerprint(const QList<vx::domain::CatalogEntry> &entries, const QList<vx::domain::CardSet> &sets)
{
    auto combine = [](size_t seed, size_t value) {
        return seed ^ (value + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2));
    };
    size_t seed = 0;
    for (const vx::domain::CatalogEntry &entry : entries) {
        const vx::domain::Card &card = entry.card;
        for (const QString *text : {&card.language, &card.id, &card.setId, &card.localId, &card.name, &card.imageUrl,
                                    &card.rarity, &card.category, &card.illustrator, &entry.setName})
            seed = combine(seed, qHash(*text));
        seed = combine(seed, qHash(card.position));
        seed = combine(seed, qHash(card.detailsLoaded));
        seed = combine(seed, qHash(card.variants));
        seed = combine(seed, qHash(entry.setOfficialCount));
    }
    for (const vx::domain::CardSet &set : sets) {
        for (const QString *text : {&set.id, &set.name, &set.serieName, &set.releaseDate, &set.symbolUrl})
            seed = combine(seed, qHash(*text));
    }
    return seed;
}

} // namespace

CatalogLoader::CatalogLoader(const GameServices *game, vx::foundation::LibraryInfo info, QObject *parent)
    : QThread(parent)
    , m_game(game)
    , m_info(std::move(info))
{
    // Emitido na thread de leitura, tratado na da janela
    connect(this, &CatalogLoader::readFinished, this, &CatalogLoader::onReadFinished);
    m_delay.setSingleShot(true);
    connect(&m_delay, &QTimer::timeout, this, &CatalogLoader::startRead);
}

CatalogLoader::~CatalogLoader()
{
    // Uma leitura em andamento termina antes; o resultado é descartado.
    quit();
    wait();
}

void CatalogLoader::requestLoad()
{
    if (m_reading) {
        m_pending = true;
        return;
    }
    if (m_delay.isActive())
        return; // já agendada
    const qint64 wait = m_minIntervalMs - m_sinceRead.elapsed();
    if (wait > 0) {
        m_delay.start(int(wait));
        return;
    }
    startRead();
}

void CatalogLoader::requestSources()
{
    if (!m_loadedOnce) {
        m_sourcesPending = true;
        return;
    }
    emit sourcesRequested(QPrivateSignal());
}

void CatalogLoader::startRead()
{
    m_reading = true;
    emit loadRequested(QPrivateSignal());
}

void CatalogLoader::onReadFinished(const QList<vx::domain::CatalogEntry> &entries,
                                   const QList<vx::domain::CardSet> &sets, const vx::ui::CatalogIndex &index,
                                   bool changed)
{
    m_loadedOnce = true;
    m_reading = false;
    m_sinceRead.start();
    if (std::exchange(m_sourcesPending, false))
        emit sourcesRequested(QPrivateSignal());
    // Chegou um pedido durante a leitura: este resultado já está velho
    if (m_pending) {
        m_pending = false;
        requestLoad();
    }
    if (changed)
        emit loaded(entries, sets, index);
}

void CatalogLoader::run()
{
    // Conexão criada, usada e fechada nesta thread
    vx::storage::Database database(QStringLiteral("vx_%1_reader").arg(m_info.id));
    QString error;
    if (!openLibraryDatabase(database, m_info.id, &error)) {
        emit failed(tr("Não foi possível ler o catálogo: %1").arg(error));
        return;
    }

    {
        vx::storage::CatalogRepository catalog(database.connection());
        vx::storage::ImageRepository images(database.connection());
        m_game->configureCatalog(&catalog);
        const std::unique_ptr<SourcesDescription> sources = m_game->createSources(&catalog, &images);

        // Catálogo igual ao último entregue não vai para a janela: aplicá-lo
        // custa uma pausa curta sem mudar nada na tela
        vx::storage::DeckRepository decks(database.connection());
        decks.setGame(m_game->game());

        size_t lastFingerprint = 0;
        auto read = [this, &catalog, &decks, &lastFingerprint] {
            QList<vx::domain::CatalogEntry> entries = catalog.loadCatalog();
            QList<vx::domain::CardSet> sets = catalog.loadDisplaySets();
            const size_t fingerprint = catalogFingerprint(entries, sets);
            const bool changed = fingerprint != lastFingerprint;
            lastFingerprint = fingerprint;
            if (!changed) {
                entries.clear();
                sets.clear();
            }
            // Índices do modelo montados aqui, não na thread da janela
            const vx::ui::CatalogIndex index =
                changed ? vx::ui::CardListModel::buildIndex(entries) : vx::ui::CatalogIndex();
            emit readFinished(entries, sets, index, changed, QPrivateSignal());
            // Depois do catálogo, para não atrasar a grade
            if (changed)
                emit cardTypesLoaded(decks.loadCardTypes());
        };

        QObject receiver; // contexto nesta thread para os pedidos da janela
        connect(this, &CatalogLoader::loadRequested, &receiver, read);
        connect(this, &CatalogLoader::sourcesRequested, &receiver, [this, &sources] {
            if (sources)
                emit sourcesLoaded(SourcesSnapshot::from(*sources));
        });
        read(); // primeira leitura
        exec();
    }
}
