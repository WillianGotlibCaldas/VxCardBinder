#pragma once

#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QString>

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
};

// Chave única de coleção ou carta entre idiomas: "pt/sv01", "pt/sv01-001"
inline QString catalogKey(const QString &language, const QString &id)
{
    return language + u'/' + id;
}

// Bits de CardVariant a partir do JSON da carta (com a chave "variants") ou
// do próprio objeto "variants". kVariantsUnknown se o JSON não disser.
inline int variantsFromJson(const QByteArray &json)
{
    const QJsonObject root = QJsonDocument::fromJson(json).object();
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

// Acabamentos a exibir, na ordem B, F, RF. Sem informação (ou nenhum dos três
// marcado), uma única entrada VariantUnknown: a carta aparece uma vez, sem TAG.
inline QList<CardVariant> variantList(int bits)
{
    QList<CardVariant> list;
    if (bits > 0) {
        for (CardVariant variant : {VariantNormal, VariantHolo, VariantReverse}) {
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
    case VariantUnknown:
        break;
    }
    return {};
}

} // namespace vx::domain
