#include "services/pokemon_tcg_image_service.h"

#include "catalog_sources/pokemon_tcg_data_client.h"
#include "storage/catalog_repository.h"

#include <QDateTime>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcPokemonTcg, "vx.pokemontcg")

namespace vx::services {

namespace {

// Registro em source_documents e extra_card_images
const QString kSource = QStringLiteral("pokemontcg");
const QString kLanguage = QStringLiteral("en");
const QString kEndpoint = QStringLiteral("cards");
constexpr int kStaleDays = 30;

} // namespace

PokemonTcgImageService::PokemonTcgImageService(catalog_sources::PokemonTcgDataClient *client,
                                               storage::CatalogRepository *repository,
                                               QObject *parent)
    : QObject(parent)
    , m_client(client)
    , m_repository(repository)
{
}

void PokemonTcgImageService::start()
{
    if (m_running)
        return;
    m_running = true;
    m_found = 0;
    m_failed = 0;
    m_queue.clear();
    for (const QString &setId : catalog_sources::PokemonTcgDataClient::mappedSetIds()) {
        if (!m_repository->cardsWithoutImage(setId, kLanguage).isEmpty())
            m_queue << setId;
    }
    next();
}

void PokemonTcgImageService::next()
{
    if (m_queue.isEmpty()) {
        m_running = false;
        if (m_found > 0) {
            emit statusChanged(tr("Imagens do pokemontcg.io: %1 cartas ganharam imagem.").arg(m_found));
            emit imagesFound(m_found);
        }
        emit finished(m_failed == 0);
        return;
    }

    const QString setId = m_queue.takeFirst();
    const QString sourceSetId = catalog_sources::PokemonTcgDataClient::sourceSetIdFor(setId);
    const QDateTime fetchedAt = m_repository->sourceDocumentFetchedAt(kSource, kLanguage, kEndpoint, sourceSetId);
    if (fetchedAt.isValid() && fetchedAt > QDateTime::currentDateTimeUtc().addDays(-kStaleDays)) {
        match(setId, m_repository->sourceDocument(kSource, kLanguage, kEndpoint, sourceSetId));
        next();
        return;
    }

    m_client->fetchCards(sourceSetId, [this, setId, sourceSetId](const QByteArray &body, const QString &error) {
        if (!error.isEmpty()) {
            qCWarning(lcPokemonTcg) << sourceSetId << error;
            ++m_failed;
        } else {
            m_repository->saveSourceDocument(kSource, kLanguage, kEndpoint, sourceSetId, body);
            match(setId, body);
        }
        next();
    });
}

void PokemonTcgImageService::match(const QString &setId, const QByteArray &json)
{
    const QList<domain::Card> cards = m_repository->cardsWithoutImage(setId, kLanguage);
    const auto matches = catalog_sources::PokemonTcgDataClient::matchImages(json, cards);
    if (matches.isEmpty())
        return;
    QList<storage::CatalogRepository::ExtraCardImage> images;
    images.reserve(matches.size());
    for (const auto &m : matches)
        images.append({m.cardId, m.imageUrl, m.sourceCardId});
    if (!m_repository->saveExtraCardImages(kSource, images)) {
        qCWarning(lcPokemonTcg) << "falha ao gravar" << setId << m_repository->lastError();
        ++m_failed;
        return;
    }
    qCInfo(lcPokemonTcg) << setId << ":" << matches.size() << "de" << cards.size() << "cartas com imagem";
    m_found += int(matches.size());
}

} // namespace vx::services
