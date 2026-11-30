#include "main_window.h"

#include "main_menu.h"
#include "services/catalog_sync_service.h"
#include "storage/catalog_repository.h"
#include "ui/card_delegate.h"
#include "ui/card_list_model.h"
#include "ui/image_cache.h"

#include <QDate>
#include <QHeaderView>
#include <QLabel>
#include <QListView>
#include <QRegularExpression>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

constexpr int kSetIdRole = Qt::UserRole + 1;

} // namespace

MainWindow::MainWindow(vx::storage::CatalogRepository *repository,
                       vx::services::CatalogSyncService *sync,
                       vx::ui::ImageCache *images,
                       QWidget *parent)
    : QMainWindow(parent)
    , m_repository(repository)
    , m_pages(new QStackedWidget(this))
    , m_mainMenu(new MainMenu(this))
    , m_collectionPage(new QSplitter(Qt::Horizontal, this))
    , m_deckPage(nullptr)
    , m_navigationBar(nullptr)
    , m_model(new vx::ui::CardListModel(this))
    , m_proxy(new QSortFilterProxyModel(this))
    , m_setTree(new QTreeWidget(this))
    , m_view(new QListView(this))
    , m_countLabel(new QLabel(this))
    , m_priorityTimer(new QTimer(this))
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

    // Menu lateral: coleções agrupadas por série, com mês/ano de lançamento
    m_setTree->setColumnCount(2);
    m_setTree->setHeaderLabels({tr("Coleção"), tr("Lançamento")});
    m_setTree->setRootIsDecorated(true);
    m_setTree->setUniformRowHeights(true);
    m_setTree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_setTree->header()->setStretchLastSection(false);
    m_setTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_setTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_setTree->setMinimumWidth(240);
    connect(m_setTree, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem *current) { selectSet(current); });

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

    m_collectionPage->addWidget(m_setTree);
    m_collectionPage->addWidget(m_view);
    m_collectionPage->setStretchFactor(0, 0);
    m_collectionPage->setStretchFactor(1, 1);
    m_collectionPage->setChildrenCollapsible(false);
    m_collectionPage->setSizes({320, 960});

    // Páginas: menu principal, Coleção (menu lateral + grade) e Deck
    m_deckPage = createDeckPage();
    m_pages->addWidget(m_mainMenu);
    m_pages->addWidget(m_collectionPage);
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

    // Linhas entram e saem quando as variantes chegam: atualiza o contador
    connect(m_proxy, &QAbstractItemModel::rowsInserted, this, &MainWindow::updateCount);
    connect(m_proxy, &QAbstractItemModel::rowsRemoved, this, &MainWindow::updateCount);

    // Cartas da coleção aberta: avisa uma vez, depois que a troca assenta (regra R3)
    m_priorityTimer->setSingleShot(true);
    m_priorityTimer->setInterval(300);
    connect(m_priorityTimer, &QTimer::timeout, this, &MainWindow::emitPriorityCards);

    reloadCatalog();
    showMainMenu();
}

QString MainWindow::formatReleaseMonth(const QString &isoDate)
{
    const QDate date = QDate::fromString(isoDate.left(10), Qt::ISODate);
    if (!date.isValid())
        return QStringLiteral("—");
    return date.toString(QStringLiteral("MM/yyyy"));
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
    m_pages->setCurrentWidget(m_collectionPage);
    updateNavigation();
    schedulePriorityCards();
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
    m_countLabel->setVisible(current == m_collectionPage);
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

void MainWindow::schedulePriorityCards()
{
    m_priorityTimer->start();
}

void MainWindow::emitPriorityCards()
{
    // Só a Coleção mostra cartas; fora dela não há o que priorizar
    if (m_pages->currentWidget() != m_collectionPage)
        return;

    QStringList ids;
    QSet<QString> seen;
    for (int row = 0; row < m_proxy->rowCount(); ++row) {
        const QString id = m_proxy->index(row, 0).data(vx::ui::CardListModel::CardIdRole).toString();
        if (!seen.contains(id)) {
            seen.insert(id);
            ids << id;
        }
    }
    if (!ids.isEmpty())
        emit priorityCardsChanged(ids);
}

void MainWindow::reloadCatalog()
{
    m_model->setEntries(m_repository->loadCatalog());
    rebuildSetTree();
    updateCount();
    schedulePriorityCards();
}

void MainWindow::rebuildSetTree()
{
    const QString previous = m_currentSetId;

    QSignalBlocker blocker(m_setTree);
    m_setTree->clear();

    // Coleções com cartas, já agrupadas por série e na ordem de lançamento
    QTreeWidgetItem *serie = nullptr;
    QString currentGroup;
    QTreeWidgetItem *toSelect = nullptr;
    QTreeWidgetItem *newest = nullptr;
    QString newestDate;
    for (const vx::domain::CardSet &set : m_repository->loadDisplaySets()) {
        // Cabeçalho não selecionável por série
        const QString group = set.serieName.isEmpty() ? tr("Outras") : set.serieName;
        if (!serie || group != currentGroup) {
            currentGroup = group;
            serie = new QTreeWidgetItem(m_setTree, {group});
            serie->setFlags(Qt::ItemIsEnabled);
            QFont font = serie->font(0);
            font.setBold(true);
            serie->setFont(0, font);
            serie->setFirstColumnSpanned(true);
        }

        auto *item = new QTreeWidgetItem(serie, {set.name, formatReleaseMonth(set.releaseDate)});
        item->setData(0, kSetIdRole, set.id);
        item->setToolTip(0, set.name);
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);

        if (set.id == previous)
            toSelect = item;
        if (!set.releaseDate.isEmpty() && set.releaseDate >= newestDate) {
            newestDate = set.releaseDate;
            newest = item;
        }
    }
    m_setTree->expandAll();

    // Mantém a coleção aberta; na primeira vez, a lançada mais recentemente
    if (!toSelect)
        toSelect = newest;
    if (!toSelect && serie && serie->childCount() > 0)
        toSelect = serie->child(0);

    if (toSelect) {
        m_setTree->setCurrentItem(toSelect);
        m_setTree->scrollToItem(toSelect);
    }
    blocker.unblock();
    selectSet(toSelect);
}

void MainWindow::selectSet(QTreeWidgetItem *item)
{
    if (!item)
        return;
    const QString setId = item->data(0, kSetIdRole).toString();
    if (setId.isEmpty())
        return; // cabeçalho de série
    applySetFilter(setId);
}

void MainWindow::applySetFilter(const QString &setId)
{
    const bool changed = setId != m_currentSetId;
    m_currentSetId = setId;
    m_proxy->setFilterRegularExpression(
        QRegularExpression(QRegularExpression::anchoredPattern(QRegularExpression::escape(setId))));
    if (changed)
        m_view->scrollToTop();
    updateCount();
    schedulePriorityCards();
}

void MainWindow::updateCount()
{
    QSet<QString> cards;
    for (int row = 0; row < m_proxy->rowCount(); ++row)
        cards.insert(m_proxy->index(row, 0).data(vx::ui::CardListModel::CardIdRole).toString());
    m_countLabel->setText(tr("%1 cartas, %2 versões").arg(cards.size()).arg(m_proxy->rowCount()));
}
