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
const QString kSetsEndpoint = QStringLiteral("sets");
constexpr int kStaleDays = 30;
// Série das coleções do TCG Pocket no catálogo: o pokemontcg.io não as tem
const QString kPocketSerie = QStringLiteral("tcgp");

bool isFresh(const QDateTime &fetchedAt)
{
    return fetchedAt.isValid() && fetchedAt > QDateTime::currentDateTimeUtc().addDays(-kStaleDays);
}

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
    startSymbols();
}

void PokemonTcgImageService::startSymbols()
{
    bool missing = false;
    for (const domain::CardSet &set : m_repository->setsWithoutSymbol(kLanguage))
        missing = missing || set.serieId != kPocketSerie;
    if (!missing) {
        next();
        return;
    }

    const QDateTime fetchedAt = m_repository->sourceDocumentFetchedAt(kSource, kLanguage, kSetsEndpoint, kLanguage);
    if (isFresh(fetchedAt)) {
        matchSymbols(m_repository->sourceDocument(kSource, kLanguage, kSetsEndpoint, kLanguage));
        next();
        return;
    }
    m_client->fetchSets([this](const QByteArray &body, const QString &error) {
        if (!error.isEmpty()) {
            qCWarning(lcPokemonTcg) << "coleções" << error;
            ++m_failed;
        } else {
            m_repository->saveSourceDocument(kSource, kLanguage, kSetsEndpoint, kLanguage, body);
            matchSymbols(body);
        }
        next();
    });
}

void PokemonTcgImageService::matchSymbols(const QByteArray &json)
{
    QList<domain::CardSet> sets;
    for (const domain::CardSet &set : m_repository->setsWithoutSymbol(kLanguage)) {
        if (set.serieId != kPocketSerie)
            sets << set;
    }
    const auto matches = catalog_sources::PokemonTcgDataClient::matchSetSymbols(json, sets);
    if (matches.isEmpty())
        return;
    QList<storage::CatalogRepository::ExtraSetImage> images;
    images.reserve(matches.size());
    for (const auto &m : matches)
        images.append({m.setId, m.symbolUrl, m.sourceSetId});
    if (!m_repository->saveExtraSetImages(kSource, images)) {
        qCWarning(lcPokemonTcg) << "falha ao gravar símbolos" << m_repository->lastError();
        ++m_failed;
        return;
    }
    qCInfo(lcPokemonTcg) << matches.size() << "de" << sets.size() << "coleções com símbolo";
    emit statusChanged(tr("Símbolos do pokemontcg.io: %1 coleção(ões) ganharam símbolo.").arg(matches.size()));
    emit setSymbolsFound(int(matches.size()));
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
    if (isFresh(fetchedAt)) {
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
