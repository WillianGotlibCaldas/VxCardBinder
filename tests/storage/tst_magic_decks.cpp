#include "domain/catalog.h"
#include "domain/deck.h"
#include "storage/catalog_repository.h"
#include "storage/database.h"
#include "storage/deck_repository.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

using namespace vx;

namespace {

domain::MagicCardFields fields(const QString &typeLine, const QStringList &colors,
                               const QHash<QString, QString> &legalities = {}, const QString &oracle = {})
{
    domain::MagicCardFields f;
    f.typeLine = typeLine;
    f.colors = colors;
    f.legalities = legalities;
    f.oracleText = oracle;
    return f;
}

// Carta como a Scryfall devolve, só com os campos usados no deck
QString scryfallJson(const QString &typeLine, const QStringList &colors, const QString &standard)
{
    QJsonObject card;
    card.insert(QStringLiteral("type_line"), typeLine);
    card.insert(QStringLiteral("colors"), QJsonArray::fromStringList(colors));
    QJsonObject legal;
    legal.insert(QStringLiteral("standard"), standard);
    legal.insert(QStringLiteral("commander"), QStringLiteral("legal"));
    card.insert(QStringLiteral("legalities"), legal);
    card.insert(QStringLiteral("finishes"), QJsonArray{QStringLiteral("nonfoil")});
    return QString::fromUtf8(QJsonDocument(card).toJson(QJsonDocument::Compact));
}

} // namespace

// Decks de Magic: classificação das cartas, regras por formato e leitura do banco
class TestMagicDecks : public QObject
{
    Q_OBJECT

private slots:
    void classifiesByMainType()
    {
        using domain::DeckCardKind;
        QCOMPARE(domain::classifyMagicCard(fields(QStringLiteral("Creature — Elf"), {QStringLiteral("G")})).kind,
                 DeckCardKind::Creature);
        QCOMPARE(domain::classifyMagicCard(fields(QStringLiteral("Artifact Creature — Golem"), {})).kind,
                 DeckCardKind::Creature);
        QCOMPARE(domain::classifyMagicCard(fields(QStringLiteral("Artifact Land"), {})).kind, DeckCardKind::Land);
        QCOMPARE(domain::classifyMagicCard(fields(QStringLiteral("Instant"), {QStringLiteral("U")})).kind,
                 DeckCardKind::Instant);
        QCOMPARE(domain::classifyMagicCard(fields(QStringLiteral("Legendary Planeswalker — Karn"), {})).kind,
                 DeckCardKind::Planeswalker);
        // Duas faces: vale a frente
        QCOMPARE(domain::classifyMagicCard(
                     fields(QStringLiteral("Enchantment — Saga // Enchantment Creature — Insect"), {})).kind,
                 DeckCardKind::Enchantment);
    }

    void colorsAndBasicLands()
    {
        const domain::DeckCardType gold =
            domain::classifyMagicCard(fields(QStringLiteral("Creature"), {QStringLiteral("W"), QStringLiteral("U")}));
        QCOMPARE(gold.elements, quint16(domain::elementBit(domain::ElementType::White)
                                        | domain::elementBit(domain::ElementType::Blue)));
        const domain::DeckCardType land = domain::classifyMagicCard(fields(QStringLiteral("Basic Land — Forest"), {}));
        QVERIFY(land.basicEnergy);
        QCOMPARE(land.elements, domain::elementBit(domain::ElementType::Colorless));
        const domain::DeckCardType rats = domain::classifyMagicCard(
            fields(QStringLiteral("Creature — Rat"), {QStringLiteral("B")}, {},
                   QStringLiteral("A deck can have any number of cards named Relentless Rats.")));
        QVERIFY(rats.basicEnergy);
    }

    void legalityPerFormat()
    {
        const domain::DeckCardType type = domain::classifyMagicCard(
            fields(QStringLiteral("Sorcery"), {QStringLiteral("R")},
                   {{QStringLiteral("standard"), QStringLiteral("not_legal")},
                    {QStringLiteral("modern"), QStringLiteral("legal")},
                    {QStringLiteral("vintage"), QStringLiteral("restricted")},
                    {QStringLiteral("legacy"), QStringLiteral("banned")}}));
        QCOMPARE(type.legality(domain::DeckFormat::Standard), domain::Legality::NotLegal);
        QCOMPARE(type.legality(domain::DeckFormat::Modern), domain::Legality::Legal);
        QCOMPARE(type.legality(domain::DeckFormat::Vintage), domain::Legality::Legal);
        QCOMPARE(type.legality(domain::DeckFormat::Legacy), domain::Legality::NotLegal);
        QCOMPARE(type.legality(domain::DeckFormat::Pauper), domain::Legality::Unknown);
        QCOMPARE(type.legality(domain::DeckFormat::Unlimited), domain::Legality::Legal);
        QCOMPARE(domain::deckFormatFromKey(domain::deckFormatKey(domain::DeckFormat::Commander)),
                 domain::DeckFormat::Commander);
    }

    void constructedRules()
    {
        const domain::DeckRules rules = domain::deckRules(domain::Game::Magic, domain::DeckFormat::Modern);
        QCOMPARE(rules.deckSize, 60);
        QVERIFY(!rules.exactSize);
        domain::DeckStats stats;
        const domain::DeckCardType spell =
            domain::classifyMagicCard(fields(QStringLiteral("Instant"), {QStringLiteral("U")},
                                             {{QStringLiteral("modern"), QStringLiteral("legal")}}));
        stats.add(spell, 61, domain::DeckFormat::Modern);
        // Mais de 60 é válido e o deck não fica "cheio"
        QVERIFY(stats.isValid(rules));
        QCOMPARE(domain::checkDeckAdd(stats, spell, 3, -1, rules), domain::DeckAddCheck::Ok);
        QCOMPARE(domain::checkDeckAdd(stats, spell, 4, -1, rules), domain::DeckAddCheck::CopyLimit);
        QVERIFY(!stats.isValid()); // regras do Pokémon: exatamente 60
    }

    void commanderIsSingletonWithHundredCards()
    {
        const domain::DeckRules rules = domain::deckRules(domain::Game::Magic, domain::DeckFormat::Commander);
        QCOMPARE(rules.deckSize, 100);
        QVERIFY(rules.exactSize);
        QCOMPARE(rules.maxCopies, 1);
        const domain::DeckCardType creature = domain::classifyMagicCard(fields(QStringLiteral("Creature"), {}));
        const domain::DeckCardType forest = domain::classifyMagicCard(fields(QStringLiteral("Basic Land — Forest"), {}));
        domain::DeckStats stats;
        QCOMPARE(domain::checkDeckAdd(stats, creature, 1, -1, rules), domain::DeckAddCheck::CopyLimit);
        QCOMPARE(domain::checkDeckAdd(stats, forest, 30, -1, rules), domain::DeckAddCheck::Ok);
        stats.add(forest, 100, domain::DeckFormat::Commander);
        QCOMPARE(domain::checkDeckAdd(stats, forest, 100, -1, rules), domain::DeckAddCheck::DeckFull);
        QCOMPARE(stats.basicLands, 100);
    }

    void pokemonRulesUnchanged()
    {
        const domain::DeckRules rules = domain::deckRules(domain::Game::Pokemon, domain::DeckFormat::Standard);
        QCOMPARE(rules.deckSize, domain::kDeckSize);
        QVERIFY(rules.exactSize);
        QVERIFY(rules.pokemonLimits);
        QCOMPARE(domain::gameElements(domain::Game::Pokemon).size(), 11);
        QCOMPARE(domain::gameElements(domain::Game::Magic).size(), 6);
    }

    void repositoryReadsMagicTypesFromAnyLanguage()
    {
        storage::Database db(QStringLiteral("tst_magic_decks"));
        QString error;
        QVERIFY2(db.open(QStringLiteral(":memory:"), &error), qPrintable(error));
        storage::CatalogRepository catalog(db.connection());

        domain::CardSet set;
        set.id = QStringLiteral("dmu");
        set.name = QStringLiteral("Dominaria United");
        set.totalCount = 2;
        for (const QString &language : {QStringLiteral("en"), QStringLiteral("pt")}) {
            set.language = language;
            domain::Card elf;
            elf.language = language;
            elf.id = QStringLiteral("dmu-1");
            elf.setId = set.id;
            elf.localId = QStringLiteral("1");
            elf.name = QStringLiteral("Elfo");
            elf.category = QStringLiteral("Criatura — Elfo");
            elf.detailLevel = domain::DetailFull;
            // Em português a Scryfall também manda type_line em inglês
            elf.sourceJson = scryfallJson(QStringLiteral("Creature — Elf"), {QStringLiteral("G")},
                                          language == u"en" ? QStringLiteral("legal") : QStringLiteral("not_legal"));
            QVERIFY(catalog.saveSetCards(set, {elf}));
            QVERIFY(catalog.saveCardDetails({elf}));
        }

        // Catálogo: acabamentos vêm de "finishes" da Scryfall
        catalog.setLanguagePriority({QStringLiteral("pt"), QStringLiteral("en")});
        const QList<domain::CatalogEntry> entries = catalog.loadCatalog();
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries.first().card.language, QStringLiteral("pt"));
        QCOMPARE(entries.first().card.variants, int(domain::VariantNormal));

        storage::DeckRepository decks(db.connection());
        decks.setGame(domain::Game::Magic);
        const domain::DeckCardTypes types = decks.loadCardTypes();
        QVERIFY(types.contains(QStringLiteral("dmu-1")));
        const domain::DeckCardType type = types.value(QStringLiteral("dmu-1"));
        QCOMPARE(type.kind, domain::DeckCardKind::Creature);
        QCOMPARE(type.elements, domain::elementBit(domain::ElementType::Green));
        // Legal em algum idioma = legal
        QCOMPARE(type.legality(domain::DeckFormat::Standard), domain::Legality::Legal);
        QCOMPARE(type.legality(domain::DeckFormat::Commander), domain::Legality::Legal);
        db.close();
    }
};

QTEST_GUILESS_MAIN(TestMagicDecks)
#include "tst_magic_decks.moc"
