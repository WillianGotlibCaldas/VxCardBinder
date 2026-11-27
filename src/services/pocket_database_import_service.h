#pragma once

#include <QObject>

namespace vx::catalog_sources {
class PocketDatabaseClient;
}
namespace vx::storage {
class CatalogRepository;
}

namespace vx::services {

// Importa a base comunitária do TCG Pocket para o banco.
// São 2 downloads (coleções e cartas); só grava as coleções novas ou cujo
// total de cartas mudou, junto com a raridade das cartas.
class PocketDatabaseImportService : public QObject
{
    Q_OBJECT

public:
    PocketDatabaseImportService(catalog_sources::PocketDatabaseClient *client,
                                storage::CatalogRepository *repository,
                                QObject *parent = nullptr);

public slots:
    void start();

signals:
    void statusChanged(const QString &message);
    void catalogChanged();
    void finished(bool ok, const QString &summary);

private:
    void finish(bool ok, const QString &summary);

    catalog_sources::PocketDatabaseClient *m_client;
    storage::CatalogRepository *m_repository;
    bool m_running = false;
};

} // namespace vx::services
