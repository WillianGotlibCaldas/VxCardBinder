#include "services/catalog_sync_service.h"

#include "catalog_sources/tcgdex_client.h"
#include "storage/catalog_repository.h"

#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcSync, "vx.sync")

namespace vx::services {

namespace {

constexpr int kMaxParallelSets = 4;
constexpr int kMaxParallelCards = 8;
constexpr int kFlushBatchSize = 50;
constexpr int kFlushIntervalMs = 700;

} // namespace

CatalogSyncService::CatalogSyncService(catalog_sources::TcgdexClient *client,
                                       storage::CatalogRepository *repository,
                                       QObject *parent)
    : QObject(parent)
    , m_client(client)
    , m_repository(repository)
{
    m_flushTimer.setInterval(kFlushIntervalMs);
    connect(&m_flushTimer, &QTimer::timeout, this, &CatalogSyncService::flushDetails);
}

void CatalogSyncService::start()
{
    if (m_running)
        return;
    m_running = true;
    m_failures = 0;
    emit statusChanged(tr("Buscando coleções no TCGdex..."));
    m_client->fetchSets([this](const QList<domain::CardSet> &sets, const QString &error) {
        onSetsFetched(sets, error);
    });
}

void CatalogSyncService::onSetsFetched(const QList<domain::CardSet> &sets, const QString &error)
{
    if (!error.isEmpty()) {
        finish(false, tr("Não foi possível buscar as coleções: %1").arg(error));
        return;
    }
    if (!m_repository->upsertSets(sets)) {
        finish(false, tr("Erro ao gravar coleções: %1").arg(m_repository->lastError()));
        return;
    }

    m_pendingSets.clear();
    m_setPositions.clear();
    for (const domain::CardSet &set : sets) {
        m_pendingSets << set.id;
        m_setPositions.insert(set.id, set.position);
    }
    m_setsTotal = static_cast<int>(sets.size());
    m_setsDone = 0;
    pumpSets();
}

void CatalogSyncService::pumpSets()
{
    while (m_inFlight < kMaxParallelSets && !m_pendingSets.isEmpty()) {
        const QString setId = m_pendingSets.takeFirst();
        ++m_inFlight;
        m_client->fetchSet(setId, [this, setId](domain::CardSet set, const QList<domain::Card> &cards, const QString &error) {
            --m_inFlight;
            ++m_setsDone;
            if (!error.isEmpty()) {
                ++m_failures;
                qCWarning(lcSync) << "Falha na coleção" << setId << error;
            } else {
                set.position = m_setPositions.value(set.id);
                if (!m_repository->upsertSets({set}) || !m_repository->upsertCardStubs(cards)) {
                    ++m_failures;
                    qCWarning(lcSync) << "Falha ao gravar coleção" << setId << m_repository->lastError();
                }
            }
            emit statusChanged(tr("Coleções: %1 de %2").arg(m_setsDone).arg(m_setsTotal));

            if (m_inFlight == 0 && m_pendingSets.isEmpty()) {
                emit catalogChanged();
                startDetails();
            } else {
                pumpSets();
            }
        });
    }
}

void CatalogSyncService::startDetails()
{
    m_pendingCards = m_repository->cardIdsMissingDetails();
    m_cardsTotal = static_cast<int>(m_pendingCards.size());
    m_cardsDone = 0;
    if (m_pendingCards.isEmpty()) {
        finish(m_failures == 0, tr("Catálogo atualizado."));
        return;
    }
    m_flushTimer.start();
    pumpDetails();
}

void CatalogSyncService::pumpDetails()
{
    while (m_inFlight < kMaxParallelCards && !m_pendingCards.isEmpty()) {
        const QString cardId = m_pendingCards.takeFirst();
        ++m_inFlight;
        m_client->fetchCard(cardId, [this, cardId](const domain::Card &card, const QString &error) {
            --m_inFlight;
            ++m_cardsDone;
            if (!error.isEmpty()) {
                ++m_failures;
                qCWarning(lcSync) << "Falha na carta" << cardId << error;
            } else {
                m_detailBuffer << card;
                if (m_detailBuffer.size() >= kFlushBatchSize)
                    flushDetails();
            }

            if (m_inFlight == 0 && m_pendingCards.isEmpty()) {
                flushDetails();
                m_flushTimer.stop();
                const QString summary = m_failures == 0
                    ? tr("Catálogo atualizado: %1 cartas.").arg(m_cardsTotal)
                    : tr("Catálogo atualizado com %1 falha(s). Tente de novo na próxima abertura.").arg(m_failures);
                finish(m_failures == 0, summary);
            } else {
                pumpDetails();
            }
        });
    }
}

void CatalogSyncService::flushDetails()
{
    if (m_detailBuffer.isEmpty())
        return;
    const QList<domain::Card> batch = std::exchange(m_detailBuffer, {});
    if (!m_repository->updateCardDetails(batch)) {
        m_failures += static_cast<int>(batch.size());
        qCWarning(lcSync) << "Falha ao gravar detalhes" << m_repository->lastError();
        return;
    }
    emit cardDetailsUpdated(batch);
    emit statusChanged(tr("Detalhes das cartas: %1 de %2").arg(m_cardsDone).arg(m_cardsTotal));
}

void CatalogSyncService::finish(bool ok, const QString &summary)
{
    m_running = false;
    m_flushTimer.stop();
    emit statusChanged(summary);
    emit finished(ok, summary);
}

} // namespace vx::services
