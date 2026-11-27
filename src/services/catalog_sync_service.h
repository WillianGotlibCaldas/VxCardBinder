#pragma once

#include "domain/catalog.h"

#include <QHash>
#include <QObject>
#include <QStringList>

namespace vx::catalog_sources {
class TcgdexClient;
}
namespace vx::storage {
class CatalogRepository;
}

namespace vx::services {

// Baixa o catálogo da fonte e grava no banco, um idioma por vez.
// Fase 1: lista de coleções; cartas só das coleções novas ou alteradas.
// Fase 2: raridades em lote (uma requisição por raridade), só se faltar alguma.
// Numa abertura sem novidades, custa uma requisição por idioma.
class CatalogSyncService : public QObject
{
    Q_OBJECT

public:
    CatalogSyncService(catalog_sources::TcgdexClient *client,
                       storage::CatalogRepository *repository,
                       QStringList languages,
                       QObject *parent = nullptr);

    bool isRunning() const { return m_running; }

public slots:
    void start();

signals:
    void statusChanged(const QString &message);
    void catalogChanged(); // coleções/cartas novas no banco
    void raritiesUpdated(const QString &language, const QString &rarity, const QStringList &cardIds);
    void raritiesChecked(const QString &language); // demais cartas do idioma ficam sem raridade
    void finished(bool ok, const QString &summary);

private:
    void startLanguage();
    void onSetsFetched(const QList<domain::CardSet> &sets, const QString &error);
    void pumpSets();
    void startRarities();
    void pumpRarities();
    void nextLanguage();
    void finish();
    QString prefix() const;

    catalog_sources::TcgdexClient *m_client;
    storage::CatalogRepository *m_repository;
    QStringList m_languages;

    bool m_running = false;
    int m_languageIndex = 0;
    QString m_language;
    int m_inFlight = 0;
    int m_failures = 0;
    int m_rarityFailures = 0;
    QHash<QString, int> m_attempts; // tentativas com falha por coleção/raridade
    int m_waitingRetries = 0;       // novas tentativas agendadas (fonte sobrecarregada)

    QStringList m_pendingSets;
    QHash<QString, int> m_setPositions;
    int m_setsTotal = 0;
    int m_setsDone = 0;
    int m_setsSaved = 0;

    QStringList m_pendingRarities;
    int m_raritiesTotal = 0;
    int m_raritiesDone = 0;
};

} // namespace vx::services
