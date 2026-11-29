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
        // Sem símbolo: fica o texto
        QVERIFY(!raritySymbol(QStringLiteral("Promo")).isValid());
        QVERIFY(!raritySymbol(QStringLiteral("None")).isValid());
        QVERIFY(!raritySymbol(QString()).isValid());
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
