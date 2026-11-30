#include "main_window.h"
#include "sources_page.h"

#include "catalog_sources/pocket_database_client.h"
#include "catalog_sources/pokemon_tcg_data_client.h"
#include "catalog_sources/tcgdex_client.h"
#include "foundation/app_paths.h"
#include "foundation/crash_log.h"
#include "services/card_detail_collector.h"
#include "services/catalog_sync_service.h"
#include "services/image_library.h"
#include "services/pocket_database_import_service.h"
#include "services/pocket_image_pack_service.h"
#include "services/pokemon_tcg_image_service.h"
#include "storage/catalog_repository.h"
#include "storage/collection_repository.h"
#include "storage/database.h"
#include "storage/deck_repository.h"
#include "storage/image_repository.h"
#include "ui/card_list_model.h"
#include "ui/image_cache.h"

#include <QApplication>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QTimer>

int main(int argc, char *argv[])
{
    // Se o programa travar, grava a pilha e um minidump em
    // %LOCALAPPDATA%\VxCardBinder\crashes
    vx::foundation::installCrashLog(vx::foundation::crashLogDir());

    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("VxCardBinder"));
    QApplication::setOrganizationName(QStringLiteral("VxCardBinder"));
    QApplication::setApplicationVersion(QStringLiteral(VXCARDBINDER_VERSION));

    vx::storage::Database database;
    QString error;
    if (!database.open(vx::foundation::databaseFilePath(), &error)) {
        QMessageBox::critical(nullptr, QStringLiteral("VxCardBinder"), error);
        return 1;
    }

    QNetworkAccessManager network;
    // Regra R1 (docs/regras-catalogo.md): português primeiro, inglês como reserva.
    //   pt-br       : TCGdex, TCG Pocket (com imagens)
    //   pt-pocketdb : base comunitária do TCG Pocket (nomes em português; imagens
    //                 em inglês do pacote da versão, só quando nenhuma outra existe)
    //   pt          : TCGdex, TCG físico
    //   en          : TCGdex, cartas, coleções e imagens que faltam
    const QString pocketDbLanguage = QStringLiteral("pt-pocketdb");
    const QStringList tcgdexLanguages = {QStringLiteral("pt-br"), QStringLiteral("pt"), QStringLiteral("en")};
    const QStringList languagePriority = {QStringLiteral("pt-br"), pocketDbLanguage, QStringLiteral("pt"),
                                          QStringLiteral("en")};

    vx::storage::CatalogRepository repository(database.connection());
    repository.setLanguagePriority(languagePriority);
    // TCG Pocket é digital: só existe a versão básica (B)
    repository.setNormalOnlyLanguages({pocketDbLanguage});
    vx::storage::ImageRepository imageRepository(database.connection());
    // Coleção do usuário: quantas cópias tem de cada carta e acabamento
    vx::storage::CollectionRepository collection(database.connection());
    // Decks do usuário, montados com as cartas da coleção
    vx::storage::DeckRepository decks(database.connection());

    vx::catalog_sources::TcgdexClient tcgdex(&network);
    vx::services::CatalogSyncService sync(&tcgdex, &repository, tcgdexLanguages);
    vx::catalog_sources::PocketDatabaseClient pocketDb(&network, QStringLiteral("pt"), pocketDbLanguage);
    vx::services::PocketDatabaseImportService pocketImport(&pocketDb, &repository);
    // Regras R2/R3: detalhe completo de cada carta, aos poucos
    vx::services::CardDetailCollector details(&tcgdex, &repository, tcgdexLanguages);

    // Regra R4: biblioteca de imagens. Aproveita o cache antigo, se existir.
    vx::services::ImageLibrary::adoptLegacyCache(vx::foundation::imageCacheDir(),
                                                 vx::foundation::imageLibraryDir());
    vx::services::ImageLibrary library(&network, &imageRepository, &repository,
                                       vx::foundation::imageLibraryDir(), QStringLiteral("en"));
    vx::ui::ImageCache images(&library);
    // Imagens do TCG Pocket: pacote da base comunitária, uma vez por versão
    vx::services::PocketImagePackService pocketImages(&network, &repository, vx::foundation::imageLibraryDir(),
                                                      vx::foundation::cacheDir() + QStringLiteral("/downloads/pocketdb"));
    // Imagens de cartas físicas que o TCGdex não tem: pokemontcg.io (última reserva)
    vx::catalog_sources::PokemonTcgDataClient pokemonTcg(&network);
    vx::services::PokemonTcgImageService pokemonTcgImages(&pokemonTcg, &repository);

    MainWindow window(&repository, &collection, &decks, &sync, &images, &imageRepository);
    QObject::connect(&pocketImport, &vx::services::PocketDatabaseImportService::catalogChanged,
                     &window, &MainWindow::reloadCatalog);
    QObject::connect(&pocketImport, &vx::services::PocketDatabaseImportService::statusChanged,
                     &window, &MainWindow::showStatus);
    QObject::connect(&window, &MainWindow::priorityCardsChanged,
                     &details, &vx::services::CardDetailCollector::prioritize);
    QObject::connect(&details, &vx::services::CardDetailCollector::cardDetailsSaved,
                     window.model(), &vx::ui::CardListModel::applyCardDetails);
    QObject::connect(&details, &vx::services::CardDetailCollector::statusChanged,
                     &window, &MainWindow::showStatus);
    QObject::connect(&pocketImages, &vx::services::PocketImagePackService::statusChanged,
                     &window, &MainWindow::showStatus);
    // Imagens novas na pasta: recarrega a grade para exibi-las
    QObject::connect(&pocketImages, &vx::services::PocketImagePackService::imagesInstalled,
                     &window, &MainWindow::reloadCatalog);
    QObject::connect(&pokemonTcgImages, &vx::services::PokemonTcgImageService::statusChanged,
                     &window, &MainWindow::showStatus);
    QObject::connect(&pokemonTcgImages, &vx::services::PokemonTcgImageService::imagesFound,
                     &window, &MainWindow::reloadCatalog);
    QObject::connect(&pokemonTcgImages, &vx::services::PokemonTcgImageService::setSymbolsFound,
                     &window, &MainWindow::reloadCatalog);
    QObject::connect(&library, &vx::services::ImageLibrary::statusChanged,
                     &window, &MainWindow::showStatus);
    window.show();

    // Ordem: catálogo do TCGdex -> base do Pocket -> segundo plano (detalhes e
    // imagens). As cartas visíveis são atendidas a qualquer momento.
    QObject::connect(&sync, &vx::services::CatalogSyncService::finished,
                     &pocketImport, &vx::services::PocketDatabaseImportService::start);
    QObject::connect(&pocketImport, &vx::services::PocketDatabaseImportService::finished,
                     &details, &vx::services::CardDetailCollector::startBackground);
    QObject::connect(&pocketImport, &vx::services::PocketDatabaseImportService::finished,
                     &library, &vx::services::ImageLibrary::startBackground);
    QObject::connect(&pocketImport, &vx::services::PocketDatabaseImportService::finished,
                     &pocketImages, &vx::services::PocketImagePackService::start);
    QObject::connect(&pocketImages, &vx::services::PocketImagePackService::finished,
                     &pokemonTcgImages, &vx::services::PokemonTcgImageService::start);
    // "Atualizar" (Fontes de dados) roda a mesma sequência; o botão fica
    // desligado até a última etapa (pokemontcg.io) terminar
    SourcesPage *sourcesPage = window.sourcesPage();
    QObject::connect(sourcesPage, &SourcesPage::updateRequested, &sync, &vx::services::CatalogSyncService::start);
    QObject::connect(&pokemonTcgImages, &vx::services::PokemonTcgImageService::finished, sourcesPage,
                     [sourcesPage] { sourcesPage->setUpdating(false); });
    sourcesPage->setUpdating(true);
    QTimer::singleShot(0, &sync, &vx::services::CatalogSyncService::start);

    return app.exec();
}
