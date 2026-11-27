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
    // Regra R1 (docs/regras-catalogo.md): português primeiro, inglês como reserva.
    // pt-br: TCG Pocket; pt: TCG físico; en: cartas, coleções e imagens que faltam
    const QStringList languagePriority = {QStringLiteral("pt-br"), QStringLiteral("pt"), QStringLiteral("en")};

    vx::storage::CatalogRepository repository(database.connection());
    repository.setLanguagePriority(languagePriority);
    vx::catalog_sources::TcgdexClient tcgdex(&network);
    vx::services::CatalogSyncService sync(&tcgdex, &repository, languagePriority);
    vx::ui::ImageCache images(&network, vx::foundation::imageCacheDir(), QStringLiteral("en"));

    MainWindow window(&repository, &sync, &images);
    window.show();

    // Atualiza o catálogo depois que a janela já apareceu com os dados locais
    QTimer::singleShot(0, &sync, &vx::services::CatalogSyncService::start);

    return app.exec();
}
