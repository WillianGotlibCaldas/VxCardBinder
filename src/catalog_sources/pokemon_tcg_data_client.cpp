#include "catalog_sources/pokemon_tcg_data_client.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>

namespace vx::catalog_sources {

namespace {

const QString kBaseUrl =
    QStringLiteral("https://raw.githubusercontent.com/PokemonTCG/pokemon-tcg-data/master/cards/en/");
const QString kImageHost = QStringLiteral("https://images.pokemontcg.io/");
const QString kScrydexHost = QStringLiteral("https://images.scrydex.com/pokemon/");

// TCGdex -> pokemontcg.io. Só coleções em que o TCGdex não tem imagem e o
// pokemontcg.io tem (conferido em 2026-11-30, comparando número e nome).
const QHash<QString, QString> &setMap()
{
    static const QHash<QString, QString> map = {
        {QStringLiteral("2011bw"), QStringLiteral("mcd11")},
        {QStringLiteral("2012bw"), QStringLiteral("mcd12")},
        {QStringLiteral("2014xy"), QStringLiteral("mcd14")},
        {QStringLiteral("2015xy"), QStringLiteral("mcd15")},
        {QStringLiteral("2016xy"), QStringLiteral("mcd16")},
        {QStringLiteral("2017sm"), QStringLiteral("mcd17")},
        {QStringLiteral("2018sm"), QStringLiteral("mcd18")},
        {QStringLiteral("2019sm"), QStringLiteral("mcd19")},
        {QStringLiteral("2021swsh"), QStringLiteral("mcd21")},
        {QStringLiteral("2022swsh"), QStringLiteral("mcd22")},
        {QStringLiteral("30th-c"), QStringLiteral("me55c")},
        {QStringLiteral("bog"), QStringLiteral("bp")},
        {QStringLiteral("bwp"), QStringLiteral("bwp")},
        {QStringLiteral("cel25"), QStringLiteral("cel25")},
        {QStringLiteral("cel25cc"), QStringLiteral("cel25c")},
        {QStringLiteral("det1"), QStringLiteral("det1")},
        {QStringLiteral("ecard2"), QStringLiteral("ecard2")},
        {QStringLiteral("ecard3"), QStringLiteral("ecard3")},
        {QStringLiteral("exu"), QStringLiteral("ex10")},
        {QStringLiteral("hgssp"), QStringLiteral("hsp")},
        {QStringLiteral("pl2"), QStringLiteral("pl2")},
        {QStringLiteral("pop6"), QStringLiteral("pop6")},
        {QStringLiteral("sm7.5"), QStringLiteral("sm75")},
        {QStringLiteral("smp"), QStringLiteral("smp")},
        {QStringLiteral("sve"), QStringLiteral("sve")},
        {QStringLiteral("svp"), QStringLiteral("svp")},
        {QStringLiteral("swsh10tg"), QStringLiteral("swsh10tg")},
        {QStringLiteral("swsh11tg"), QStringLiteral("swsh11tg")},
        {QStringLiteral("swsh12.5gg"), QStringLiteral("swsh12pt5gg")},
        {QStringLiteral("swsh12tg"), QStringLiteral("swsh12tg")},
        {QStringLiteral("swsh4.5sv"), QStringLiteral("swsh45sv")},
        {QStringLiteral("swsh9tg"), QStringLiteral("swsh9tg")},
        {QStringLiteral("swshp"), QStringLiteral("swshp")},
        {QStringLiteral("tk-ex-latia"), QStringLiteral("tk1a")},
        {QStringLiteral("tk-ex-latio"), QStringLiteral("tk1b")},
        {QStringLiteral("tk-ex-p"), QStringLiteral("tk2a")},
        {QStringLiteral("tk-ex-m"), QStringLiteral("tk2b")},
        {QStringLiteral("xy8"), QStringLiteral("xy8")},
        {QStringLiteral("xyp"), QStringLiteral("xyp")},
    };
    return map;
}

} // namespace

PokemonTcgDataClient::PokemonTcgDataClient(QNetworkAccessManager *network, QObject *parent)
    : QObject(parent)
    , m_network(network)
{
}

void PokemonTcgDataClient::fetchCards(const QString &sourceSetId,
                                      std::function<void(QByteArray, QString)> callback)
{
    QNetworkRequest request{QUrl(kBaseUrl + sourceSetId + QStringLiteral(".json"))};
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

QString PokemonTcgDataClient::sourceSetIdFor(const QString &tcgdexSetId)
{
    return setMap().value(tcgdexSetId);
}

QStringList PokemonTcgDataClient::mappedSetIds()
{
    QStringList ids = setMap().keys();
    ids.sort();
    return ids;
}

QString PokemonTcgDataClient::normalizeNumber(const QString &number)
{
    // Zeros à esquerda depois do prefixo de letras: "SV001" e "SV1", "001" e "1"
    static const QRegularExpression leadingZeros(QStringLiteral("^([A-Z]*)0+(?=\\d)"));
    QString value = QUrl::fromPercentEncoding(number.toUtf8()).trimmed().toUpper();
    value.replace(leadingZeros, QStringLiteral("\\1"));
    return value;
}

QString PokemonTcgDataClient::normalizeName(const QString &name)
{
    // "Naganadel GX" e "Naganadel-GX"; "Grass Energy" e "Basic Grass Energy";
    // apóstrofo tipográfico e reto; acentos ("Flabébé")
    QString value = name.normalized(QString::NormalizationForm_D).toLower();
    if (value.startsWith(u"basic "))
        value.remove(0, 6);
    QString out;
    out.reserve(value.size());
    for (const QChar ch : std::as_const(value)) {
        if ((ch >= u'a' && ch <= u'z') || (ch >= u'0' && ch <= u'9'))
            out.append(ch);
    }
    return out;
}

QList<PokemonTcgDataClient::ImageMatch> PokemonTcgDataClient::matchImages(const QByteArray &cardsJson,
                                                                          const QList<domain::Card> &cards)
{
    struct SourceCard
    {
        QString id;
        QString image;
        QString name;
    };
    QHash<QString, SourceCard> byNumber;
    QHash<QString, QList<SourceCard>> byName;
    for (const QJsonValue &value : QJsonDocument::fromJson(cardsJson).array()) {
        const QJsonObject item = value.toObject();
        // URL base: a da imagem pequena sem o final. Dois servidores:
        //   images.pokemontcg.io/sm75/1.png         -> .../sm75/1
        //   images.scrydex.com/pokemon/me55c-4/small -> .../pokemon/me55c-4 (coleções novas)
        QString image = item.value(u"images").toObject().value(u"small").toString();
        if (image.startsWith(kImageHost) && image.endsWith(u".png"))
            image.chop(4);
        else if (image.startsWith(kScrydexHost) && image.endsWith(u"/small"))
            image.chop(6);
        else
            continue;
        const SourceCard card{item.value(u"id").toString(), image, normalizeName(item.value(u"name").toString())};
        byNumber.insert(normalizeNumber(item.value(u"number").toString()), card);
        byName[card.name].append(card);
    }

    QList<ImageMatch> matches;
    for (const domain::Card &card : cards) {
        const QString name = normalizeName(card.name);
        const auto number = byNumber.constFind(normalizeNumber(card.localId));
        if (number != byNumber.cend() && number->name == name) {
            matches.append({card.id, number->image, number->id});
            continue;
        }
        // Numeração diferente entre as fontes: só confia no nome se for único
        const QList<SourceCard> sameName = byName.value(name);
        if (!name.isEmpty() && sameName.size() == 1)
            matches.append({card.id, sameName.first().image, sameName.first().id});
    }
    return matches;
}

} // namespace vx::catalog_sources
