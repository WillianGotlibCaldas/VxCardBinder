#include "ui/card_list_model.h"

#include <QSignalSpy>
#include <QTest>

using vx::ui::CardListModel;

class TestCardListModel : public QObject
{
    Q_OBJECT

private slots:
    void formatNumber()
    {
        QCOMPARE(CardListModel::formatNumber(QStringLiteral("001"), 226), QStringLiteral("001/226"));
        QCOMPARE(CardListModel::formatNumber(QStringLiteral("001"), 69), QStringLiteral("001/069"));
        QCOMPARE(CardListModel::formatNumber(QStringLiteral("007"), 0), QStringLiteral("007"));
    }

    void applyDetailsUpdatesRarity()
    {
        vx::domain::CatalogEntry entry;
        entry.card.id = QStringLiteral("X1-001");
        entry.card.localId = QStringLiteral("001");
        entry.setName = QStringLiteral("Coleção");
        entry.setOfficialCount = 10;

        CardListModel model;
        model.setEntries({entry});
        QSignalSpy spy(&model, &CardListModel::dataChanged);

        vx::domain::Card detail = entry.card;
        detail.rarity = QStringLiteral("Rara");
        model.applyDetails({detail});

        QCOMPARE(spy.count(), 1);
        const QModelIndex index = model.index(0);
        QCOMPARE(index.data(CardListModel::RarityRole).toString(), QStringLiteral("Rara"));
        QCOMPARE(index.data(CardListModel::NumberRole).toString(), QStringLiteral("001/010"));
        QVERIFY(index.data(CardListModel::DetailsLoadedRole).toBool());
    }
};

QTEST_GUILESS_MAIN(TestCardListModel)
#include "tst_card_list_model.moc"
