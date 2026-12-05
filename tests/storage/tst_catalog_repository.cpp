#include "storage/catalog_repository.h"
#include "storage/collection_repository.h"
#include "storage/database.h"
#include "storage/image_pack.h"
#include "storage/image_repository.h"
#include "storage/library_files.h"
#include "storage/source_data.h"

#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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
    set.sourceJson = QStringLiteral("{\"id\":\"%1\"}").arg(id);
    set.detailLevel = domain::DetailFull;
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

// JSON como objeto: a gravação enxuta reordena as chaves
QJsonObject json(const QString &text)
{
    return QJsonDocument::fromJson(text.toUtf8()).object();
}

// Executa um script de migração antiga num banco aberto
bool runScript(QSqlDatabase db, const QString &resource)
{
    QFile script(resource);
    if (!script.open(QIODevice::ReadOnly))
        return false;
    QSqlQuery query(db);
    for (QString statement : QString::fromUtf8(script.readAll()).split(u';')) {
        QStringList lines;
        for (const QString &line : statement.split(u'\n'))
            if (!line.trimmed().startsWith(QStringLiteral("--")))
                lines << line;
        statement = lines.join(u'\n').trimmed();
        if (!statement.isEmpty() && !query.exec(statement))
            return false;
    }
    return true;
}

} // namespace

class TestCatalogRepository : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        QString error;
        QVERIFY2(m_db.openInMemory(&error), qPrintable(error));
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

        // Coleção só com o item da lista (sem detalhe): também precisa (R2)
        domain::CardSet listOnly = makeSet(QStringLiteral("pt"), QStringLiteral("X2"), 0);
        listOnly.detailLevel = domain::DetailListItem;
        QVERIFY(repo.upsertSets({listOnly}));
        QVERIFY(repo.setsNeedingCardSync(QStringLiteral("pt")).contains(QStringLiteral("X2")));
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

    void otherLanguageNamesForSearch()
    {
        storage::CatalogRepository repo(m_db.connection());
        repo.setLanguagePriority({QStringLiteral("pt"), QStringLiteral("en")});
        const domain::CardSet pt = makeSet(QStringLiteral("pt"), QStringLiteral("X1"), 2);
        const domain::CardSet en = makeSet(QStringLiteral("en"), QStringLiteral("X1"), 2);
        QVERIFY(repo.upsertSets({pt, en}));
        QList<domain::Card> ptCards = makeCards(pt, 2);
        ptCards[0].name = QStringLiteral("Elfos de Llanowar");
        QList<domain::Card> enCards = makeCards(en, 2);
        enCards[0].name = QStringLiteral("Llanowar Elves");
        QVERIFY(repo.saveSetCards(pt, ptCards));
        QVERIFY(repo.saveSetCards(en, enCards));

        // Exibe o português; o nome em inglês vem junto para a busca
        const QList<domain::CatalogEntry> entries = repo.loadCatalog();
        QCOMPARE(entries.size(), 2);
        QCOMPARE(entries.at(0).card.name, QStringLiteral("Elfos de Llanowar"));
        QCOMPARE(entries.at(0).otherNames, QStringList{QStringLiteral("Llanowar Elves")});
        QVERIFY(entries.at(1).otherNames.isEmpty()); // mesmo nome nos dois idiomas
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

    void variantsComeFromPreferredLanguageThatHasThem()
    {
        storage::CatalogRepository repo(m_db.connection());
        repo.setLanguagePriority({QStringLiteral("pt"), QStringLiteral("pocket"), QStringLiteral("en")});
        repo.setNormalOnlyLanguages({QStringLiteral("pocket")});

        const domain::CardSet pt = makeSet(QStringLiteral("pt"), QStringLiteral("X1"), 3);
        const domain::CardSet en = makeSet(QStringLiteral("en"), QStringLiteral("X1"), 3);
        const domain::CardSet pocket = makeSet(QStringLiteral("pocket"), QStringLiteral("X1"), 3);
        QVERIFY(repo.upsertSets({pt, en, pocket}));

        // X1-001: pt sem detalhe, en informa B + RF
        // X1-002: pt informa só F (vence o en)
        // X1-003: ninguém informa, mas existe no Pocket -> só B
        QList<domain::Card> ptCards = makeCards(pt, 3);
        ptCards[1].sourceJson = QStringLiteral(R"({"variants":{"normal":false,"holo":true,"reverse":false}})");
        ptCards[1].detailLevel = domain::DetailFull;
        QList<domain::Card> enCards = makeCards(en, 2);
        for (domain::Card &card : enCards) {
            card.sourceJson = QStringLiteral(R"({"variants":{"normal":true,"holo":false,"reverse":true}})");
            card.detailLevel = domain::DetailFull;
        }
        QList<domain::Card> pocketCards = makeCards(pocket, 3);
        pocketCards[0].sourceJson = QStringLiteral(R"({"sem":"variantes"})");
        QVERIFY2(repo.saveSetCards(pt, ptCards), qPrintable(repo.lastError()));
        QVERIFY2(repo.saveSetCards(en, enCards), qPrintable(repo.lastError()));
        QVERIFY2(repo.saveSetCards(pocket, pocketCards), qPrintable(repo.lastError()));

        const QList<domain::CatalogEntry> entries = repo.loadCatalog();
        QVERIFY2(!entries.isEmpty(), qPrintable(repo.lastError()));
        QCOMPARE(entries.size(), 3);
        QCOMPARE(entries.at(0).card.variants, domain::VariantNormal | domain::VariantReverse);
        QCOMPARE(entries.at(1).card.variants, int(domain::VariantHolo));
        QCOMPARE(entries.at(2).card.variants, int(domain::VariantNormal));

        // Sem a regra do Pocket, X1-003 fica sem variantes conhecidas
        repo.setNormalOnlyLanguages({});
        QCOMPARE(repo.loadCatalog().at(2).card.variants, domain::kVariantsUnknown);
    }

    void cachedVariantsMatchJsonAndResetOnNewJson()
    {
        // Acabamentos calculados (coluna variants) dão o mesmo resultado que
        // ler o JSON; JSON novo volta a ser lido até o próximo cálculo
        storage::CatalogRepository repo(m_db.connection());
        repo.setLanguagePriority({QStringLiteral("pt"), QStringLiteral("pocket"), QStringLiteral("en")});
        repo.setNormalOnlyLanguages({QStringLiteral("pocket")});

        const domain::CardSet pt = makeSet(QStringLiteral("pt"), QStringLiteral("X1"), 3);
        const domain::CardSet en = makeSet(QStringLiteral("en"), QStringLiteral("X1"), 3);
        const domain::CardSet pocket = makeSet(QStringLiteral("pocket"), QStringLiteral("X1"), 3);
        QVERIFY(repo.upsertSets({pt, en, pocket}));
        QList<domain::Card> ptCards = makeCards(pt, 3);
        ptCards[1].sourceJson = QStringLiteral(R"({"variants":{"normal":false,"holo":true,"reverse":false}})");
        ptCards[1].detailLevel = domain::DetailFull;
        QList<domain::Card> enCards = makeCards(en, 2);
        for (domain::Card &card : enCards) {
            card.sourceJson = QStringLiteral(R"({"variants":{"normal":true,"holo":false,"reverse":true}})");
            card.detailLevel = domain::DetailFull;
        }
        QList<domain::Card> pocketCards = makeCards(pocket, 3);
        pocketCards[0].sourceJson = QStringLiteral(R"({"sem":"variantes"})");
        QVERIFY2(repo.saveSetCards(pt, ptCards), qPrintable(repo.lastError()));
        QVERIFY2(repo.saveSetCards(en, enCards), qPrintable(repo.lastError()));
        QVERIFY2(repo.saveSetCards(pocket, pocketCards), qPrintable(repo.lastError()));

        auto variants = [&repo] {
            QList<int> values;
            for (const domain::CatalogEntry &entry : repo.loadCatalog())
                values << entry.card.variants;
            return values;
        };
        // Calculados na gravação: nada fica para o atualizador
        const QList<int> fromJson = variants();
        QCOMPARE(fromJson.at(1), int(domain::VariantHolo));
        QCOMPARE(repo.fillMissingVariants(), 0);
        QCOMPARE(variants(), fromJson);

        // JSON novo (B + F): a coluna acompanha o JSON gravado
        ptCards[1].sourceJson = QStringLiteral(R"({"variants":{"normal":true,"holo":true,"reverse":false}})");
        QVERIFY2(repo.saveSetCards(pt, ptCards), qPrintable(repo.lastError()));
        const int expected = domain::VariantNormal | domain::VariantHolo;
        QCOMPARE(variants().at(1), expected);
        QCOMPARE(repo.fillMissingVariants(), 0);

        // Linha antiga sem o valor calculado: o atualizador preenche do JSON
        QVERIFY(QSqlQuery(m_db.connection()).exec(QStringLiteral("UPDATE cards SET variants = NULL")));
        QCOMPARE(repo.fillMissingVariants(), 8);
        QCOMPARE(variants().at(1), expected);
    }

    void cachedMagicFinishes()
    {
        // Scryfall (Magic): acabamentos em "finishes", também pela coluna
        storage::CatalogRepository repo(m_db.connection());
        repo.setLanguagePriority({QStringLiteral("en")});
        const domain::CardSet en = makeSet(QStringLiteral("en"), QStringLiteral("M1"), 1);
        QVERIFY(repo.upsertSets({en}));
        QList<domain::Card> cards = makeCards(en, 1);
        cards[0].sourceJson = QStringLiteral(R"({"finishes":["nonfoil","etched"]})");
        cards[0].detailLevel = domain::DetailFull;
        QVERIFY2(repo.saveSetCards(en, cards), qPrintable(repo.lastError()));
        const int expected = domain::VariantNormal | domain::VariantEtched;
        QCOMPARE(repo.loadCatalog().at(0).card.variants, expected);
        QCOMPARE(repo.fillMissingVariants(), 0);
        QVERIFY(QSqlQuery(m_db.connection()).exec(QStringLiteral("UPDATE cards SET variants = NULL")));
        QCOMPARE(repo.fillMissingVariants(), 1);
        QCOMPARE(repo.loadCatalog().at(0).card.variants, expected);
    }

    void generatedVariantsUsePricing()
    {
        storage::CatalogRepository repo(m_db.connection());
        repo.setLanguagePriority({QStringLiteral("pt")});
        const domain::CardSet pt = makeSet(QStringLiteral("pt"), QStringLiteral("X1"), 2);
        QVERIFY(repo.upsertSets({pt}));

        // X1-001: variantes geradas pelo TCGdex ("só B"), preço em B e RF
        // X1-002: geradas e sem preço: fica o que o TCGdex disse
        QList<domain::Card> cards = makeCards(pt, 2);
        cards[0].sourceJson = QStringLiteral(
            R"({"variants":{"normal":true,"holo":false,"reverse":false},)"
            R"("variants_detailed":[{"type":"normal","variantId":"generated","size":"standard"}],)"
            R"("pricing":{"tcgplayer":{"normal":{"marketPrice":0.1},"reverse-holofoil":{"marketPrice":0.2},"unit":"USD"}}})");
        cards[1].sourceJson = QStringLiteral(
            R"({"variants":{"normal":true,"holo":false,"reverse":false},)"
            R"("variants_detailed":[{"type":"normal","variantId":"generated"}]})");
        for (domain::Card &card : cards)
            card.detailLevel = domain::DetailFull;
        QVERIFY2(repo.saveSetCards(pt, cards), qPrintable(repo.lastError()));

        const QList<domain::CatalogEntry> entries = repo.loadCatalog();
        QVERIFY2(entries.size() == 2, qPrintable(repo.lastError()));
        QCOMPARE(entries.at(0).card.variants, domain::VariantNormal | domain::VariantReverse);
        QCOMPARE(entries.at(1).card.variants, int(domain::VariantNormal));
    }

    void packImageOnlyWhenNoOtherImage()
    {
        storage::CatalogRepository repo(m_db.connection());
        repo.setLanguagePriority({QStringLiteral("pt-pocketdb"), QStringLiteral("en")});
        const domain::CardSet pocket = makeSet(QStringLiteral("pt-pocketdb"), QStringLiteral("X1"), 2);
        const domain::CardSet en = makeSet(QStringLiteral("en"), QStringLiteral("X1"), 1);
        QVERIFY(repo.upsertSets({pocket, en}));

        // Base do Pocket (maior prioridade) com imagem do pacote nas duas cartas;
        // o inglês tem imagem da rede só da X1-001
        QList<domain::Card> pocketCards = makeCards(pocket, 2);
        for (domain::Card &card : pocketCards)
            card.imageUrl = QStringLiteral("vxpack://pocketdb/en/tcgp/X1/") + card.localId;
        QList<domain::Card> enCards = makeCards(en, 1);
        enCards[0].imageUrl = QStringLiteral("https://example.test/en/X1-001");
        QVERIFY2(repo.saveSetCards(pocket, pocketCards), qPrintable(repo.lastError()));
        QVERIFY2(repo.saveSetCards(en, enCards), qPrintable(repo.lastError()));

        const QList<domain::CatalogEntry> entries = repo.loadCatalog();
        QVERIFY2(entries.size() == 2, qPrintable(repo.lastError()));
        QCOMPARE(entries.at(0).card.language, QStringLiteral("pt-pocketdb"));
        QCOMPARE(entries.at(0).card.imageUrl, QStringLiteral("https://example.test/en/X1-001"));
        QCOMPARE(entries.at(1).card.imageUrl, QStringLiteral("vxpack://pocketdb/en/tcgp/X1/002"));
    }

    void extraImageOnlyWhenNoCatalogImage()
    {
        storage::CatalogRepository repo(m_db.connection());
        repo.setLanguagePriority({QStringLiteral("pt"), QStringLiteral("en")});
        const domain::CardSet pt = makeSet(QStringLiteral("pt"), QStringLiteral("X1"), 3);
        const domain::CardSet en = makeSet(QStringLiteral("en"), QStringLiteral("X1"), 3);
        QVERIFY(repo.upsertSets({pt, en}));
        QList<domain::Card> ptCards = makeCards(pt, 3);
        ptCards[0].imageUrl = QStringLiteral("https://example.test/pt/X1-001");
        QList<domain::Card> enCards = makeCards(en, 3);
        for (domain::Card &card : enCards)
            card.name = QStringLiteral("Card ") + card.localId;
        QVERIFY2(repo.saveSetCards(pt, ptCards), qPrintable(repo.lastError()));
        QVERIFY2(repo.saveSetCards(en, enCards), qPrintable(repo.lastError()));

        // Sem imagem: X1-002 e X1-003, com o nome em inglês
        QList<domain::Card> missing = repo.cardsWithoutImage(QStringLiteral("X1"), QStringLiteral("en"));
        QCOMPARE(missing.size(), 2);
        QCOMPARE(missing.at(0).id, QStringLiteral("X1-002"));
        QCOMPARE(missing.at(0).name, QStringLiteral("Card 002"));

        // Outra fonte para X1-001 (já tem imagem) e X1-002
        QVERIFY2(repo.saveExtraCardImages(QStringLiteral("pokemontcg"),
                                          {{QStringLiteral("X1-001"), QStringLiteral("https://images.pokemontcg.io/x1/1"), {}},
                                           {QStringLiteral("X1-002"), QStringLiteral("https://images.pokemontcg.io/x1/2"),
                                            QStringLiteral("x1-2")}}),
                 qPrintable(repo.lastError()));
        missing = repo.cardsWithoutImage(QStringLiteral("X1"), QStringLiteral("en"));
        QCOMPARE(missing.size(), 1);
        QCOMPARE(missing.at(0).id, QStringLiteral("X1-003"));
        QCOMPARE(repo.countCardsWithoutAnyImage(), 1);

        const QList<domain::CatalogEntry> entries = repo.loadCatalog();
        QVERIFY2(entries.size() == 3, qPrintable(repo.lastError()));
        QCOMPARE(entries.at(0).card.imageUrl, QStringLiteral("https://example.test/pt/X1-001"));
        QCOMPARE(entries.at(1).card.imageUrl, QStringLiteral("https://images.pokemontcg.io/x1/2"));
        QVERIFY(entries.at(2).card.imageUrl.isEmpty());

        // Documento da fonte: data da busca
        QVERIFY(!repo.sourceDocumentFetchedAt(QStringLiteral("s"), QStringLiteral("en"), QStringLiteral("e"), {}).isValid());
        QVERIFY(repo.saveSourceDocument(QStringLiteral("s"), QStringLiteral("en"), QStringLiteral("e"), {}, "[]"));
        const QDateTime fetched =
            repo.sourceDocumentFetchedAt(QStringLiteral("s"), QStringLiteral("en"), QStringLiteral("e"), {});
        QVERIFY(fetched.isValid());
        QVERIFY(qAbs(fetched.secsTo(QDateTime::currentDateTimeUtc())) < 120);
    }

    void extraSetSymbolOnlyWhenNoCatalogSymbol()
    {
        storage::CatalogRepository repo(m_db.connection());
        repo.setLanguagePriority({QStringLiteral("pt"), QStringLiteral("en")});
        // X1: símbolo só no inglês; X2: sem símbolo; X3: símbolo indisponível
        domain::CardSet x1pt = makeSet(QStringLiteral("pt"), QStringLiteral("X1"), 1);
        domain::CardSet x1en = makeSet(QStringLiteral("en"), QStringLiteral("X1"), 1);
        x1en.symbolUrl = QStringLiteral("https://example.test/en/x1/symbol");
        domain::CardSet x2pt = makeSet(QStringLiteral("pt"), QStringLiteral("X2"), 1);
        domain::CardSet x2en = makeSet(QStringLiteral("en"), QStringLiteral("X2"), 1);
        x2en.name = QStringLiteral("Set X2");
        domain::CardSet x3en = makeSet(QStringLiteral("en"), QStringLiteral("X3"), 1);
        x3en.symbolUrl = QStringLiteral("https://example.test/en/x3/symbol");
        QVERIFY(repo.upsertSets({x1pt, x1en, x2pt, x2en, x3en}));
        for (const domain::CardSet &set : {x1pt, x1en, x2pt, x2en, x3en})
            QVERIFY2(repo.saveSetCards(set, makeCards(set, 1)), qPrintable(repo.lastError()));

        storage::ImageRepository images(m_db.connection());
        storage::ImageRecord gone;
        gone.sourceUrl = x3en.symbolUrl;
        gone.quality = QStringLiteral("symbol");
        gone.ownerType = QStringLiteral("set");
        gone.status = QStringLiteral("unavailable");
        QVERIFY(images.upsert(gone));

        // Sem símbolo utilizável: X2 (nome em inglês) e X3
        QList<domain::CardSet> missing = repo.setsWithoutSymbol(QStringLiteral("en"));
        QCOMPARE(missing.size(), 2);
        QCOMPARE(missing.at(0).id, QStringLiteral("X2"));
        QCOMPARE(missing.at(0).name, QStringLiteral("Set X2"));
        QCOMPARE(missing.at(1).id, QStringLiteral("X3"));

        QVERIFY2(repo.saveExtraSetImages(QStringLiteral("pokemontcg"),
                                         {{QStringLiteral("X2"), QStringLiteral("https://images.pokemontcg.io/x2/symbol"),
                                           QStringLiteral("x2")},
                                          {QStringLiteral("X3"), QStringLiteral("https://images.pokemontcg.io/x3/symbol"),
                                           QStringLiteral("x3")}}),
                 qPrintable(repo.lastError()));
        QVERIFY(repo.setsWithoutSymbol(QStringLiteral("en")).isEmpty());

        QHash<QString, QString> symbols;
        for (const domain::CardSet &set : repo.loadDisplaySets())
            symbols.insert(set.id, set.symbolUrl);
        // Outro idioma do catálogo antes da outra fonte
        QCOMPARE(symbols.value(QStringLiteral("X1")), QStringLiteral("https://example.test/en/x1/symbol"));
        QCOMPARE(symbols.value(QStringLiteral("X2")), QStringLiteral("https://images.pokemontcg.io/x2/symbol"));
        QCOMPARE(symbols.value(QStringLiteral("X3")), QStringLiteral("https://images.pokemontcg.io/x3/symbol"));
    }

    void sourceStatistics()
    {
        storage::CatalogRepository repo(m_db.connection());
        repo.setLanguagePriority({QStringLiteral("pt"), QStringLiteral("en")});
        const domain::CardSet pt = makeSet(QStringLiteral("pt"), QStringLiteral("X1"), 2);
        const domain::CardSet en = makeSet(QStringLiteral("en"), QStringLiteral("X1"), 3);
        QVERIFY(repo.upsertSets({pt, en}));
        QVERIFY(repo.saveSetCards(pt, makeCards(pt, 2)));
        QVERIFY(repo.saveSetCards(en, makeCards(en, 3)));
        QVERIFY(repo.saveExtraCardImages(QStringLiteral("pokemontcg"),
                                         {{QStringLiteral("X1-003"), QStringLiteral("https://images.pokemontcg.io/x1/3"), {}}}));
        QVERIFY(repo.saveSourceDocument(QStringLiteral("pokemontcg"), QStringLiteral("en"), QStringLiteral("cards"),
                                        QStringLiteral("x1"), "[]"));

        const auto stats = repo.sourceStatistics();
        QCOMPARE(stats.cardsByLanguage.value(QStringLiteral("pt")), 2);
        QCOMPARE(stats.cardsByLanguage.value(QStringLiteral("en")), 3);
        QCOMPARE(stats.setsByLanguage.value(QStringLiteral("en")), 1);
        QVERIFY(!stats.lastFetchByLanguage.value(QStringLiteral("pt")).isEmpty());
        QCOMPARE(stats.extraImagesBySource.value(QStringLiteral("pokemontcg")), 1);
        QVERIFY(!stats.lastDocumentBySource.value(QStringLiteral("pokemontcg")).isEmpty());

        // Imagens de carta na biblioteca, por pasta da fonte e idioma
        storage::ImageRepository images(m_db.connection());
        auto record = [](const QString &url, const QString &file, const QString &language, const QString &status) {
            storage::ImageRecord r;
            r.sourceUrl = url;
            r.quality = QStringLiteral("low");
            r.ownerType = QStringLiteral("card");
            r.language = language;
            r.filePath = file;
            r.status = status;
            return r;
        };
        QVERIFY(images.upsert(record(QStringLiteral("a"), QStringLiteral("tcgdex/pt/x/1/low.webp"), QStringLiteral("pt"),
                                     QStringLiteral("ok"))));
        QVERIFY(images.upsert(record(QStringLiteral("b"), QStringLiteral("tcgdex/pt/x/2/low.webp"), QStringLiteral("pt"),
                                     QStringLiteral("unavailable"))));
        QVERIFY(images.upsert(record(QStringLiteral("c"), QStringLiteral("pokemontcg/x1/3/low.png"), QStringLiteral("en"),
                                     QStringLiteral("ok"))));
        const QHash<QString, int> counts = images.countCardImagesBySource();
        QCOMPARE(counts.value(QStringLiteral("tcgdex/pt")), 1);
        QCOMPARE(counts.value(QStringLiteral("pokemontcg/en")), 1);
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

    void collectionQuantities()
    {
        storage::CollectionRepository collection(m_db.connection());
        QVERIFY(collection.loadQuantities().isEmpty());

        QVERIFY2(collection.setQuantity(QStringLiteral("X1-001"), domain::VariantNormal, 2),
                 qPrintable(collection.lastError()));
        QVERIFY(collection.setQuantity(QStringLiteral("X1-001"), domain::VariantReverse, 1));
        QVERIFY(collection.setQuantity(QStringLiteral("X1-001"), domain::VariantNormal, 3));
        domain::OwnedQuantities loaded = collection.loadQuantities();
        QCOMPARE(loaded.size(), 2);
        QCOMPARE(loaded.value(domain::ownedKey(QStringLiteral("X1-001"), domain::VariantNormal)), 3);

        // Zero apaga o registro
        QVERIFY(collection.setQuantity(QStringLiteral("X1-001"), domain::VariantNormal, 0));
        loaded = collection.loadQuantities();
        QCOMPARE(loaded.size(), 1);
        QVERIFY(!loaded.contains(domain::ownedKey(QStringLiteral("X1-001"), domain::VariantNormal)));
    }

    void displaySetsNewestFirst()
    {
        storage::CatalogRepository repo(m_db.connection());
        repo.setLanguagePriority({QStringLiteral("pt")});
        auto make = [](const QString &id, const QString &serie, const QString &date) {
            domain::CardSet set = makeSet(QStringLiteral("pt"), id, 1);
            set.serieId = serie;
            set.serieName = serie;
            set.releaseDate = date;
            return set;
        };
        const QList<domain::CardSet> sets = {make(QStringLiteral("A1"), QStringLiteral("A"), QStringLiteral("2020-01-10")),
                                             make(QStringLiteral("A2"), QStringLiteral("A"), QStringLiteral("2021-05-10")),
                                             make(QStringLiteral("B1"), QStringLiteral("B"), QStringLiteral("2021-03-10")),
                                             make(QStringLiteral("B2"), QStringLiteral("B"), QStringLiteral("2024-08-10"))};
        QVERIFY(repo.upsertSets(sets));
        for (const domain::CardSet &set : sets)
            QVERIFY(repo.saveSetCards(set, makeCards(set, 1)));

        QStringList order;
        for (const domain::CardSet &set : repo.loadDisplaySets())
            order << set.id;
        // Só a data conta: as séries se intercalam
        QCOMPARE(order, (QStringList{QStringLiteral("B2"), QStringLiteral("A2"),
                                     QStringLiteral("B1"), QStringLiteral("A1")}));

        // A grade continua na ordem de lançamento dentro da coleção
        QCOMPARE(repo.loadCatalog().first().card.setId, QStringLiteral("A1"));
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

    void lessDetailNeverReplacesMoreDetail()
    {
        storage::CatalogRepository repo(m_db.connection());
        domain::CardSet set = makeSet(QStringLiteral("pt"), QStringLiteral("X1"), 1);
        set.sourceJson = QStringLiteral("{\"id\":\"X1\",\"full\":true}");
        set.detailLevel = domain::DetailFull;
        QList<domain::Card> cards = makeCards(set, 1);
        cards[0].sourceJson = QStringLiteral("{\"id\":\"X1-001\",\"inSet\":true}");
        cards[0].detailLevel = domain::DetailInSet;
        QVERIFY(repo.upsertSets({set}));
        QVERIFY(repo.saveSetCards(set, cards));

        // Detalhe completo da carta
        domain::Card detail = cards.at(0);
        detail.sourceJson = QStringLiteral("{\"id\":\"X1-001\",\"hp\":70}");
        detail.rarity = QStringLiteral("Comum");
        detail.illustrator = QStringLiteral("Fulano");
        QVERIFY2(repo.saveCardDetails({detail}), qPrintable(repo.lastError()));
        QCOMPARE(json(repo.cardSourceJson(QStringLiteral("pt"), QStringLiteral("X1-001"))), json(detail.sourceJson));

        // Nova sincronização da lista: não pode apagar o detalhe
        domain::CardSet listItem = set;
        listItem.sourceJson = QStringLiteral("{\"id\":\"X1\"}");
        listItem.detailLevel = domain::DetailListItem;
        QVERIFY(repo.saveSetCards(set, cards));
        QVERIFY(repo.upsertSets({listItem}));
        QCOMPARE(json(repo.cardSourceJson(QStringLiteral("pt"), QStringLiteral("X1-001"))), json(detail.sourceJson));

        repo.setLanguagePriority({QStringLiteral("pt")});
        const QList<domain::CatalogEntry> entries = repo.loadCatalog();
        QCOMPARE(entries.first().card.illustrator, QStringLiteral("Fulano"));
        QVERIFY(repo.cardsNeedingDetail({QStringLiteral("pt")}, 10, 30).isEmpty());

        QSqlQuery query(m_db.connection());
        QVERIFY(query.exec(QStringLiteral("SELECT source_data, detail_level FROM card_sets WHERE id = 'X1'")));
        QVERIFY(query.next());
        QCOMPARE(json(storage::unpackSourceJson(query.value(0))), json(set.sourceJson));
        QCOMPARE(query.value(1).toInt(), static_cast<int>(domain::DetailFull));
    }

    void cardsNeedingDetailRespectsOrderAndIds()
    {
        storage::CatalogRepository repo(m_db.connection());
        const domain::CardSet pt = makeSet(QStringLiteral("pt"), QStringLiteral("X1"), 2);
        const domain::CardSet en = makeSet(QStringLiteral("en"), QStringLiteral("X1"), 2);
        QVERIFY(repo.upsertSets({pt, en}));
        QVERIFY(repo.saveSetCards(pt, makeCards(pt, 2)));
        QVERIFY(repo.saveSetCards(en, makeCards(en, 2)));

        const QStringList languages = {QStringLiteral("pt"), QStringLiteral("en")};
        const QList<domain::Card> all = repo.cardsNeedingDetail(languages, 0, 30);
        QCOMPARE(all.size(), 4);
        QCOMPARE(all.first().language, QStringLiteral("pt"));
        QCOMPARE(all.last().language, QStringLiteral("en"));
        QCOMPARE(repo.countCardsNeedingDetail(languages, 30), 4);

        const QList<domain::Card> visible = repo.cardsNeedingDetailFor(languages, {QStringLiteral("X1-002")}, 30);
        QCOMPARE(visible.size(), 2);
        QCOMPARE(visible.at(0).id, QStringLiteral("X1-002"));
        QCOMPARE(visible.at(0).language, QStringLiteral("pt"));

        QCOMPARE(repo.cardsNeedingDetail(languages, 1, 30).size(), 1);
    }

    void sourceDocuments()
    {
        storage::CatalogRepository repo(m_db.connection());
        QVERIFY(repo.saveSourceDocument(QStringLiteral("tcgdex"), QStringLiteral("pt"), QStringLiteral("rarities"),
                                        {}, "[\"Comum\"]"));
        QVERIFY(repo.saveSourceDocument(QStringLiteral("tcgdex"), QStringLiteral("pt"), QStringLiteral("rarities"),
                                        {}, "[\"Comum\",\"Rara\"]"));
        QCOMPARE(repo.sourceDocument(QStringLiteral("tcgdex"), QStringLiteral("pt"), QStringLiteral("rarities"), {}),
                 QByteArray("[\"Comum\",\"Rara\"]"));
    }

    void imageRecords()
    {
        storage::ImageRepository images(m_db.connection());
        storage::ImageRecord record;
        record.sourceUrl = QStringLiteral("https://assets.tcgdex.net/pt/sv/sv01/001");
        record.quality = QStringLiteral("low");
        record.ownerType = QStringLiteral("card");
        record.language = QStringLiteral("pt");
        record.ownerId = QStringLiteral("sv01-001");
        record.filePath = QStringLiteral("tcgdex/pt/sv/sv01/001/low.webp");
        record.bytes = 1234;
        record.status = QStringLiteral("ok");
        QVERIFY2(images.upsert(record), qPrintable(images.lastError()));
        record.bytes = 999;
        QVERIFY(images.upsert(record));

        const QList<storage::ImageRecord> all = images.loadAll();
        QCOMPARE(all.size(), 1);
        QCOMPARE(all.first().bytes, 999);
        QCOMPARE(all.first().ownerId, QStringLiteral("sv01-001"));
        QVERIFY(all.first().fetchedAt.isValid());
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
            QVERIFY(runScript(raw, QStringLiteral(":/vx/storage/migrations/001_inicial.sql")));
            QSqlQuery query(raw);
            QVERIFY(query.exec(QStringLiteral(
                "INSERT INTO card_sets (id, name, card_count_total, card_count_official) VALUES ('A1', 'Antiga', 1, 1)")));
            QVERIFY(query.exec(QStringLiteral(
                "INSERT INTO cards (id, set_id, local_id, name, rarity, details_loaded)"
                " VALUES ('A1-001', 'A1', '001', 'Bulbasaur', 'One Diamond', 1)")));
            QVERIFY(query.exec(QStringLiteral("PRAGMA user_version = 1")));
            raw.close();
        }
        QSqlDatabase::removeDatabase(QStringLiteral("tst_v1"));

        // Arquivo antigo separado em catálogo e dados do usuário
        storage::LibraryFiles files;
        files.legacy = path;
        files.catalog = dir.filePath(QStringLiteral("cache/catalog.db"));
        files.user = dir.filePath(QStringLiteral("data/user.db"));
        QString error;
        QVERIFY2(storage::prepareLibraryFiles(files, &error), qPrintable(error));
        QVERIFY(!QFileInfo::exists(path));

        storage::Database migrated(QStringLiteral("tst_migrated"));
        QVERIFY2(migrated.open(files.catalog, files.user, &error), qPrintable(error));
        QCOMPARE(migrated.schemaVersion(), storage::Database::latestSchemaVersion());
        QCOMPARE(migrated.userSchemaVersion(), storage::Database::latestUserSchemaVersion());

        storage::CatalogRepository repo(migrated.connection());
        repo.setLanguagePriority({QStringLiteral("pt-br")});
        const QList<domain::CatalogEntry> entries = repo.loadCatalog();
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries.first().card.language, QStringLiteral("pt-br"));
        QCOMPARE(entries.first().card.rarity, QStringLiteral("One Diamond"));
        // Dados antigos não têm o JSON original: a coleção é buscada de novo (R2)
        QCOMPARE(repo.setsNeedingCardSync(QStringLiteral("pt-br")), QStringList{QStringLiteral("A1")});
    }

    void splitsLegacyUserDataAndPacksJson()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("collection.db"));
        QString error;
        // collection.db da 1.1.0: catálogo com JSON em texto, coleção e deck
        QVERIFY2(storage::Database::migrateLegacy(path, &error), qPrintable(error));
        {
            QSqlDatabase raw = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("tst_v16"));
            raw.setDatabaseName(path);
            QVERIFY(raw.open());
            QSqlQuery query(raw);
            QVERIFY(query.exec(QStringLiteral(
                "INSERT INTO card_sets (language, id, name, source_json, detail_level)"
                " VALUES ('en', 'dmu', 'Dominaria United', '{\"object\":\"set\",\"code\":\"dmu\",\"uri\":\"x\"}', 3)")));
            QVERIFY(query.exec(QStringLiteral(
                "INSERT INTO cards (language, id, set_id, local_id, name, source_json, detail_level)"
                " VALUES ('en', 'dmu-1', 'dmu', '1', 'Carta',"
                " '{\"object\":\"card\",\"name\":\"Carta\",\"type_line\":\"Creature\",\"finishes\":[\"nonfoil\",\"foil\"],"
                "   \"prices\":{\"usd\":\"1\"},\"image_uris\":{\"normal\":\"x\"},\"purchase_uris\":{\"a\":\"b\"}}', 3)")));
            QVERIFY(query.exec(QStringLiteral("INSERT INTO owned_cards (card_id, variant, quantity) VALUES ('dmu-1', 2, 3)")));
            QVERIFY(query.exec(QStringLiteral("INSERT INTO decks (id, name, format) VALUES (7, 'Meu deck', 'modern')")));
            QVERIFY(query.exec(QStringLiteral(
                "INSERT INTO deck_cards (deck_id, card_id, variant, quantity) VALUES (7, 'dmu-1', 1, 4)")));
            raw.close();
        }
        QSqlDatabase::removeDatabase(QStringLiteral("tst_v16"));

        storage::LibraryFiles files;
        files.legacy = path;
        files.catalog = dir.filePath(QStringLiteral("catalog.db"));
        files.user = dir.filePath(QStringLiteral("user.db"));
        {
            // user.db vazio criado antes da separação (ex.: atualizador
            // aberto primeiro): a coleção ainda vem do arquivo antigo
            storage::Database early(QStringLiteral("tst_split_early"));
            QVERIFY(early.open(dir.filePath(QStringLiteral("early.db")), files.user));
        }
        QVERIFY2(storage::prepareLibraryFiles(files, &error), qPrintable(error));
        QVERIFY(!QFileInfo::exists(path));

        storage::Database db(QStringLiteral("tst_split"));
        QVERIFY2(db.open(files.catalog, files.user, &error), qPrintable(error));
        QSqlQuery query(db.connection());
        QVERIFY(query.exec(QStringLiteral("SELECT quantity FROM userdata.owned_cards WHERE card_id = 'dmu-1'")));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toInt(), 3);
        QVERIFY(query.exec(QStringLiteral(
            "SELECT d.name, d.format, c.quantity FROM decks d JOIN deck_cards c ON c.deck_id = d.id")));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toString(), QStringLiteral("Meu deck"));
        QCOMPARE(query.value(1).toString(), QStringLiteral("modern"));
        QCOMPARE(query.value(2).toInt(), 4);
        // Próximo deck continua a numeração (AUTOINCREMENT)
        QVERIFY(query.exec(QStringLiteral("INSERT INTO decks (name) VALUES ('Outro')")));
        QCOMPARE(query.lastInsertId().toInt(), 8);

        storage::CatalogRepository repo(db.connection());
        const QJsonObject card = json(repo.cardSourceJson(QStringLiteral("en"), QStringLiteral("dmu-1")));
        QCOMPARE(card.value(QLatin1String("type_line")).toString(), QStringLiteral("Creature"));
        QVERIFY(!card.contains(QLatin1String("prices")));
        QVERIFY(!card.contains(QLatin1String("image_uris")));
        QVERIFY(!card.contains(QLatin1String("purchase_uris")));
        repo.setLanguagePriority({QStringLiteral("en")});
        const QList<domain::CatalogEntry> entries = repo.loadCatalog();
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries.first().card.variants, domain::VariantNormal | domain::VariantHolo);
    }

    void installsSeedOnlyWhenNewer()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString seed = dir.filePath(QStringLiteral("seed/catalog.db"));
        QDir().mkpath(dir.filePath(QStringLiteral("seed")));
        auto writeSeed = [&](const QString &builtAt, const QString &setId) {
            QFile::remove(seed);
            storage::Database db(QStringLiteral("tst_seed_writer"));
            QString error;
            QVERIFY2(db.open(seed, QStringLiteral(":memory:"), &error), qPrintable(error));
            storage::CatalogRepository repo(db.connection());
            QVERIFY(repo.upsertSets({makeSet(QStringLiteral("pt"), setId, 1)}));
            QSqlQuery query(db.connection());
            query.prepare(QStringLiteral("INSERT INTO catalog_info (key, value) VALUES ('seed_built_at', ?)"));
            query.addBindValue(builtAt);
            QVERIFY(query.exec());
            QVERIFY(query.exec(QStringLiteral("PRAGMA journal_mode = DELETE")));
        };
        auto setIds = [&](const QString &catalog, const QString &user) {
            storage::Database db(QStringLiteral("tst_seed_reader"));
            QString error;
            [&] { QVERIFY2(db.open(catalog, user, &error), qPrintable(error)); }();
            QStringList ids;
            QSqlQuery query(db.connection());
            query.exec(QStringLiteral("SELECT id FROM card_sets ORDER BY id"));
            while (query.next())
                ids << query.value(0).toString();
            return ids;
        };

        storage::LibraryFiles files;
        files.catalog = dir.filePath(QStringLiteral("catalog.db"));
        files.user = dir.filePath(QStringLiteral("user.db"));
        files.seedCatalog = seed;

        writeSeed(QStringLiteral("2026-01-01T00:00:00Z"), QStringLiteral("A1"));
        QVERIFY(storage::prepareLibraryFiles(files));
        QCOMPARE(setIds(files.catalog, files.user), QStringList{QStringLiteral("A1")});
        QCOMPARE(storage::seedBuiltAt(files.catalog), QStringLiteral("2026-01-01T00:00:00Z"));
        {
            // Coleção do usuário: nunca tocada pela troca do catálogo
            storage::Database db(QStringLiteral("tst_seed_user"));
            QVERIFY(db.open(files.catalog, files.user));
            QVERIFY(QSqlQuery(db.connection())
                        .exec(QStringLiteral("INSERT INTO owned_cards (card_id, variant, quantity) VALUES ('A1-001', 1, 2)")));
        }

        // Semente mais antiga (ou igual): o catálogo atual fica
        writeSeed(QStringLiteral("2025-06-01T00:00:00Z"), QStringLiteral("OLD"));
        QVERIFY(storage::prepareLibraryFiles(files));
        QCOMPARE(setIds(files.catalog, files.user), QStringList{QStringLiteral("A1")});

        // Semente mais nova: o catálogo é trocado; a coleção continua
        writeSeed(QStringLiteral("2026-06-01T00:00:00Z"), QStringLiteral("B2"));
        QVERIFY(storage::prepareLibraryFiles(files));
        QCOMPARE(setIds(files.catalog, files.user), QStringList{QStringLiteral("B2")});
        storage::Database db(QStringLiteral("tst_seed_check"));
        QVERIFY(db.open(files.catalog, files.user));
        QSqlQuery owned(db.connection());
        QVERIFY(owned.exec(QStringLiteral("SELECT quantity FROM owned_cards WHERE card_id = 'A1-001'")));
        QVERIFY(owned.next());
        QCOMPARE(owned.value(0).toInt(), 2);
    }

    void slimSourceJsonKeepsWhatTheProgramUses()
    {
        const QByteArray scryfall =
            "{\"object\":\"card\",\"id\":\"u1\",\"name\":\"Fable\",\"type_line\":\"Enchantment\","
            "\"legalities\":{\"modern\":\"legal\"},\"finishes\":[\"nonfoil\"],\"cmc\":3,"
            "\"card_faces\":[{\"name\":\"A\",\"oracle_text\":\"x\",\"image_uris\":{\"n\":\"u\"},\"artist\":\"y\"}],"
            "\"prices\":{\"usd\":\"1\"},\"related_uris\":{\"e\":\"u\"},\"tcgplayer_id\":5,\"frame\":\"2015\"}";
        const QJsonObject slim = QJsonDocument::fromJson(storage::slimSourceJson(scryfall)).object();
        for (const char *key : {"id", "name", "type_line", "legalities", "finishes", "cmc", "card_faces"})
            QVERIFY2(slim.contains(QLatin1String(key)), key);
        for (const char *key : {"object", "prices", "related_uris", "tcgplayer_id", "frame"})
            QVERIFY2(!slim.contains(QLatin1String(key)), key);
        const QJsonObject face = slim.value(QLatin1String("card_faces")).toArray().first().toObject();
        QVERIFY(face.contains(QLatin1String("oracle_text")));
        QVERIFY(!face.contains(QLatin1String("image_uris")));

        // TCGdex: só os preços do TCGplayer ficam (acabamentos gerados)
        const QByteArray tcgdex = "{\"id\":\"sv1-1\",\"hp\":70,\"variants\":{\"normal\":true},"
                                  "\"pricing\":{\"cardmarket\":{\"avg\":1},\"tcgplayer\":{\"normal\":{}}}}";
        const QJsonObject pokemon = QJsonDocument::fromJson(storage::slimSourceJson(tcgdex)).object();
        QCOMPARE(pokemon.value(QLatin1String("hp")).toInt(), 70);
        QVERIFY(pokemon.value(QLatin1String("variants")).isObject());
        const QJsonObject pricing = pokemon.value(QLatin1String("pricing")).toObject();
        QVERIFY(pricing.contains(QLatin1String("tcgplayer")));
        QVERIFY(!pricing.contains(QLatin1String("cardmarket")));

        // Compressão e volta; texto JSON sem compressão também é lido
        const QString text = QString::fromUtf8(tcgdex);
        QCOMPARE(json(storage::unpackSourceJson(storage::packSourceJson(text))),
                 QJsonDocument::fromJson(storage::slimSourceJson(tcgdex)).object());
        QCOMPARE(storage::unpackSourceJson(QVariant(text)), text);
        QVERIFY(storage::unpackSourceJson(QVariant()).isEmpty());
    }

    void imagePackRoundTrip()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("images.pack"));
        {
            storage::ImagePackWriter writer(QStringLiteral("tst_pack_writer"));
            QString error;
            QVERIFY2(writer.open(path, &error), qPrintable(error));
            QVERIFY(writer.add(QStringLiteral("https://x/a"), QStringLiteral("low"), QByteArray("RIFF1234WEBP")));
            QVERIFY(writer.add(QStringLiteral("https://x/s.svg"), QStringLiteral("symbol"), QByteArray("<svg/>")));
            QVERIFY(writer.contains(QStringLiteral("https://x/a"), QStringLiteral("low")));
            QVERIFY2(writer.finish(QStringLiteral("2026-12-04T00:00:00Z"), &error), qPrintable(error));
            QCOMPARE(writer.count(), 2);
        }
        QVERIFY(!QFileInfo::exists(path + QStringLiteral("-wal")));

        storage::ImagePack pack(QStringLiteral("tst_pack_reader"));
        QVERIFY(pack.open(path));
        QCOMPARE(pack.read(QStringLiteral("https://x/a"), QStringLiteral("low")), QByteArray("RIFF1234WEBP"));
        QVERIFY(pack.contains(QStringLiteral("https://x/s.svg"), QStringLiteral("symbol")));
        QVERIFY(!pack.contains(QStringLiteral("https://x/a"), QStringLiteral("high")));
        QVERIFY(pack.read(QStringLiteral("https://x/b"), QStringLiteral("low")).isEmpty());

        storage::ImagePack missing(QStringLiteral("tst_pack_missing"));
        QVERIFY(!missing.open(dir.filePath(QStringLiteral("nao_existe.pack"))));
        QVERIFY(missing.read(QStringLiteral("https://x/a"), QStringLiteral("low")).isEmpty());
    }

private:
    storage::Database m_db{QStringLiteral("tst_catalog")};
};

QTEST_GUILESS_MAIN(TestCatalogRepository)
#include "tst_catalog_repository.moc"
