#include "ui/card_list_model.h"
#include "ui/image_cache.h"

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

    void imageFallbackUrl()
    {
        using vx::ui::ImageCache;
        QCOMPARE(ImageCache::fallbackUrl(QStringLiteral("https://assets.tcgdex.net/pt/xy/xy6/1"), QStringLiteral("en")),
                 QStringLiteral("https://assets.tcgdex.net/en/xy/xy6/1"));
        QCOMPARE(ImageCache::fallbackUrl(QStringLiteral("https://assets.tcgdex.net/pt-br/tcgp/A1/001"), QStringLiteral("en")),
                 QStringLiteral("https://assets.tcgdex.net/en/tcgp/A1/001"));
        QVERIFY(ImageCache::fallbackUrl(QStringLiteral("https://assets.tcgdex.net/en/xy/xy6/1"), QStringLiteral("en")).isEmpty());
        QVERIFY(ImageCache::fallbackUrl(QStringLiteral("https://assets.tcgdex.net/pt/xy/xy6/1"), QString()).isEmpty());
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
};

QTEST_GUILESS_MAIN(TestCardListModel)
#include "tst_card_list_model.moc"
