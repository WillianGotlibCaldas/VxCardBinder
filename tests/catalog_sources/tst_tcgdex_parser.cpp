#include "catalog_sources/tcgdex_client.h"

#include <QTest>

using vx::catalog_sources::TcgdexClient;

// JSON sintético no formato da API TCGdex v2
class TestTcgdexParser : public QObject
{
    Q_OBJECT

private slots:
    void setList()
    {
        const QByteArray json =
            "[{\"id\":\"X1\",\"name\":\"Coleção Um\",\"cardCount\":{\"total\":10,\"official\":8}},"
            " {\"id\":\"X2\",\"name\":\"Coleção Dois\",\"cardCount\":{\"total\":5,\"official\":0}}]";
        QString error;
        const auto sets = TcgdexClient::parseSetList(json, QStringLiteral("pt"), &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(sets.size(), 2);
        QCOMPARE(sets.at(0).id, QStringLiteral("X1"));
        QCOMPARE(sets.at(0).language, QStringLiteral("pt"));
        QCOMPARE(sets.at(0).officialCount, 8);
        QCOMPARE(sets.at(1).position, 1);
    }

    void setDetail()
    {
        const QByteArray json =
            "{\"id\":\"X1\",\"name\":\"Coleção Um\",\"releaseDate\":\"2024-10-30\","
            " \"serie\":{\"id\":\"s1\",\"name\":\"Série\"},"
            " \"cardCount\":{\"total\":2,\"official\":2},"
            " \"cards\":["
            "   {\"id\":\"X1-001\",\"localId\":\"001\",\"name\":\"Carta A\",\"image\":\"https://example.test/X1/001\"},"
            "   {\"id\":\"X1-002\",\"localId\":\"002\",\"name\":\"Carta B\"}"
            " ]}";
        vx::domain::CardSet set;
        QList<vx::domain::Card> cards;
        QString error;
        QVERIFY(TcgdexClient::parseSet(json, QStringLiteral("pt"), &set, &cards, &error));
        QCOMPARE(set.serieName, QStringLiteral("Série"));
        QCOMPARE(set.releaseDate, QStringLiteral("2024-10-30"));
        QCOMPARE(cards.size(), 2);
        QCOMPARE(cards.at(0).setId, QStringLiteral("X1"));
        QCOMPARE(cards.at(0).language, QStringLiteral("pt"));
        QCOMPARE(cards.at(1).position, 1);
        QVERIFY(cards.at(1).imageUrl.isEmpty());

        // Regra R2: JSON original guardado; a lista de cartas fica em cada carta
        QCOMPARE(set.detailLevel, static_cast<int>(vx::domain::DetailFull));
        QVERIFY(set.sourceJson.contains(QStringLiteral("\"releaseDate\":\"2024-10-30\"")));
        QVERIFY(!set.sourceJson.contains(QStringLiteral("\"cards\"")));
        QCOMPARE(cards.at(0).detailLevel, static_cast<int>(vx::domain::DetailInSet));
        QVERIFY(cards.at(0).sourceJson.contains(QStringLiteral("\"localId\":\"001\"")));
    }

    void cardDetail()
    {
        const QByteArray json =
            "{\"id\":\"X1-001\",\"localId\":\"001\",\"name\":\"Carta A\","
            " \"rarity\":\"Comum\",\"category\":\"Pokemon\",\"illustrator\":\"Fulano\","
            " \"set\":{\"id\":\"X1\",\"name\":\"Coleção Um\"}}";
        vx::domain::Card card;
        QString error;
        QVERIFY(TcgdexClient::parseCard(json, QStringLiteral("pt"), &card, &error));
        QCOMPARE(card.rarity, QStringLiteral("Comum"));
        QCOMPARE(card.setId, QStringLiteral("X1"));
        QVERIFY(card.detailsLoaded);
        QCOMPARE(card.detailLevel, static_cast<int>(vx::domain::DetailFull));
        QVERIFY(card.sourceJson.contains(QStringLiteral("\"illustrator\":\"Fulano\"")));
    }

    void rarityList()
    {
        QString error;
        const QStringList values =
            TcgdexClient::parseStringList("[\"Comum\",\"Rara Holo\",\"\"]", &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(values, (QStringList{QStringLiteral("Comum"), QStringLiteral("Rara Holo")}));
    }

    void cardIds()
    {
        QString error;
        const QStringList ids = TcgdexClient::parseCardIds(
            "[{\"id\":\"bw1-1\",\"localId\":\"1\"},{\"localId\":\"2\"},{\"id\":\"sv01-001\"}]", &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(ids, (QStringList{QStringLiteral("bw1-1"), QStringLiteral("sv01-001")}));
    }

    void invalidJson()
    {
        vx::domain::Card card;
        QString error;
        QVERIFY(!TcgdexClient::parseCard("{nope", QStringLiteral("pt"), &card, &error));
        QVERIFY(!error.isEmpty());

        error.clear();
        QVERIFY(TcgdexClient::parseCardIds("{\"id\":\"x\"}", &error).isEmpty());
        QVERIFY(!error.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestTcgdexParser)
#include "tst_tcgdex_parser.moc"
