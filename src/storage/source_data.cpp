#include "storage/source_data.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

namespace vx::storage {

namespace {

// Carta da Scryfall (Magic): texto, tipo, custo, cores, legalidade,
// acabamentos e identificação. Ficam de fora URLs, imagens, preços, ids de
// outros serviços e marcações de impressão (moldura, promo etc.).
const QStringList kScryfallCardKeys = {
    QStringLiteral("id"),           QStringLiteral("oracle_id"),       QStringLiteral("lang"),
    QStringLiteral("name"),         QStringLiteral("printed_name"),    QStringLiteral("layout"),
    QStringLiteral("mana_cost"),    QStringLiteral("cmc"),             QStringLiteral("type_line"),
    QStringLiteral("printed_type_line"), QStringLiteral("oracle_text"), QStringLiteral("printed_text"),
    QStringLiteral("colors"),       QStringLiteral("color_identity"),  QStringLiteral("produced_mana"),
    QStringLiteral("keywords"),     QStringLiteral("legalities"),      QStringLiteral("finishes"),
    QStringLiteral("power"),        QStringLiteral("toughness"),       QStringLiteral("loyalty"),
    QStringLiteral("defense"),      QStringLiteral("rarity"),          QStringLiteral("artist"),
    QStringLiteral("collector_number"), QStringLiteral("set"),         QStringLiteral("set_name"),
    QStringLiteral("released_at"),  QStringLiteral("card_faces"),
};

// Face de carta de duas faces (Scryfall)
const QStringList kScryfallFaceKeys = {
    QStringLiteral("name"),        QStringLiteral("printed_name"), QStringLiteral("mana_cost"),
    QStringLiteral("type_line"),   QStringLiteral("printed_type_line"), QStringLiteral("oracle_text"),
    QStringLiteral("printed_text"), QStringLiteral("colors"),     QStringLiteral("power"),
    QStringLiteral("toughness"),   QStringLiteral("loyalty"),      QStringLiteral("defense"),
};

// Coleção da Scryfall
const QStringList kScryfallSetKeys = {
    QStringLiteral("id"),          QStringLiteral("code"),         QStringLiteral("name"),
    QStringLiteral("set_type"),    QStringLiteral("released_at"),  QStringLiteral("block"),
    QStringLiteral("block_code"),  QStringLiteral("parent_set_code"), QStringLiteral("card_count"),
    QStringLiteral("printed_size"), QStringLiteral("digital"),    QStringLiteral("icon_svg_uri"),
};

QJsonObject keepOnly(const QJsonObject &object, const QStringList &keys)
{
    QJsonObject kept;
    for (const QString &key : keys) {
        const auto it = object.constFind(key);
        if (it != object.constEnd())
            kept.insert(key, *it);
    }
    return kept;
}

// URL de API ou página (Scryfall "*_uri", "*_uris"): o programa monta as
// próprias URLs
bool isUriKey(const QString &key)
{
    return key.endsWith(QLatin1String("_uri")) || key.endsWith(QLatin1String("_uris"));
}

QJsonObject slimScryfallCard(const QJsonObject &card)
{
    QJsonObject kept = keepOnly(card, kScryfallCardKeys);
    if (kept.contains(QLatin1String("card_faces"))) {
        QJsonArray faces;
        for (const QJsonValue &face : kept.value(QLatin1String("card_faces")).toArray())
            faces.append(keepOnly(face.toObject(), kScryfallFaceKeys));
        kept.insert(QStringLiteral("card_faces"), faces);
    }
    return kept;
}

// Demais fontes (TCGdex, pokemon-tcg-data, base do Pocket, MTGJSON): o JSON
// já é pequeno. Saem URLs e os preços, menos os do TCGplayer (deles saem os
// acabamentos das cartas com variantes geradas, ver variantsFromJson).
QJsonObject slimGeneric(const QJsonObject &object)
{
    QJsonObject kept;
    for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
        if (isUriKey(it.key()))
            continue;
        if (it.key() == u"pricing" && it->isObject()) {
            const QJsonValue tcgplayer = it->toObject().value(QLatin1String("tcgplayer"));
            if (!tcgplayer.isUndefined())
                kept.insert(it.key(), QJsonObject{{QStringLiteral("tcgplayer"), tcgplayer}});
            continue;
        }
        kept.insert(it.key(), *it);
    }
    return kept;
}

} // namespace

QByteArray slimSourceJson(const QByteArray &json)
{
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(json, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return json;

    const QJsonObject object = document.object();
    const QString kind = object.value(QLatin1String("object")).toString();
    QJsonObject slim;
    if (kind == u"card")
        slim = slimScryfallCard(object);
    else if (kind == u"set")
        slim = keepOnly(object, kScryfallSetKeys);
    else
        slim = slimGeneric(object);
    return QJsonDocument(slim).toJson(QJsonDocument::Compact);
}

QByteArray packSourceJson(const QString &json)
{
    if (json.isEmpty())
        return {};
    return qCompress(slimSourceJson(json.toUtf8()), 9);
}

QString unpackSourceJson(const QVariant &stored)
{
    if (stored.isNull())
        return {};
    const QByteArray bytes = stored.toByteArray();
    if (bytes.isEmpty())
        return {};
    // Texto JSON sem compressão (objeto ou lista)
    if (bytes.front() == '{' || bytes.front() == '[')
        return QString::fromUtf8(bytes);
    return QString::fromUtf8(qUncompress(bytes));
}

} // namespace vx::storage
