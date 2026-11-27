#include "main_window.h"

#include "catalog_sources/tcgdex_client.h"
#include "foundation/app_paths.h"
#include "services/catalog_sync_service.h"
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
    vx::storage::CatalogRepository repository(database.connection());
    vx::catalog_sources::TcgdexClient tcgdex(&network);
    // pt-br: TCG Pocket; pt: TCG físico em português
    vx::services::CatalogSyncService sync(&tcgdex, &repository,
                                          {QStringLiteral("pt-br"), QStringLiteral("pt")});
    vx::ui::ImageCache images(&network, vx::foundation::imageCacheDir());

    MainWindow window(&repository, &sync, &images);
    window.show();

    // Atualiza o catálogo depois que a janela já apareceu com os dados locais
    QTimer::singleShot(0, &sync, &vx::services::CatalogSyncService::start);

    return app.exec();
}
