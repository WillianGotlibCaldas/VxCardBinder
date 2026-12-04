#include "ui/card_list_model.h"
#include "ui/magic_rarity.h"
#include "ui/rarity_symbol.h"

#include <QImage>
#include <QPainter>
#include <QSet>
#include <QTest>

using namespace vx;

// Raridade de Magic: nomes, cores e desenho, separados do Pokémon
class TestMagicRarity : public QObject
{
    Q_OBJECT

private slots:
    void namesFromCatalogAndScryfall()
    {
        QCOMPARE(ui::magicRarity(QStringLiteral("Comum")), ui::MagicRarity::Common);
        QCOMPARE(ui::magicRarity(QStringLiteral("Incomum")), ui::MagicRarity::Uncommon);
        QCOMPARE(ui::magicRarity(QStringLiteral("Rara")), ui::MagicRarity::Rare);
        QCOMPARE(ui::magicRarity(QStringLiteral("Rara Mítica")), ui::MagicRarity::Mythic);
        QCOMPARE(ui::magicRarity(QStringLiteral("Especial")), ui::MagicRarity::Special);
        QCOMPARE(ui::magicRarity(QStringLiteral("Bônus")), ui::MagicRarity::Bonus);
        QCOMPARE(ui::magicRarity(QStringLiteral("mythic")), ui::MagicRarity::Mythic);
        QCOMPARE(ui::magicRarity(QStringLiteral("Rara Holo")), ui::MagicRarity::None);
    }

    void eachRarityHasItsOwnColor()
    {
        const QList<ui::MagicRarity> all = {ui::MagicRarity::Common, ui::MagicRarity::Uncommon, ui::MagicRarity::Rare,
                                            ui::MagicRarity::Mythic, ui::MagicRarity::Special};
        QSet<QRgb> colors;
        for (ui::MagicRarity rarity : all)
            colors.insert(ui::magicRarityLight(rarity).rgb());
        QCOMPARE(colors.size(), all.size());
    }

    void paintsWithAndWithoutSetSymbol()
    {
        // Sem símbolo: losango na cor; com símbolo: silhueta do símbolo na cor
        QImage image(32, 32, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        {
            QPainter painter(&image);
            ui::paintMagicRarity(&painter, QPointF(8, 8), 16, ui::MagicRarity::Rare, QPixmap());
        }
        QVERIFY(qAlpha(image.pixel(16, 16)) > 0);

        QPixmap symbol(64, 64);
        symbol.fill(Qt::black);
        image.fill(Qt::transparent);
        {
            QPainter painter(&image);
            ui::paintMagicRarity(&painter, QPointF(8, 8), 16, ui::MagicRarity::Mythic, symbol);
        }
        const QColor center = QColor::fromRgba(image.pixel(16, 16));
        QVERIFY(center.alpha() > 0);
        QVERIFY(center.red() > center.blue()); // laranja-avermelhado, não preto
    }

    void modelTellsGameAndSetSymbol()
    {
        domain::CatalogEntry entry;
        entry.card.id = QStringLiteral("dmu-1");
        entry.card.setId = QStringLiteral("dmu");
        entry.card.rarity = QStringLiteral("Rara Mítica");
        ui::CardListModel model;
        model.setGame(domain::Game::Magic);
        model.setSetSymbols({{QStringLiteral("dmu"), QStringLiteral("https://svgs.scryfall.io/sets/dmu.svg")}});
        model.setEntries({entry});
        const QModelIndex index = model.index(0);
        QCOMPARE(index.data(ui::CardListModel::GameRole).toInt(), int(domain::Game::Magic));
        QCOMPARE(index.data(ui::CardListModel::SetSymbolRole).toString(),
                 QStringLiteral("https://svgs.scryfall.io/sets/dmu.svg"));

        // Pokémon continua com os seus símbolos
        ui::CardListModel pokemon;
        QCOMPARE(pokemon.game(), domain::Game::Pokemon);
        QVERIFY(ui::raritySymbol(QStringLiteral("Comum")).isValid());
    }
};

QTEST_MAIN(TestMagicRarity)
#include "tst_magic_rarity.moc"
