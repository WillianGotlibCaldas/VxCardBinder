#pragma once

#include "domain/catalog.h"

#include <QByteArray>
#include <QObject>

#include <functional>

class QNetworkAccessManager;

namespace vx::catalog_sources {

// Dados do pokemontcg.io (github.com/PokemonTCG/pokemon-tcg-data), em inglês,
// servidos pelo GitHub em arquivos JSON. Sem chave. Usado só para completar
// imagens de cartas físicas e símbolos de coleções que o TCGdex não tem
// (regra R1: última reserva).
// As imagens ficam em images.pokemontcg.io ou, nas coleções novas, em
// images.scrydex.com (PNG nos dois).
class PokemonTcgDataClient : public QObject
{
    Q_OBJECT

public:
    // Carta do catálogo ligada a uma imagem do pokemontcg.io
    struct ImageMatch
    {
        QString cardId;       // id do catálogo (TCGdex), ex.: "sm7.5-1"
        QString imageUrl;     // URL base: https://images.pokemontcg.io/sm75/1
        QString sourceCardId; // id no pokemontcg.io, ex.: "sm75-1"
    };

    // Coleção do catálogo ligada ao símbolo do pokemontcg.io
    struct SetSymbolMatch
    {
        QString setId;       // id do catálogo (TCGdex), ex.: "sv08.5"
        QString symbolUrl;   // URL base: https://images.pokemontcg.io/sv8pt5/symbol
        QString sourceSetId; // id no pokemontcg.io, ex.: "sv8pt5"
    };

    explicit PokemonTcgDataClient(QNetworkAccessManager *network, QObject *parent = nullptr);

    // Cartas de uma coleção do pokemontcg.io (cards/en/<id>.json)
    void fetchCards(const QString &sourceSetId, std::function<void(QByteArray body, QString error)> callback);
    // Lista de coleções (sets/en.json), com símbolo e logo de cada uma
    void fetchSets(std::function<void(QByteArray body, QString error)> callback);

    // Liga as coleções (id, nome em inglês e data) às do arquivo de coleções:
    // pelo mapa fixo (sourceSetIdFor), pelo id ("sv08.5" -> "sv8pt5") ou pelo
    // nome único. Id e nome só valem se a data de lançamento bater (até 180
    // dias de diferença), quando as duas existem. Públicas para teste.
    static QList<SetSymbolMatch> matchSetSymbols(const QByteArray &setsJson, const QList<domain::CardSet> &sets);
    static QString normalizeSetId(const QString &tcgdexSetId); // "sv08.5" -> "sv8pt5"

    // Coleção do pokemontcg.io equivalente à do TCGdex ("sm7.5" -> "sm75");
    // vazio se não houver.
    static QString sourceSetIdFor(const QString &tcgdexSetId);
    static QStringList mappedSetIds(); // ids do TCGdex com equivalente

    // Liga as cartas (id, localId e nome em inglês) às do arquivo: primeiro
    // pelo número, conferindo o nome; se não bater, pelo nome, quando ele é
    // único na coleção. Públicas para teste.
    static QList<ImageMatch> matchImages(const QByteArray &cardsJson, const QList<domain::Card> &cards);
    static QString normalizeNumber(const QString &number); // "SV001" -> "SV1", "%3F" -> "?"
    static QString normalizeName(const QString &name);     // "Basic Grass Energy" -> "grassenergy"

private:
    QNetworkAccessManager *m_network;
};

} // namespace vx::catalog_sources
