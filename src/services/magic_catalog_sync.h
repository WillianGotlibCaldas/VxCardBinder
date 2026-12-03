#pragma once

#include "domain/catalog.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>

#include <functional>

namespace vx::catalog_sources {
class ScryfallClient;
}
namespace vx::storage {
class CatalogRepository;
}

namespace vx::services {

// Catálogo de Magic a partir da Scryfall, gravado aos poucos (regras R2/R3).
//   1. Lista de coleções (uma requisição).
//   2. Varredura de todas as impressões em português ("pt", regra R1), quando
//      nunca foi feita ou tem mais de kPortugueseSweepDays dias.
//   3. Cartas das coleções novas ou alteradas, na impressão padrão ("en").
//      Coleção nova sem varredura nesta vez: o português dela também.
// Numa abertura sem novidades, custa uma requisição.
class MagicCatalogSync : public QObject
{
    Q_OBJECT

public:
    static constexpr int kPortugueseSweepDays = 30;

    MagicCatalogSync(catalog_sources::ScryfallClient *client, storage::CatalogRepository *repository,
                     QObject *parent = nullptr);

    bool isRunning() const { return m_running; }

public slots:
    void start();

signals:
    void statusChanged(const QString &message);
    void catalogChanged(); // coleções/cartas novas no banco
    void finished(bool ok, const QString &summary);

private:
    void onSets(const QList<domain::CardSet> &sets, const QString &error);
    void nextSet();
    void requestSetCards(const QString &language);
    void onSetPage(const QList<domain::Card> &cards, const QString &nextPage, const QString &error);
    void saveCurrentSet();
    bool portugueseSweepDue() const;
    void startPortugueseSweep();
    void onSweepPage(const QList<domain::Card> &cards, const QString &nextPage, const QString &error);
    void requestSweepPage();
    void retryLater(const std::function<void()> &again);
    void notifyChanged(bool force = false);
    void finish(bool ok);

    catalog_sources::ScryfallClient *m_client;
    storage::CatalogRepository *m_repository;
    bool m_running = false;
    QHash<QString, domain::CardSet> m_sets; // coleções colecionáveis, por código
    QStringList m_pending;                  // coleções a sincronizar
    int m_setsTotal = 0;
    int m_setsDone = 0;
    int m_failures = 0;
    int m_retries = 0;
    int m_cardsSaved = 0;

    // Coleção em andamento
    QString m_currentSet;
    QString m_currentLanguage; // "en" ou "pt"
    QList<domain::Card> m_currentCards;

    // Varredura em português
    QHash<QString, int> m_sweepCounts; // cartas em português por coleção
    int m_sweepCards = 0;
    QString m_sweepUrl;                 // página em andamento (vazio = primeira)
    bool m_sweptThisRun = false;        // varredura feita nesta atualização
    QSet<QString> m_knownSets;          // coleções que já tinham cartas
    QElapsedTimer m_sinceNotify;
};

} // namespace vx::services
