#include "catalog_sources/pocket_database_client.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

namespace vx::catalog_sources {

namespace {

// Versão maior fixa: mudança de formato da fonte vem numa versão 3
const QString kBaseUrl = QStringLiteral("https://cdn.jsdelivr.net/npm/pokemon-tcg-pocket-database@2/dist/");

// Mesma série do TCGdex, para agrupar as coleções juntas
const QString kSerieId = QStringLiteral("tcgp");
const QString kSerieName = QStringLiteral("Pokémon Estampas Ilustradas Pocket");

QString compactJson(const QJsonObject &object)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

} // namespace

PocketDatabaseClient::PocketDatabaseClient(QNetworkAccessManager *network, QString dataLanguage,
                                           QString catalogLanguage, QObject *parent)
    : QObject(parent)
    , m_network(network)
    , m_dataLanguage(std::move(dataLanguage))
    , m_catalogLanguage(std::move(catalogLanguage))
{
}

void PocketDatabaseClient::get(const QString &file, std::function<void(QByteArray, QString)> callback)
{
    QNetworkRequest request(QUrl(kBaseUrl + file));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("VxCardBinder"));
    request.setTransferTimeout(60'000);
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

void PocketDatabaseClient::fetchCatalog(CatalogCallback callback)
{
    get(QStringLiteral("sets.json"), [this, callback = std::move(callback)](const QByteArray &setsBody,
                                                                           const QString &setsError) mutable {
        if (!setsError.isEmpty()) {
            callback({}, setsError);
            return;
        }
        QString error;
        QList<domain::CardSet> sets = parseSets(setsBody, m_catalogLanguage, m_dataLanguage, &error);
        if (!error.isEmpty()) {
            callback({}, error);
            return;
        }

        const QString cardsFile = QStringLiteral("cards.%1.json").arg(m_dataLanguage);
        get(cardsFile, [this, sets = std::move(sets), callback = std::move(callback)](const QByteArray &cardsBody,
                                                                                       const QString &cardsError) {
            if (!cardsError.isEmpty()) {
                callback({}, cardsError);
                return;
            }
            QString parseError;
            Catalog catalog;
            catalog.cards = parseCards(cardsBody, m_catalogLanguage, &parseError);
            catalog.sets = sets;
            applyOfficialCounts(catalog.sets, catalog.cards);
            callback(parseError.isEmpty() ? std::move(catalog) : Catalog{}, parseError);
        });
    });
}

void PocketDatabaseClient::applyOfficialCounts(QList<domain::CardSet> &sets, const QList<domain::Card> &cards)
{
    QHash<QString, int> lastRegular;
    for (const domain::Card &card : cards) {
        if (!card.rarity.endsWith(QStringLiteral("Diamond")))
            continue;
        int &last = lastRegular[card.setId];
        last = qMax(last, card.localId.toInt());
    }
    for (domain::CardSet &set : sets)
        set.officialCount = set.id.startsWith(QStringLiteral("P-")) ? 0 : lastRegular.value(set.id);
}

QString PocketDatabaseClient::setIdFor(const QString &code)
{
    // Promoções: "PROMO-A" na fonte, "P-A" no TCGdex
    if (code.startsWith(QStringLiteral("PROMO-")))
        return QStringLiteral("P-") + code.mid(6);
    return code;
}

QString PocketDatabaseClient::rarityName(const QString &code)
{
    // Mesmos nomes que o TCGdex usa para o Pocket, para a grade ficar uniforme
    static const QHash<QString, QString> names = {
        {QStringLiteral("C"), QStringLiteral("One Diamond")},
        {QStringLiteral("U"), QStringLiteral("Two Diamond")},
        {QStringLiteral("R"), QStringLiteral("Three Diamond")},
        {QStringLiteral("RR"), QStringLiteral("Four Diamond")},
        {QStringLiteral("AR"), QStringLiteral("One Star")},
        {QStringLiteral("SR"), QStringLiteral("Two Star")},
        {QStringLiteral("SAR"), QStringLiteral("Two Star")},
        {QStringLiteral("IM"), QStringLiteral("Three Star")},
        {QStringLiteral("UR"), QStringLiteral("Crown")},
        {QStringLiteral("S"), QStringLiteral("One Shiny")},
        {QStringLiteral("SSR"), QStringLiteral("Two Shiny")},
        {QStringLiteral("AN"), QStringLiteral("Anomaly")},
    };
    return names.value(code, code);
}

QList<domain::CardSet> PocketDatabaseClient::parseSets(const QByteArray &json, const QString &catalogLanguage,
                                                       const QString &nameLanguage, QString *error)
{
    QList<domain::CardSet> sets;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = QStringLiteral("sets.json inválido: %1").arg(parseError.errorString());
        return sets;
    }

    // Formato: { "A": [ {code, releaseDate, count, name: {pt, en, ...}} ], "B": [...] }
    int position = 0;
    const QJsonObject groups = doc.object();
    for (auto group = groups.begin(); group != groups.end(); ++group) {
        for (const QJsonValue &value : group.value().toArray()) {
            const QJsonObject item = value.toObject();
            const QString code = item.value(u"code").toString();
            if (code.isEmpty())
                continue;
            const QJsonObject names = item.value(u"name").toObject();

            domain::CardSet set;
            set.language = catalogLanguage;
            set.id = setIdFor(code);
            set.name = names.value(nameLanguage).toString();
            if (set.name.isEmpty())
                set.name = names.value(u"en").toString(code);
            set.serieId = kSerieId;
            set.serieName = kSerieName;
            set.releaseDate = item.value(u"releaseDate").toString();
            set.totalCount = item.value(u"count").toInt();
            set.position = position++;
            // A fonte não tem nível mais detalhado que este (regra R2)
            set.sourceJson = compactJson(item);
            set.detailLevel = domain::DetailFull;
            sets << set;
        }
    }
    return sets;
}

QList<domain::Card> PocketDatabaseClient::parseCards(const QByteArray &json, const QString &catalogLanguage,
                                                     QString *error)
{
    QList<domain::Card> cards;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isArray()) {
        if (error)
            *error = QStringLiteral("Arquivo de cartas inválido: %1").arg(parseError.errorString());
        return cards;
    }

    QHash<QString, int> positionBySet;
    for (const QJsonValue &value : doc.array()) {
        const QJsonObject item = value.toObject();
        const QString packSetCode = item.value(u"set").toString();
        const QString setId = setIdFor(packSetCode);
        const int number = item.value(u"number").toInt();
        if (setId.isEmpty() || number <= 0)
            continue;

        domain::Card card;
        card.language = catalogLanguage;
        card.setId = setId;
        card.localId = QString::number(number).rightJustified(3, u'0');
        card.id = setId + u'-' + card.localId;
        card.name = item.value(u"name").toString();
        card.rarity = rarityName(item.value(u"rarity").toString());
        card.imageUrl = packImageUrl(packSetCode, number);
        card.position = positionBySet[setId]++;
        card.detailsLoaded = true;
        card.sourceJson = compactJson(item);
        card.detailLevel = domain::DetailFull;
        cards << card;
    }
    return cards;
}

QString PocketDatabaseClient::packImageUrl(const QString &packSetCode, int number)
{
    if (packSetCode.isEmpty() || number <= 0)
        return {};
    // Mesmo formato gravado pela migração 007 para as cartas já importadas
    return QStringLiteral("vxpack://pocketdb/en/tcgp/") + packSetCode + u'/' + QString::number(number);
}

} // namespace vx::catalog_sources
