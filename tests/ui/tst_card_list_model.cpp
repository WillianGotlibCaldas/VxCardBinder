#include "ui/card_filter_proxy.h"
#include "ui/card_list_model.h"
#include "ui/rarity_symbol.h"

#include <QSignalSpy>
#include <QTest>

using vx::ui::CardListModel;

namespace {

vx::domain::CatalogEntry makeEntry(const QString &language, const QString &id)
{
    vx::domain::CatalogEntry entry;
    entry.card.language = language;
    entry.card.id = id;
    entry.card.setId = QStringLiteral("X1");
    entry.card.localId = QStringLiteral("001");
    entry.setName = QStringLiteral("Coleção");
    entry.setOfficialCount = 10;
    return entry;
}

} // namespace

class TestCardListModel : public QObject
{
    Q_OBJECT

private slots:
    void formatNumber()
    {
        QCOMPARE(CardListModel::formatNumber(QStringLiteral("001"), 226), QStringLiteral("001/226"));
        QCOMPARE(CardListModel::formatNumber(QStringLiteral("001"), 69), QStringLiteral("001/069"));
        QCOMPARE(CardListModel::formatNumber(QStringLiteral("1"), 102), QStringLiteral("1/102"));
        QCOMPARE(CardListModel::formatNumber(QStringLiteral("007"), 0), QStringLiteral("007"));
    }

    void applyRarityOnlyTouchesLanguage()
    {
        CardListModel model;
        model.setEntries({makeEntry(QStringLiteral("pt"), QStringLiteral("X1-001")),
                          makeEntry(QStringLiteral("en"), QStringLiteral("X1-001"))});
        QSignalSpy spy(&model, &CardListModel::dataChanged);

        model.applyRarity(QStringLiteral("pt"), QStringLiteral("Rara"), {QStringLiteral("X1-001")});

        QCOMPARE(spy.count(), 1);
        QCOMPARE(model.index(0).data(CardListModel::RarityRole).toString(), QStringLiteral("Rara"));
        QVERIFY(model.index(0).data(CardListModel::DetailsLoadedRole).toBool());
        QVERIFY(model.index(1).data(CardListModel::RarityRole).toString().isEmpty());
        QVERIFY(!model.index(1).data(CardListModel::DetailsLoadedRole).toBool());
        QCOMPARE(model.index(0).data(CardListModel::SetKeyRole).toString(), QStringLiteral("X1"));
        QCOMPARE(model.index(1).data(CardListModel::LanguageRole).toString(), QStringLiteral("en"));
    }

    void applyCardDetails()
    {
        CardListModel model;
        model.setEntries({makeEntry(QStringLiteral("pt"), QStringLiteral("X1-001"))});
        vx::domain::Card detail;
        detail.language = QStringLiteral("pt");
        detail.id = QStringLiteral("X1-001");
        detail.rarity = QStringLiteral("None");
        detail.illustrator = QStringLiteral("Fulano");
        model.applyCardDetails({detail});
        QVERIFY(model.index(0).data(CardListModel::RarityRole).toString().isEmpty());
        QVERIFY(model.index(0).data(Qt::ToolTipRole).toString().contains(QStringLiteral("Fulano")));
    }

    void markRaritiesChecked()
    {
        CardListModel model;
        model.setEntries({makeEntry(QStringLiteral("pt"), QStringLiteral("X1-001")),
                          makeEntry(QStringLiteral("en"), QStringLiteral("X1-001"))});
        model.markRaritiesChecked(QStringLiteral("en"));
        QVERIFY(!model.index(0).data(CardListModel::DetailsLoadedRole).toBool());
        QVERIFY(model.index(1).data(CardListModel::DetailsLoadedRole).toBool());
    }

    void variantsFromJson()
    {
        using namespace vx::domain;
        QCOMPARE(vx::domain::variantsFromJson(R"({"id":"x","variants":{"normal":true,"holo":false,"reverse":true}})"),
                 VariantNormal | VariantReverse);
        QCOMPARE(vx::domain::variantsFromJson(R"({"normal":false,"holo":true,"reverse":false})"), int(VariantHolo));
        QCOMPARE(vx::domain::variantsFromJson(R"({"id":"x"})"), kVariantsUnknown);
        QCOMPARE(vx::domain::variantsFromJson("não é json"), kVariantsUnknown);
        // Variantes geradas pelo TCGdex: valem os acabamentos com preço no TCGplayer
        QCOMPARE(vx::domain::variantsFromJson(
                     R"({"variants":{"normal":true,"holo":false,"reverse":false},)"
                     R"("variants_detailed":[{"variantId":"generated"}],)"
                     R"("pricing":{"tcgplayer":{"holofoil":{},"reverse-holofoil":{},"unit":"USD"}}})"),
                 VariantHolo | VariantReverse);
        // Variantes conferidas: o preço não muda nada
        QCOMPARE(vx::domain::variantsFromJson(
                     R"({"variants":{"normal":true,"holo":false,"reverse":false},)"
                     R"("variants_detailed":[{"variantId":"abc123"}],)"
                     R"("pricing":{"tcgplayer":{"holofoil":{}}}})"),
                 int(VariantNormal));
        // Geradas sem preço no TCGplayer (ex.: Pocket): fica o que o TCGdex disse
        QCOMPARE(vx::domain::variantsFromJson(
                     R"({"variants":{"normal":true},"variants_detailed":[{"variantId":"generated"}],"pricing":{"tcgplayer":null}})"),
                 int(VariantNormal));
        // Só primeira edição marcada: nenhum dos três acabamentos
        QCOMPARE(variantList(0), QList<CardVariant>{VariantUnknown});
        QCOMPARE(variantList(kVariantsUnknown), QList<CardVariant>{VariantUnknown});
        QCOMPARE(variantList(VariantNormal | VariantHolo | VariantReverse),
                 (QList<CardVariant>{VariantNormal, VariantHolo, VariantReverse}));
    }

    void oneRowPerVariant()
    {
        vx::domain::CatalogEntry a = makeEntry(QStringLiteral("pt"), QStringLiteral("X1-001"));
        a.card.variants = vx::domain::VariantNormal | vx::domain::VariantReverse;
        vx::domain::CatalogEntry b = makeEntry(QStringLiteral("pt"), QStringLiteral("X1-002"));
        vx::domain::CatalogEntry c = makeEntry(QStringLiteral("pt"), QStringLiteral("X1-003"));
        c.card.variants = vx::domain::VariantHolo;

        CardListModel model;
        model.setEntries({a, b, c});
        QCOMPARE(model.rowCount(), 4);
        QCOMPARE(model.cardCount(), 3);
        QCOMPARE(model.index(0).data(CardListModel::VariantTagRole).toString(), QStringLiteral("B"));
        QCOMPARE(model.index(1).data(CardListModel::VariantTagRole).toString(), QStringLiteral("RF"));
        QCOMPARE(model.index(1).data(CardListModel::CardIdRole).toString(), QStringLiteral("X1-001"));
        // Sem variantes conhecidas: uma linha, sem TAG
        QCOMPARE(model.index(2).data(CardListModel::CardIdRole).toString(), QStringLiteral("X1-002"));
        QVERIFY(model.index(2).data(CardListModel::VariantTagRole).toString().isEmpty());
        QCOMPARE(model.index(3).data(CardListModel::VariantTagRole).toString(), QStringLiteral("F"));
    }

    void detailExpandsAndShrinksRows()
    {
        vx::domain::CatalogEntry a = makeEntry(QStringLiteral("pt"), QStringLiteral("X1-001"));
        vx::domain::CatalogEntry b = makeEntry(QStringLiteral("pt"), QStringLiteral("X1-002"));
        CardListModel model;
        model.setEntries({a, b});
        QSignalSpy inserted(&model, &CardListModel::rowsInserted);
        QSignalSpy removed(&model, &CardListModel::rowsRemoved);

        // Detalhe chega com B, F e RF: a primeira carta passa a ocupar 3 linhas
        vx::domain::Card detail;
        detail.language = QStringLiteral("pt");
        detail.id = QStringLiteral("X1-001");
        detail.sourceJson = QStringLiteral(R"({"variants":{"normal":true,"holo":true,"reverse":true}})");
        model.applyCardDetails({detail});
        QCOMPARE(inserted.count(), 1);
        QCOMPARE(model.rowCount(), 4);
        QCOMPARE(model.index(2).data(CardListModel::VariantTagRole).toString(), QStringLiteral("RF"));
        QCOMPARE(model.index(3).data(CardListModel::CardIdRole).toString(), QStringLiteral("X1-002"));

        // Nova versão do detalhe só com F: sobra uma linha
        detail.sourceJson = QStringLiteral(R"({"variants":{"normal":false,"holo":true,"reverse":false}})");
        model.applyCardDetails({detail});
        QCOMPARE(removed.count(), 1);
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.index(0).data(CardListModel::VariantTagRole).toString(), QStringLiteral("F"));
        QCOMPARE(model.index(1).data(CardListModel::CardIdRole).toString(), QStringLiteral("X1-002"));
    }

    void otherLanguageOnlyFillsUnknownVariants()
    {
        vx::domain::CatalogEntry a = makeEntry(QStringLiteral("pt"), QStringLiteral("X1-001"));
        vx::domain::CatalogEntry b = makeEntry(QStringLiteral("pt"), QStringLiteral("X1-002"));
        b.card.variants = vx::domain::VariantNormal;
        CardListModel model;
        model.setEntries({a, b});

        vx::domain::Card en1;
        en1.language = QStringLiteral("en");
        en1.id = QStringLiteral("X1-001");
        en1.rarity = QStringLiteral("Rare");
        en1.sourceJson = QStringLiteral(R"({"variants":{"normal":true,"reverse":true}})");
        vx::domain::Card en2 = en1;
        en2.id = QStringLiteral("X1-002");
        model.applyCardDetails({en1, en2});

        // X1-001 ganha B e RF; raridade em inglês não substitui a do português
        QCOMPARE(model.rowCount(), 3);
        QCOMPARE(model.index(1).data(CardListModel::VariantTagRole).toString(), QStringLiteral("RF"));
        QVERIFY(model.index(0).data(CardListModel::RarityRole).toString().isEmpty());
        // X1-002 já sabia as suas: continua só com B
        QCOMPARE(model.index(2).data(CardListModel::VariantTagRole).toString(), QStringLiteral("B"));
    }

    void raritySymbols()
    {
        using vx::ui::RaritySymbol;
        using vx::ui::raritySymbol;
        using S = RaritySymbol::Shape;
        using T = RaritySymbol::Tone;
        QCOMPARE(raritySymbol(QStringLiteral("Comum")), (RaritySymbol{S::Circle, 1, T::Black}));
        QCOMPARE(raritySymbol(QStringLiteral("Uncommon")), (RaritySymbol{S::Diamond, 1, T::Black}));
        QCOMPARE(raritySymbol(QStringLiteral("Rara Holo V")), (RaritySymbol{S::Star, 1, T::Black}));
        QCOMPARE(raritySymbol(QStringLiteral("Ilustração Rara Especial")), (RaritySymbol{S::Star, 2, T::Gold}));
        QCOMPARE(raritySymbol(QStringLiteral("Hiper rara")), (RaritySymbol{S::Star, 3, T::Gold}));
        // TCG Pocket: nome do TCGdex e código da base comunitária
        QCOMPARE(raritySymbol(QStringLiteral("Three Diamond")), (RaritySymbol{S::Diamond, 3, T::Silver}));
        QCOMPARE(raritySymbol(QStringLiteral("RR")), (RaritySymbol{S::Diamond, 4, T::Silver}));
        QCOMPARE(raritySymbol(QStringLiteral("Crown")), (RaritySymbol{S::Crown, 1, T::Gold}));
        // 30th Celebration
        QCOMPARE(raritySymbol(QStringLiteral("Pikachu Rare")), (RaritySymbol{S::PikachuBadge, 1, T::Gold}));
        QVERIFY(vx::ui::raritySymbolWidth(raritySymbol(QStringLiteral("Pikachu Rare")), 10.0) > 10.0);
        // Sem símbolo: fica o texto
        QVERIFY(!raritySymbol(QStringLiteral("Promo")).isValid());
        QVERIFY(!raritySymbol(QStringLiteral("None")).isValid());
        QVERIFY(!raritySymbol(QString()).isValid());
    }

    void quantityPerVariant()
    {
        vx::domain::CatalogEntry a = makeEntry(QStringLiteral("pt"), QStringLiteral("X1-001"));
        a.card.variants = vx::domain::VariantNormal | vx::domain::VariantReverse;
        CardListModel model;
        model.setEntries({a});
        model.setQuantities({{vx::domain::ownedKey(QStringLiteral("X1-001"), vx::domain::VariantReverse), 2}});
        QCOMPARE(model.index(0).data(CardListModel::QuantityRole).toInt(), 0);
        QCOMPARE(model.index(1).data(CardListModel::QuantityRole).toInt(), 2);

        QSignalSpy saved(&model, &CardListModel::quantityChanged);
        QVERIFY(model.setData(model.index(0), 1, CardListModel::QuantityRole));
        QCOMPARE(saved.count(), 1);
        QCOMPARE(saved.at(0).at(0).toString(), QStringLiteral("X1-001"));
        QCOMPARE(saved.at(0).at(1).toInt(), int(vx::domain::VariantNormal));
        QCOMPARE(saved.at(0).at(2).toInt(), 1);

        // Não fica negativo nem passa do máximo; sem mudança, nada a salvar
        QVERIFY(model.setData(model.index(0), -5, CardListModel::QuantityRole));
        QCOMPARE(model.index(0).data(CardListModel::QuantityRole).toInt(), 0);
        QVERIFY(!model.setData(model.index(0), -1, CardListModel::QuantityRole));
        QVERIFY(model.setData(model.index(1), 5000, CardListModel::QuantityRole));
        QCOMPARE(model.index(1).data(CardListModel::QuantityRole).toInt(), CardListModel::kMaxQuantity);
    }

    void unknownQuantityMovesToFirstVariant()
    {
        CardListModel model;
        model.setEntries({makeEntry(QStringLiteral("pt"), QStringLiteral("X1-001"))});
        QVERIFY(model.setData(model.index(0), 2, CardListModel::QuantityRole));

        // Detalhe chega com F e RF: as 2 cópias passam para a primeira (F)
        QSignalSpy saved(&model, &CardListModel::quantityChanged);
        vx::domain::Card detail;
        detail.language = QStringLiteral("pt");
        detail.id = QStringLiteral("X1-001");
        detail.sourceJson = QStringLiteral(R"({"variants":{"holo":true,"reverse":true}})");
        model.applyCardDetails({detail});
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.index(0).data(CardListModel::QuantityRole).toInt(), 2);
        QCOMPARE(model.index(1).data(CardListModel::QuantityRole).toInt(), 0);
        QCOMPARE(saved.count(), 2); // apaga o desconhecido, grava o F
    }

    void ownershipFilter()
    {
        vx::domain::CatalogEntry a = makeEntry(QStringLiteral("pt"), QStringLiteral("X1-001"));
        vx::domain::CatalogEntry b = makeEntry(QStringLiteral("pt"), QStringLiteral("X1-002"));
        vx::domain::CatalogEntry other = makeEntry(QStringLiteral("pt"), QStringLiteral("X2-001"));
        other.card.setId = QStringLiteral("X2");
        CardListModel model;
        model.setEntries({a, b, other});
        model.setQuantities({{vx::domain::ownedKey(QStringLiteral("X1-001"), 0), 1}});

        vx::ui::CardFilterProxy proxy;
        proxy.setSourceModel(&model);
        QCOMPARE(proxy.rowCount(), 0); // nenhuma coleção escolhida
        proxy.setSetId(QStringLiteral("X1"));
        QCOMPARE(proxy.rowCount(), 2);

        proxy.setOwnership(vx::ui::CardFilterProxy::Ownership::Owned);
        QCOMPARE(proxy.rowCount(), 1);
        QCOMPARE(proxy.index(0, 0).data(CardListModel::CardIdRole).toString(), QStringLiteral("X1-001"));

        proxy.setOwnership(vx::ui::CardFilterProxy::Ownership::Missing);
        QCOMPARE(proxy.rowCount(), 1);
        // +1 na carta que faltava: sai de "Não tenho" na hora
        QVERIFY(proxy.setData(proxy.index(0, 0), 1, CardListModel::QuantityRole));
        QCOMPARE(proxy.rowCount(), 0);
    }

    void searchByNameInAnyLanguage()
    {
        vx::domain::CatalogEntry elves = makeEntry(QStringLiteral("pt"), QStringLiteral("X1-001"));
        elves.card.name = QStringLiteral("Elfos de Llanowar");
        elves.otherNames = {QStringLiteral("Llanowar Elves")};
        vx::domain::CatalogEntry potion = makeEntry(QStringLiteral("pt"), QStringLiteral("X1-002"));
        potion.card.name = QStringLiteral("Poção");
        potion.otherNames = {QStringLiteral("Potion")};
        CardListModel model;
        model.setEntries({elves, potion});

        vx::ui::CardFilterProxy proxy;
        proxy.setSourceModel(&model);
        proxy.setSetId(vx::ui::CardFilterProxy::kAllSets);
        QCOMPARE(proxy.rowCount(), 2);

        auto only = [&](const QString &text) {
            proxy.setSearchText(text);
            return proxy.rowCount() == 1 ? proxy.index(0, 0).data(CardListModel::CardIdRole).toString() : QString();
        };
        QCOMPARE(only(QStringLiteral("elfos")), QStringLiteral("X1-001"));        // português
        QCOMPARE(only(QStringLiteral("LLANOWAR ELV")), QStringLiteral("X1-001")); // inglês, caixa alta
        QCOMPARE(only(QStringLiteral("pocao")), QStringLiteral("X1-002"));        // sem acento
        QCOMPARE(only(QStringLiteral("potion")), QStringLiteral("X1-002"));       // inglês
        proxy.setSearchText(QStringLiteral("dragão"));
        QCOMPARE(proxy.rowCount(), 0);
        proxy.setSearchText(QStringLiteral("  "));
        QCOMPARE(proxy.rowCount(), 2); // vazio: sem busca
    }

    void searchRefiltersInOnePass()
    {
        // Cartas que casam espalhadas pelo catálogo: o filtro incremental
        // emitiria um rowsRemoved por trecho e travava a janela em "Todas"
        QList<vx::domain::CatalogEntry> entries;
        for (int i = 0; i < 200; ++i) {
            vx::domain::CatalogEntry entry =
                makeEntry(QStringLiteral("pt"), QStringLiteral("X1-%1").arg(i, 3, 10, QLatin1Char('0')));
            entry.card.name = i % 2 ? QStringLiteral("Dragão") : QStringLiteral("Elfo");
            entries.append(entry);
        }
        CardListModel model;
        model.setEntries(entries);

        vx::ui::CardFilterProxy proxy;
        proxy.setSourceModel(&model);
        proxy.setSetId(vx::ui::CardFilterProxy::kAllSets);
        QCOMPARE(proxy.rowCount(), 200);

        QSignalSpy removed(&proxy, &QAbstractItemModel::rowsRemoved);
        QSignalSpy inserted(&proxy, &QAbstractItemModel::rowsInserted);
        QSignalSpy layout(&proxy, &QAbstractItemModel::layoutChanged);
        proxy.setSearchText(QStringLiteral("dragao"));
        QCOMPARE(proxy.rowCount(), 100);
        proxy.setSearchText(QString());
        QCOMPARE(proxy.rowCount(), 200);
        proxy.setOwnership(vx::ui::CardFilterProxy::Ownership::Owned);
        QCOMPARE(proxy.rowCount(), 0);
        QCOMPARE(removed.count(), 0);
        QCOMPARE(inserted.count(), 0);
        QCOMPARE(layout.count(), 3);
    }

    void allSetsInSidebarOrder()
    {
        // Catálogo: X1 (2 cartas), depois X2; o menu lateral mostra X2 antes
        vx::domain::CatalogEntry a = makeEntry(QStringLiteral("pt"), QStringLiteral("X1-001"));
        vx::domain::CatalogEntry b = makeEntry(QStringLiteral("pt"), QStringLiteral("X1-002"));
        vx::domain::CatalogEntry other = makeEntry(QStringLiteral("pt"), QStringLiteral("X2-001"));
        other.card.setId = QStringLiteral("X2");
        CardListModel model;
        model.setEntries({a, b, other});

        vx::ui::CardFilterProxy proxy;
        proxy.setSourceModel(&model);
        proxy.setSetOrder({QStringLiteral("X2"), QStringLiteral("X1")});
        proxy.setSetId(vx::ui::CardFilterProxy::kAllSets);
        QCOMPARE(proxy.rowCount(), 3);
        auto id = [&](int row) { return proxy.index(row, 0).data(CardListModel::CardIdRole).toString(); };
        QCOMPARE(id(0), QStringLiteral("X2-001"));
        QCOMPARE(id(1), QStringLiteral("X1-001"));
        QCOMPARE(id(2), QStringLiteral("X1-002"));

        // Uma coleção só: ordem do catálogo
        proxy.setSetId(QStringLiteral("X1"));
        QCOMPARE(proxy.rowCount(), 2);
        QCOMPARE(id(0), QStringLiteral("X1-001"));
    }

    void tooltipShowsRarity()
    {
        vx::domain::CatalogEntry a = makeEntry(QStringLiteral("pt"), QStringLiteral("X1-001"));
        a.card.rarity = QStringLiteral("Rara Dupla");
        CardListModel model;
        model.setEntries({a});
        QVERIFY(model.index(0).data(Qt::ToolTipRole).toString().contains(QStringLiteral("Raridade: Rara Dupla")));
    }
};

QTEST_GUILESS_MAIN(TestCardListModel)
#include "tst_card_list_model.moc"
