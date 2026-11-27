#include "main_window.h"

#include "main_menu.h"
#include "services/catalog_sync_service.h"
#include "storage/catalog_repository.h"
#include "ui/card_delegate.h"
#include "ui/card_list_model.h"
#include "ui/image_cache.h"

#include <QComboBox>
#include <QLabel>
#include <QListView>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSortFilterProxyModel>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>

MainWindow::MainWindow(vx::storage::CatalogRepository *repository,
                       vx::services::CatalogSyncService *sync,
                       vx::ui::ImageCache *images,
                       QWidget *parent)
    : QMainWindow(parent)
    , m_repository(repository)
    , m_pages(new QStackedWidget(this))
    , m_mainMenu(new MainMenu(this))
    , m_deckPage(nullptr)
    , m_navigationBar(nullptr)
    , m_filterBar(nullptr)
    , m_model(new vx::ui::CardListModel(this))
    , m_proxy(new QSortFilterProxyModel(this))
    , m_view(new QListView(this))
    , m_setFilter(new QComboBox(this))
    , m_countLabel(new QLabel(this))
    , m_visibleTimer(new QTimer(this))
{
    setWindowTitle(QStringLiteral("VxCardBinder"));
    resize(1280, 800);

    // Filtro por coleção: compara o id inteiro da coleção
    m_proxy->setSourceModel(m_model);
    m_proxy->setFilterRole(vx::ui::CardListModel::SetKeyRole);

    // Navegação: volta ao menu principal a partir de qualquer área
    m_navigationBar = addToolBar(tr("Navegação"));
    m_navigationBar->setMovable(false);
    m_navigationBar->addAction(tr("Menu principal"), this, &MainWindow::showMainMenu);

    m_filterBar = addToolBar(tr("Filtros"));
    m_filterBar->setMovable(false);
    m_filterBar->addWidget(new QLabel(tr("Coleção: "), this));
    m_setFilter->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_setFilter->setMaxVisibleItems(30);
    m_filterBar->addWidget(m_setFilter);
    connect(m_setFilter, &QComboBox::currentIndexChanged, this, &MainWindow::applySetFilter);

    // Grade de cartas: células de tamanho fixo que se reorganizam com a largura
    m_view->setViewMode(QListView::IconMode);
    m_view->setResizeMode(QListView::Adjust);
    m_view->setMovement(QListView::Static);
    m_view->setWrapping(true);
    m_view->setUniformItemSizes(true);
    m_view->setLayoutMode(QListView::Batched);
    m_view->setGridSize(vx::ui::CardDelegate::cellSize() + QSize(12, 12));
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_view->setMouseTracking(true);
    m_view->setItemDelegate(new vx::ui::CardDelegate(images, m_view));
    m_view->setModel(m_proxy);

    // Páginas: menu principal, Coleção (grade) e Deck
    m_deckPage = createDeckPage();
    m_pages->addWidget(m_mainMenu);
    m_pages->addWidget(m_view);
    m_pages->addWidget(m_deckPage);
    setCentralWidget(m_pages);
    connect(m_mainMenu, &MainMenu::collectionRequested, this, &MainWindow::showCollection);
    connect(m_mainMenu, &MainMenu::deckRequested, this, &MainWindow::showDeck);

    statusBar()->addPermanentWidget(m_countLabel);

    connect(images, &vx::ui::ImageCache::imageReady, m_model, &vx::ui::CardListModel::notifyImageReady);
    connect(sync, &vx::services::CatalogSyncService::catalogChanged, this, &MainWindow::reloadCatalog);
    connect(sync, &vx::services::CatalogSyncService::raritiesUpdated, m_model, &vx::ui::CardListModel::applyRarity);
    connect(sync, &vx::services::CatalogSyncService::raritiesChecked, m_model, &vx::ui::CardListModel::markRaritiesChecked);
    connect(sync, &vx::services::CatalogSyncService::statusChanged, this, &MainWindow::showStatus);

    // Cartas visíveis: avisa depois que a rolagem para (regra R3)
    m_visibleTimer->setSingleShot(true);
    m_visibleTimer->setInterval(300);
    connect(m_visibleTimer, &QTimer::timeout, this, &MainWindow::emitVisibleCards);
    connect(m_view->verticalScrollBar(), &QScrollBar::valueChanged, this, &MainWindow::scheduleVisibleCards);
    connect(m_proxy, &QAbstractItemModel::modelReset, this, &MainWindow::scheduleVisibleCards);
    connect(m_proxy, &QAbstractItemModel::layoutChanged, this, &MainWindow::scheduleVisibleCards);
    connect(m_proxy, &QAbstractItemModel::rowsInserted, this, &MainWindow::scheduleVisibleCards);

    reloadCatalog();
    showMainMenu();
}

void MainWindow::showStatus(const QString &message)
{
    statusBar()->showMessage(message);
}

void MainWindow::showMainMenu()
{
    m_pages->setCurrentWidget(m_mainMenu);
    updateNavigation();
}

void MainWindow::showCollection()
{
    m_pages->setCurrentWidget(m_view);
    updateNavigation();
    scheduleVisibleCards();
}

void MainWindow::showDeck()
{
    m_pages->setCurrentWidget(m_deckPage);
    updateNavigation();
}

void MainWindow::updateNavigation()
{
    QWidget *current = m_pages->currentWidget();
    m_navigationBar->setVisible(current != m_mainMenu);
    m_filterBar->setVisible(current == m_view);
    m_countLabel->setVisible(current == m_view);
}

QWidget *MainWindow::createDeckPage()
{
    // Página provisória: a montagem de decks ainda não existe
    auto *page = new QWidget(this);
    auto *title = new QLabel(tr("Deck"), page);
    QFont titleFont = title->font();
    titleFont.setPointSize(titleFont.pointSize() + 10);
    titleFont.setBold(true);
    title->setFont(titleFont);
    title->setAlignment(Qt::AlignCenter);

    auto *message = new QLabel(tr("A montagem de decks chega em breve."), page);
    message->setAlignment(Qt::AlignCenter);

    auto *layout = new QVBoxLayout(page);
    layout->addStretch();
    layout->addWidget(title);
    layout->addWidget(message);
    layout->addStretch();
    return page;
}

void MainWindow::scheduleVisibleCards()
{
    m_visibleTimer->start();
}

void MainWindow::emitVisibleCards()
{
    // Só a Coleção mostra cartas; fora dela não há o que priorizar
    if (m_pages->currentWidget() != m_view)
        return;

    const int rows = m_proxy->rowCount();
    if (rows == 0)
        return;

    // Primeira e última célula na tela; inclui mais uma tela à frente
    const QRect area = m_view->viewport()->rect();
    const QModelIndex first = m_view->indexAt(area.topLeft() + QPoint(8, 8));
    QModelIndex last = m_view->indexAt(area.bottomRight() - QPoint(8, 8));
    const int firstRow = first.isValid() ? first.row() : 0;
    int lastRow = last.isValid() ? last.row() : qMin(rows - 1, firstRow + 60);
    lastRow = qMin(rows - 1, lastRow + (lastRow - firstRow + 1));

    QStringList ids;
    for (int row = firstRow; row <= lastRow; ++row)
        ids << m_proxy->index(row, 0).data(vx::ui::CardListModel::CardIdRole).toString();
    emit visibleCardsChanged(ids);
}

void MainWindow::reloadCatalog()
{
    m_model->setEntries(m_repository->loadCatalog());
    rebuildSetFilter();
    updateCount();
}

void MainWindow::rebuildSetFilter()
{
    const QString previous = m_setFilter->currentData().toString();

    QSignalBlocker blocker(m_setFilter);
    m_setFilter->clear();
    m_setFilter->addItem(tr("Todas as coleções"), QString());

    // Coleções com cartas, já agrupadas por série e na ordem de lançamento
    auto *items = qobject_cast<QStandardItemModel *>(m_setFilter->model());
    QString currentGroup;
    for (const vx::domain::CardSet &set : m_repository->loadDisplaySets()) {
        const QString key = set.id;

        // Cabeçalho não selecionável por série
        const QString group = set.serieName.isEmpty() ? tr("Outras") : set.serieName;
        if (group != currentGroup) {
            currentGroup = group;
            m_setFilter->addItem(group);
            if (items) {
                QStandardItem *header = items->item(items->rowCount() - 1);
                header->setFlags(header->flags() & ~(Qt::ItemIsSelectable | Qt::ItemIsEnabled));
                QFont font = header->font();
                font.setBold(true);
                header->setFont(font);
            }
        }
        m_setFilter->addItem(QStringLiteral("    ") + set.name, key);
    }

    const int index = m_setFilter->findData(previous);
    m_setFilter->setCurrentIndex(index >= 0 ? index : 0);
    applySetFilter();
}

void MainWindow::applySetFilter()
{
    const QString key = m_setFilter->currentData().toString();
    if (key.isEmpty())
        m_proxy->setFilterRegularExpression(QRegularExpression());
    else
        m_proxy->setFilterRegularExpression(
            QRegularExpression(QRegularExpression::anchoredPattern(QRegularExpression::escape(key))));
    m_view->scrollToTop();
    updateCount();
}

void MainWindow::updateCount()
{
    m_countLabel->setText(tr("%1 de %2 cartas").arg(m_proxy->rowCount()).arg(m_model->rowCount()));
}
