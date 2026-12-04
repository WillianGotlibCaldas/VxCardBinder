#include "catalog_sources/scryfall_client.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QUrl>
#include <QUrlQuery>

namespace vx::catalog_sources {

namespace {

const QString kApiBase = QStringLiteral("https://api.scryfall.com");
const QString kThrottledPrefix = QStringLiteral("[throttled] ");
const QString kImageHost = QStringLiteral("cards.scryfall.io");

// Tipos de coleção que não são cartas colecionáveis de jogo
const QSet<QString> kExcludedSetTypes = {
    QStringLiteral("token"),   QStringLiteral("memorabilia"), QStringLiteral("minigame"),
    QStringLiteral("alchemy"), QStringLiteral("vanguard"),    QStringLiteral("treasure_chest"),
};

QString str(const QJsonObject &object, const char *key)
{
    return object.value(QLatin1String(key)).toString();
}

QJsonObject firstFace(const QJsonObject &card)
{
    const QJsonArray faces = card.value(QLatin1String("card_faces")).toArray();
    return faces.isEmpty() ? QJsonObject() : faces.first().toObject();
}

// Nome impresso: printed_name (idiomas não ingleses), senão o nome; cartas de
// duas faces sem printed_name no topo juntam as faces com " // "
QString printedName(const QJsonObject &card)
{
    const QString top = str(card, "printed_name");
    if (!top.isEmpty())
        return top;
    QStringList faces;
    for (const QJsonValue &face : card.value(QLatin1String("card_faces")).toArray()) {
        const QString name = str(face.toObject(), "printed_name");
        if (name.isEmpty()) {
            faces.clear();
            break;
        }
        faces << name;
    }
    return faces.isEmpty() ? str(card, "name") : faces.join(QStringLiteral(" // "));
}

QString printedTypeLine(const QJsonObject &card)
{
    QString type = str(card, "printed_type_line");
    if (type.isEmpty())
        type = str(card, "type_line");
    if (type.isEmpty())
        type = str(firstFace(card), "type_line");
    return type;
}

} // namespace

ScryfallClient::ScryfallClient(QNetworkAccessManager *network, QObject *parent)
    : QObject(parent)
    , m_network(network)
{
    m_wait.setSingleShot(true);
    connect(&m_wait, &QTimer::timeout, this, &ScryfallClient::pump);
}

bool ScryfallClient::isThrottled(const QString &error)
{
    return error.startsWith(kThrottledPrefix);
}

void ScryfallClient::enqueue(const QString &url, bool search, std::function<void(QByteArray, int, QString)> callback)
{
    m_queue.append({url, search, std::move(callback)});
    pump();
}

void ScryfallClient::pump()
{
    if (m_busy || m_queue.isEmpty() || m_wait.isActive())
        return;
    // Intervalo mínimo desde o último pedido (limite da API)
    const int interval = std::max(m_lastInterval, m_queue.first().search ? kSearchIntervalMs : kApiIntervalMs);
    if (m_sinceLast.isValid() && m_sinceLast.elapsed() < interval) {
        m_wait.start(int(interval - m_sinceLast.elapsed()));
        return;
    }

    Pending next = m_queue.takeFirst();
    m_busy = true;
    m_lastInterval = next.search ? kSearchIntervalMs : kApiIntervalMs;
    m_sinceLast.start();

    QNetworkRequest request{QUrl(next.url)};
    const QString version = QCoreApplication::applicationVersion();
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      version.isEmpty() ? QStringLiteral("VxCardBinder") : QStringLiteral("VxCardBinder/") + version);
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(60'000);
    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, callback = std::move(next.callback)] {
        reply->deleteLater();
        m_busy = false;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError && status != 404) {
            const bool throttled = status == 429 || status == 503;
            callback({}, status, (throttled ? kThrottledPrefix : QString()) + reply->errorString());
        } else {
            callback(body, status, {});
        }
        pump();
    });
}

void ScryfallClient::fetchSets(SetsCallback callback)
{
    enqueue(kApiBase + QStringLiteral("/sets"), false,
            [callback = std::move(callback)](const QByteArray &body, int, const QString &netError) {
                if (!netError.isEmpty()) {
                    callback({}, netError);
                    return;
                }
                QString error;
                QList<domain::CardSet> sets = parseSets(body, &error);
                callback(std::move(sets), error);
            });
}

void ScryfallClient::fetchSetCards(const QString &setCode, const QString &language, int firstPosition,
                                   PageCallback callback)
{
    QString q = QStringLiteral("e:") + setCode;
    if (!language.isEmpty())
        q += QStringLiteral(" lang:") + language;
    QUrl url(kApiBase + QStringLiteral("/cards/search"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("q"), q);
    query.addQueryItem(QStringLiteral("unique"), QStringLiteral("prints"));
    query.addQueryItem(QStringLiteral("order"), QStringLiteral("set"));
    query.addQueryItem(QStringLiteral("include_extras"), QStringLiteral("true"));
    query.addQueryItem(QStringLiteral("include_variations"), QStringLiteral("true"));
    url.setQuery(query);
    pageRequest(url.toString(QUrl::FullyEncoded), language.isEmpty() ? QStringLiteral("en") : language,
                firstPosition, std::move(callback));
}

void ScryfallClient::fetchLanguageCards(const QString &language, PageCallback callback)
{
    QUrl url(kApiBase + QStringLiteral("/cards/search"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("q"), QStringLiteral("lang:%1 game:paper").arg(language));
    query.addQueryItem(QStringLiteral("unique"), QStringLiteral("prints"));
    query.addQueryItem(QStringLiteral("order"), QStringLiteral("set"));
    query.addQueryItem(QStringLiteral("include_extras"), QStringLiteral("true"));
    query.addQueryItem(QStringLiteral("include_variations"), QStringLiteral("true"));
    url.setQuery(query);
    pageRequest(url.toString(QUrl::FullyEncoded), language, 0, std::move(callback));
}

void ScryfallClient::fetchPage(const QString &url, const QString &storeLanguage, int firstPosition,
                               PageCallback callback)
{
    pageRequest(url, storeLanguage, firstPosition, std::move(callback));
}

void ScryfallClient::pageRequest(const QString &url, const QString &storeLanguage, int firstPosition,
                                 PageCallback callback)
{
    enqueue(url, true,
            [storeLanguage, firstPosition, callback = std::move(callback)](const QByteArray &body, int status,
                                                                           const QString &netError) {
                if (!netError.isEmpty()) {
                    callback({}, {}, netError);
                    return;
                }
                if (status == 404) { // "No cards found": coleção sem cartas nesse idioma
                    callback({}, {}, {});
                    return;
                }
                QString nextPage;
                QString error;
                QList<domain::Card> cards = parseCardPage(body, storeLanguage, firstPosition, &nextPage, &error);
                callback(std::move(cards), nextPage, error);
            });
}

bool ScryfallClient::isCollectibleSet(const QJsonObject &set)
{
    if (set.value(QLatin1String("digital")).toBool())
        return false;
    if (set.value(QLatin1String("card_count")).toInt() <= 0)
        return false;
    return !kExcludedSetTypes.contains(str(set, "set_type"));
}

QList<domain::CardSet> ScryfallClient::parseSets(const QByteArray &json, QString *error)
{
    QList<domain::CardSet> sets;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = QStringLiteral("Lista de coleções da Scryfall inválida: %1").arg(parseError.errorString());
        return sets;
    }
    int position = 0;
    for (const QJsonValue &value : doc.object().value(QLatin1String("data")).toArray()) {
        const QJsonObject object = value.toObject();
        if (!isCollectibleSet(object))
            continue;
        domain::CardSet set;
        set.language = QStringLiteral("en");
        set.id = str(object, "code");
        set.name = str(object, "name");
        // Série: coleção principal (promos e extras apontam para ela)
        set.serieId = str(object, "parent_set_code").isEmpty() ? set.id : str(object, "parent_set_code");
        set.serieName = str(object, "set_type");
        set.releaseDate = str(object, "released_at");
        // Símbolo da coleção em SVG (svgs.scryfall.io, sem limite de pedidos)
        set.symbolUrl = str(object, "icon_svg_uri");
        set.totalCount = object.value(QLatin1String("card_count")).toInt();
        set.officialCount = object.value(QLatin1String("printed_size")).toInt(set.totalCount);
        set.position = position++;
        set.sourceJson = QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
        set.detailLevel = domain::DetailFull;
        if (!set.id.isEmpty())
            sets << set;
    }
    return sets;
}

QList<domain::Card> ScryfallClient::parseCardPage(const QByteArray &json, const QString &storeLanguage,
                                                  int firstPosition, QString *nextPage, QString *error)
{
    QList<domain::Card> cards;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = QStringLiteral("Página de cartas da Scryfall inválida: %1").arg(parseError.errorString());
        return cards;
    }
    const QJsonObject root = doc.object();
    if (nextPage)
        *nextPage = root.value(QLatin1String("has_more")).toBool() ? str(root, "next_page") : QString();
    int position = firstPosition;
    for (const QJsonValue &value : root.value(QLatin1String("data")).toArray()) {
        domain::Card card;
        if (parseCard(value.toObject(), storeLanguage, &card)) {
            card.position = position++;
            cards << card;
        }
    }
    return cards;
}

bool ScryfallClient::parseCard(const QJsonObject &object, const QString &storeLanguage, domain::Card *out)
{
    const QString set = str(object, "set");
    const QString number = str(object, "collector_number");
    if (set.isEmpty() || number.isEmpty())
        return false;
    domain::Card card;
    card.language = storeLanguage;
    card.id = cardId(set, number);
    card.setId = set;
    card.localId = number;
    card.name = printedName(object);
    card.imageUrl = imageBaseUrl(object);
    card.rarity = rarityName(str(object, "rarity"));
    card.category = printedTypeLine(object);
    card.illustrator = str(object, "artist");
    if (card.illustrator.isEmpty())
        card.illustrator = str(firstFace(object), "artist");
    card.detailsLoaded = true;
    // Regra R2: o objeto inteiro, como veio
    card.sourceJson = QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
    card.detailLevel = domain::DetailFull;
    card.variants = domain::variantsFromJson(card.sourceJson.toUtf8());
    *out = card;
    return true;
}

QString ScryfallClient::cardId(const QString &setCode, const QString &collectorNumber)
{
    return setCode.toLower() + u'-' + collectorNumber;
}

QString ScryfallClient::imageBaseUrl(const QJsonObject &card)
{
    QJsonObject uris = card.value(QLatin1String("image_uris")).toObject();
    if (uris.isEmpty())
        uris = firstFace(card).value(QLatin1String("image_uris")).toObject();
    // Sem imagem real (só o verso genérico): não vale como imagem da carta
    const QString status = str(card, "image_status");
    if (status == QLatin1String("missing") || status == QLatin1String("placeholder"))
        return {};
    const QUrl url(uris.value(QLatin1String("normal")).toString());
    if (url.host() != kImageHost)
        return {};
    // /normal/front/8/4/<uuid>.jpg -> /front/8/4/<uuid>
    QStringList segments = url.path().split(u'/', Qt::SkipEmptyParts);
    if (segments.size() < 2)
        return {};
    segments.removeFirst();
    QString last = segments.takeLast();
    last = last.left(last.lastIndexOf(u'.'));
    segments << last;
    return QStringLiteral("https://") + kImageHost + u'/' + segments.join(u'/');
}

QString ScryfallClient::rarityName(const QString &rarity)
{
    if (rarity == QLatin1String("common"))
        return QStringLiteral("Comum");
    if (rarity == QLatin1String("uncommon"))
        return QStringLiteral("Incomum");
    if (rarity == QLatin1String("rare"))
        return QStringLiteral("Rara");
    if (rarity == QLatin1String("mythic"))
        return QStringLiteral("Rara Mítica");
    if (rarity == QLatin1String("special"))
        return QStringLiteral("Especial");
    if (rarity == QLatin1String("bonus"))
        return QStringLiteral("Bônus");
    return rarity;
}

} // namespace vx::catalog_sources
