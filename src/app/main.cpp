#include "main_window.h"

#include "catalog_sources/pocket_database_client.h"
#include "catalog_sources/tcgdex_client.h"
#include "foundation/app_paths.h"
#include "services/catalog_sync_service.h"
#include "services/pocket_database_import_service.h"
#include "storage/catalog_repository.h"
#include "storage/database.h"
#include "ui/image_cache.h"

#include <QApplication>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QTimer>

int main(int argc, char *argv[])
{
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
    //   pt-pocketdb : base comunitária do TCG Pocket (nomes em português, sem imagens)
    //   pt          : TCGdex, TCG físico
    //   en          : TCGdex, cartas, coleções e imagens que faltam
    const QString pocketDbLanguage = QStringLiteral("pt-pocketdb");
    const QStringList tcgdexLanguages = {QStringLiteral("pt-br"), QStringLiteral("pt"), QStringLiteral("en")};
    const QStringList languagePriority = {QStringLiteral("pt-br"), pocketDbLanguage, QStringLiteral("pt"),
                                          QStringLiteral("en")};

    vx::storage::CatalogRepository repository(database.connection());
    repository.setLanguagePriority(languagePriority);
    vx::catalog_sources::TcgdexClient tcgdex(&network);
    vx::services::CatalogSyncService sync(&tcgdex, &repository, tcgdexLanguages);
    vx::catalog_sources::PocketDatabaseClient pocketDb(&network, QStringLiteral("pt"), pocketDbLanguage);
    vx::services::PocketDatabaseImportService pocketImport(&pocketDb, &repository);
    vx::ui::ImageCache images(&network, vx::foundation::imageCacheDir(), QStringLiteral("en"));

    MainWindow window(&repository, &sync, &images);
    QObject::connect(&pocketImport, &vx::services::PocketDatabaseImportService::catalogChanged,
                     &window, &MainWindow::reloadCatalog);
    QObject::connect(&pocketImport, &vx::services::PocketDatabaseImportService::statusChanged,
                     &window, &MainWindow::showStatus);
    window.show();

    // Atualiza o catálogo depois que a janela já apareceu com os dados locais.
    // A base comunitária do Pocket roda depois do TCGdex, para a barra de status
    // mostrar uma etapa por vez.
    QObject::connect(&sync, &vx::services::CatalogSyncService::finished,
                     &pocketImport, &vx::services::PocketDatabaseImportService::start);
    QTimer::singleShot(0, &sync, &vx::services::CatalogSyncService::start);

    return app.exec();
}
