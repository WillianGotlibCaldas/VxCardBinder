#include "domain/catalog.h"
#include "domain/deck.h"
#include "storage/catalog_repository.h"
#include "storage/database.h"
#include "storage/deck_repository.h"
#include "ui/card_list_model.h"
#include "ui/deck_card_proxy.h"
#include "ui/deck_contents.h"

#include <QDebug>
#include <QSqlError>
#include <QSqlQuery>
#include <QTest>

using namespace vx;

class TestDeckRepository : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        QString error;
        QVERIFY2(m_db.openInMemory(&error), qPrintable(error));
    }

    void cleanup() { m_db.close(); }

    // --- domínio -------------------------------------------------------

    static domain::DeckCardType classify(const QString &category, const QString &stage = {},
                                         const QString &trainerType = {}, const QString &energyType = {},
                                         const QString &rarity = {}, int standard = -1, int expanded = -1)
    {
        return domain::classifyDeckCard({category, stage, trainerType, energyType, rarity, standard, expanded});
    }

    static domain::DeckCardType make(domain::DeckCardKind kind)
    {
        domain::DeckCardType type;
        type.kind = kind;
        return type;
    }

    void classifiesInPortugueseAndEnglish()
    {
        using domain::DeckCardKind;
        using domain::PokemonStage;
        using domain::TrainerKind;
        QCOMPARE(classify(QStringLiteral("Pokémon")).kind, DeckCardKind::Pokemon);
        QCOMPARE(classify(QStringLiteral("Pokemon")).kind, DeckCardKind::Pokemon);

        // Estágios
        QCOMPARE(classify(QStringLiteral("Pokémon"), QStringLiteral("Básico")).stage, PokemonStage::Basic);
        QCOMPARE(classify(QStringLiteral("Pokemon"), QStringLiteral("Basic")).stage, PokemonStage::Basic);
        QCOMPARE(classify(QStringLiteral("Pokemon"), QStringLiteral("Baby")).stage, PokemonStage::Basic);
        QCOMPARE(classify(QStringLiteral("Pokémon"), QStringLiteral("Estágio 1")).stage, PokemonStage::Stage1);
        QCOMPARE(classify(QStringLiteral("Pokemon"), QStringLiteral("Stage2")).stage, PokemonStage::Stage2);
        QCOMPARE(classify(QStringLiteral("Pokémon"), QStringLiteral("V-ASTRO")).stage, PokemonStage::Other);
        QVERIFY(classify(QStringLiteral("Pokémon"), QStringLiteral("Básico")).isBasicPokemon());
        QVERIFY(!classify(QStringLiteral("Pokémon"), QStringLiteral("RESTAURADO")).isBasicPokemon());

        // Treinadores
        QCOMPARE(classify(QStringLiteral("Treinador"), {}, QStringLiteral("Apoiador")).trainer,
                 TrainerKind::Supporter);
        QCOMPARE(classify(QStringLiteral("Trainer"), {}, QStringLiteral("Tool")).trainer, TrainerKind::Tool);
        QVERIFY(classify(QStringLiteral("Treinador"), {}, QStringLiteral("Estádio")).isStadium());
        QVERIFY(classify(QStringLiteral("Trainer"), {}, QStringLiteral("Stadium")).isStadium());
        QCOMPARE(classify(QStringLiteral("Trainer"), {}, QStringLiteral("Technical Machine")).trainer,
                 TrainerKind::Item);
        QCOMPARE(classify(QStringLiteral("Treinador"), {}, QStringLiteral("Item")).trainer, TrainerKind::Item);

        // ACE SPEC e Radiante
        QVERIFY(classify(QStringLiteral("Treinador"), {}, QStringLiteral("Item"), {}, QStringLiteral("ACE SPEC Raro"))
                    .aceSpec);
        QVERIFY(classify(QStringLiteral("Energy"), {}, {}, QStringLiteral("Special"), QStringLiteral("ACE SPEC Rare"))
                    .aceSpec);
        QVERIFY(classify(QStringLiteral("Pokémon"), QStringLiteral("Básico"), {}, {}, QStringLiteral("Rara Radiante"))
                    .radiant);
        QVERIFY(classify(QStringLiteral("Pokemon"), QStringLiteral("Basic"), {}, {}, QStringLiteral("Radiant Rare"))
                    .radiant);

        // Energias
        const domain::DeckCardType basic = classify(QStringLiteral("Energia"), {}, {}, QStringLiteral("Normal"));
        QCOMPARE(basic.kind, DeckCardKind::Energy);
        QVERIFY(basic.basicEnergy);
        QVERIFY(!classify(QStringLiteral("Energia"), {}, {}, QStringLiteral("Especial")).basicEnergy);

        // Legalidade
        const domain::DeckCardType legal = classify(QStringLiteral("Pokémon"), {}, {}, {}, {}, 1, 1);
        QCOMPARE(legal.legality(domain::DeckFormat::Standard), domain::Legality::Legal);
        const domain::DeckCardType rotated = classify(QStringLiteral("Pokémon"), {}, {}, {}, {}, 0, 1);
        QCOMPARE(rotated.legality(domain::DeckFormat::Standard), domain::Legality::NotLegal);
        QCOMPARE(rotated.legality(domain::DeckFormat::Expanded), domain::Legality::Legal);
        QCOMPARE(rotated.legality(domain::DeckFormat::Unlimited), domain::Legality::Legal);
        QCOMPARE(classify(QStringLiteral("Pokémon")).legality(domain::DeckFormat::Standard),
                 domain::Legality::Unknown);

        QCOMPARE(classify({}).kind, DeckCardKind::Unknown);
    }

    void classifiesElementTypes()
    {
        using domain::ElementType;
        using domain::elementBit;
        auto withTypes = [](const QString &category, const QStringList &types, const QString &energyType = {},
                            const QString &name = {}) {
            domain::DeckCardFields fields;
            fields.category = category;
            fields.energyType = energyType;
            fields.types = types;
            fields.name = name;
            return domain::classifyDeckCard(fields);
        };
        QCOMPARE(withTypes(QStringLiteral("Pokemon"), {QStringLiteral("Fire")}).elements, elementBit(ElementType::Fire));
        QCOMPARE(withTypes(QStringLiteral("Pokémon"), {QStringLiteral("Água")}).elements, elementBit(ElementType::Water));
        QCOMPARE(withTypes(QStringLiteral("Pokemon"), {QStringLiteral("Grass"), QStringLiteral("Darkness")}).elements,
                 quint16(elementBit(ElementType::Grass) | elementBit(ElementType::Darkness)));
        // Energia básica sem "types": pelo nome
        QCOMPARE(withTypes(QStringLiteral("Energia"), {}, QStringLiteral("Normal"), QStringLiteral("Energia de Fogo"))
                     .elements,
                 elementBit(ElementType::Fire));
        QCOMPARE(withTypes(QStringLiteral("Energia"), {}, QStringLiteral("Normal"), QStringLiteral("Energia Psíquica"))
                     .elements,
                 elementBit(ElementType::Psychic));
        QCOMPARE(withTypes(QStringLiteral("Energy"), {}, QStringLiteral("Normal"), QStringLiteral("Basic Water Energy"))
                     .elements,
                 elementBit(ElementType::Water));
        // Energia especial não usa o nome; Treinador nunca tem tipo
        QCOMPARE(withTypes(QStringLiteral("Energy"), {}, QStringLiteral("Special"), QStringLiteral("Fire Energy Plus"))
                     .elements,
                 quint16(0));
        QCOMPARE(withTypes(QStringLiteral("Trainer"), {QStringLiteral("Fire")}).elements, quint16(0));

        // Outro idioma completa o tipo que faltava
        domain::DeckCardType pt = withTypes(QStringLiteral("Pokémon"), {});
        domain::mergeDeckCardType(pt, withTypes(QStringLiteral("Pokemon"), {QStringLiteral("Metal")}));
        QCOMPARE(pt.elements, elementBit(ElementType::Metal));
    }

    void collectionOrderFlipsSetsKeepsNumbers()
    {
        // Catálogo da mais antiga para a mais nova: s1 (1, 2), s2 (1, 2)
        QList<domain::CatalogEntry> entries;
        for (const char *id : {"s1-1", "s1-2", "s2-1", "s2-2"}) {
            domain::CatalogEntry entry;
            entry.card.language = QStringLiteral("pt");
            entry.card.id = QString::fromLatin1(id);
            entry.card.setId = entry.card.id.section(u'-', 0, 0);
            entry.card.localId = entry.card.id.section(u'-', 1);
            entry.card.name = entry.card.id;
            entry.card.variants = domain::VariantNormal;
            entries << entry;
        }
        ui::CardListModel model;
        model.setEntries(entries);
        ui::DeckContents contents;
        ui::DeckCardProxy proxy(ui::DeckCardProxy::Mode::Collection, &contents);
        proxy.setSourceModel(&model);
        proxy.setShowAllCards(true);

        auto ids = [&] {
            QStringList out;
            for (int row = 0; row < proxy.rowCount(); ++row)
                out << proxy.index(row, 0).data(ui::CardListModel::CardIdRole).toString();
            return out;
        };
        QCOMPARE(ids(), QStringList({"s1-1", "s1-2", "s2-1", "s2-2"}));
        proxy.setCollectionOrder(ui::DeckCardProxy::CollectionOrder::NewestFirst);
        QCOMPARE(ids(), QStringList({"s2-1", "s2-2", "s1-1", "s1-2"}));
        proxy.setCollectionOrder(ui::DeckCardProxy::CollectionOrder::OldestFirst);
        QCOMPARE(ids(), QStringList({"s1-1", "s1-2", "s2-1", "s2-2"}));
    }

    void mergeCompletesFromOtherLanguage()
    {
        domain::DeckCardType pt = classify(QStringLiteral("Pokémon"), {}, {}, {}, {}, 0, 0);
        const domain::DeckCardType en = classify(QStringLiteral("Pokemon"), QStringLiteral("Basic"), {}, {}, {}, 1, -1);
        domain::mergeDeckCardType(pt, en);
        QCOMPARE(pt.stage, domain::PokemonStage::Basic);
        QCOMPARE(pt.standard, domain::Legality::Legal);   // legal em algum idioma = legal
        QCOMPARE(pt.expanded, domain::Legality::NotLegal); // o outro não informou
    }

    void statsCountDetailsInsideGroups()
    {
        using domain::DeckFormat;
        domain::DeckStats stats;
        const auto basic = classify(QStringLiteral("Pokémon"), QStringLiteral("Básico"), {}, {}, {}, 1, 1);
        const auto stage1 = classify(QStringLiteral("Pokémon"), QStringLiteral("Estágio 1"), {}, {}, {}, 0, 1);
        const auto vstar = classify(QStringLiteral("Pokémon"), QStringLiteral("V-ASTRO"), {}, {}, {}, 1, 1);
        const auto radiant = classify(QStringLiteral("Pokémon"), QStringLiteral("Básico"), {}, {},
                                      QStringLiteral("Rara Radiante"), 1, 1);
        const auto supporter = classify(QStringLiteral("Treinador"), {}, QStringLiteral("Apoiador"), {}, {}, 1, 1);
        const auto item = classify(QStringLiteral("Treinador"), {}, QStringLiteral("Item"), {}, {}, 1, 1);
        const auto tool = classify(QStringLiteral("Treinador"), {}, QStringLiteral("Ferramenta"), {}, {}, 1, 1);
        const auto stadium = classify(QStringLiteral("Treinador"), {}, QStringLiteral("Estádio"), {}, {}, 1, 1);
        const auto aceSpec = classify(QStringLiteral("Treinador"), {}, QStringLiteral("Item"), {},
                                      QStringLiteral("ACE SPEC Raro"), 1, 1);
        const auto energy = classify(QStringLiteral("Energia"), {}, {}, QStringLiteral("Normal"), {}, 1, 1);
        const auto special = classify(QStringLiteral("Energia"), {}, {}, QStringLiteral("Especial"));

        stats.add(basic, 8, DeckFormat::Standard);
        stats.add(stage1, 3, DeckFormat::Standard); // fora do Padrão
        stats.add(vstar, 1, DeckFormat::Standard);
        stats.add(radiant, 1, DeckFormat::Standard);
        stats.add(supporter, 4, DeckFormat::Standard);
        stats.add(item, 6, DeckFormat::Standard);
        stats.add(tool, 2, DeckFormat::Standard);
        stats.add(stadium, 2, DeckFormat::Standard);
        stats.add(aceSpec, 1, DeckFormat::Standard);
        stats.add(energy, 10, DeckFormat::Standard);
        stats.add(special, 2, DeckFormat::Standard); // sem informação de formato
        stats.add({}, 1, DeckFormat::Standard);

        QCOMPARE(stats.total, 41);
        QCOMPARE(stats.pokemon, 13);
        QCOMPARE(stats.basicPokemon, 9);
        QCOMPARE(stats.stage1, 3);
        QCOMPARE(stats.stage2, 0);
        QCOMPARE(stats.otherStages, 1);
        QCOMPARE(stats.trainers, 15);
        QCOMPARE(stats.supporters, 4);
        QCOMPARE(stats.items, 7); // inclui o ACE SPEC (que é um Item)
        QCOMPARE(stats.tools, 2);
        QCOMPARE(stats.stadiums, 2);
        QCOMPARE(stats.energies, 12);
        QCOMPARE(stats.basicEnergies, 10);
        QCOMPARE(stats.specialEnergies, 2);
        QCOMPARE(stats.aceSpecs, 1);
        QCOMPARE(stats.radiants, 1);
        QCOMPARE(stats.unknown, 1);
        QCOMPARE(stats.notLegal, 3);
        QCOMPARE(stats.legalityUnknown, 3); // 2 especiais + 1 sem categoria
        QVERIFY(!stats.isValid());
    }

    void validDeckNeedsSixtyBasicAndLegalCards()
    {
        using domain::DeckFormat;
        const auto basic = classify(QStringLiteral("Pokémon"), QStringLiteral("Básico"), {}, {}, {}, 1, 1);
        const auto stage1 = classify(QStringLiteral("Pokémon"), QStringLiteral("Estágio 1"), {}, {}, {}, 1, 1);
        const auto energy = classify(QStringLiteral("Energia"), {}, {}, QStringLiteral("Normal"), {}, 1, 1);
        const auto rotated = classify(QStringLiteral("Treinador"), {}, QStringLiteral("Item"), {}, {}, 0, 1);

        domain::DeckStats ok;
        ok.add(basic, 4, DeckFormat::Standard);
        ok.add(energy, 56, DeckFormat::Standard);
        QVERIFY(ok.isValid());

        domain::DeckStats noBasic;
        noBasic.add(stage1, 4, DeckFormat::Standard);
        noBasic.add(energy, 56, DeckFormat::Standard);
        QVERIFY(!noBasic.isValid());

        domain::DeckStats short59;
        short59.add(basic, 4, DeckFormat::Standard);
        short59.add(energy, 55, DeckFormat::Standard);
        QVERIFY(!short59.isValid());

        // Carta que saiu do Padrão: inválido no Padrão, válido no Expandido
        domain::DeckStats standard;
        domain::DeckStats expanded;
        for (auto [stats, format] : {std::pair{&standard, DeckFormat::Standard},
                                     std::pair{&expanded, DeckFormat::Expanded}}) {
            stats->add(basic, 4, format);
            stats->add(rotated, 1, format);
            stats->add(energy, 55, format);
        }
        QVERIFY(!standard.isValid());
        QCOMPARE(standard.notLegal, 1);
        QVERIFY(expanded.isValid());
    }

    void addRules()
    {
        using domain::DeckAddCheck;
        const domain::DeckCardType pokemon = make(domain::DeckCardKind::Pokemon);
        domain::DeckCardType basicEnergy = make(domain::DeckCardKind::Energy);
        basicEnergy.basicEnergy = true;
        domain::DeckCardType aceSpec = make(domain::DeckCardKind::Trainer);
        aceSpec.aceSpec = true;
        domain::DeckCardType radiant = make(domain::DeckCardKind::Pokemon);
        radiant.radiant = true;

        domain::DeckStats stats;
        QCOMPARE(domain::checkDeckAdd(stats, pokemon, 3, -1), DeckAddCheck::Ok);
        QCOMPARE(domain::checkDeckAdd(stats, pokemon, 4, -1), DeckAddCheck::CopyLimit);
        QCOMPARE(domain::checkDeckAdd(stats, basicEnergy, 20, -1), DeckAddCheck::Ok);
        QCOMPARE(domain::checkDeckAdd(stats, pokemon, 0, 0), DeckAddCheck::NoCopiesLeft);
        QCOMPARE(domain::checkDeckAdd(stats, pokemon, 0, 1), DeckAddCheck::Ok);

        stats.add(aceSpec, 1);
        QCOMPARE(domain::checkDeckAdd(stats, aceSpec, 0, -1), DeckAddCheck::AceSpecLimit);
        stats.add(radiant, 1);
        QCOMPARE(domain::checkDeckAdd(stats, radiant, 0, -1), DeckAddCheck::RadiantLimit);

        stats.add(basicEnergy, domain::kDeckSize - 2);
        QCOMPARE(domain::checkDeckAdd(stats, basicEnergy, 0, -1), DeckAddCheck::DeckFull);
    }

    // --- DeckContents (estado do editor) --------------------------------

    void contentsLimitCopiesByNameAcrossVariants()
    {
        ui::DeckContents contents;
        contents.setCardTypes({{QStringLiteral("a-1"), make(domain::DeckCardKind::Pokemon)},
                               {QStringLiteral("b-7"), make(domain::DeckCardKind::Pokemon)}});
        const QString name = QStringLiteral("Pikachu");
        // Duas impressões diferentes do mesmo Pokémon, em acabamentos diferentes
        QCOMPARE(contents.add(QStringLiteral("a-1"), domain::VariantNormal, name, -1), domain::DeckAddCheck::Ok);
        QCOMPARE(contents.add(QStringLiteral("a-1"), domain::VariantHolo, name, -1), domain::DeckAddCheck::Ok);
        QCOMPARE(contents.add(QStringLiteral("b-7"), domain::VariantNormal, name, -1), domain::DeckAddCheck::Ok);
        QCOMPARE(contents.add(QStringLiteral("b-7"), domain::VariantNormal, QStringLiteral("pikachu"), -1),
                 domain::DeckAddCheck::Ok);
        QCOMPARE(contents.add(QStringLiteral("b-7"), domain::VariantNormal, name, -1),
                 domain::DeckAddCheck::CopyLimit);
        QCOMPARE(contents.stats().pokemon, 4);
        QCOMPARE(contents.quantity(QStringLiteral("b-7"), domain::VariantNormal), 2);

        QVERIFY(contents.remove(QStringLiteral("a-1"), domain::VariantHolo));
        QCOMPARE(contents.quantity(QStringLiteral("a-1"), domain::VariantHolo), 0);
        QCOMPARE(contents.position(QStringLiteral("b-7"), domain::VariantNormal), 1);
        QVERIFY(!contents.remove(QStringLiteral("a-1"), domain::VariantHolo));
    }

    // --- repositório ----------------------------------------------------

    void createListRenameDelete()
    {
        storage::DeckRepository repo(m_db.connection());
        QVERIFY(repo.listDecks().isEmpty());

        const qint64 first = repo.createDeck(QStringLiteral("Dragapult"));
        QVERIFY2(first > 0, qPrintable(repo.lastError()));
        const qint64 second = repo.createDeck(QStringLiteral("Gardevoir"));
        QVERIFY(second > first);

        QList<domain::DeckSummary> decks = repo.listDecks();
        QCOMPARE(decks.size(), 2);
        QCOMPARE(decks.first().id, second); // mais recente primeiro
        QCOMPARE(decks.first().cardCount, 0);

        // Formato: Padrão por padrão; muda e a cópia herda
        QCOMPARE(decks.first().format, domain::DeckFormat::Standard);
        QVERIFY(repo.setFormat(first, domain::DeckFormat::Expanded));
        const qint64 copy = repo.duplicateDeck(first, QStringLiteral("Cópia"));
        for (const domain::DeckSummary &deck : repo.listDecks()) {
            if (deck.id == first || deck.id == copy)
                QCOMPARE(deck.format, domain::DeckFormat::Expanded);
        }
        QVERIFY(repo.deleteDeck(copy));

        QVERIFY(repo.renameDeck(first, QStringLiteral("Dragapult ex")));
        QVERIFY(repo.deleteDeck(second));
        decks = repo.listDecks();
        QCOMPARE(decks.size(), 1);
        QCOMPARE(decks.first().name, QStringLiteral("Dragapult ex"));
    }

    void deckColorsStartEmptyAndAreCopied()
    {
        using domain::ElementType;
        storage::DeckRepository repo(m_db.connection());
        const qint64 deck = repo.createDeck(QStringLiteral("Elétrico e Psíquico"));
        QVERIFY(repo.listDecks().first().colors.isEmpty()); // deck novo: sem cor
        const QString updatedAt = repo.listDecks().first().updatedAt;

        QVERIFY2(repo.setColors(deck, {ElementType::Lightning, ElementType::Psychic}), qPrintable(repo.lastError()));
        domain::DeckSummary summary = repo.listDecks().first();
        QCOMPARE(summary.colors, (QList<ElementType>{ElementType::Lightning, ElementType::Psychic}));
        QCOMPARE(summary.updatedAt, updatedAt); // cor não muda a ordem da lista

        // Só as duas primeiras valem
        QVERIFY(repo.setColors(deck, {ElementType::Fire, ElementType::Water, ElementType::Grass}));
        QCOMPARE(repo.listDecks().first().colors, (QList<ElementType>{ElementType::Fire, ElementType::Water}));

        const qint64 copy = repo.duplicateDeck(deck, QStringLiteral("Cópia"));
        QVERIFY2(copy > 0, qPrintable(repo.lastError()));
        for (const domain::DeckSummary &item : repo.listDecks())
            QCOMPARE(item.colors, (QList<ElementType>{ElementType::Fire, ElementType::Water}));

        QVERIFY(repo.setColors(deck, {}));
        for (const domain::DeckSummary &item : repo.listDecks())
            QCOMPARE(item.colors.isEmpty(), item.id == deck);
    }

    void favoritesComeFirstAndDuplicateCopiesCards()
    {
        storage::DeckRepository repo(m_db.connection());
        const qint64 older = repo.createDeck(QStringLiteral("Antigo"));
        const qint64 newer = repo.createDeck(QStringLiteral("Novo"));
        QCOMPARE(repo.listDecks().first().id, newer);

        QVERIFY(repo.setFavorite(older, true));
        QList<domain::DeckSummary> decks = repo.listDecks();
        QCOMPARE(decks.first().id, older);
        QVERIFY(decks.first().favorite);
        QVERIFY(!decks.last().favorite);

        const QString key = domain::ownedKey(QStringLiteral("sv1-1"), domain::VariantNormal);
        QVERIFY(repo.saveCards(older, {{key, 3}}, {key}));
        const qint64 copy = repo.duplicateDeck(older, QStringLiteral("Antigo (cópia)"));
        QVERIFY2(copy > 0, qPrintable(repo.lastError()));
        QCOMPARE(repo.loadCards(copy), (domain::DeckQuantities{{key, 3}}));

        decks = repo.listDecks();
        QCOMPARE(decks.size(), 3);
        for (const domain::DeckSummary &deck : decks) {
            if (deck.id == copy) {
                QCOMPARE(deck.name, QStringLiteral("Antigo (cópia)"));
                QVERIFY(!deck.favorite); // a cópia não herda o favorito
                QCOMPARE(deck.coverCardId, QStringLiteral("sv1-1"));
                QCOMPARE(deck.cardCount, 3);
            }
        }

        // Mudar o original não mexe na cópia
        QVERIFY(repo.saveCards(older, {}, {}));
        QCOMPARE(repo.loadCards(copy).value(key), 3);

        QCOMPARE(repo.duplicateDeck(9999, QStringLiteral("x")), qint64(0));
    }

    void saveAndLoadCardsKeepsOrderAndCover()
    {
        storage::DeckRepository repo(m_db.connection());
        const qint64 deck = repo.createDeck(QStringLiteral("Teste"));

        const QString energy = domain::ownedKey(QStringLiteral("sve-1"), domain::VariantNormal);
        const QString pikachu = domain::ownedKey(QStringLiteral("sv8-57"), domain::VariantHolo);
        const domain::DeckQuantities cards{{energy, 10}, {pikachu, 3}};
        QVERIFY2(repo.saveCards(deck, cards, {pikachu, energy}), qPrintable(repo.lastError()));

        QStringList order;
        QCOMPARE(repo.loadCards(deck, &order), cards);
        QCOMPARE(order, (QStringList{pikachu, energy}));

        const domain::DeckSummary summary = repo.listDecks().first();
        QCOMPARE(summary.cardCount, 13);
        QCOMPARE(summary.coverCardId, QStringLiteral("sv8-57"));

        // Salvar de novo substitui tudo; deck vazio fica sem capa
        QVERIFY(repo.saveCards(deck, {}, {}));
        QVERIFY(repo.loadCards(deck).isEmpty());
        QVERIFY(repo.listDecks().first().coverCardId.isEmpty());

        // Excluir o deck apaga as cartas dele
        QVERIFY(repo.saveCards(deck, cards, {}));
        QVERIFY(repo.deleteDeck(deck));
        QSqlQuery count(m_db.connection());
        QVERIFY(count.exec(QStringLiteral("SELECT COUNT(*) FROM deck_cards")) && count.next());
        QCOMPARE(count.value(0).toInt(), 0);
    }

    void chosenCoverStaysWhileCardIsInDeck()
    {
        storage::DeckRepository repo(m_db.connection());
        const qint64 deck = repo.createDeck(QStringLiteral("Capa"));
        const QString energy = domain::ownedKey(QStringLiteral("sve-1"), domain::VariantNormal);
        const QString pikachu = domain::ownedKey(QStringLiteral("sv8-57"), domain::VariantHolo);
        const QString greninja = domain::ownedKey(QStringLiteral("swsh6-36"), domain::VariantNormal);
        auto summaryOf = [&repo](qint64 id) {
            for (const domain::DeckSummary &d : repo.listDecks()) {
                if (d.id == id)
                    return d;
            }
            return domain::DeckSummary{};
        };
        QVERIFY(repo.saveCards(deck, {{energy, 10}, {pikachu, 3}}, {pikachu, energy}));
        QVERIFY(!summaryOf(deck).coverManual);

        // Escolhida: fica mesmo com outra carta entrando antes
        QVERIFY2(repo.setCover(deck, QStringLiteral("sve-1")), qPrintable(repo.lastError()));
        QCOMPARE(summaryOf(deck).coverCardId, QStringLiteral("sve-1"));
        QVERIFY(summaryOf(deck).coverManual);
        QVERIFY(repo.saveCards(deck, {{greninja, 1}, {energy, 10}, {pikachu, 3}}, {greninja, pikachu, energy}));
        QCOMPARE(summaryOf(deck).coverCardId, QStringLiteral("sve-1"));

        // Duplicar copia a escolha
        const qint64 copy = repo.duplicateDeck(deck, QStringLiteral("Capa 2"));
        QVERIFY(copy > 0);
        QCOMPARE(summaryOf(copy).coverCardId, QStringLiteral("sve-1"));
        QVERIFY(summaryOf(copy).coverManual);

        // A carta saiu do deck: volta a ser automática (a primeira)
        QVERIFY(repo.saveCards(deck, {{greninja, 1}, {pikachu, 3}}, {greninja, pikachu}));
        QCOMPARE(summaryOf(deck).coverCardId, QStringLiteral("swsh6-36"));
        QVERIFY(!summaryOf(deck).coverManual);

        // Voltar para automática pelo setter
        QVERIFY(repo.setCover(deck, QStringLiteral("sv8-57")));
        QCOMPARE(summaryOf(deck).coverCardId, QStringLiteral("sv8-57"));
        QVERIFY(repo.setCover(deck, QString()));
        QCOMPARE(summaryOf(deck).coverCardId, QStringLiteral("swsh6-36"));
        QVERIFY(!summaryOf(deck).coverManual);
    }

    void cardTypesMergeLanguages()
    {
        storage::CatalogRepository catalog(m_db.connection());
        domain::CardSet set;
        set.language = QStringLiteral("pt");
        set.id = QStringLiteral("sv1");
        set.name = QStringLiteral("Escarlate e Violeta");
        QVERIFY2(catalog.upsertSets({set}), qPrintable(catalog.lastError()));
        set.language = QStringLiteral("en");
        QVERIFY2(catalog.upsertSets({set}), qPrintable(catalog.lastError()));

        auto insert = [this](const QString &language, const QString &id, const QString &category,
                             const QString &rarity, const QString &json) {
            QSqlQuery query(m_db.connection());
            query.prepare(QStringLiteral(
                "INSERT INTO cards (language, id, set_id, local_id, name, category, rarity, source_data)"
                " VALUES (?, ?, 'sv1', '1', 'x', ?, ?, ?)"));
            query.addBindValue(language);
            query.addBindValue(id);
            query.addBindValue(category.isEmpty() ? QVariant() : QVariant(category));
            query.addBindValue(rarity);
            query.addBindValue(json.isEmpty() ? QVariant() : QVariant(json));
            const bool ok = query.exec();
            if (!ok)
                qWarning() << query.lastError().text();
            return ok;
        };
        QVERIFY(insert(QStringLiteral("pt"), QStringLiteral("sv1-1"), QStringLiteral("Pokémon"), {}, {}));
        QVERIFY(insert(QStringLiteral("pt"), QStringLiteral("sv1-2"), QStringLiteral("Treinador"), {},
                       QStringLiteral("{\"trainerType\":\"Estádio\"}")));
        QVERIFY(insert(QStringLiteral("en"), QStringLiteral("sv1-3"), QStringLiteral("Trainer"),
                       QStringLiteral("ACE SPEC Rare"), QStringLiteral("{\"trainerType\":\"Item\"}")));
        QVERIFY(insert(QStringLiteral("pt"), QStringLiteral("sv1-4"), QStringLiteral("Energia"), {},
                       QStringLiteral("{\"energyType\":\"Normal\"}")));
        // Sem categoria em pt, com categoria em en: vale a de en
        QVERIFY(insert(QStringLiteral("pt"), QStringLiteral("sv1-5"), {}, {}, {}));
        QVERIFY(insert(QStringLiteral("en"), QStringLiteral("sv1-5"), QStringLiteral("Pokemon"), {}, {}));
        QVERIFY(insert(QStringLiteral("pt"), QStringLiteral("sv1-6"), QStringLiteral("Pokémon"), {},
                       QStringLiteral("{\"stage\":\"Básico\",\"legal\":{\"standard\":false,\"expanded\":true}}")));
        QVERIFY(insert(QStringLiteral("pt"), QStringLiteral("sv1-7"), QStringLiteral("Pokémon"), {},
                       QStringLiteral("{\"types\":[\"Fogo\"]}")));
        {
            // Energia básica: tipo pelo nome da carta
            QSqlQuery query(m_db.connection());
            QVERIFY(query.exec(QStringLiteral(
                "INSERT INTO cards (language, id, set_id, local_id, name, category, source_data)"
                " VALUES ('pt', 'sv1-8', 'sv1', '8', 'Energia de Água', 'Energia', '{\"energyType\":\"Normal\"}')")));
        }

        storage::DeckRepository repo(m_db.connection());
        const domain::DeckCardTypes types = repo.loadCardTypes();
        QVERIFY2(repo.lastError().isEmpty(), qPrintable(repo.lastError()));
        QCOMPARE(types.value(QStringLiteral("sv1-1")).kind, domain::DeckCardKind::Pokemon);
        QVERIFY(types.value(QStringLiteral("sv1-2")).isStadium());
        // Estágio e legalidade vêm do JSON
        QCOMPARE(types.value(QStringLiteral("sv1-6")).stage, domain::PokemonStage::Basic);
        QCOMPARE(types.value(QStringLiteral("sv1-6")).standard, domain::Legality::NotLegal);
        QCOMPARE(types.value(QStringLiteral("sv1-6")).expanded, domain::Legality::Legal);
        QVERIFY(types.value(QStringLiteral("sv1-3")).aceSpec);
        QVERIFY(types.value(QStringLiteral("sv1-4")).basicEnergy);
        QCOMPARE(types.value(QStringLiteral("sv1-5")).kind, domain::DeckCardKind::Pokemon);
        QCOMPARE(types.value(QStringLiteral("sv1-7")).elements, domain::elementBit(domain::ElementType::Fire));
        QCOMPARE(types.value(QStringLiteral("sv1-8")).elements, domain::elementBit(domain::ElementType::Water));
    }

    // Ataques, HP, recuo, fraqueza e sufixo do JSON do TCGdex; leitura por ids
    void loadsPokemonBattleFields()
    {
        domain::CardSet set;
        set.language = QStringLiteral("en");
        set.id = QStringLiteral("sv3");
        set.name = QStringLiteral("Obsidian Flames");
        storage::CatalogRepository catalog(m_db.connection());
        QVERIFY2(catalog.upsertSets({set}), qPrintable(catalog.lastError()));
        QSqlQuery query(m_db.connection());
        QVERIFY(query.exec(QStringLiteral(
            "INSERT INTO cards (language, id, set_id, local_id, name, category, source_data) VALUES "
            "('en', 'sv3-125', 'sv3', '125', 'Charizard ex', 'Pokemon', "
            "'{\"stage\":\"Stage2\",\"hp\":330,\"retreat\":2,\"suffix\":\"EX\",\"types\":[\"Darkness\"],"
            "\"weaknesses\":[{\"type\":\"Grass\",\"value\":\"×2\"}],"
            "\"attacks\":[{\"name\":\"Burning Darkness\",\"cost\":[\"Fire\",\"Fire\"],\"damage\":\"180+\"}]}')")));

        storage::DeckRepository repo(m_db.connection());
        const domain::DeckCardTypes some = repo.loadCardTypes(QStringList{QStringLiteral("sv3-125")});
        QCOMPARE(some.size(), 1);
        const domain::DeckCardType zard = some.value(QStringLiteral("sv3-125"));
        QCOMPARE(zard.hp, 330);
        QCOMPARE(zard.retreat, 2);
        QCOMPARE(zard.prizes, 2);
        QCOMPARE(zard.weakness, domain::elementBit(domain::ElementType::Grass));
        QCOMPARE(zard.attacks.size(), 1);
        QCOMPARE(zard.attacks.first().name, QStringLiteral("Burning Darkness"));
        QCOMPARE(zard.attacks.first().energyCount(), 2);
        QCOMPARE(zard.attacks.first().damage, 180);
        QVERIFY(zard.attacks.first().damagePlus);
        QVERIFY(repo.loadCardTypes(QStringList{}).isEmpty());
    }

private:
    storage::Database m_db{QStringLiteral("tst_deck_repository")};
};

QTEST_GUILESS_MAIN(TestDeckRepository)
#include "tst_deck_repository.moc"
