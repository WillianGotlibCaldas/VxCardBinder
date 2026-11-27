#include "services/catalog_sync_service.h"

#include "catalog_sources/tcgdex_client.h"
#include "storage/catalog_repository.h"

#include <QLoggingCategory>
#include <QTimer>

Q_LOGGING_CATEGORY(lcSync, "vx.sync")

namespace vx::services {

namespace {

constexpr int kMaxParallelSets = 4;
constexpr int kMaxParallelRarities = 4;
constexpr int kMaxAttempts = 3; // falhas de rede são comuns na primeira carga, com muitas requisições
constexpr int kMaxThrottledAttempts = 6; // 429/503: a fonte só pediu para esperar
constexpr int kThrottleDelayMs = 5'000;

} // namespace

CatalogSyncService::CatalogSyncService(catalog_sources::TcgdexClient *client,
                                       storage::CatalogRepository *repository,
                                       QStringList languages,
                                       QObject *parent)
    : QObject(parent)
    , m_client(client)
    , m_repository(repository)
    , m_languages(std::move(languages))
{
}

QString CatalogSyncService::prefix() const
{
    return QStringLiteral("[%1] ").arg(m_language);
}

void CatalogSyncService::start()
{
    if (m_running || m_languages.isEmpty())
        return;
    m_running = true;
    m_failures = 0;
    m_languageIndex = 0;
    startLanguage();
}

void CatalogSyncService::startLanguage()
{
    m_language = m_languages.at(m_languageIndex);
    m_setsSaved = 0;
    m_attempts.clear();
    emit statusChanged(prefix() + tr("Buscando coleções no TCGdex..."));
    m_client->fetchSets(m_language, [this](const QList<domain::CardSet> &sets, const QString &error) {
        onSetsFetched(sets, error);
    });
}

void CatalogSyncService::onSetsFetched(const QList<domain::CardSet> &sets, const QString &error)
{
    if (!error.isEmpty()) {
        ++m_failures;
        qCWarning(lcSync) << m_language << "falha na lista de coleções" << error;
        nextLanguage();
        return;
    }
    if (!m_repository->upsertSets(sets)) {
        ++m_failures;
        qCWarning(lcSync) << m_language << "falha ao gravar coleções" << m_repository->lastError();
        nextLanguage();
        return;
    }

    m_setPositions.clear();
    for (const domain::CardSet &set : sets)
        m_setPositions.insert(set.id, set.position);

    m_pendingSets = m_repository->setsNeedingCardSync(m_language);
    m_setsTotal = static_cast<int>(m_pendingSets.size());
    m_setsDone = 0;
    if (m_pendingSets.isEmpty())
        startRarities();
    else
        pumpSets();
}

void CatalogSyncService::pumpSets()
{
    while (m_inFlight < kMaxParallelSets && !m_pendingSets.isEmpty()) {
        const QString setId = m_pendingSets.takeFirst();
        ++m_inFlight;
        m_client->fetchSet(m_language, setId,
                           [this, setId](domain::CardSet set, const QList<domain::Card> &cards, const QString &error) {
            --m_inFlight;
            const bool throttled = catalog_sources::TcgdexClient::isThrottled(error);
            const int attempt = error.isEmpty() ? 0 : ++m_attempts[setId];
            if (!error.isEmpty() && attempt < (throttled ? kMaxThrottledAttempts : kMaxAttempts)) {
                // Fonte sobrecarregada: espera mais a cada tentativa (regra R3)
                const int delayMs = throttled ? kThrottleDelayMs * attempt : 0;
                qCInfo(lcSync) << m_language << "nova tentativa da coleção" << setId << "em" << delayMs << "ms" << error;
                ++m_waitingRetries;
                QTimer::singleShot(delayMs, this, [this, setId] {
                    --m_waitingRetries;
                    m_pendingSets.append(setId);
                    pumpSets();
                });
                return;
            }
            ++m_setsDone;
            if (!error.isEmpty()) {
                ++m_failures;
                qCWarning(lcSync) << m_language << "falha na coleção" << setId << error;
            } else {
                set.position = m_setPositions.value(set.id);
                if (m_repository->saveSetCards(set, cards)) {
                    ++m_setsSaved;
                } else {
                    ++m_failures;
                    qCWarning(lcSync) << m_language << "falha ao gravar coleção" << setId << m_repository->lastError();
                }
            }
            emit statusChanged(prefix() + tr("Coleções: %1 de %2").arg(m_setsDone).arg(m_setsTotal));

            if (m_inFlight == 0 && m_pendingSets.isEmpty() && m_waitingRetries == 0)
                startRarities();
            else
                pumpSets();
        });
    }
}

void CatalogSyncService::startRarities()
{
    if (m_setsSaved > 0)
        emit catalogChanged();

    // Regra R2: também busca uma vez se as respostas de raridade ainda não
    // estão guardadas em source_documents
    const bool rarityDocsSaved = !m_repository
                                      ->sourceDocument(QStringLiteral("tcgdex"), m_language,
                                                       QStringLiteral("rarities"), {})
                                      .isEmpty();
    if (m_repository->countCardsMissingRarity(m_language) == 0 && rarityDocsSaved) {
        nextLanguage();
        return;
    }

    emit statusChanged(prefix() + tr("Buscando raridades..."));
    m_client->fetchRarities(m_language, [this](const QStringList &rarities, const QString &error,
                                               const QByteArray &raw) {
        if (!raw.isEmpty())
            m_repository->saveSourceDocument(QStringLiteral("tcgdex"), m_language, QStringLiteral("rarities"), {}, raw);
        if (!error.isEmpty()) {
            ++m_failures;
            qCWarning(lcSync) << m_language << "falha na lista de raridades" << error;
            nextLanguage();
            return;
        }
        m_pendingRarities = rarities;
        m_raritiesTotal = static_cast<int>(rarities.size());
        m_raritiesDone = 0;
        m_rarityFailures = 0;
        if (m_pendingRarities.isEmpty())
            nextLanguage();
        else
            pumpRarities();
    });
}

void CatalogSyncService::pumpRarities()
{
    while (m_inFlight < kMaxParallelRarities && !m_pendingRarities.isEmpty()) {
        const QString rarity = m_pendingRarities.takeFirst();
        ++m_inFlight;
        m_client->fetchCardIdsByRarity(m_language, rarity, [this, rarity](const QStringList &ids, const QString &error,
                                                                         const QByteArray &raw) {
            --m_inFlight;
            if (!raw.isEmpty()) {
                m_repository->saveSourceDocument(QStringLiteral("tcgdex"), m_language,
                                                 QStringLiteral("cards?rarity"), rarity, raw);
            }
            const QString attemptKey = QStringLiteral("rarity:") + rarity;
            if (!error.isEmpty() && ++m_attempts[attemptKey] < kMaxAttempts) {
                qCInfo(lcSync) << m_language << "nova tentativa da raridade" << rarity << error;
                m_pendingRarities.append(rarity);
                pumpRarities();
                return;
            }
            ++m_raritiesDone;
            if (!error.isEmpty()) {
                ++m_rarityFailures;
                qCWarning(lcSync) << m_language << "falha na raridade" << rarity << error;
            } else if (!ids.isEmpty()) {
                // "None" é como a fonte marca carta sem raridade
                const QString stored = rarity == u"None" ? QString() : rarity;
                if (m_repository->updateRarity(m_language, stored, ids)) {
                    emit raritiesUpdated(m_language, stored, ids);
                } else {
                    ++m_rarityFailures;
                    qCWarning(lcSync) << m_language << "falha ao gravar raridade" << rarity << m_repository->lastError();
                }
            }
            emit statusChanged(prefix() + tr("Raridades: %1 de %2").arg(m_raritiesDone).arg(m_raritiesTotal));

            if (m_inFlight == 0 && m_pendingRarities.isEmpty()) {
                // Só marca o restante como "sem raridade" se todas as consultas deram certo
                if (m_rarityFailures == 0 && m_repository->markRaritiesChecked(m_language))
                    emit raritiesChecked(m_language);
                m_failures += m_rarityFailures;
                nextLanguage();
            } else {
                pumpRarities();
            }
        });
    }
}

void CatalogSyncService::nextLanguage()
{
    ++m_languageIndex;
    if (m_languageIndex < m_languages.size())
        startLanguage();
    else
        finish();
}

void CatalogSyncService::finish()
{
    m_running = false;
    const QString summary = m_failures == 0
        ? tr("Catálogo atualizado.")
        : tr("Catálogo atualizado com %1 falha(s). Tente de novo na próxima abertura.").arg(m_failures);
    emit statusChanged(summary);
    emit finished(m_failures == 0, summary);
}

} // namespace vx::services
