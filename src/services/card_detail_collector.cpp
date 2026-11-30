#include "services/card_detail_collector.h"

#include "catalog_sources/tcgdex_client.h"
#include "storage/catalog_repository.h"

#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcDetails, "vx.sync.details")

namespace vx::services {

namespace {

constexpr int kMaxParallelPriority = 4;  // cartas visíveis
constexpr int kMaxParallelBackground = 2; // segundo plano, para não pesar na fonte
constexpr int kBackgroundPauseMs = 250;
constexpr int kBackgroundBatch = 200;   // quantas pendências ler do banco por vez
constexpr int kFlushBatch = 50;
constexpr int kFlushIntervalMs = 1000;
constexpr int kMaxAttempts = 3;
constexpr int kMinBackoffMs = 5'000;
constexpr int kMaxBackoffMs = 120'000;

} // namespace

CardDetailCollector::CardDetailCollector(catalog_sources::TcgdexClient *client,
                                         storage::CatalogRepository *repository,
                                         QStringList languages,
                                         QObject *parent)
    : QObject(parent)
    , m_client(client)
    , m_repository(repository)
    , m_languages(std::move(languages))
{
    m_flushTimer.setInterval(kFlushIntervalMs);
    connect(&m_flushTimer, &QTimer::timeout, this, &CardDetailCollector::flush);
    m_flushTimer.start();

    m_pauseTimer.setSingleShot(true);
    m_pauseTimer.setInterval(kBackgroundPauseMs);
    connect(&m_pauseTimer, &QTimer::timeout, this, &CardDetailCollector::pump);

    m_backoffTimer.setSingleShot(true);
    connect(&m_backoffTimer, &QTimer::timeout, this, &CardDetailCollector::pump);
}

void CardDetailCollector::prioritize(const QStringList &cardIds)
{
    if (cardIds.isEmpty())
        return;
    // A tela mais recente manda: a fila anterior de visíveis é descartada
    m_priority.clear();
    for (const domain::Card &card : m_repository->cardsNeedingDetailFor(m_languages, cardIds, kStaleDays)) {
        if (!m_inFlightKeys.contains(key(card)) && m_failures.value(key(card)) < kMaxAttempts)
            m_priority << card;
    }
    pump();
}

void CardDetailCollector::startBackground()
{
    m_backgroundEnabled = true;
    m_backgroundDone = false;
    // Nova rodada (abertura ou "Atualizar"): as que falharam tentam de novo
    m_failures.clear();
    pump();
}

void CardDetailCollector::refillBackground()
{
    QSet<QString> queued;
    for (const domain::Card &card : m_priority)
        queued.insert(key(card));

    // Lê mais que um lote para pular as que já estão em andamento ou falharam
    const QList<domain::Card> pending =
        m_repository->cardsNeedingDetail(m_languages, kBackgroundBatch + m_inFlight + m_failures.size(), kStaleDays);
    for (const domain::Card &card : pending) {
        const QString k = key(card);
        if (m_inFlightKeys.contains(k) || queued.contains(k) || m_failures.value(k) >= kMaxAttempts)
            continue;
        m_background << card;
        if (m_background.size() >= kBackgroundBatch)
            break;
    }
    if (m_background.isEmpty() && m_inFlight == 0) {
        m_backgroundDone = true;
        flush();
        emit statusChanged(m_failures.isEmpty()
                               ? tr("Detalhes completos de todas as cartas salvos.")
                               : tr("Detalhes completos salvos; %1 carta(s) com falha ficam para a próxima abertura.")
                                     .arg(m_failures.size()));
    }
}

void CardDetailCollector::pump()
{
    if (m_backoffTimer.isActive())
        return; // fonte pediu para desacelerar: nada sai até o tempo acabar

    while (m_inFlight < kMaxParallelPriority && !m_priority.isEmpty()) {
        const domain::Card card = m_priority.takeFirst();
        if (!m_inFlightKeys.contains(key(card)))
            startRequest(card);
    }

    if (!m_backgroundEnabled || m_backgroundDone || !m_priority.isEmpty())
        return;
    if (m_inFlight >= kMaxParallelBackground || m_pauseTimer.isActive())
        return;

    if (m_background.isEmpty())
        refillBackground();
    if (m_background.isEmpty())
        return;

    startRequest(m_background.takeFirst());
    m_pauseTimer.start(); // próxima do segundo plano só depois da pausa
}

void CardDetailCollector::startRequest(const domain::Card &card)
{
    const QString k = key(card);
    m_inFlightKeys.insert(k);
    ++m_inFlight;
    m_client->fetchCard(card.language, card.id, [this, card, k](const domain::Card &detail, const QString &error) {
        --m_inFlight;
        m_inFlightKeys.remove(k);
        if (catalog_sources::TcgdexClient::isThrottled(error)) {
            // A fonte pediu calma: volta para a fila e espera cada vez mais
            m_background.prepend(card);
            m_backoffMs = qBound(kMinBackoffMs, m_backoffMs * 2, kMaxBackoffMs);
            m_backoffTimer.start(m_backoffMs);
            qCInfo(lcDetails) << "fonte sobrecarregada; aguardando" << m_backoffMs << "ms";
            return;
        }
        if (!error.isEmpty()) {
            ++m_failures[k];
            qCWarning(lcDetails) << card.language << card.id << error;
        } else {
            m_backoffMs = 0;
            m_failures.remove(k);
            m_buffer << detail;
            if (m_buffer.size() >= kFlushBatch)
                flush();
        }
        pump();
    });
}

void CardDetailCollector::flush()
{
    if (m_buffer.isEmpty())
        return;
    const QList<domain::Card> batch = std::exchange(m_buffer, {});
    if (!m_repository->saveCardDetails(batch)) {
        qCWarning(lcDetails) << "falha ao gravar detalhes" << m_repository->lastError();
        return;
    }
    m_savedTotal += static_cast<int>(batch.size());
    emit cardDetailsSaved(batch);
    if (m_backgroundEnabled && !m_backgroundDone) {
        emit statusChanged(tr("Detalhes completos: %1 salvos nesta sessão, %2 pendentes")
                               .arg(m_savedTotal)
                               .arg(m_repository->countCardsNeedingDetail(m_languages, kStaleDays)));
    }
}

} // namespace vx::services
