#include "catalog_sources/pocket_database_client.h"

#include <QTest>

using vx::catalog_sources::PocketDatabaseClient;

// JSON sintético no formato da pokemon-tcg-pocket-database v2
class TestPocketDatabaseParser : public QObject
{
    Q_OBJECT

private slots:
    void sets()
    {
        const QByteArray json =
            "{\"A\":[{\"code\":\"A1\",\"releaseDate\":\"2024-10-30\",\"count\":286,"
            "         \"name\":{\"en\":\"Genetic Apex\",\"pt\":\"Dominação Genética\"}},"
            "        {\"code\":\"PROMO-A\",\"count\":100,\"name\":{\"en\":\"Promo-A\"}}],"
            " \"B\":[{\"code\":\"B1\",\"count\":10,\"name\":{\"pt\":\"Mega Ascensão\"}}]}";
        QString error;
        const auto sets = PocketDatabaseClient::parseSets(json, QStringLiteral("pt-pocketdb"),
                                                          QStringLiteral("pt"), &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(sets.size(), 3);
        QCOMPARE(sets.at(0).id, QStringLiteral("A1"));
        QCOMPARE(sets.at(0).name, QStringLiteral("Dominação Genética"));
        QCOMPARE(sets.at(0).language, QStringLiteral("pt-pocketdb"));
        QCOMPARE(sets.at(0).serieId, QStringLiteral("tcgp"));
        QCOMPARE(sets.at(0).totalCount, 286);
        // Sem nome em português: usa o inglês; id de promoção no formato do TCGdex
        QCOMPARE(sets.at(1).id, QStringLiteral("P-A"));
        QCOMPARE(sets.at(1).name, QStringLiteral("Promo-A"));
        QCOMPARE(sets.at(2).position, 2);
    }

    void cards()
    {
        const QByteArray json =
            "[{\"set\":\"A1\",\"number\":1,\"rarity\":\"C\",\"name\":\"Bulbasaur\"},"
            " {\"set\":\"A1\",\"number\":284,\"rarity\":\"UR\",\"name\":\"Mewtwo ex\"},"
            " {\"set\":\"PROMO-A\",\"number\":1,\"rarity\":\"C\",\"name\":\"Poção\"},"
            " {\"set\":\"A1\",\"number\":0,\"name\":\"inválida\"}]";
        QString error;
        const auto cards = PocketDatabaseClient::parseCards(json, QStringLiteral("pt-pocketdb"), &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(cards.size(), 3);
        QCOMPARE(cards.at(0).id, QStringLiteral("A1-001"));
        QCOMPARE(cards.at(0).localId, QStringLiteral("001"));
        QCOMPARE(cards.at(0).rarity, QStringLiteral("One Diamond"));
        QVERIFY(cards.at(0).detailsLoaded);
        // Imagem do pacote da versão: código e número como no pacote
        QCOMPARE(cards.at(0).imageUrl, QStringLiteral("vxpack://pocketdb/en/tcgp/A1/1"));
        QCOMPARE(cards.at(2).imageUrl, QStringLiteral("vxpack://pocketdb/en/tcgp/PROMO-A/1"));
        QCOMPARE(cards.at(1).id, QStringLiteral("A1-284"));
        QCOMPARE(cards.at(1).rarity, QStringLiteral("Crown"));
        QCOMPARE(cards.at(1).position, 1);
        QCOMPARE(cards.at(2).id, QStringLiteral("P-A-001"));
        QCOMPARE(cards.at(2).name, QStringLiteral("Poção"));
        QCOMPARE(cards.at(2).position, 0);
    }

    void unknownRarityKeepsCode()
    {
        QCOMPARE(PocketDatabaseClient::rarityName(QStringLiteral("XYZ")), QStringLiteral("XYZ"));
        QCOMPARE(PocketDatabaseClient::rarityName(QStringLiteral("SSR")), QStringLiteral("Two Shiny"));
    }

    void officialCountFromRarities()
    {
        // Número impresso ("001/226"): maior número entre as cartas de losango;
        // as secretas (estrela, coroa, brilhante) vêm depois dele
        auto card = [](const QString &setId, int number, const QString &rarity) {
            vx::domain::Card c;
            c.setId = setId;
            c.localId = QString::number(number).rightJustified(3, u'0');
            c.rarity = rarity;
            return c;
        };
        QList<vx::domain::CardSet> sets(4);
        sets[0].id = QStringLiteral("A1");
        sets[1].id = QStringLiteral("P-A");
        sets[2].id = QStringLiteral("SP1");
        sets[3].id = QStringLiteral("B1");
        sets[3].officialCount = 99; // valor antigo é recalculado
        const QList<vx::domain::Card> cards = {
            card(QStringLiteral("A1"), 1, QStringLiteral("One Diamond")),
            card(QStringLiteral("A1"), 226, QStringLiteral("Two Diamond")),
            card(QStringLiteral("A1"), 227, QStringLiteral("One Star")),
            card(QStringLiteral("A1"), 286, QStringLiteral("Crown")),
            card(QStringLiteral("P-A"), 5, QStringLiteral("One Diamond")), // promo: sem total
            card(QStringLiteral("SP1"), 1, QStringLiteral("One Star")),     // sem losango: sem total
            card(QStringLiteral("B1"), 226, QStringLiteral("Four Diamond")),
            card(QStringLiteral("B1"), 300, QStringLiteral("One Shiny")),
        };

        PocketDatabaseClient::applyOfficialCounts(sets, cards);
        QCOMPARE(sets.at(0).officialCount, 226);
        QCOMPARE(sets.at(1).officialCount, 0);
        QCOMPARE(sets.at(2).officialCount, 0);
        QCOMPARE(sets.at(3).officialCount, 226);
    }

    void invalidJson()
    {
        QString error;
        QVERIFY(PocketDatabaseClient::parseCards("{}", QStringLiteral("x"), &error).isEmpty());
        QVERIFY(!error.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestPocketDatabaseParser)
#include "tst_pocket_database_parser.moc"
