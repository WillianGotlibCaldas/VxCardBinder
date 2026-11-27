#pragma once

#include "domain/catalog.h"

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QTimer>

namespace vx::catalog_sources {
class TcgdexClient;
}
namespace vx::storage {
class CatalogRepository;
}

namespace vx::services {

// Baixa o catálogo da fonte e grava no banco.
// Fase 1: lista de coleções e cartas de cada coleção (poucas requisições).
// Fase 2: detalhes de cada carta ainda sem raridade (uma requisição por carta).
// Na próxima abertura só a fase 1 se repete; a fase 2 baixa apenas o que falta.
class CatalogSyncService : public QObject
{
    Q_OBJECT

public:
    CatalogSyncService(catalog_sources::TcgdexClient *client,
                       storage::CatalogRepository *repository,
                       QObject *parent = nullptr);

    bool isRunning() const { return m_running; }

public slots:
    void start();

signals:
    void statusChanged(const QString &message);
    void catalogChanged();                                          // coleções/cartas novas no banco
    void cardDetailsUpdated(const QList<vx::domain::Card> &cards); // raridade gravada
    void finished(bool ok, const QString &summary);

private:
    void onSetsFetched(const QList<domain::CardSet> &sets, const QString &error);
    void pumpSets();
    void startDetails();
    void pumpDetails();
    void flushDetails();
    void finish(bool ok, const QString &summary);

    catalog_sources::TcgdexClient *m_client;
    storage::CatalogRepository *m_repository;

    bool m_running = false;
    int m_inFlight = 0;
    int m_failures = 0;

    QStringList m_pendingSets;
    QHash<QString, int> m_setPositions;
    int m_setsTotal = 0;
    int m_setsDone = 0;

    QStringList m_pendingCards;
    QList<domain::Card> m_detailBuffer;
    QTimer m_flushTimer;
    int m_cardsTotal = 0;
    int m_cardsDone = 0;
};

} // namespace vx::services
