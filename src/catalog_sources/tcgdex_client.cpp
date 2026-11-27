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

bool parseObject(const QByteArray &json, QJsonObject *object, QString *error)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = QStringLiteral("JSON inválido: %1").arg(parseError.errorString());
        return false;
    }
    *object = doc.object();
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

} // namespace

TcgdexClient::TcgdexClient(QNetworkAccessManager *network, QString language, QObject *parent)
    : QObject(parent)
    , m_network(network)
    , m_language(std::move(language))
{
}

void TcgdexClient::get(const QString &path, std::function<void(QByteArray, QString)> callback)
{
    QNetworkRequest request(QUrl(kApiBase + m_language + path));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("VxCardBinder"));
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(30'000);

    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [reply, callback = std::move(callback)] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            callback({}, reply->errorString());
            return;
        }
        callback(reply->readAll(), {});
    });
}

void TcgdexClient::fetchSets(SetsCallback callback)
{
    get(QStringLiteral("/sets"), [callback = std::move(callback)](const QByteArray &body, const QString &netError) {
        if (!netError.isEmpty()) {
            callback({}, netError);
            return;
        }
        QString error;
        QList<domain::CardSet> sets = parseSetList(body, &error);
        callback(std::move(sets), error);
    });
}

void TcgdexClient::fetchSet(const QString &setId, SetCallback callback)
{
    const QString path = QStringLiteral("/sets/") + QString::fromLatin1(QUrl::toPercentEncoding(setId));
    get(path, [callback = std::move(callback)](const QByteArray &body, const QString &netError) {
        if (!netError.isEmpty()) {
            callback({}, {}, netError);
            return;
        }
        domain::CardSet set;
        QList<domain::Card> cards;
        QString error;
        if (!parseSet(body, &set, &cards, &error)) {
            callback({}, {}, error);
            return;
        }
        callback(std::move(set), std::move(cards), {});
    });
}

void TcgdexClient::fetchCard(const QString &cardId, CardCallback callback)
{
    const QString path = QStringLiteral("/cards/") + QString::fromLatin1(QUrl::toPercentEncoding(cardId));
    get(path, [callback = std::move(callback)](const QByteArray &body, const QString &netError) {
        if (!netError.isEmpty()) {
            callback({}, netError);
            return;
        }
        domain::Card card;
        QString error;
        if (!parseCard(body, &card, &error)) {
            callback({}, error);
            return;
        }
        callback(std::move(card), {});
    });
}

QList<domain::CardSet> TcgdexClient::parseSetList(const QByteArray &json, QString *error)
{
    QList<domain::CardSet> sets;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isArray()) {
        if (error)
            *error = QStringLiteral("Lista de coleções inválida: %1").arg(parseError.errorString());
        return sets;
    }

    int position = 0;
    for (const QJsonValue &value : doc.array()) {
        domain::CardSet set;
        readSetFields(value.toObject(), &set);
        if (set.id.isEmpty())
            continue;
        set.position = position++;
        sets << set;
    }
    return sets;
}

bool TcgdexClient::parseSet(const QByteArray &json, domain::CardSet *set, QList<domain::Card> *cards, QString *error)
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

    int position = 0;
    for (const QJsonValue &value : object.value(u"cards").toArray()) {
        const QJsonObject item = value.toObject();
        domain::Card card;
        card.id = item.value(u"id").toString();
        card.setId = set->id;
        card.localId = item.value(u"localId").toString();
        card.name = item.value(u"name").toString();
        card.imageUrl = item.value(u"image").toString();
        card.position = position++;
        if (!card.id.isEmpty())
            *cards << card;
    }
    return true;
}

bool TcgdexClient::parseCard(const QByteArray &json, domain::Card *card, QString *error)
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
    card->setId = object.value(u"set").toObject().value(u"id").toString();
    card->localId = object.value(u"localId").toString();
    card->name = object.value(u"name").toString();
    card->imageUrl = object.value(u"image").toString();
    card->rarity = object.value(u"rarity").toString();
    card->category = object.value(u"category").toString();
    card->illustrator = object.value(u"illustrator").toString();
    card->detailsLoaded = true;
    return true;
}

} // namespace vx::catalog_sources
