#include "catalog_sources/pokemon_tcg_data_client.h"

#include <QTest>

using vx::catalog_sources::PokemonTcgDataClient;

namespace {

vx::domain::Card card(const QString &id, const QString &localId, const QString &name)
{
    vx::domain::Card c;
    c.id = id;
    c.localId = localId;
    c.name = name;
    return c;
}

} // namespace

// Ligação das cartas do catálogo às imagens do pokemontcg.io
class TestPokemonTcgData : public QObject
{
    Q_OBJECT

private slots:
    void setMapping()
    {
        QCOMPARE(PokemonTcgDataClient::sourceSetIdFor(QStringLiteral("sm7.5")), QStringLiteral("sm75"));
        QCOMPARE(PokemonTcgDataClient::sourceSetIdFor(QStringLiteral("swsh12.5gg")), QStringLiteral("swsh12pt5gg"));
        QVERIFY(PokemonTcgDataClient::sourceSetIdFor(QStringLiteral("A1")).isEmpty());
        QVERIFY(PokemonTcgDataClient::mappedSetIds().contains(QStringLiteral("2021swsh")));
    }

    void normalizeNumber()
    {
        QCOMPARE(PokemonTcgDataClient::normalizeNumber(QStringLiteral("SV001")), QStringLiteral("SV1"));
        QCOMPARE(PokemonTcgDataClient::normalizeNumber(QStringLiteral("001")), QStringLiteral("1"));
        QCOMPARE(PokemonTcgDataClient::normalizeNumber(QStringLiteral("tg01")), QStringLiteral("TG1"));
        QCOMPARE(PokemonTcgDataClient::normalizeNumber(QStringLiteral("%3F")), QStringLiteral("?"));
        QCOMPARE(PokemonTcgDataClient::normalizeNumber(QStringLiteral("50a")), QStringLiteral("50A"));
        QCOMPARE(PokemonTcgDataClient::normalizeNumber(QStringLiteral("0")), QStringLiteral("0"));
    }

    void normalizeName()
    {
        QCOMPARE(PokemonTcgDataClient::normalizeName(QStringLiteral("Naganadel GX")),
                 PokemonTcgDataClient::normalizeName(QStringLiteral("Naganadel-GX")));
        QCOMPARE(PokemonTcgDataClient::normalizeName(QStringLiteral("Basic Grass Energy")),
                 PokemonTcgDataClient::normalizeName(QStringLiteral("Grass Energy")));
        QCOMPARE(PokemonTcgDataClient::normalizeName(QStringLiteral("Rocket’s Scizor")),
                 PokemonTcgDataClient::normalizeName(QStringLiteral("Rocket's Scizor")));
        QCOMPARE(PokemonTcgDataClient::normalizeName(QStringLiteral("Flabébé")), QStringLiteral("flabebe"));
    }

    void matchByNumberAndName()
    {
        // Sem string bruta: o moc não entende R"(...)"
        auto item = [](const char *id, const char *number, const char *name, const char *image) {
            return QStringLiteral("{\"id\":\"%1\",\"number\":\"%2\",\"name\":\"%3\",\"images\":{\"small\":\"%4\"}}")
                .arg(QLatin1StringView(id), QLatin1StringView(number), QLatin1StringView(name),
                     QLatin1StringView(image));
        };
        const QStringList items = {
            item("sm75-1", "1", "Charmander", "https://images.pokemontcg.io/sm75/1.png"),
            item("sm75-2", "2", "Charmeleon", "https://images.pokemontcg.io/sm75/2.png"),
            // Coleções novas: imagem no servidor scrydex
            item("me55c-4", "4", "Charizard", "https://images.scrydex.com/pokemon/me55c-4/small"),
            item("x-9", "9", "Pikachu", "https://images.pokemontcg.io/x/9.png"),
            item("x-10", "10", "Pikachu", "https://images.pokemontcg.io/x/10.png"),
            item("x-11", "11", "Sem imagem", "https://outro.site/11.png"),
        };
        const QByteArray json = (u'[' + items.join(u',') + u']').toUtf8();
        const QList<vx::domain::Card> cards = {
            card(QStringLiteral("sm7.5-1"), QStringLiteral("1"), QStringLiteral("Charmander")),
            // Número igual, nome diferente: não confia no número; "Charizard" é único
            card(QStringLiteral("30th-c-002"), QStringLiteral("002"), QStringLiteral("Charizard")),
            // Nome repetido na coleção e número sem par: fica sem imagem
            card(QStringLiteral("svp-190"), QStringLiteral("190"), QStringLiteral("Pikachu")),
            // Imagem fora do pokemontcg.io: ignorada
            card(QStringLiteral("x-11"), QStringLiteral("11"), QStringLiteral("Sem imagem")),
        };
        const auto matches = PokemonTcgDataClient::matchImages(json, cards);
        QCOMPARE(matches.size(), 2);
        QCOMPARE(matches.at(0).cardId, QStringLiteral("sm7.5-1"));
        QCOMPARE(matches.at(0).imageUrl, QStringLiteral("https://images.pokemontcg.io/sm75/1"));
        QCOMPARE(matches.at(0).sourceCardId, QStringLiteral("sm75-1"));
        QCOMPARE(matches.at(1).cardId, QStringLiteral("30th-c-002"));
        QCOMPARE(matches.at(1).imageUrl, QStringLiteral("https://images.scrydex.com/pokemon/me55c-4"));
    }

    void setSymbols()
    {
        auto source = [](const QString &id, const QString &name, const QString &date, const QString &symbol) {
            return QStringLiteral("{\"id\":\"%1\",\"name\":\"%2\",\"releaseDate\":\"%3\",\"images\":{\"symbol\":\"%4\"}}")
                .arg(id, name, date, symbol);
        };
        const QStringList items = {
            source(QStringLiteral("sv8pt5"), QStringLiteral("Prismatic Evolutions"), QStringLiteral("2025/01/17"),
                   QStringLiteral("https://images.pokemontcg.io/sv8pt5/symbol.png")),
            source(QStringLiteral("me6"), QStringLiteral("Delta Reign"), QStringLiteral("2026/11/06"),
                   QStringLiteral("https://images.scrydex.com/pokemon/me6-symbol/symbol")),
            source(QStringLiteral("mcd11"), QStringLiteral("McDonald's Collection 2011"), QStringLiteral("2011/06/17"),
                   QStringLiteral("https://images.pokemontcg.io/mcd11/symbol.png")),
            source(QStringLiteral("me55c"), QStringLiteral("30th Celebration: Classic Collection"),
                   QStringLiteral("2026/09/16"), QStringLiteral("https://images.scrydex.com/pokemon/me55c-symbol/symbol")),
            source(QStringLiteral("x9"), QStringLiteral("Nome Igual"), QStringLiteral("2010/01/01"),
                   QStringLiteral("https://images.pokemontcg.io/x9/symbol.png")),
            source(QStringLiteral("y9"), QStringLiteral("Data Longe"), QStringLiteral("2001/01/01"),
                   QStringLiteral("https://images.pokemontcg.io/y9/symbol.png")),
        };
        const QByteArray json = (u'[' + items.join(u',') + u']').toUtf8();

        auto set = [](const QString &id, const QString &name, const QString &date) {
            vx::domain::CardSet s;
            s.id = id;
            s.name = name;
            s.releaseDate = date;
            return s;
        };
        const QList<vx::domain::CardSet> sets = {
            set(QStringLiteral("sv08.5"), QStringLiteral("Prismatic Evolutions"), QStringLiteral("2025-01-17")), // id
            set(QStringLiteral("me06"), QStringLiteral("Reinado Delta"), QStringLiteral("2026-11-06")),          // id
            set(QStringLiteral("2011bw"), QStringLiteral("McDonald's Collection 2011"), QStringLiteral("2011-06-17")),
            set(QStringLiteral("30th-c"), QStringLiteral("Outro nome"), QString()),                  // mapa fixo
            set(QStringLiteral("x1"), QStringLiteral("Nome Igual"), QStringLiteral("2010-01-01")),  // nome
            set(QStringLiteral("y9"), QStringLiteral("Data Longe"), QStringLiteral("2020-01-01")),  // data não bate
            set(QStringLiteral("A1"), QStringLiteral("Genetic Apex"), QStringLiteral("2024-10-30")), // sem par
        };

        const auto matches = PokemonTcgDataClient::matchSetSymbols(json, sets);
        QCOMPARE(matches.size(), 5);
        QCOMPARE(matches.at(0).setId, QStringLiteral("sv08.5"));
        QCOMPARE(matches.at(0).symbolUrl, QStringLiteral("https://images.pokemontcg.io/sv8pt5/symbol"));
        QCOMPARE(matches.at(0).sourceSetId, QStringLiteral("sv8pt5"));
        // scrydex: a biblioteca baixa em /small
        QCOMPARE(matches.at(1).symbolUrl, QStringLiteral("https://images.scrydex.com/pokemon/me6-symbol"));
        QCOMPARE(matches.at(2).sourceSetId, QStringLiteral("mcd11"));
        QCOMPARE(matches.at(3).sourceSetId, QStringLiteral("me55c"));
        QCOMPARE(matches.at(4).setId, QStringLiteral("x1"));
        QCOMPARE(matches.at(4).sourceSetId, QStringLiteral("x9"));

        QCOMPARE(PokemonTcgDataClient::normalizeSetId(QStringLiteral("sv08.5")), QStringLiteral("sv8pt5"));
        QCOMPARE(PokemonTcgDataClient::normalizeSetId(QStringLiteral("swsh12.5gg")), QStringLiteral("swsh12pt5gg"));
        QCOMPARE(PokemonTcgDataClient::normalizeSetId(QStringLiteral("base1")), QStringLiteral("base1"));
    }

    void invalidJson()
    {
        QVERIFY(PokemonTcgDataClient::matchSetSymbols("{}", {}).isEmpty());
        QVERIFY(PokemonTcgDataClient::matchImages("{}", {card(QStringLiteral("a"), QStringLiteral("1"),
                                                              QStringLiteral("b"))})
                    .isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestPokemonTcgData)
#include "tst_pokemon_tcg_data.moc"
