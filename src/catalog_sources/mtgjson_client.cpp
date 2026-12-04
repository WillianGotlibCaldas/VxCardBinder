#include "catalog_sources/mtgjson_client.h"

#include "catalog_sources/scryfall_client.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QUrl>

namespace vx::catalog_sources {

namespace {

const QString kApiBase = QStringLiteral("https://mtgjson.com/api/v5/");

QString str(const QJsonObject &object, const char *key)
{
    return object.value(QLatin1String(key)).toString();
}

} // namespace

const QString MtgjsonClient::kPortugueseLanguage = QStringLiteral("Portuguese (Brazil)");

MtgjsonClient::MtgjsonClient(QNetworkAccessManager *network, QObject *parent)
    : QObject(parent)
    , m_network(network)
{
}

void MtgjsonClient::get(const QString &url, BodyCallback callback)
{
    QNetworkRequest request{QUrl(url)};
    const QString version = QCoreApplication::applicationVersion();
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      version.isEmpty() ? QStringLiteral("VxCardBinder") : QStringLiteral("VxCardBinder/") + version);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(180'000);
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

void MtgjsonClient::fetchSetList(BodyCallback callback)
{
    get(kApiBase + QStringLiteral("SetList.json"), std::move(callback));
}

void MtgjsonClient::fetchSet(const QString &code, BodyCallback callback)
{
    get(kApiBase + fileCode(code) + QStringLiteral(".json"), std::move(callback));
}

QString MtgjsonClient::fileCode(const QString &code)
{
    static const QSet<QString> reserved = [] {
        QSet<QString> names = {QStringLiteral("CON"), QStringLiteral("PRN"), QStringLiteral("AUX"),
                               QStringLiteral("NUL")};
        for (int i = 1; i <= 9; ++i) {
            names << QStringLiteral("COM%1").arg(i) << QStringLiteral("LPT%1").arg(i);
        }
        return names;
    }();
    return reserved.contains(code.toUpper()) ? code + u'_' : code;
}

QList<MtgjsonSetInfo> MtgjsonClient::parseSetList(const QByteArray &json, QString *version, QString *error)
{
    QList<MtgjsonSetInfo> sets;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = QStringLiteral("Lista de coleções do MTGJSON inválida: %1").arg(parseError.errorString());
        return sets;
    }
    const QJsonObject root = doc.object();
    if (version)
        *version = str(root.value(QLatin1String("meta")).toObject(), "version");
    for (const QJsonValue &value : root.value(QLatin1String("data")).toArray()) {
        const QJsonObject object = value.toObject();
        MtgjsonSetInfo info;
        info.code = str(object, "code");
        info.name = str(object, "name");
        info.portugueseName = object.value(QLatin1String("translations")).toObject()
                                  .value(kPortugueseLanguage).toString();
        for (const QJsonValue &language : object.value(QLatin1String("languages")).toArray()) {
            if (language.toString() == kPortugueseLanguage)
                info.hasPortuguese = true;
        }
        if (!info.code.isEmpty())
            sets << info;
    }
    return sets;
}

QList<domain::Card> MtgjsonClient::parsePortugueseCards(const QByteArray &json, const QString &storeLanguage,
                                                        QString *error)
{
    QList<domain::Card> cards;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = QStringLiteral("Coleção do MTGJSON inválida: %1").arg(parseError.errorString());
        return cards;
    }
    const QJsonObject set = doc.object().value(QLatin1String("data")).toObject();
    const QString setCode = str(set, "code").toLower();
    QSet<QString> seen;
    int position = 0;
    for (const QJsonValue &value : set.value(QLatin1String("cards")).toArray()) {
        const QJsonObject card = value.toObject();
        const QString side = str(card, "side");
        if (!side.isEmpty() && side != QLatin1String("a"))
            continue; // outras faces: o nome em português já vem com as duas
        const QString number = str(card, "number");
        if (number.isEmpty() || seen.contains(number))
            continue;
        QJsonObject portuguese;
        for (const QJsonValue &foreign : card.value(QLatin1String("foreignData")).toArray()) {
            if (str(foreign.toObject(), "language") == kPortugueseLanguage) {
                portuguese = foreign.toObject();
                break;
            }
        }
        if (str(portuguese, "name").isEmpty())
            continue;
        seen.insert(number);

        domain::Card out;
        out.language = storeLanguage;
        out.id = ScryfallClient::cardId(setCode, number);
        out.setId = setCode;
        out.localId = number;
        out.name = str(portuguese, "name");
        out.category = str(portuguese, "type");
        if (out.category.isEmpty())
            out.category = str(card, "type");
        out.rarity = ScryfallClient::rarityName(str(card, "rarity"));
        out.illustrator = str(card, "artist");
        out.position = position++;
        out.detailsLoaded = true;
        // Regra R2 (exceção documentada): só a parte em português e a
        // identificação, não o arquivo inteiro com todos os idiomas
        QJsonObject kept;
        kept.insert(QStringLiteral("uuid"), card.value(QLatin1String("uuid")));
        kept.insert(QStringLiteral("setCode"), card.value(QLatin1String("setCode")));
        kept.insert(QStringLiteral("number"), number);
        kept.insert(QStringLiteral("name"), card.value(QLatin1String("name")));
        kept.insert(QStringLiteral("finishes"), card.value(QLatin1String("finishes")));
        kept.insert(QStringLiteral("foreignData"), portuguese);
        out.sourceJson = QString::fromUtf8(QJsonDocument(kept).toJson(QJsonDocument::Compact));
        out.detailLevel = domain::DetailFull;
        out.variants = domain::variantsFromJson(out.sourceJson.toUtf8());
        cards << out;
    }
    return cards;
}

} // namespace vx::catalog_sources
