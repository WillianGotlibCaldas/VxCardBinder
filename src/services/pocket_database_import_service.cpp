#include "services/pocket_database_import_service.h"

#include "catalog_sources/pocket_database_client.h"
#include "storage/catalog_repository.h"

#include <QHash>
#include <QLoggingCategory>
#include <QSet>

Q_LOGGING_CATEGORY(lcPocketImport, "vx.sync.pocketdb")

namespace vx::services {

PocketDatabaseImportService::PocketDatabaseImportService(catalog_sources::PocketDatabaseClient *client,
                                                         storage::CatalogRepository *repository,
                                                         QObject *parent)
    : QObject(parent)
    , m_client(client)
    , m_repository(repository)
{
}

void PocketDatabaseImportService::start()
{
    if (m_running)
        return;
    m_running = true;
    emit statusChanged(tr("[Pocket] Buscando base comunitária..."));

    m_client->fetchCatalog([this](const catalog_sources::PocketDatabaseClient::Catalog &catalog,
                                  const QString &error) {
        if (!error.isEmpty()) {
            qCWarning(lcPocketImport) << "falha no download" << error;
            finish(false, tr("[Pocket] Falha ao baixar a base comunitária: %1").arg(error));
            return;
        }

        const QString language = m_client->catalogLanguage();
        if (!m_repository->upsertSets(catalog.sets)) {
            finish(false, tr("[Pocket] Erro ao gravar coleções: %1").arg(m_repository->lastError()));
            return;
        }

        QStringList pending = m_repository->setsNeedingCardSync(language);
        // Regra R2: cartas gravadas antes sem o JSON original são regravadas.
        // O prazo enorme faz contar só as que não têm JSON, não as antigas.
        constexpr int kOnlyMissingJson = 36'500;
        if (m_repository->countCardsNeedingDetail({language}, kOnlyMissingJson) > 0) {
            pending.clear();
            for (const domain::CardSet &set : catalog.sets)
                pending << set.id;
        }
        const QSet<QString> pendingSet(pending.cbegin(), pending.cend());

        QHash<QString, QList<domain::Card>> cardsBySet;
        for (const domain::Card &card : catalog.cards) {
            if (pendingSet.contains(card.setId))
                cardsBySet[card.setId] << card;
        }

        int saved = 0;
        int failures = 0;
        QHash<QString, QStringList> idsByRarity;
        for (const domain::CardSet &set : catalog.sets) {
            if (!pendingSet.contains(set.id))
                continue;
            const QList<domain::Card> cards = cardsBySet.value(set.id);
            if (!m_repository->saveSetCards(set, cards)) {
                ++failures;
                qCWarning(lcPocketImport) << "falha ao gravar coleção" << set.id << m_repository->lastError();
                continue;
            }
            ++saved;
            for (const domain::Card &card : cards)
                idsByRarity[card.rarity] << card.id;
        }

        for (auto it = idsByRarity.cbegin(); it != idsByRarity.cend(); ++it) {
            if (!m_repository->updateRarity(language, it.key(), it.value())) {
                ++failures;
                qCWarning(lcPocketImport) << "falha ao gravar raridade" << it.key() << m_repository->lastError();
            }
        }
        if (failures == 0)
            m_repository->markRaritiesChecked(language);

        if (saved > 0)
            emit catalogChanged();

        const QString summary = failures == 0
            ? tr("[Pocket] Base comunitária atualizada (%1 coleção(ões) nova(s) ou alterada(s)).").arg(saved)
            : tr("[Pocket] Base comunitária com %1 falha(s).").arg(failures);
        finish(failures == 0, summary);
    });
}

void PocketDatabaseImportService::finish(bool ok, const QString &summary)
{
    m_running = false;
    emit statusChanged(summary);
    emit finished(ok, summary);
}

} // namespace vx::services
