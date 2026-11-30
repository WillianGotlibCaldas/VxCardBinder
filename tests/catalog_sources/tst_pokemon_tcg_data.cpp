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

    void invalidJson()
    {
        QVERIFY(PokemonTcgDataClient::matchImages("{}", {card(QStringLiteral("a"), QStringLiteral("1"),
                                                              QStringLiteral("b"))})
                    .isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestPokemonTcgData)
#include "tst_pokemon_tcg_data.moc"
