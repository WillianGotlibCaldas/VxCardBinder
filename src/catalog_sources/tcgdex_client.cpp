#include "catalog_sources/tcgdex_client.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

namespace vx::catalog_sources {

namespace {

const QString kApiBase = QStringLiteral("https://api.tcgdex.net/v2/");
const QString kThrottledPrefix = QStringLiteral("[desacelerar] ");

bool parseDocument(const QByteArray &json, QJsonDocument *doc, QString *error)
{
    QJsonParseError parseError;
    *doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        if (error)
            *error = QStringLiteral("JSON inválido: %1").arg(parseError.errorString());
        return false;
    }
    return true;
}

bool parseObject(const QByteArray &json, QJsonObject *object, QString *error)
{
    QJsonDocument doc;
    if (!parseDocument(json, &doc, error))
        return false;
    if (!doc.isObject()) {
        if (error)
            *error = QStringLiteral("JSON inválido: objeto esperado.");
        return false;
    }
    *object = doc.object();
    return true;
}

bool parseArray(const QByteArray &json, QJsonArray *array, QString *error)
{
    QJsonDocument doc;
    if (!parseDocument(json, &doc, error))
        return false;
    if (!doc.isArray()) {
        if (error)
            *error = QStringLiteral("JSON inválido: lista esperada.");
        return false;
    }
    *array = doc.array();
    return true;
}

void readSetFields(const QJsonObject &object, domain::CardSet *set)
{
    set->id = object.value(u"id").toString();
    set->name = object.value(u"name").toString();
    set->logoUrl = object.value(u"logo").toString();
    set->symbolUrl = object.value(u"symbol").toString();
    set->releaseDate = object.value(u"releaseDate").toString();

    const QJsonObject count = object.value(u"cardCount").toObject();
    set->totalCount = count.value(u"total").toInt();
    set->officialCount = count.value(u"official").toInt();

    const QJsonObject serie = object.value(u"serie").toObject();
    set->serieId = serie.value(u"id").toString();
    set->serieName = serie.value(u"name").toString();
}

QString encodedId(const QString &id)
{
    return QString::fromLatin1(QUrl::toPercentEncoding(id));
}

QString compactJson(const QJsonObject &object)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

} // namespace

TcgdexClient::TcgdexClient(QNetworkAccessManager *network, QObject *parent)
    : QObject(parent)
    , m_network(network)
{
}

void TcgdexClient::get(const QString &language, const QString &path, const QUrlQuery &query,
                       std::function<void(QByteArray, QString)> callback)
{
    QUrl url(kApiBase + language + path);
    if (!query.isEmpty())
        url.setQuery(query);

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("VxCardBinder"));
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(60'000);

    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [reply, callback = std::move(callback)] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const bool throttled = status == 429 || status == 503;
            callback({}, (throttled ? kThrottledPrefix : QString()) + reply->errorString());
            return;
        }
        callback(reply->readAll(), {});
    });
}

bool TcgdexClient::isThrottled(const QString &error)
{
    return error.startsWith(kThrottledPrefix);
}

void TcgdexClient::fetchSets(const QString &language, SetsCallback callback)
{
    get(language, QStringLiteral("/sets"), {},
        [language, callback = std::move(callback)](const QByteArray &body, const QString &netError) {
            if (!netError.isEmpty()) {
                callback({}, netError);
                return;
            }
            QString error;
            QList<domain::CardSet> sets = parseSetList(body, language, &error);
            callback(std::move(sets), error);
        });
}

void TcgdexClient::fetchSet(const QString &language, const QString &setId, SetCallback callback)
{
    get(language, QStringLiteral("/sets/") + encodedId(setId), {},
        [language, callback = std::move(callback)](const QByteArray &body, const QString &netError) {
            if (!netError.isEmpty()) {
                callback({}, {}, netError);
                return;
            }
            domain::CardSet set;
            QList<domain::Card> cards;
            QString error;
            if (!parseSet(body, language, &set, &cards, &error)) {
                callback({}, {}, error);
                return;
            }
            callback(std::move(set), std::move(cards), {});
        });
}

void TcgdexClient::fetchCard(const QString &language, const QString &cardId, CardCallback callback)
{
    get(language, QStringLiteral("/cards/") + encodedId(cardId), {},
        [language, callback = std::move(callback)](const QByteArray &body, const QString &netError) {
            if (!netError.isEmpty()) {
                callback({}, netError);
                return;
            }
            domain::Card card;
            QString error;
            if (!parseCard(body, language, &card, &error)) {
                callback({}, error);
                return;
            }
            callback(std::move(card), {});
        });
}

void TcgdexClient::fetchRarities(const QString &language, StringsCallback callback)
{
    get(language, QStringLiteral("/rarities"), {},
        [callback = std::move(callback)](const QByteArray &body, const QString &netError) {
            if (!netError.isEmpty()) {
                callback({}, netError, {});
                return;
            }
            QString error;
            QStringList values = parseStringList(body, &error);
            callback(std::move(values), error, body);
        });
}

void TcgdexClient::fetchCardIdsByRarity(const QString &language, const QString &rarity, StringsCallback callback)
{
    // "eq:" pede igualdade exata ("Rara Holo" não traz "Rara Holo V")
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("rarity"), QStringLiteral("eq:") + rarity);
    get(language, QStringLiteral("/cards"), query,
        [callback = std::move(callback)](const QByteArray &body, const QString &netError) {
            if (!netError.isEmpty()) {
                callback({}, netError, {});
                return;
            }
            QString error;
            QStringList ids = parseCardIds(body, &error);
            callback(std::move(ids), error, body);
        });
}

QList<domain::CardSet> TcgdexClient::parseSetList(const QByteArray &json, const QString &language, QString *error)
{
    QList<domain::CardSet> sets;
    QJsonArray array;
    if (!parseArray(json, &array, error))
        return sets;

    int position = 0;
    for (const QJsonValue &value : array) {
        const QJsonObject item = value.toObject();
        domain::CardSet set;
        readSetFields(item, &set);
        if (set.id.isEmpty())
            continue;
        set.language = language;
        set.position = position++;
        set.sourceJson = compactJson(item);
        set.detailLevel = domain::DetailListItem;
        sets << set;
    }
    return sets;
}

bool TcgdexClient::parseSet(const QByteArray &json, const QString &language,
                            domain::CardSet *set, QList<domain::Card> *cards, QString *error)
{
    QJsonObject object;
    if (!parseObject(json, &object, error))
        return false;

    readSetFields(object, set);
    if (set->id.isEmpty()) {
        if (error)
            *error = QStringLiteral("Coleção sem id.");
        return false;
    }
    set->language = language;

    // A lista de cartas fica gravada em cada carta; o resto vai na coleção
    QJsonObject setOnly = object;
    setOnly.remove(QStringLiteral("cards"));
    set->sourceJson = compactJson(setOnly);
    set->detailLevel = domain::DetailFull;

    int position = 0;
    for (const QJsonValue &value : object.value(u"cards").toArray()) {
        const QJsonObject item = value.toObject();
        domain::Card card;
        card.language = language;
        card.id = item.value(u"id").toString();
        card.setId = set->id;
        card.localId = item.value(u"localId").toString();
        card.name = item.value(u"name").toString();
        card.imageUrl = item.value(u"image").toString();
        card.position = position++;
        card.sourceJson = compactJson(item);
        card.detailLevel = domain::DetailInSet;
        if (!card.id.isEmpty())
            *cards << card;
    }
    return true;
}

bool TcgdexClient::parseCard(const QByteArray &json, const QString &language, domain::Card *card, QString *error)
{
    QJsonObject object;
    if (!parseObject(json, &object, error))
        return false;

    card->id = object.value(u"id").toString();
    if (card->id.isEmpty()) {
        if (error)
            *error = QStringLiteral("Carta sem id.");
        return false;
    }
    card->language = language;
    card->setId = object.value(u"set").toObject().value(u"id").toString();
    card->localId = object.value(u"localId").toString();
    card->name = object.value(u"name").toString();
    card->imageUrl = object.value(u"image").toString();
    card->rarity = object.value(u"rarity").toString();
    card->category = object.value(u"category").toString();
    card->illustrator = object.value(u"illustrator").toString();
    card->detailsLoaded = true;
    card->sourceJson = compactJson(object);
    card->detailLevel = domain::DetailFull;
    return true;
}

QStringList TcgdexClient::parseStringList(const QByteArray &json, QString *error)
{
    QStringList values;
    QJsonArray array;
    if (!parseArray(json, &array, error))
        return values;
    for (const QJsonValue &value : array) {
        if (value.isString() && !value.toString().isEmpty())
            values << value.toString();
    }
    return values;
}

QStringList TcgdexClient::parseCardIds(const QByteArray &json, QString *error)
{
    QStringList ids;
    QJsonArray array;
    if (!parseArray(json, &array, error))
        return ids;
    for (const QJsonValue &value : array) {
        const QString id = value.toObject().value(u"id").toString();
        if (!id.isEmpty())
            ids << id;
    }
    return ids;
}

} // namespace vx::catalog_sources
