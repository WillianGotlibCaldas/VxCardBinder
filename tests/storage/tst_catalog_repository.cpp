#include "storage/catalog_repository.h"
#include "storage/database.h"

#include <QFile>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>

using namespace vx;

namespace {

domain::CardSet makeSet(const QString &language, const QString &id, int total)
{
    domain::CardSet set;
    set.language = language;
    set.id = id;
    set.name = QStringLiteral("Coleção %1").arg(id);
    set.totalCount = total;
    set.officialCount = total;
    return set;
}

QList<domain::Card> makeCards(const domain::CardSet &set, int count)
{
    QList<domain::Card> cards;
    for (int i = 0; i < count; ++i) {
        domain::Card card;
        card.language = set.language;
        card.id = QStringLiteral("%1-00%2").arg(set.id).arg(i + 1);
        card.setId = set.id;
        card.localId = QStringLiteral("00%1").arg(i + 1);
        card.name = QStringLiteral("Carta %1").arg(i + 1);
        card.position = i;
        cards << card;
    }
    return cards;
}

} // namespace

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

    void setsNeedingCardSyncUntilSaved()
    {
        storage::CatalogRepository repo(m_db.connection());
        const domain::CardSet set = makeSet(QStringLiteral("pt"), QStringLiteral("X1"), 3);
        QVERIFY2(repo.upsertSets({set}), qPrintable(repo.lastError()));
        QCOMPARE(repo.setsNeedingCardSync(QStringLiteral("pt")), QStringList{QStringLiteral("X1")});

        QVERIFY2(repo.saveSetCards(set, makeCards(set, 3)), qPrintable(repo.lastError()));
        QVERIFY(repo.setsNeedingCardSync(QStringLiteral("pt")).isEmpty());

        // Total mudou na fonte: precisa sincronizar de novo
        QVERIFY(repo.upsertSets({makeSet(QStringLiteral("pt"), QStringLiteral("X1"), 4)}));
        QCOMPARE(repo.setsNeedingCardSync(QStringLiteral("pt")).size(), 1);
    }

    void sameIdInTwoLanguages()
    {
        storage::CatalogRepository repo(m_db.connection());
        repo.setLanguagePriority({QStringLiteral("pt"), QStringLiteral("en")});
        const domain::CardSet pt = makeSet(QStringLiteral("pt"), QStringLiteral("X1"), 2);
        const domain::CardSet en = makeSet(QStringLiteral("en"), QStringLiteral("X1"), 2);
        QVERIFY(repo.upsertSets({pt, en}));
        QVERIFY(repo.saveSetCards(pt, makeCards(pt, 2)));
        QVERIFY(repo.saveSetCards(en, makeCards(en, 2)));

        // Regra R1: uma carta por id, na versão de maior prioridade
        const QList<domain::CatalogEntry> entries = repo.loadCatalog();
        QCOMPARE(entries.size(), 2);
        QCOMPARE(entries.at(0).card.language, QStringLiteral("pt"));
        QCOMPARE(entries.at(1).card.language, QStringLiteral("pt"));
        QCOMPARE(repo.countCardsMissingRarity(QStringLiteral("pt")), 2);
    }

    void fallbackFillsMissingCardsAndImages()
    {
        storage::CatalogRepository repo(m_db.connection());
        repo.setLanguagePriority({QStringLiteral("pt"), QStringLiteral("en")});

        // Coleção X1: pt tem 1 carta sem imagem; en tem 3 cartas com imagem
        domain::CardSet pt = makeSet(QStringLiteral("pt"), QStringLiteral("X1"), 3);
        pt.name = QStringLiteral("Nome em português");
        domain::CardSet en = makeSet(QStringLiteral("en"), QStringLiteral("X1"), 3);
        en.name = QStringLiteral("English name");
        // Coleção X2: só existe a lista em pt, sem cartas; cartas só em en
        domain::CardSet ptEmpty = makeSet(QStringLiteral("pt"), QStringLiteral("X2"), 1);
        ptEmpty.name = QStringLiteral("Só nome em português");
        const domain::CardSet enOnly = makeSet(QStringLiteral("en"), QStringLiteral("X2"), 1);
        QVERIFY(repo.upsertSets({pt, en, ptEmpty, enOnly}));

        QList<domain::Card> ptCards = makeCards(pt, 1);
        QList<domain::Card> enCards = makeCards(en, 3);
        for (domain::Card &card : enCards)
            card.imageUrl = QStringLiteral("https://example.test/en/") + card.id;
        QVERIFY(repo.saveSetCards(pt, ptCards));
        QVERIFY(repo.saveSetCards(en, enCards));
        QVERIFY(repo.saveSetCards(ptEmpty, {}));
        QVERIFY(repo.saveSetCards(enOnly, makeCards(enOnly, 1)));

        const QList<domain::CatalogEntry> entries = repo.loadCatalog();
        QCOMPARE(entries.size(), 4);

        // X1-001 em português, com imagem emprestada do inglês
        QCOMPARE(entries.at(0).card.id, QStringLiteral("X1-001"));
        QCOMPARE(entries.at(0).card.language, QStringLiteral("pt"));
        QCOMPARE(entries.at(0).card.imageUrl, QStringLiteral("https://example.test/en/X1-001"));
        QCOMPARE(entries.at(0).setName, QStringLiteral("Nome em português"));
        // X1-002 e X1-003 só existem em inglês; nome da coleção segue em português
        QCOMPARE(entries.at(1).card.language, QStringLiteral("en"));
        QCOMPARE(entries.at(1).setName, QStringLiteral("Nome em português"));
        // X2 inteira vem do inglês, com o nome da coleção em português
        QCOMPARE(entries.at(3).card.setId, QStringLiteral("X2"));
        QCOMPARE(entries.at(3).card.language, QStringLiteral("en"));
        QCOMPARE(entries.at(3).setName, QStringLiteral("Só nome em português"));

        const QList<domain::CardSet> sets = repo.loadDisplaySets();
        QCOMPARE(sets.size(), 2);
        QCOMPARE(sets.at(0).name, QStringLiteral("Nome em português"));
        QCOMPARE(sets.at(0).language, QStringLiteral("pt"));
    }

    void languageOutsidePriorityIsHidden()
    {
        storage::CatalogRepository repo(m_db.connection());
        repo.setLanguagePriority({QStringLiteral("pt")});
        const domain::CardSet en = makeSet(QStringLiteral("en"), QStringLiteral("X1"), 1);
        QVERIFY(repo.upsertSets({en}));
        QVERIFY(repo.saveSetCards(en, makeCards(en, 1)));
        QVERIFY(repo.loadCatalog().isEmpty());
        QVERIFY(repo.loadDisplaySets().isEmpty());
    }

    void rarityUpdatesSurviveResync()
    {
        storage::CatalogRepository repo(m_db.connection());
        repo.setLanguagePriority({QStringLiteral("pt")});
        const domain::CardSet set = makeSet(QStringLiteral("pt"), QStringLiteral("X1"), 2);
        QVERIFY(repo.upsertSets({set}));
        QVERIFY(repo.saveSetCards(set, makeCards(set, 2)));

        QVERIFY(repo.updateRarity(QStringLiteral("pt"), QStringLiteral("Comum"), {QStringLiteral("X1-001")}));
        QCOMPARE(repo.countCardsMissingRarity(QStringLiteral("pt")), 1);
        QVERIFY(repo.markRaritiesChecked(QStringLiteral("pt")));
        QCOMPARE(repo.countCardsMissingRarity(QStringLiteral("pt")), 0);

        // Nova sincronização da coleção não pode apagar a raridade
        QVERIFY(repo.saveSetCards(set, makeCards(set, 2)));
        const QList<domain::CatalogEntry> entries = repo.loadCatalog();
        QCOMPARE(entries.size(), 2);
        QCOMPARE(entries.at(0).card.rarity, QStringLiteral("Comum"));
        QVERIFY(entries.at(0).card.detailsLoaded);
        QVERIFY(entries.at(1).card.rarity.isEmpty());
        QVERIFY(entries.at(1).card.detailsLoaded);
    }

    void migratesVersionOneData()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("v1.db"));

        // Monta um banco na versão 1 com uma carta, como o app antigo gravava
        {
            QSqlDatabase raw = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("tst_v1"));
            raw.setDatabaseName(path);
            QVERIFY(raw.open());
            QFile script(QStringLiteral(":/vx/storage/migrations/001_inicial.sql"));
            QVERIFY(script.open(QIODevice::ReadOnly));
            QSqlQuery query(raw);
            for (QString statement : QString::fromUtf8(script.readAll()).split(u';')) {
                QStringList lines;
                for (const QString &line : statement.split(u'\n'))
                    if (!line.trimmed().startsWith(QStringLiteral("--")))
                        lines << line;
                statement = lines.join(u'\n').trimmed();
                if (!statement.isEmpty())
                    QVERIFY(query.exec(statement));
            }
            QVERIFY(query.exec(QStringLiteral(
                "INSERT INTO card_sets (id, name, card_count_total, card_count_official) VALUES ('A1', 'Antiga', 1, 1)")));
            QVERIFY(query.exec(QStringLiteral(
                "INSERT INTO cards (id, set_id, local_id, name, rarity, details_loaded)"
                " VALUES ('A1-001', 'A1', '001', 'Bulbasaur', 'One Diamond', 1)")));
            QVERIFY(query.exec(QStringLiteral("PRAGMA user_version = 1")));
            raw.close();
        }
        QSqlDatabase::removeDatabase(QStringLiteral("tst_v1"));

        storage::Database migrated(QStringLiteral("tst_migrated"));
        QString error;
        QVERIFY2(migrated.open(path, &error), qPrintable(error));
        QCOMPARE(migrated.schemaVersion(), storage::Database::latestSchemaVersion());

        storage::CatalogRepository repo(migrated.connection());
        repo.setLanguagePriority({QStringLiteral("pt-br")});
        const QList<domain::CatalogEntry> entries = repo.loadCatalog();
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries.first().card.language, QStringLiteral("pt-br"));
        QCOMPARE(entries.first().card.rarity, QStringLiteral("One Diamond"));
        QVERIFY(repo.setsNeedingCardSync(QStringLiteral("pt-br")).isEmpty());
    }

private:
    storage::Database m_db{QStringLiteral("tst_catalog")};
};

QTEST_GUILESS_MAIN(TestCatalogRepository)
#include "tst_catalog_repository.moc"
