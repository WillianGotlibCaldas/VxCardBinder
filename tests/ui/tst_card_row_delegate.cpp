#include "ui/card_list_model.h"
#include "ui/card_row_delegate.h"

#include <QListView>
#include <QTest>
#include <QVBoxLayout>

using vx::ui::CardListModel;
using vx::ui::CardRowDelegate;

namespace {

vx::domain::CatalogEntry makeEntry(const QString &id, const QString &name, const QString &rarity, int variants)
{
    vx::domain::CatalogEntry entry;
    entry.card.language = QStringLiteral("pt");
    entry.card.id = id;
    entry.card.setId = QStringLiteral("X1");
    entry.card.localId = id.section(u'-', 1);
    entry.card.name = name;
    entry.card.rarity = rarity;
    entry.card.detailsLoaded = true;
    entry.card.variants = variants;
    entry.setName = QStringLiteral("Escarlate e Violeta");
    entry.setOfficialCount = 198;
    return entry;
}

} // namespace

class TestCardRowDelegate : public QObject
{
    Q_OBJECT

private slots:
    void columnsFillTheRow()
    {
        const QRect row(0, 0, 1000, CardRowDelegate::kRowHeight);
        const auto c = CardRowDelegate::columns(row);
        QVERIFY(c.number.right() < c.name.left());
        QVERIFY(c.name.right() < c.set.left());
        QVERIFY(c.language.right() < c.quantity.left());
        // Contador termina dentro da linha, com a mesma margem do começo
        QCOMPARE(row.right() - c.quantity.right(), c.number.left() - row.left());

        // Linha estreita: a coluna "Carta" não some
        const auto narrow = CardRowDelegate::columns(QRect(0, 0, 300, CardRowDelegate::kRowHeight));
        QVERIFY(narrow.name.width() >= 160);
    }

    void counterButtonsChangeQuantity()
    {
        CardListModel model;
        model.setEntries({makeEntry(QStringLiteral("X1-001"), QStringLiteral("Sprigatito"), QStringLiteral("Common"),
                                    vx::domain::VariantNormal | vx::domain::VariantReverse),
                          makeEntry(QStringLiteral("X1-002"), QStringLiteral("Floragato"), QStringLiteral("Uncommon"),
                                    vx::domain::VariantNormal),
                          makeEntry(QStringLiteral("X1-003"), QStringLiteral("Meowscarada ex"),
                                    QStringLiteral("Double rare"), vx::domain::VariantHolo)});

        QWidget window;
        auto *layout = new QVBoxLayout(&window);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        auto *view = new QListView(&window);
        auto *header = new vx::ui::CardRowHeader(view, &window);
        layout->addWidget(header);
        layout->addWidget(view);
        view->setViewMode(QListView::ListMode);
        view->setResizeMode(QListView::Adjust);
        view->setItemDelegate(new CardRowDelegate(nullptr, view));
        view->setModel(&model);
        window.resize(1100, 300);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        // A linha vai de ponta a ponta da área visível
        const QModelIndex first = model.index(0);
        const QRect rowRect = view->visualRect(first);
        QCOMPARE(rowRect.width(), view->viewport()->width());
        QCOMPARE(rowRect.height(), CardRowDelegate::kRowHeight);

        const QRect quantity = CardRowDelegate::columns(rowRect).quantity;
        const QPoint plus(quantity.right() - 10, quantity.center().y());
        const QPoint minus(quantity.left() + 10, quantity.center().y());
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, plus);
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, plus);
        QCOMPARE(first.data(CardListModel::QuantityRole).toInt(), 2);
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, minus);
        QCOMPARE(first.data(CardListModel::QuantityRole).toInt(), 1);
        // Outras linhas não mudam
        QCOMPARE(model.index(1).data(CardListModel::QuantityRole).toInt(), 0);

        // Print para conferir o desenho: VX_SNAPSHOT=<arquivo.png>
        const QString snapshot = qEnvironmentVariable("VX_SNAPSHOT");
        if (!snapshot.isEmpty())
            QVERIFY(window.grab().save(snapshot));
    }

    void readOnlyIgnoresCounterClicks()
    {
        // "Minha coleção": cliques onde ficariam [-] e [+] não mudam nada
        CardListModel model;
        model.setEntries({makeEntry(QStringLiteral("X1-001"), QStringLiteral("Sprigatito"), QStringLiteral("Common"),
                                    vx::domain::VariantNormal)});
        model.setData(model.index(0), 2, CardListModel::QuantityRole);

        QListView view;
        view.setViewMode(QListView::ListMode);
        view.setResizeMode(QListView::Adjust);
        auto *delegate = new CardRowDelegate(nullptr, &view);
        delegate->setReadOnly(true);
        QVERIFY(delegate->isReadOnly());
        view.setItemDelegate(delegate);
        view.setModel(&model);
        view.resize(1100, 200);
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));

        const QModelIndex first = model.index(0);
        const QRect quantity = CardRowDelegate::columns(view.visualRect(first)).quantity;
        QTest::mouseClick(view.viewport(), Qt::LeftButton, {}, QPoint(quantity.right() - 10, quantity.center().y()));
        QTest::mouseClick(view.viewport(), Qt::LeftButton, {}, QPoint(quantity.left() + 10, quantity.center().y()));
        QCOMPARE(first.data(CardListModel::QuantityRole).toInt(), 2);

        // De volta à edição: os botões funcionam
        delegate->setReadOnly(false);
        QTest::mouseClick(view.viewport(), Qt::LeftButton, {}, QPoint(quantity.right() - 10, quantity.center().y()));
        QCOMPARE(first.data(CardListModel::QuantityRole).toInt(), 3);
    }
};

QTEST_MAIN(TestCardRowDelegate)
#include "tst_card_row_delegate.moc"
