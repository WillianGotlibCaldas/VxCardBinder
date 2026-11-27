#pragma once

#include <QList>
#include <QString>

namespace vx::domain {

// Coleção/expansão de um jogo (ex.: "Dominação Genética").
struct CardSet
{
    QString language; // código do idioma na fonte (ex.: "pt", "pt-br")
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
};

// Carta de catálogo (não é um exemplar do usuário).
struct Card
{
    QString language; // código do idioma na fonte (ex.: "pt", "pt-br")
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

} // namespace vx::domain
