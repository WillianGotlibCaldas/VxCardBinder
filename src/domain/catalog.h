#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace vx::domain {

// Quanto do dado da fonte está salvo (regra R2). Um nível menor nunca
// substitui um maior.
enum DetailLevel : int {
    DetailNone = 0,
    DetailListItem = 1, // item de uma lista (ex.: /sets)
    DetailInSet = 2,    // item dentro da coleção (ex.: cartas em /sets/{id})
    DetailFull = 3,     // detalhe completo (ex.: /cards/{id})
};

// Acabamentos em que uma carta foi impressa (bits; "variants" do TCGdex).
enum CardVariant : int {
    VariantUnknown = 0, // ainda sem o detalhe que diz quais existem
    VariantNormal = 1,  // básica         -> TAG "B"
    VariantHolo = 2,    // foil (holo)    -> TAG "F"
    VariantReverse = 4, // reverse foil   -> TAG "RF"
    VariantEtched = 8,  // foil gravado (Magic, "etched") -> TAG "E"
};

// Valor de Card::variants quando ainda não se sabe os acabamentos.
constexpr int kVariantsUnknown = -1;

// Coleção/expansão de um jogo (ex.: "Dominação Genética").
struct CardSet
{
    QString language; // código da fonte/idioma (ex.: "pt", "pt-br", "pt-pocketdb")
    QString id;
    QString name;
    QString serieId;
    QString serieName;
    QString releaseDate; // ISO 8601 (aaaa-mm-dd), pode ficar vazio
    QString logoUrl;
    QString symbolUrl;
    int totalCount = 0;    // total de cartas, incluindo secretas
    int officialCount = 0; // número impresso na carta ("001/226")
    int position = 0;      // ordem de exibição
    QString sourceJson;    // JSON original da fonte (regra R2)
    int detailLevel = DetailNone;
};

// Carta de catálogo (não é um exemplar do usuário).
struct Card
{
    QString language; // código da fonte/idioma (ex.: "pt", "pt-br", "pt-pocketdb")
    QString id;       // id da fonte, igual em todos os idiomas (ex.: "A1-001")
    QString setId;
    QString localId; // numeração dentro da coleção (ex.: "001")
    QString name;
    QString imageUrl; // URL base, sem qualidade/extensão
    QString rarity;
    QString category;
    QString illustrator;
    int position = 0;
    bool detailsLoaded = false; // raridade já consultada na fonte
    QString sourceJson;         // JSON original da fonte (regra R2)
    int detailLevel = DetailNone;
    int variants = kVariantsUnknown; // bits de CardVariant
};

// Carta pronta para exibir, com os dados da coleção que a tela precisa.
struct CatalogEntry
{
    Card card;
    QString setName;
    int setOfficialCount = 0;
    // Nomes da carta nos outros idiomas (ex.: o inglês de uma carta exibida
    // em português), para a busca por nome
    QStringList otherNames;
};

// Texto para comparar na busca: minúsculas e sem acentos ("Poção" -> "pocao")
inline QString searchKey(const QString &text)
{
    const QString decomposed = text.normalized(QString::NormalizationForm_D);
    QString key;
    key.reserve(decomposed.size());
    for (const QChar c : decomposed) {
        if (c.category() != QChar::Mark_NonSpacing)
            key.append(c.toLower());
    }
    return key;
}

// Chave única de coleção ou carta entre idiomas: "pt/sv01", "pt/sv01-001"
inline QString catalogKey(const QString &language, const QString &id)
{
    return language + u'/' + id;
}

// Chave de uma carta da coleção do usuário: id (igual em todos os idiomas)
// + acabamento (CardVariant; 0 enquanto as variantes são desconhecidas).
inline QString ownedKey(const QString &cardId, int variant)
{
    return cardId + u'#' + QString::number(variant);
}

// Quantidade que o usuário tem, por ownedKey. Só entram quantidades > 0.
using OwnedQuantities = QHash<QString, int>;

// TCGdex marca com variantId "generated" as variantes que ainda não foram
// conferidas (coleção recém-lançada): vêm todas como "só básica".
inline bool variantsAreGenerated(const QJsonObject &card)
{
    const QJsonArray detailed = card.value(QLatin1String("variants_detailed")).toArray();
    if (detailed.isEmpty())
        return false;
    for (const QJsonValue &variant : detailed) {
        if (variant.toObject().value(QLatin1String("variantId")).toString() != QLatin1String("generated"))
            return false;
    }
    return true;
}

// Acabamentos com preço no TCGplayer: normal -> B, holofoil -> F,
// reverse-holofoil -> RF. kVariantsUnknown se não houver nenhum.
inline int variantsFromTcgplayerPricing(const QJsonObject &card)
{
    const QJsonObject tcgplayer = card.value(QLatin1String("pricing")).toObject()
                                      .value(QLatin1String("tcgplayer")).toObject();
    int bits = 0;
    if (tcgplayer.value(QLatin1String("normal")).isObject())
        bits |= VariantNormal;
    if (tcgplayer.value(QLatin1String("holofoil")).isObject())
        bits |= VariantHolo;
    if (tcgplayer.value(QLatin1String("reverse-holofoil")).isObject())
        bits |= VariantReverse;
    return bits == 0 ? kVariantsUnknown : bits;
}

// Bits de CardVariant a partir do JSON da carta (com a chave "variants") ou
// do próprio objeto "variants". kVariantsUnknown se o JSON não disser.
// Variantes geradas automaticamente pelo TCGdex dão lugar aos acabamentos
// com preço no TCGplayer, quando houver.
inline int variantsFromJson(const QByteArray &json)
{
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    // Scryfall (Magic): "finishes": ["nonfoil", "foil", "etched"]
    if (root.value(QLatin1String("finishes")).isArray()) {
        int bits = 0;
        for (const QJsonValue &finish : root.value(QLatin1String("finishes")).toArray()) {
            const QString name = finish.toString();
            if (name == QLatin1String("nonfoil"))
                bits |= VariantNormal;
            else if (name == QLatin1String("foil"))
                bits |= VariantHolo;
            else if (name == QLatin1String("etched"))
                bits |= VariantEtched;
        }
        return bits == 0 ? kVariantsUnknown : bits;
    }
    if (variantsAreGenerated(root)) {
        const int fromPricing = variantsFromTcgplayerPricing(root);
        if (fromPricing != kVariantsUnknown)
            return fromPricing;
    }
    const QJsonObject variants = root.value(QLatin1String("variants")).isObject()
                                     ? root.value(QLatin1String("variants")).toObject()
                                     : root;
    if (!variants.contains(QLatin1String("normal")) && !variants.contains(QLatin1String("holo"))
        && !variants.contains(QLatin1String("reverse")))
        return kVariantsUnknown;

    int bits = 0;
    if (variants.value(QLatin1String("normal")).toBool())
        bits |= VariantNormal;
    if (variants.value(QLatin1String("holo")).toBool())
        bits |= VariantHolo;
    if (variants.value(QLatin1String("reverse")).toBool())
        bits |= VariantReverse;
    return bits;
}

// Acabamentos a exibir, na ordem B, F, RF, E. Sem informação (ou nenhum
// marcado), uma única entrada VariantUnknown: a carta aparece uma vez, sem TAG.
inline QList<CardVariant> variantList(int bits)
{
    QList<CardVariant> list;
    if (bits > 0) {
        for (CardVariant variant : {VariantNormal, VariantHolo, VariantReverse, VariantEtched}) {
            if (bits & variant)
                list << variant;
        }
    }
    if (list.isEmpty())
        list << VariantUnknown;
    return list;
}

// TAG mostrada no topo da carta.
inline QString variantTag(CardVariant variant)
{
    switch (variant) {
    case VariantNormal:
        return QStringLiteral("B");
    case VariantHolo:
        return QStringLiteral("F");
    case VariantReverse:
        return QStringLiteral("RF");
    case VariantEtched:
        return QStringLiteral("E");
    case VariantUnknown:
        break;
    }
    return {};
}

} // namespace vx::domain
