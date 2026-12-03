#include "game_services.h"
#include "main_window.h"
#include "sources_page.h"

#include "catalog_sources/pocket_database_client.h"
#include "catalog_sources/pokemon_tcg_data_client.h"
#include "catalog_sources/tcgdex_client.h"
#include "foundation/app_paths.h"
#include "services/card_detail_collector.h"
#include "services/catalog_sync_service.h"
#include "services/image_library.h"
#include "services/pocket_database_import_service.h"
#include "services/pocket_image_pack_service.h"
#include "services/pokemon_tcg_image_service.h"
#include "storage/catalog_repository.h"
#include "ui/card_list_model.h"

#include <QStringList>
#include <QTimer>

namespace {

// Regra R1 (docs/regras-catalogo.md): português primeiro, inglês como reserva.
//   pt-br       : TCGdex, TCG Pocket (com imagens)
//   pt-pocketdb : base comunitária do TCG Pocket (nomes em português; imagens
//                 em inglês do pacote da versão, só quando nenhuma outra existe)
//   pt          : TCGdex, TCG físico
//   en          : TCGdex, cartas, coleções e imagens que faltam
const QString kPocketDbLanguage = QStringLiteral("pt-pocketdb");

QStringList tcgdexLanguages()
{
    return {QStringLiteral("pt-br"), QStringLiteral("pt"), QStringLiteral("en")};
}

class PokemonServices final : public GameServices
{
public:
    explicit PokemonServices(const LibraryResources &resources)
        : m_resources(resources)
        , m_tcgdex(resources.network)
        , m_sync(&m_tcgdex, resources.catalog, tcgdexLanguages())
        , m_pocketDb(resources.network, QStringLiteral("pt"), kPocketDbLanguage)
        , m_pocketImport(&m_pocketDb, resources.catalog)
        // Regras R2/R3: detalhe completo de cada carta, aos poucos
        , m_details(&m_tcgdex, resources.catalog, tcgdexLanguages())
        // Imagens do TCG Pocket: pacote da base comunitária, uma vez por versão
        , m_pocketImages(resources.network, resources.catalog, vx::foundation::imageLibraryDir(resources.info.id),
                         vx::foundation::libraryCacheDir(resources.info.id) + QStringLiteral("/downloads/pocketdb"))
        // Imagens de cartas físicas que o TCGdex não tem: pokemontcg.io (última reserva)
        , m_pokemonTcg(resources.network)
        , m_pokemonTcgImages(&m_pokemonTcg, resources.catalog)
    {
        resources.catalog->setLanguagePriority(
            {QStringLiteral("pt-br"), kPocketDbLanguage, QStringLiteral("pt"), QStringLiteral("en")});
        // TCG Pocket é digital: só existe a versão básica (B)
        resources.catalog->setNormalOnlyLanguages({kPocketDbLanguage});
    }

    vx::services::CatalogSyncService *catalogSync() override { return &m_sync; }

    void attach(MainWindow *window) override
    {
        using namespace vx::services;
        QObject::connect(&m_pocketImport, &PocketDatabaseImportService::catalogChanged,
                         window, &MainWindow::reloadCatalog);
        QObject::connect(&m_pocketImport, &PocketDatabaseImportService::statusChanged,
                         window, &MainWindow::showStatus);
        QObject::connect(window, &MainWindow::priorityCardsChanged,
                         &m_details, &CardDetailCollector::prioritize);
        QObject::connect(&m_details, &CardDetailCollector::cardDetailsSaved,
                         window->model(), &vx::ui::CardListModel::applyCardDetails);
        QObject::connect(&m_details, &CardDetailCollector::statusChanged,
                         window, &MainWindow::showStatus);
        QObject::connect(&m_pocketImages, &PocketImagePackService::statusChanged,
                         window, &MainWindow::showStatus);
        // Imagens novas na pasta: recarrega a grade para exibi-las
        QObject::connect(&m_pocketImages, &PocketImagePackService::imagesInstalled,
                         window, &MainWindow::reloadCatalog);
        QObject::connect(&m_pokemonTcgImages, &PokemonTcgImageService::statusChanged,
                         window, &MainWindow::showStatus);
        QObject::connect(&m_pokemonTcgImages, &PokemonTcgImageService::imagesFound,
                         window, &MainWindow::reloadCatalog);
        QObject::connect(&m_pokemonTcgImages, &PokemonTcgImageService::setSymbolsFound,
                         window, &MainWindow::reloadCatalog);

        // Ordem: catálogo do TCGdex -> base do Pocket -> segundo plano (detalhes e
        // imagens). As cartas visíveis são atendidas a qualquer momento.
        QObject::connect(&m_sync, &CatalogSyncService::finished,
                         &m_pocketImport, &PocketDatabaseImportService::start);
        QObject::connect(&m_pocketImport, &PocketDatabaseImportService::finished,
                         &m_details, &CardDetailCollector::startBackground);
        QObject::connect(&m_pocketImport, &PocketDatabaseImportService::finished,
                         m_resources.imageLibrary, &ImageLibrary::startBackground);
        QObject::connect(&m_pocketImport, &PocketDatabaseImportService::finished,
                         &m_pocketImages, &PocketImagePackService::start);
        QObject::connect(&m_pocketImages, &PocketImagePackService::finished,
                         &m_pokemonTcgImages, &PokemonTcgImageService::start);
        // "Atualizar" (Fontes de dados) roda a mesma sequência; o botão fica
        // desligado até a última etapa (pokemontcg.io) terminar
        SourcesPage *sourcesPage = window->sourcesPage();
        QObject::connect(sourcesPage, &SourcesPage::updateRequested, &m_sync, &CatalogSyncService::start);
        QObject::connect(&m_pokemonTcgImages, &PokemonTcgImageService::finished, sourcesPage,
                         [sourcesPage] { sourcesPage->setUpdating(false); });
        sourcesPage->setUpdating(true);
        QTimer::singleShot(0, &m_sync, &CatalogSyncService::start);
    }

private:
    LibraryResources m_resources;
    vx::catalog_sources::TcgdexClient m_tcgdex;
    vx::services::CatalogSyncService m_sync;
    vx::catalog_sources::PocketDatabaseClient m_pocketDb;
    vx::services::PocketDatabaseImportService m_pocketImport;
    vx::services::CardDetailCollector m_details;
    vx::services::PocketImagePackService m_pocketImages;
    vx::catalog_sources::PokemonTcgDataClient m_pokemonTcg;
    vx::services::PokemonTcgImageService m_pokemonTcgImages;
};

} // namespace

std::unique_ptr<GameServices> createPokemonServices(const LibraryResources &resources)
{
    return std::make_unique<PokemonServices>(resources);
}
