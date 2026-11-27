#include "storage/catalog_repository.h"
#include "storage/database.h"

#include <QTest>

using namespace vx;

class TestCatalogRepository : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        QString error;
        QVERIFY2(m_db.open(QStringLiteral(":memory:"), &error), qPrintable(error));
    }

    void cleanup() { m_db.close(); }

    void migrationSetsLatestVersion()
    {
        QCOMPARE(m_db.schemaVersion(), storage::Database::latestSchemaVersion());
    }

    void upsertAndLoadCatalog()
    {
        storage::CatalogRepository repo(m_db.connection());

        domain::CardSet set;
        set.id = QStringLiteral("X1");
        set.name = QStringLiteral("Coleção Teste");
        set.officialCount = 2;
        set.totalCount = 3;
        QVERIFY2(repo.upsertSets({set}), qPrintable(repo.lastError()));

        QList<domain::Card> cards;
        for (int i = 0; i < 3; ++i) {
            domain::Card card;
            card.id = QStringLiteral("X1-00%1").arg(i + 1);
            card.setId = set.id;
            card.localId = QStringLiteral("00%1").arg(i + 1);
            card.name = QStringLiteral("Carta %1").arg(i + 1);
            card.position = i;
            cards << card;
        }
        QVERIFY2(repo.upsertCardStubs(cards), qPrintable(repo.lastError()));

        const QList<domain::CatalogEntry> entries = repo.loadCatalog();
        QCOMPARE(entries.size(), 3);
        QCOMPARE(entries.first().setName, set.name);
        QCOMPARE(entries.first().setOfficialCount, 2);
        QCOMPARE(repo.cardIdsMissingDetails().size(), 3);
    }

    void stubUpsertKeepsDetails()
    {
        storage::CatalogRepository repo(m_db.connection());

        domain::CardSet set;
        set.id = QStringLiteral("X1");
        set.name = QStringLiteral("Coleção Teste");
        QVERIFY(repo.upsertSets({set}));

        domain::Card card;
        card.id = QStringLiteral("X1-001");
        card.setId = set.id;
        card.localId = QStringLiteral("001");
        card.name = QStringLiteral("Carta");
        QVERIFY(repo.upsertCardStubs({card}));

        domain::Card detail = card;
        detail.rarity = QStringLiteral("Rara");
        QVERIFY(repo.updateCardDetails({detail}));

        // Nova sincronização da coleção não pode apagar a raridade
        card.name = QStringLiteral("Carta renomeada");
        QVERIFY(repo.upsertCardStubs({card}));

        const QList<domain::CatalogEntry> entries = repo.loadCatalog();
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries.first().card.name, QStringLiteral("Carta renomeada"));
        QCOMPARE(entries.first().card.rarity, QStringLiteral("Rara"));
        QVERIFY(entries.first().card.detailsLoaded);
        QVERIFY(repo.cardIdsMissingDetails().isEmpty());
    }

private:
    storage::Database m_db{QStringLiteral("tst_catalog")};
};

QTEST_GUILESS_MAIN(TestCatalogRepository)
#include "tst_catalog_repository.moc"
