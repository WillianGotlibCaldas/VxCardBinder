#include "analysis/deck_analysis.h"
#include "analysis/deck_recommender.h"
#include "analysis/goldfish.h"
#include "domain/card_tags.h"
#include "domain/deck.h"

#include <QTest>

#include <cmath>

using namespace vx;
using domain::CardTag;
using domain::DeckCardKind;
using domain::ElementType;

namespace {

domain::DeckCardType magicCard(DeckCardKind kind, int manaValue, quint16 colors, quint32 tags = 0,
                               quint16 produced = 0)
{
    domain::DeckCardType t;
    t.kind = kind;
    t.manaValue = manaValue;
    t.elements = colors ? colors : domain::elementBit(ElementType::Colorless);
    t.tags = tags;
    t.producedMana = produced;
    t.standard = domain::Legality::Legal;
    return t;
}

domain::DeckCardType land(quint16 produced, bool basic = true)
{
    domain::DeckCardType t = magicCard(DeckCardKind::Land, 0, 0, 0, produced);
    t.basicEnergy = basic;
    return t;
}

domain::DeckCardType pokemon(domain::PokemonStage stage, quint16 element, int attackCost, quint16 attackElements,
                             const QString &evolvesFrom = {})
{
    domain::DeckCardType t;
    t.kind = DeckCardKind::Pokemon;
    t.stage = stage;
    t.elements = element;
    t.attackCost = attackCost;
    t.attackElements = attackElements;
    t.evolvesFrom = evolvesFrom;
    t.standard = domain::Legality::Legal;
    return t;
}

domain::DeckCardType trainer(domain::TrainerKind kind, quint32 tags)
{
    domain::DeckCardType t;
    t.kind = DeckCardKind::Trainer;
    t.trainer = kind;
    t.tags = tags;
    t.standard = domain::Legality::Legal;
    return t;
}

domain::DeckCardType energy(quint16 element)
{
    domain::DeckCardType t;
    t.kind = DeckCardKind::Energy;
    t.basicEnergy = true;
    t.elements = element;
    t.standard = domain::Legality::Legal;
    return t;
}

const quint16 kRed = domain::elementBit(ElementType::Red);
const quint16 kBlue = domain::elementBit(ElementType::Blue);
const quint16 kFire = domain::elementBit(ElementType::Fire);
const quint16 kWater = domain::elementBit(ElementType::Water);

bool hasFinding(const analysis::DeckAnalysis &a, const QString &text)
{
    for (const analysis::Finding &f : a.findings) {
        if (f.title.contains(text) || f.detail.contains(text))
            return true;
    }
    return false;
}

// Deck vermelho de 60: Montanhas e mágicas de custo 1 a 4
QList<analysis::DeckEntry> redDeck(int lands = 24)
{
    QList<analysis::DeckEntry> deck;
    deck << analysis::DeckEntry{QStringLiteral("m"), QStringLiteral("Mountain"), lands, land(kRed)};
    const int spells = 60 - lands;
    for (int i = 0; i < spells; ++i) {
        const quint32 tags = i < 6 ? domain::cardTagBit(CardTag::Removal) : 0;
        deck << analysis::DeckEntry{QStringLiteral("s%1").arg(i), QStringLiteral("Spell %1").arg(i), 1,
                                    magicCard(i % 3 == 0 ? DeckCardKind::Instant : DeckCardKind::Creature,
                                              1 + i % 4, kRed, tags)};
    }
    return deck;
}

// Deck Pokémon de 60: Charmander/Charmeleon/Charizard, Apoiadores, Energias
QList<analysis::DeckEntry> fireDeck(bool withCharmeleon = true, bool withFireEnergy = true)
{
    using domain::PokemonStage;
    using domain::TrainerKind;
    QList<analysis::DeckEntry> deck;
    deck << analysis::DeckEntry{QStringLiteral("c1"), QStringLiteral("Charmander"), 4,
                                pokemon(PokemonStage::Basic, kFire, 1, kFire)};
    if (withCharmeleon)
        deck << analysis::DeckEntry{QStringLiteral("c2"), QStringLiteral("Charmeleon"), 3,
                                    pokemon(PokemonStage::Stage1, kFire, 2, kFire, QStringLiteral("charmander"))};
    deck << analysis::DeckEntry{QStringLiteral("c3"), QStringLiteral("Charizard"), 3,
                                pokemon(PokemonStage::Stage2, kFire, 3, kFire, QStringLiteral("charmeleon"))};
    deck << analysis::DeckEntry{QStringLiteral("p1"), QStringLiteral("Vulpix"), 6,
                                pokemon(PokemonStage::Basic, kFire, 1, kFire)};
    deck << analysis::DeckEntry{QStringLiteral("t1"), QStringLiteral("Professor"), 4,
                                trainer(TrainerKind::Supporter, domain::cardTagBit(CardTag::Draw))};
    deck << analysis::DeckEntry{QStringLiteral("t2"), QStringLiteral("Iono"), 4,
                                trainer(TrainerKind::Supporter, domain::cardTagBit(CardTag::Draw))};
    deck << analysis::DeckEntry{QStringLiteral("t3"), QStringLiteral("Ultra Ball"), 4,
                                trainer(TrainerKind::Item, domain::cardTagBit(CardTag::Search))};
    deck << analysis::DeckEntry{QStringLiteral("t4"), QStringLiteral("Switch"), 2,
                                trainer(TrainerKind::Item, domain::cardTagBit(CardTag::Switch))};
    const int used = 4 + (withCharmeleon ? 3 : 0) + 3 + 6 + 4 + 4 + 4 + 2;
    deck << analysis::DeckEntry{QStringLiteral("e1"), withFireEnergy ? QStringLiteral("Fire Energy")
                                                                     : QStringLiteral("Water Energy"),
                                60 - used - 10, energy(withFireEnergy ? kFire : kWater)};
    deck << analysis::DeckEntry{QStringLiteral("t5"), QStringLiteral("Pokégear"), 10, trainer(TrainerKind::Item, 0)};
    return deck;
}

} // namespace

class TestDeckAnalysis : public QObject
{
    Q_OBJECT

private slots:
    void detectsTagsInEnglishAndPortuguese()
    {
        using domain::detectCardTags;
        QVERIFY(domain::hasCardTag(detectCardTags(QStringLiteral("Draw two cards.")), CardTag::Draw));
        QVERIFY(domain::hasCardTag(detectCardTags(QStringLiteral("Compre 3 cartas.")), CardTag::Draw));
        QVERIFY(domain::hasCardTag(detectCardTags(QStringLiteral("Destroy target creature.")), CardTag::Removal));
        QVERIFY(domain::hasCardTag(detectCardTags(QStringLiteral("Counter target spell.")), CardTag::Counter));
        QVERIFY(domain::hasCardTag(detectCardTags(QStringLiteral("{T}: Add {G}.")), CardTag::Ramp));
        QVERIFY(domain::hasCardTag(detectCardTags(QStringLiteral("Create a 1/1 white Soldier creature token.")),
                                   CardTag::Token));
        QVERIFY(domain::hasCardTag(
            detectCardTags(QStringLiteral("Procure em seu baralho por até 2 Pokémon Básicos.")), CardTag::Search));
        QVERIFY(domain::hasCardTag(detectCardTags(QStringLiteral("Troque o seu Pokémon Ativo por 1 do seu Banco.")),
                                   CardTag::Switch));
        QVERIFY(domain::hasCardTag(
            detectCardTags(QStringLiteral("Ligue 1 Energia básica da sua pilha de descarte a 1 dos seus Pokémon.")),
            CardTag::Ramp));
        QCOMPARE(detectCardTags(QString()), quint32(0));
        QCOMPARE(detectCardTags(QStringLiteral("Flying")), quint32(0));
    }

    void classifiesAnalysisFields()
    {
        domain::MagicCardFields fields;
        fields.typeLine = QStringLiteral("Creature — Elf Druid");
        fields.colors = {QStringLiteral("G")};
        fields.oracleText = QStringLiteral("{T}: Add {G}.");
        fields.manaValue = 1;
        fields.producedMana = {QStringLiteral("G")};
        const domain::DeckCardType elf = domain::classifyMagicCard(fields);
        QCOMPARE(elf.manaValue, 1);
        QCOMPARE(elf.producedMana, domain::elementBit(ElementType::Green));
        QCOMPARE(elf.subtypes, QStringList({QStringLiteral("Elf"), QStringLiteral("Druid")}));
        QVERIFY(domain::hasCardTag(elf.tags, CardTag::Ramp));

        domain::DeckCardFields pk;
        pk.category = QStringLiteral("Pokemon");
        pk.stage = QStringLiteral("Stage1");
        pk.types = {QStringLiteral("Grass")};
        pk.evolveFrom = QStringLiteral("Sprigatito");
        pk.attackCosts = {{QStringLiteral("Grass"), QStringLiteral("Colorless")}, {QStringLiteral("Grass")}};
        const domain::DeckCardType floragato = domain::classifyDeckCard(pk);
        QCOMPARE(floragato.evolvesFrom, QStringLiteral("sprigatito"));
        QCOMPARE(floragato.attackCost, 1);
        QCOMPARE(floragato.attackElements, domain::elementBit(ElementType::Grass));
    }

    void hypergeometricMatchesKnownValues()
    {
        // 60 cartas, 4 cópias, 7 na mão: ~39,95% de ter pelo menos uma
        QVERIFY(std::abs(analysis::hypergeometricAtLeast(60, 4, 7, 1) - 0.3995) < 0.001);
        // Sem cartas boas, nunca; sem exigência, sempre
        QCOMPARE(analysis::hypergeometricAtLeast(60, 0, 7, 1), 0.0);
        QCOMPARE(analysis::hypergeometricAtLeast(60, 10, 7, 0), 1.0);
        // Soma de todas as faixas = 1
        QVERIFY(std::abs(analysis::hypergeometricBetween(60, 24, 7, 0, 7) - 1.0) < 1e-9);
    }

    void magicLandCountAndCurve()
    {
        const domain::DeckRules rules = domain::deckRules(domain::Game::Magic, domain::DeckFormat::Standard);
        const analysis::DeckAnalysis good = analysis::analyzeDeck(redDeck(24), domain::Game::Magic, rules);
        QCOMPARE(good.total, 60);
        QCOMPARE(good.lands, 24);
        QCOMPARE(good.spells, 36);
        QCOMPARE(good.manaCurve[1] + good.manaCurve[2] + good.manaCurve[3] + good.manaCurve[4], 36);
        QCOMPARE(good.colorSources[analysis::Red], 24);
        QVERIFY(hasFinding(good, QStringLiteral("Quantidade de terrenos adequada")));
        QVERIFY(!good.scores.isEmpty());
        QVERIFY(good.overall > 0 && good.overall <= 100);

        const analysis::DeckAnalysis few = analysis::analyzeDeck(redDeck(14), domain::Game::Magic, rules);
        QVERIFY(hasFinding(few, QStringLiteral("Poucos terrenos")));
        QVERIFY(few.probabilities.first().value < good.probabilities.first().value);

        // Mágica azul sem fonte de azul
        QList<analysis::DeckEntry> splash = redDeck(24);
        splash << analysis::DeckEntry{QStringLiteral("b"), QStringLiteral("Blue Spell"), 4,
                                      magicCard(DeckCardKind::Sorcery, 2, kBlue)};
        const analysis::DeckAnalysis noBlue = analysis::analyzeDeck(splash, domain::Game::Magic, rules);
        QVERIFY(hasFinding(noBlue, QStringLiteral("Nenhuma fonte de mana Azul")));
    }

    void magicCurveStatistics()
    {
        // 4 criaturas de 1, 2 feitiços de 3, 1 criatura de 8 (7+), 3 terrenos
        const domain::DeckRules rules = domain::deckRules(domain::Game::Magic, domain::DeckFormat::Standard);
        const QList<analysis::DeckEntry> entries{
            {QStringLiteral("c1"), QStringLiteral("One Drop"), 4, magicCard(DeckCardKind::Creature, 1, kRed)},
            {QStringLiteral("s3"), QStringLiteral("Three Spell"), 2, magicCard(DeckCardKind::Sorcery, 3, kRed)},
            {QStringLiteral("c8"), QStringLiteral("Big One"), 1, magicCard(DeckCardKind::Creature, 8, kRed)},
            {QStringLiteral("m"), QStringLiteral("Mountain"), 3, land(kRed)}};
        const analysis::DeckAnalysis a = analysis::analyzeDeck(entries, domain::Game::Magic, rules);
        QCOMPARE(a.totalManaValue, 4 * 1 + 2 * 3 + 8);
        QCOMPARE(a.averageManaValue, 18.0 / 7);
        QCOMPARE(a.averageManaValueWithLands, 18.0 / 10);
        QCOMPARE(a.medianManaValue, 1.0); // 1 1 1 1 3 3 8
        QCOMPARE(a.creatureCurve[1], 4);
        QCOMPARE(a.creatureCurve[3], 0);
        QCOMPARE(a.creatureCurve[7], 1);
        QCOMPARE(a.manaCurve[3], 2);

        // Quantidade par: média dos dois do meio
        const QList<analysis::DeckEntry> even{
            {QStringLiteral("c1"), QStringLiteral("One Drop"), 1, magicCard(DeckCardKind::Creature, 1, kRed)},
            {QStringLiteral("s2"), QStringLiteral("Two Spell"), 1, magicCard(DeckCardKind::Instant, 2, kRed)}};
        QCOMPARE(analysis::analyzeDeck(even, domain::Game::Magic, rules).medianManaValue, 1.5);
    }

    void pokemonEnergyAndAttackers()
    {
        // Campos como vêm da fonte: ataques, HP, recuo, fraqueza e sufixo
        auto card = [](const QString &name, const QString &stage, const QString &from, int hp, int retreat,
                       const QList<QStringList> &costs, const QStringList &damages, const QString &weakness) {
            domain::DeckCardFields f;
            f.category = QStringLiteral("Pokemon");
            f.stage = stage;
            f.name = name;
            f.evolveFrom = from;
            f.types = {QStringLiteral("Fire")};
            f.hp = hp;
            f.retreat = retreat;
            f.attackCosts = costs;
            f.attackDamages = damages;
            for (qsizetype i = 0; i < costs.size(); ++i)
                f.attackNames << QStringLiteral("Ataque %1").arg(i + 1);
            f.weaknesses = {weakness};
            return domain::classifyDeckCard(f);
        };
        const QStringList fire1{QStringLiteral("Fire")};
        const QStringList fire3{QStringLiteral("Fire"), QStringLiteral("Fire"), QStringLiteral("Colorless")};
        const domain::DeckCardType charmander =
            card(QStringLiteral("Charmander"), QStringLiteral("Basic"), {}, 70, 1, {fire1}, {QStringLiteral("20")},
                 QStringLiteral("Water"));
        const domain::DeckCardType charmeleon =
            card(QStringLiteral("Charmeleon"), QStringLiteral("Stage1"), QStringLiteral("Charmander"), 100, 2,
                 {fire1}, {QStringLiteral("50")}, QStringLiteral("Water"));
        // Dois ataques: o principal é o de maior dano (180+, 3 Energias)
        const domain::DeckCardType charizard =
            card(QStringLiteral("Charizard ex"), QStringLiteral("Stage2"), QStringLiteral("Charmeleon"), 330, 2,
                 {fire1, fire3}, {QStringLiteral("30"), QStringLiteral("180+")}, QStringLiteral("Water"));
        QCOMPARE(charizard.prizes, 2);
        QCOMPARE(charizard.attacks.size(), 2);
        QCOMPARE(charizard.attacks.at(1).damage, 180);
        QVERIFY(charizard.attacks.at(1).damagePlus);
        QCOMPARE(charizard.weakness, kWater);
        QCOMPARE(charmander.prizes, 1);

        domain::DeckCardType energy;
        energy.kind = DeckCardKind::Energy;
        energy.basicEnergy = true;
        energy.elements = kFire;
        const QList<analysis::DeckEntry> entries{
            {QStringLiteral("a"), QStringLiteral("Charmander"), 4, charmander},
            {QStringLiteral("b"), QStringLiteral("Charmeleon"), 3, charmeleon},
            {QStringLiteral("c"), QStringLiteral("Charizard ex"), 2, charizard},
            {QStringLiteral("e"), QStringLiteral("Fire Energy"), 10, energy}};
        const domain::DeckRules rules = domain::deckRules(domain::Game::Pokemon, domain::DeckFormat::Standard);
        const analysis::DeckAnalysis a = analysis::analyzeDeck(entries, domain::Game::Pokemon, rules);

        QCOMPARE(a.attackers.size(), 3);
        QCOMPARE(a.attackerCopies, 9);
        QCOMPARE(a.attackCostCurve[1], 7);
        QCOMPARE(a.attackCostCurve[3], 2);
        QCOMPARE(a.averageAttackCost, (7 * 1 + 2 * 3) / 9.0);
        QCOMPARE(a.energyDemand[int(ElementType::Fire)], 7 + 2 * 2);
        QCOMPARE(a.energyDemand[int(ElementType::Colorless)], 2);
        QCOMPARE(a.energySupply[int(ElementType::Fire)], 10);
        QVERIFY(a.energyByTurn[0] > a.energyByTurn[3]); // mais Energias pedidas, menor a chance

        const analysis::Attacker &zard = a.attackers.last(); // ordenados por custo
        QCOMPARE(zard.name, QStringLiteral("Charizard ex"));
        QCOMPARE(zard.cost, 3);
        QCOMPARE(zard.damage, 180);
        QCOMPARE(zard.firstTurn, 3); // Estágio 2 sem Doce Raro
        QCOMPARE(zard.hitsToKnockOut(330), 2);
        QCOMPARE(a.attackers.first().firstTurn, 2); // ninguém ataca no 1º turno jogando primeiro

        QCOMPARE(a.multiPrizeCopies, 2);
        QCOMPARE(a.minKnockouts, 4); // 2 + 2 + 1 + 1
        QCOMPARE(a.weaknessCount[int(ElementType::Water)], 9);
        QVERIFY(hasFinding(a, QStringLiteral("Fraqueza compartilhada: Água")));
        QCOMPARE(a.averageRetreat, (4 * 1 + 3 * 2 + 2 * 2) / 9.0);
        QCOMPARE(a.averageBasicHp, 70.0);
        QCOMPARE(a.evolutionLines.size(), 1);
        QCOMPARE(a.evolutionLines.first().basics, 4);
        QCOMPARE(a.evolutionLines.first().stage1, 3);
        QCOMPARE(a.evolutionLines.first().stage2, 2);
    }

    void attackDamageText()
    {
        int damage = 0;
        bool plus = false;
        domain::parseAttackDamage(QStringLiteral("120"), &damage, &plus);
        QCOMPARE(damage, 120);
        QVERIFY(!plus);
        domain::parseAttackDamage(QStringLiteral("30×"), &damage, &plus);
        QCOMPARE(damage, 30);
        QVERIFY(plus);
        domain::parseAttackDamage(QString(), &damage, &plus);
        QCOMPARE(damage, 0);
        QCOMPARE(domain::pokemonPrizes(QStringLiteral("Mewtwo VMAX"), QStringLiteral("VMAX"), {}), 3);
        QCOMPARE(domain::pokemonPrizes(QStringLiteral("Arceus VSTAR"), QStringLiteral("VSTAR"), {}), 2);
        QCOMPARE(domain::pokemonPrizes(QStringLiteral("Pikachu"), QStringLiteral("Basic"), {}), 1);
    }

    void pokemonEvolutionAndEnergy()
    {
        const domain::DeckRules rules = domain::deckRules(domain::Game::Pokemon, domain::DeckFormat::Standard);
        const analysis::DeckAnalysis ok = analysis::analyzeDeck(fireDeck(), domain::Game::Pokemon, rules);
        QCOMPARE(ok.total, 60);
        QCOMPARE(ok.basics, 10);
        QVERIFY(ok.brokenLines.isEmpty());
        QVERIFY(ok.missingEnergy.isEmpty());

        const analysis::DeckAnalysis broken = analysis::analyzeDeck(fireDeck(false), domain::Game::Pokemon, rules);
        QCOMPARE(broken.brokenLines.size(), 1);
        QVERIFY(broken.brokenLines.first().contains(QStringLiteral("Charmeleon")));

        const analysis::DeckAnalysis water = analysis::analyzeDeck(fireDeck(true, false), domain::Game::Pokemon, rules);
        QCOMPARE(water.missingEnergy, QList<ElementType>{ElementType::Fire});
        QVERIFY(hasFinding(water, QStringLiteral("Sem Energia de Fogo")));
    }

    void goldfishIsDeterministicAndSensible()
    {
        const auto magic = analysis::simulateGoldfish(redDeck(24), domain::Game::Magic, 1000, 7);
        const auto again = analysis::simulateGoldfish(redDeck(24), domain::Game::Magic, 1000, 7);
        QCOMPARE(magic.games, 1000);
        QCOMPARE(magic.screwRate, again.screwRate);
        QCOMPARE(magic.landsInPlay.size(), 7);
        // Terrenos em jogo crescem turno a turno
        QVERIFY(magic.landsInPlay.at(3) > magic.landsInPlay.at(0));
        const auto starved = analysis::simulateGoldfish(redDeck(12), domain::Game::Magic, 1000, 7);
        QVERIFY(starved.screwRate > magic.screwRate);

        const auto pk = analysis::simulateGoldfish(fireDeck(), domain::Game::Pokemon, 1000, 7);
        QCOMPARE(pk.attackReady.size(), 7);
        // Quem joga segundo já pode atacar no turno 1; quem começa, só no 2
        QVERIFY2(pk.firstAttackTurn >= 1.0 && pk.firstAttackTurn <= 3.0,
                 qPrintable(QString::number(pk.firstAttackTurn)));
        QVERIFY2(pk.attackReady.last() > 0.8, qPrintable(QString::number(pk.attackReady.last())));
        QVERIFY(pk.stage2ByTurn4 >= 0);
        // Sem Energia de Fogo, quase nunca ataca
        const auto water = analysis::simulateGoldfish(fireDeck(true, false), domain::Game::Pokemon, 1000, 7);
        QVERIFY(water.neverAttackedRate > 0.9);
    }

    void recommendsWhatTheDeckMisses()
    {
        using domain::PokemonStage;
        const domain::DeckRules rules = domain::deckRules(domain::Game::Pokemon, domain::DeckFormat::Standard);
        const QList<analysis::DeckEntry> deck = fireDeck(false, false); // sem Charmeleon e sem Energia de Fogo
        const analysis::DeckAnalysis a = analysis::analyzeDeck(deck, domain::Game::Pokemon, rules);

        const domain::DeckCardType charmeleon =
            pokemon(PokemonStage::Stage1, kFire, 2, kFire, QStringLiteral("charmander"));
        const domain::DeckCardType fireEnergy = energy(kFire);
        domain::DeckCardType banned = trainer(domain::TrainerKind::Item, domain::cardTagBit(CardTag::Search));
        banned.standard = domain::Legality::NotLegal;
        const domain::DeckCardType squirtle = pokemon(PokemonStage::Basic, kWater, 1, kWater);
        const QList<analysis::Candidate> pool = {
            {QStringLiteral("x1"), 0, QStringLiteral("Charmeleon"), 0, &charmeleon},
            {QStringLiteral("x2"), 0, QStringLiteral("Fire Energy"), 9, &fireEnergy},
            {QStringLiteral("x3"), 0, QStringLiteral("Banned Ball"), 1, &banned},
            {QStringLiteral("x4"), 0, QStringLiteral("Squirtle"), 1, &squirtle},
        };
        analysis::RecommendOptions options;
        options.game = domain::Game::Pokemon;
        const QList<analysis::Suggestion> list = analysis::recommendCards(deck, a, pool, {}, options);
        QStringList names;
        for (const analysis::Suggestion &s : list)
            names << s.name;
        QVERIFY2(names.contains(QStringLiteral("Charmeleon")), qPrintable(names.join(u',')));
        QVERIFY(names.contains(QStringLiteral("Fire Energy")));
        QVERIFY(!names.contains(QStringLiteral("Banned Ball"))); // fora do formato
        QVERIFY(!names.contains(QStringLiteral("Squirtle")));    // tipo fora do deck

        // Só cartas que tenho: Charmeleon (0 cópias) sai
        options.onlyOwned = true;
        const QList<analysis::Suggestion> owned = analysis::recommendCards(deck, a, pool, {}, options);
        QVERIFY(!owned.isEmpty());
        for (const analysis::Suggestion &s : owned)
            QVERIFY(s.owned > 0);
    }

    void recommendsByCoOccurrenceAndGaps()
    {
        const domain::DeckRules rules = domain::deckRules(domain::Game::Magic, domain::DeckFormat::Standard);
        // Deck vermelho sem remoção nenhuma
        QList<analysis::DeckEntry> deck;
        deck << analysis::DeckEntry{QStringLiteral("m"), QStringLiteral("Mountain"), 24, land(kRed)};
        deck << analysis::DeckEntry{QStringLiteral("g"), QStringLiteral("Goblin"), 36,
                                    magicCard(DeckCardKind::Creature, 2, kRed)};
        const analysis::DeckAnalysis a = analysis::analyzeDeck(deck, domain::Game::Magic, rules);

        const domain::DeckCardType bolt =
            magicCard(DeckCardKind::Instant, 1, kRed, domain::cardTagBit(CardTag::Removal));
        const domain::DeckCardType blue =
            magicCard(DeckCardKind::Instant, 1, kBlue, domain::cardTagBit(CardTag::Removal));
        const domain::DeckCardType guide = magicCard(DeckCardKind::Creature, 1, kRed);
        const QList<analysis::Candidate> pool = {
            {QStringLiteral("b"), 0, QStringLiteral("Lightning Bolt"), 0, &bolt},
            {QStringLiteral("u"), 0, QStringLiteral("Blue Removal"), 0, &blue},
            {QStringLiteral("k"), 0, QStringLiteral("Goblin Guide"), 0, &guide},
        };
        analysis::CoOccurrence co;
        co.addDeck({QStringLiteral("Goblin"), QStringLiteral("Goblin Guide")});
        co.addDeck({QStringLiteral("goblin"), QStringLiteral("GOBLIN GUIDE")}); // caixa não importa
        QCOMPARE(co.together(QStringLiteral("Goblin Guide"), QStringLiteral("Goblin")), 2);

        analysis::RecommendOptions options;
        options.game = domain::Game::Magic;
        const QList<analysis::Suggestion> list = analysis::recommendCards(deck, a, pool, co, options);
        QStringList names;
        for (const analysis::Suggestion &s : list)
            names << s.name;
        QVERIFY2(names.contains(QStringLiteral("Lightning Bolt")), qPrintable(names.join(u',')));
        QVERIFY(!names.contains(QStringLiteral("Blue Removal"))); // cor fora do deck
        QVERIFY(names.contains(QStringLiteral("Goblin Guide")));
        for (const analysis::Suggestion &s : list) {
            if (s.name == QLatin1String("Goblin Guide"))
                QVERIFY(s.reasons.join(u' ').contains(QStringLiteral("2 deck(s)")));
        }
    }
};

QTEST_GUILESS_MAIN(TestDeckAnalysis)
#include "tst_deck_analysis.moc"
