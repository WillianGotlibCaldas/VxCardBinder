#include "main_window.h"

#include "catalog_loader.h"
#include "deck_editor_page.h"
#include "deck_list_page.h"
#include "help_dialogs.h"
#include "main_menu.h"
#include "sources_page.h"
#include "storage/catalog_repository.h"
#include "storage/collection_repository.h"
#include "storage/deck_repository.h"
#include "ui/card_delegate.h"
#include "ui/card_filter_proxy.h"
#include "ui/card_list_model.h"
#include "ui/card_row_delegate.h"
#include "ui/image_cache.h"
#include "ui/wheel_step.h"

#include <QAbstractButton>
#include <QActionGroup>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QDate>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QListView>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QPushButton>
#include <QSet>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QLineEdit>
#include <QTimer>
#include <QKeySequence>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <tuple>

namespace {

constexpr int kSetIdRole = Qt::UserRole + 1;
constexpr int kSetSymbolRole = Qt::UserRole + 2; // CardSet::symbolUrl
constexpr int kSetSearchRole = Qt::UserRole + 3; // nome, série e código, sem acentos (searchKey)
constexpr int kSetIconSize = 20;

} // namespace

MainWindow::MainWindow(const vx::foundation::LibraryInfo &library,
                       vx::storage::CatalogRepository *repository,
                       vx::storage::CollectionRepository *collection,
                       vx::storage::DeckRepository *decks,
                       bool hasSources,
                       vx::ui::ImageCache *images,
                       CatalogLoader *loader,
                       QWidget *parent)
    : QMainWindow(parent)
    , m_library(library)
    , m_loader(loader)
    , m_hasSources(hasSources)
    , m_repository(repository)
    , m_collection(collection)
    , m_images(images)
    , m_pages(new QStackedWidget(this))
    , m_mainMenu(new MainMenu(library, this))
    , m_collectionPage(new QSplitter(Qt::Horizontal, this))
    , m_sourcesPage(new SourcesPage(hasSources, this))
    , m_model(new vx::ui::CardListModel(this))
    , m_proxy(new vx::ui::CardFilterProxy(this))
    , m_setTree(new QTreeWidget(this))
    , m_view(new QListView(this))
    , m_countLabel(new QLabel(this))
    , m_priorityTimer(new QTimer(this))
    , m_countTimer(new QTimer(this))
{
    setWindowTitle(QStringLiteral("VxCardBinder — %1").arg(m_library.name));
    resize(1280, 800);
    createMenuBar();

    // Jogo da biblioteca: decide o desenho da raridade das cartas
    m_model->setGame(decks->game());

    // Filtro por coleção (menu lateral) e por posse (barra acima da grade)
    m_proxy->setSourceModel(m_model);

    // Coleção do usuário: carrega do banco e salva a cada +/-
    m_model->setQuantities(m_collection->loadQuantities());
    connect(m_model, &vx::ui::CardListModel::quantityChanged, this, &MainWindow::saveQuantity);

    // Menu lateral: lista única de coleções, com mês/ano de lançamento
    m_setTree->setColumnCount(2);
    m_setTree->setHeaderLabels({tr("Coleção"), tr("Lançamento")});
    m_setTree->setRootIsDecorated(false);
    m_setTree->setUniformRowHeights(true);
    m_setTree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_setTree->header()->setStretchLastSection(false);
    m_setTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_setTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_setTree->setMinimumWidth(240);
    m_setTree->setIconSize(QSize(kSetIconSize, kSetIconSize));
    // Símbolo da coleção à esquerda do nome; chega da biblioteca de imagens
    connect(images, &vx::ui::ImageCache::setSymbolsReady, this, &MainWindow::refreshSetIcons);
    // Símbolo da coleção chegou: a raridade das cartas de Magic usa esse símbolo
    connect(images, &vx::ui::ImageCache::setSymbolReady, m_view->viewport(), qOverload<>(&QWidget::update));
    connect(m_setTree, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem *current) { selectSet(current); });

    // Cartas: grade de miniaturas ou lista (botões no canto superior direito).
    // Modo, fluxo e movimento ficam em setCardViewMode.
    m_view->setResizeMode(QListView::Adjust);
    m_view->setLayoutMode(QListView::Batched);
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    vx::ui::setWheelStep(m_view);
    m_view->setMouseTracking(true);
    m_gridDelegate = new vx::ui::CardDelegate(images, m_view);
    m_rowDelegate = new vx::ui::CardRowDelegate(images, m_view);
    m_view->setModel(m_proxy);

    // Lado direito: filtro Todas / Tenho / Não tenho e botões de visualização
    // acima das cartas; na lista, os títulos das colunas
    auto *cardsPane = new QWidget(this);
    auto *cardsLayout = new QVBoxLayout(cardsPane);
    cardsLayout->setContentsMargins(0, 0, 0, 0);
    cardsLayout->setSpacing(0);
    cardsLayout->addWidget(createCollectionBar());
    m_rowHeader = new vx::ui::CardRowHeader(m_view, cardsPane);
    cardsLayout->addWidget(m_rowHeader);
    cardsLayout->addWidget(m_view, 1);
    setCardViewMode(CardViewMode::Thumbnails);

    // Busca no topo do menu de coleções: filtra a lista pelo nome (também série
    // e código), sem diferenciar maiúsculas nem acentos
    auto *setsPane = new QWidget(this);
    auto *setsLayout = new QVBoxLayout(setsPane);
    setsLayout->setContentsMargins(0, 0, 0, 0);
    setsLayout->setSpacing(4);
    m_setSearch = new QLineEdit(setsPane);
    m_setSearch->setObjectName(QStringLiteral("setSearch"));
    m_setSearch->setPlaceholderText(tr("Buscar coleção..."));
    m_setSearch->setClearButtonEnabled(true);
    m_setSearch->setToolTip(tr("Digite parte do nome, da série ou do código da coleção.\n"
                               "Enter abre a primeira encontrada; Esc limpa a busca."));
    m_setSearchTimer = new QTimer(this);
    m_setSearchTimer->setSingleShot(true);
    m_setSearchTimer->setInterval(150); // Magic tem milhares de coleções: espera parar de digitar
    connect(m_setSearchTimer, &QTimer::timeout, this, &MainWindow::updateSetVisibility);
    connect(m_setSearch, &QLineEdit::textChanged, m_setSearchTimer, qOverload<>(&QTimer::start));
    connect(m_setSearch, &QLineEdit::returnPressed, this, [this] {
        m_setSearchTimer->stop();
        updateSetVisibility();
        for (int i = 1; i < m_setTree->topLevelItemCount(); ++i) {
            QTreeWidgetItem *item = m_setTree->topLevelItem(i);
            if (!item->isHidden()) {
                m_setTree->setCurrentItem(item);
                m_setTree->scrollToItem(item);
                m_setTree->setFocus();
                break;
            }
        }
    });
    auto *clearSearch = new QAction(m_setSearch);
    clearSearch->setShortcut(Qt::Key_Escape);
    clearSearch->setShortcutContext(Qt::WidgetShortcut);
    connect(clearSearch, &QAction::triggered, m_setSearch, &QLineEdit::clear);
    m_setSearch->addAction(clearSearch);
    setsLayout->addWidget(m_setSearch);
    setsLayout->addWidget(m_setTree, 1);

    m_collectionPage->addWidget(setsPane);
    m_collectionPage->addWidget(cardsPane);
    m_collectionPage->setStretchFactor(0, 0);
    m_collectionPage->setStretchFactor(1, 1);
    m_collectionPage->setChildrenCollapsible(false);
    m_collectionPage->setSizes({320, 960});

    // Decks: lista de decks e editor, sobre o mesmo catálogo da Coleção
    m_deckListPage = new DeckListPage(decks, m_model, images, this);
    m_deckEditorPage = new DeckEditorPage(decks, m_model, images, this);
    connect(m_deckListPage, &DeckListPage::deckOpened, this, &MainWindow::openDeck);
    connect(m_deckListPage, &DeckListPage::statusMessage, this, &MainWindow::showStatus);
    connect(m_deckEditorPage, &DeckEditorPage::backRequested, this, &MainWindow::showDeck);
    connect(m_deckEditorPage, &DeckEditorPage::statusMessage, this, &MainWindow::showStatus);

    // Páginas: menu principal, Coleção (menu lateral + grade), Decks e editor
    m_pages->addWidget(m_mainMenu);
    m_pages->addWidget(m_collectionPage);
    m_pages->addWidget(m_deckListPage);
    m_pages->addWidget(m_deckEditorPage);
    m_pages->addWidget(m_sourcesPage);
    setCentralWidget(m_pages);
    connect(m_mainMenu, &MainMenu::collectionRequested, this, &MainWindow::showCollection);
    connect(m_mainMenu, &MainMenu::deckRequested, this, &MainWindow::showDeck);
    connect(m_mainMenu, &MainMenu::sourcesRequested, this, &MainWindow::showSources);
    connect(m_mainMenu, &MainMenu::homeRequested, this, &MainWindow::homeRequested);

    statusBar()->addPermanentWidget(m_countLabel);

    connect(images, &vx::ui::ImageCache::imageReady, m_model, &vx::ui::CardListModel::notifyImageReady);

    // Linhas entram e saem quando as variantes chegam: atualiza o contador
    // Agrupado: uma rodada de filtro pode emitir muitos sinais seguidos e a
    // contagem percorre todas as linhas; conta uma vez só no fim da rodada
    m_countTimer->setSingleShot(true);
    m_countTimer->setInterval(0);
    connect(m_countTimer, &QTimer::timeout, this, &MainWindow::updateCount);
    auto scheduleCount = [this] { m_countTimer->start(); };
    connect(m_proxy, &QAbstractItemModel::rowsInserted, this, scheduleCount);
    connect(m_proxy, &QAbstractItemModel::rowsRemoved, this, scheduleCount);
    connect(m_proxy, &QAbstractItemModel::modelReset, this, scheduleCount);
    connect(m_proxy, &QAbstractItemModel::layoutChanged, this, scheduleCount);

    // Cartas da coleção aberta: avisa uma vez, depois que a troca assenta (regra R3)
    m_priorityTimer->setSingleShot(true);
    m_priorityTimer->setInterval(300);
    connect(m_priorityTimer, &QTimer::timeout, this, &MainWindow::emitPriorityCards);

    if (m_loader) {
        connect(m_loader, &CatalogLoader::loaded, this, &MainWindow::applyCatalog);
        connect(m_loader, &CatalogLoader::cardTypesLoaded, m_deckEditorPage, &DeckEditorPage::setCardTypes);
        // Até os tipos chegarem, um deck aberto mostra tipos desconhecidos em
        // vez de ler a base inteira na thread da janela
        m_deckEditorPage->setCardTypes({});
        connect(m_loader, &CatalogLoader::failed, this, &MainWindow::showStatus);
        if (m_loader->isFirstLoadPending())
            showStatus(tr("Carregando o catálogo..."));
    } else {
        reloadCatalog();
    }
    setCollectionEditing(false);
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
    if (!leaveDeckEditor())
        return;
    m_pages->setCurrentWidget(m_mainMenu);
    updateNavigation();
}

void MainWindow::showCollection()
{
    m_pages->setCurrentWidget(m_collectionPage);
    setCollectionEditing(false);
}

void MainWindow::showLibrary()
{
    m_pages->setCurrentWidget(m_collectionPage);
    setCollectionEditing(true);
}

void MainWindow::setCollectionEditing(bool editing)
{
    using Ownership = vx::ui::CardFilterProxy::Ownership;

    m_editingCollection = editing;
    // Minha coleção: só as cartas que tenho, sem [-] [+].
    // Biblioteca: todas as cartas, com [-] [+].
    m_gridDelegate->setReadOnly(!editing);
    m_rowDelegate->setReadOnly(!editing);
    m_myCollectionTitle->setVisible(!editing);
    m_editCollectionButton->setVisible(!editing);
    m_myCollectionButton->setVisible(editing);
    m_proxy->setOwnership(editing ? Ownership::All : Ownership::Owned);
    updateSetVisibility();

    m_view->scrollToTop();
    m_view->viewport()->update();
    updateCount();
    updateNavigation();
    schedulePriorityCards();
}

void MainWindow::updateSetVisibility()
{
    // Coleções em que o usuário tem ao menos uma carta
    const QSet<QString> owned = m_editingCollection ? QSet<QString>() : m_model->ownedSetIds();
    // Busca do menu: todas as palavras digitadas precisam aparecer
    const QStringList words =
        m_setSearch ? vx::domain::searchKey(m_setSearch->text()).split(u' ', Qt::SkipEmptyParts) : QStringList();

    // "Todas" (primeiro item) fica sempre à vista. Só mexe no que muda: cada
    // setHidden refaz o leiaute do menu (milhares de coleções em Magic)
    m_setTree->setUpdatesEnabled(false);
    bool currentNotOwned = false;
    for (int i = 1; i < m_setTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_setTree->topLevelItem(i);
        const bool notOwned = !m_editingCollection && !owned.contains(item->data(0, kSetIdRole).toString());
        bool matches = true;
        if (!words.isEmpty()) {
            const QString key = item->data(0, kSetSearchRole).toString();
            for (const QString &word : words)
                matches = matches && key.contains(word);
        }
        const bool hidden = notOwned || !matches;
        if (item->isHidden() != hidden)
            item->setHidden(hidden);
        if (notOwned && item == m_setTree->currentItem())
            currentNotOwned = true;
    }
    m_setTree->setUpdatesEnabled(true);

    // Coleção aberta sumiu do menu por não ter cartas do usuário: mostra
    // "Todas". Escondida só pela busca, continua aberta (as cartas não somem
    // enquanto se digita).
    QTreeWidgetItem *current = m_setTree->currentItem();
    if ((!current || currentNotOwned) && m_setTree->topLevelItemCount() > 0) {
        m_setTree->setCurrentItem(m_setTree->topLevelItem(0));
        m_setTree->scrollToTop();
    }
}

void MainWindow::showDeck()
{
    if (!leaveDeckEditor())
        return;
    m_deckListPage->reload();
    m_pages->setCurrentWidget(m_deckListPage);
    updateNavigation();
}

void MainWindow::openDeck(qint64 deckId, bool created)
{
    m_deckEditorPage->openDeck(deckId, created);
    m_pages->setCurrentWidget(m_deckEditorPage);
    updateNavigation();
}

bool MainWindow::leaveDeckEditor()
{
    if (m_deckEditorPage && m_pages->currentWidget() == m_deckEditorPage)
        return m_deckEditorPage->confirmLeave();
    return true;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (!leaveDeckEditor()) {
        event->ignore();
        return;
    }
    QMainWindow::closeEvent(event);
}

void MainWindow::createMenuBar()
{
    // Arquivo: início, troca de biblioteca e sair
    QMenu *fileMenu = menuBar()->addMenu(tr("&Arquivo"));
    // Início: fecha a biblioteca e volta à escolha do cardgame
    QAction *home = fileMenu->addAction(tr("&Início"), this, &MainWindow::homeRequested);
    home->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Home));
    // Biblioteca: uma opção por cardgame, marcada a aberta
    QMenu *libraryMenu = fileMenu->addMenu(tr("&Biblioteca"));
    auto *group = new QActionGroup(this);
    group->setExclusive(true);
    for (const vx::foundation::LibraryInfo &info : vx::foundation::libraries()) {
        QAction *action = libraryMenu->addAction(info.name);
        action->setCheckable(true);
        action->setChecked(info.id == m_library.id);
        action->setData(info.id);
        group->addAction(action);
    }
    connect(group, &QActionGroup::triggered, this, [this, group](QAction *action) {
        const QString id = action->data().toString();
        // A marca volta para a biblioteca desta janela; se a troca acontecer,
        // a nova janela já abre com a escolhida marcada
        for (QAction *each : group->actions())
            each->setChecked(each->data().toString() == m_library.id);
        if (id != m_library.id)
            emit libraryRequested(id);
    });
    fileMenu->addSeparator();
    QAction *quit = fileMenu->addAction(tr("&Sair"), this, &QWidget::close);
    quit->setShortcut(QKeySequence::Quit);

    // Exibir: as áreas da biblioteca (antes na barra "Navegação")
    QMenu *viewMenu = menuBar()->addMenu(tr("&Exibir"));
    viewMenu->addAction(tr("&Menu principal"), QKeySequence(Qt::CTRL | Qt::Key_0), this, &MainWindow::showMainMenu);
    viewMenu->addSeparator();
    viewMenu->addAction(tr("Minha &coleção"), QKeySequence(Qt::CTRL | Qt::Key_1), this, &MainWindow::showCollection);
    viewMenu->addAction(tr("&Editar coleção"), QKeySequence(Qt::CTRL | Qt::Key_2), this, &MainWindow::showLibrary);
    viewMenu->addAction(tr("&Decks"), QKeySequence(Qt::CTRL | Qt::Key_3), this, &MainWindow::showDeck);

    // Catálogo: de onde vêm os dados e a atualização (outro programa, com
    // janela própria de progresso)
    QMenu *catalogMenu = menuBar()->addMenu(tr("&Catálogo"));
    m_sourcesAction = catalogMenu->addAction(tr("&Fontes de dados"), this, &MainWindow::showSources);
    m_sourcesAction->setVisible(m_hasSources);
    QAction *update = catalogMenu->addAction(tr("&Atualizar agora"), this, &MainWindow::updateRequested);
    update->setShortcut(QKeySequence::Refresh);
    update->setVisible(m_hasSources);
    catalogMenu->addSeparator();
    catalogMenu->addAction(tr("&Progresso da atualização..."), this, &MainWindow::updaterProgressRequested);

    // Ajuda: novidades da versão e sobre o programa
    QMenu *helpMenu = menuBar()->addMenu(tr("A&juda"));
    helpMenu->addAction(tr("&Novidades..."), this, [this] { WhatsNewDialog::showFor(this); });
    helpMenu->addSeparator();
    helpMenu->addAction(tr("&Sobre o VxCardBinder..."), this, [this] { showAboutDialog(this); });
}

void MainWindow::showSources()
{
    if (!m_hasSources) {
        showStatus(tr("A biblioteca %1 ainda não tem fontes de dados.").arg(m_library.name));
        return;
    }
    if (!leaveDeckEditor())
        return;
    m_sourcesPage->refresh(); // números do momento
    m_pages->setCurrentWidget(m_sourcesPage);
    updateNavigation();
}

void MainWindow::updateNavigation()
{
    QWidget *current = m_pages->currentWidget();
    m_countLabel->setVisible(current == m_collectionPage);
}


QWidget *MainWindow::createCollectionBar()
{
    auto *bar = new QWidget(this);
    auto *grid = new QGridLayout(bar);
    grid->setContentsMargins(8, 6, 8, 6);

    // Minha coleção: título no centro e "Editar Coleção" à esquerda, que abre
    // a biblioteca de cartas
    m_myCollectionTitle = new QLabel(tr("Minha coleção"), bar);
    QFont titleFont = m_myCollectionTitle->font();
    titleFont.setPointSize(titleFont.pointSize() + 2);
    titleFont.setBold(true);
    m_myCollectionTitle->setFont(titleFont);
    m_myCollectionTitle->setAlignment(Qt::AlignCenter);

    auto *editButton = new QPushButton(tr("Editar Coleção"), bar);
    editButton->setCursor(Qt::PointingHandCursor);
    editButton->setToolTip(tr("Abrir a biblioteca de cartas para incluir ou remover cartas"));
    connect(editButton, &QPushButton::clicked, this, &MainWindow::showLibrary);
    m_editCollectionButton = editButton;

    // Biblioteca: todas as cartas, sem filtro; "Minha coleção" à esquerda volta
    auto *backButton = new QPushButton(tr("Minha coleção"), bar);
    backButton->setCursor(Qt::PointingHandCursor);
    backButton->setToolTip(tr("Voltar para as cartas da sua coleção"));
    connect(backButton, &QPushButton::clicked, this, &MainWindow::showCollection);
    m_myCollectionButton = backButton;

    // Botão à esquerda, título no centro, visualização à direita. As colunas
    // das pontas têm a mesma largura mínima para o centro ficar centralizado.
    QWidget *viewToggle = createViewToggle(bar);
    grid->addWidget(editButton, 0, 0, Qt::AlignLeft);
    grid->addWidget(backButton, 0, 0, Qt::AlignLeft);
    grid->addWidget(m_myCollectionTitle, 0, 1);
    grid->addWidget(viewToggle, 0, 2, Qt::AlignRight);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(2, 1);
    const int sideWidth = qMax(viewToggle->sizeHint().width(),
                               qMax(editButton->sizeHint().width(), backButton->sizeHint().width()));
    grid->setColumnMinimumWidth(0, sideWidth);
    grid->setColumnMinimumWidth(2, sideWidth);

    // Busca por nome, embaixo do título: vale para "Minha coleção" e para a
    // biblioteca (onde as cartas entram na coleção). Acha a carta pelo nome
    // em português ou em inglês, sem diferenciar acentos.
    m_collectionSearch = new QLineEdit(bar);
    m_collectionSearch->setObjectName(QStringLiteral("collectionSearch"));
    m_collectionSearch->setPlaceholderText(tr("Buscar carta pelo nome (português ou inglês)…"));
    m_collectionSearch->setClearButtonEnabled(true);
    m_collectionSearch->setToolTip(tr("Digite parte do nome da carta, em português ou em inglês"));
    auto *searchTimer = new QTimer(this);
    searchTimer->setSingleShot(true);
    searchTimer->setInterval(250); // espera a pessoa parar de digitar
    connect(m_collectionSearch, &QLineEdit::textChanged, searchTimer, qOverload<>(&QTimer::start));
    connect(searchTimer, &QTimer::timeout, this,
            [this] { m_proxy->setSearchText(m_collectionSearch->text()); });
    // 30% da largura da barra, centralizada embaixo do título
    auto *searchRow = new QHBoxLayout;
    searchRow->setContentsMargins(0, 0, 0, 0);
    searchRow->addStretch(35);
    searchRow->addWidget(m_collectionSearch, 30);
    searchRow->addStretch(35);
    grid->addLayout(searchRow, 1, 0, 1, 3);
    return bar;
}

QWidget *MainWindow::createViewToggle(QWidget *parent)
{
    auto *toggle = new QWidget(parent);
    auto *layout = new QHBoxLayout(toggle);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);

    m_viewButtons = new QButtonGroup(toggle);
    m_viewButtons->setExclusive(true);
    const QList<std::tuple<QString, CardViewMode, QIcon>> options = {
        {tr("Miniaturas"), CardViewMode::Thumbnails, viewModeIcon(CardViewMode::Thumbnails)},
        {tr("Lista"), CardViewMode::List, viewModeIcon(CardViewMode::List)}};
    for (const auto &[label, mode, icon] : options) {
        auto *button = new QToolButton(toggle);
        button->setText(label);
        button->setToolTip(tr("Ver as cartas em %1").arg(label.toLower()));
        button->setIcon(icon);
        button->setCheckable(true);
        button->setChecked(mode == CardViewMode::Thumbnails);
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        m_viewButtons->addButton(button, static_cast<int>(mode));
        layout->addWidget(button);
    }
    connect(m_viewButtons, &QButtonGroup::idClicked, this,
            [this](int id) { setCardViewMode(static_cast<CardViewMode>(id)); });
    return toggle;
}

QIcon MainWindow::viewModeIcon(CardViewMode mode) const
{
    // Desenhado na cor do texto: 4 cartas (miniaturas) ou 3 linhas (lista)
    QPixmap pixmap(32, 32);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(palette().buttonText());
    if (mode == CardViewMode::Thumbnails) {
        for (int row = 0; row < 2; ++row)
            for (int col = 0; col < 2; ++col)
                painter.drawRoundedRect(QRectF(5 + col * 12, 3 + row * 14, 10, 12), 2, 2);
    } else {
        for (int row = 0; row < 3; ++row) {
            painter.drawRoundedRect(QRectF(4, 6 + row * 8, 4, 4), 1, 1);
            painter.drawRoundedRect(QRectF(11, 6 + row * 8, 17, 4), 1, 1);
        }
    }
    return QIcon(pixmap);
}

void MainWindow::setCardViewMode(CardViewMode mode)
{
    // Mantém a carta atual à vista ao trocar
    const QModelIndex current = m_view->currentIndex();
    // setViewMode muda movimento, fluxo e quebra de linha; por isso eles vêm
    // depois. No IconMode o movimento padrão é Free, que guarda a posição de
    // cada célula e não reorganiza a grade quando a largura muda.
    if (mode == CardViewMode::Thumbnails) {
        // Células de tamanho fixo que se reorganizam com a largura
        m_view->setItemDelegate(m_gridDelegate);
        m_view->setViewMode(QListView::IconMode);
        m_view->setMovement(QListView::Static);
        m_view->setFlow(QListView::LeftToRight);
        m_view->setWrapping(true);
        m_view->setSpacing(0);
        m_view->setUniformItemSizes(true);
        m_view->setGridSize(vx::ui::CardDelegate::cellSize() + QSize(12, 12));
        m_view->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    } else {
        // Uma linha por carta, da largura da lista (o tamanho muda com a
        // largura, por isso sem uniformItemSizes)
        m_view->setItemDelegate(m_rowDelegate);
        m_view->setViewMode(QListView::ListMode);
        m_view->setMovement(QListView::Static);
        m_view->setFlow(QListView::TopToBottom);
        m_view->setWrapping(false);
        m_view->setSpacing(0);
        m_view->setUniformItemSizes(false);
        m_view->setGridSize(QSize());
    }
    m_rowHeader->setVisible(mode == CardViewMode::List);
    if (m_viewButtons)
        if (QAbstractButton *button = m_viewButtons->button(static_cast<int>(mode)))
            button->setChecked(true);
    m_view->doItemsLayout();
    if (current.isValid())
        m_view->scrollTo(current, QAbstractItemView::PositionAtCenter);
}

void MainWindow::saveQuantity(const QString &cardId, int variant, int quantity)
{
    if (!m_collection->setQuantity(cardId, variant, quantity))
        showStatus(tr("Não foi possível salvar a quantidade: %1").arg(m_collection->lastError()));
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

    // Em "Todas" a lista é enorme: prioriza só o começo dela
    constexpr int kMaxPriorityCards = 1000; // maior coleção tem ~430
    QStringList ids;
    QSet<QString> seen;
    for (int row = 0; row < m_proxy->rowCount() && ids.size() < kMaxPriorityCards; ++row) {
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
    // Com leitor: a consulta roda na thread dele e o resultado chega em
    // applyCatalog. Sem leitor (testes), lê aqui mesmo.
    if (m_loader) {
        m_loader->requestLoad();
        return;
    }
    const QList<vx::domain::CatalogEntry> entries = m_repository->loadCatalog();
    applyCatalog(entries, m_repository->loadDisplaySets(), vx::ui::CardListModel::buildIndex(entries));
}

void MainWindow::applyCatalog(const QList<vx::domain::CatalogEntry> &entries,
                              const QList<vx::domain::CardSet> &sets, const vx::ui::CatalogIndex &index)
{
    m_model->setEntries(entries, index);
    // Menu lateral só é refeito quando as coleções mudam
    QStringList signature;
    signature.reserve(sets.size());
    for (const vx::domain::CardSet &set : sets)
        signature << set.id + u'\x1f' + set.name + u'\x1f' + set.serieName + u'\x1f' + set.releaseDate
                         + u'\x1f' + set.symbolUrl;
    if (signature != m_setTreeSignature) {
        m_setTreeSignature = std::move(signature);
        rebuildSetTree(sets);
    }
    updateSetVisibility();
    updateCount();
    schedulePriorityCards();
    if (statusBar()->currentMessage() == tr("Carregando o catálogo..."))
        statusBar()->clearMessage();
}

void MainWindow::rebuildSetTree(const QList<vx::domain::CardSet> &sets)
{
    const QString previous = m_proxy->setId();

    QSignalBlocker blocker(m_setTree);
    m_setTree->clear();

    // "Todas" no topo: as cartas de todas as coleções, na ordem da lista
    auto *all = new QTreeWidgetItem(m_setTree, {tr("Todas")});
    all->setData(0, kSetIdRole, vx::ui::CardFilterProxy::kAllSets);
    applySetIcon(all);
    all->setToolTip(0, tr("Cartas de todas as coleções, da mais recente para a mais antiga"));
    QFont allFont = all->font(0);
    allFont.setBold(true);
    all->setFont(0, allFont);

    // Lista única de coleções com cartas, da mais recente para a mais antiga
    QTreeWidgetItem *toSelect = previous == vx::ui::CardFilterProxy::kAllSets ? all : nullptr;
    QStringList setOrder;
    QHash<QString, QString> setSymbols; // raridade de Magic: símbolo da coleção de cada carta
    for (const vx::domain::CardSet &set : sets) {
        setOrder << set.id;
        if (!set.symbolUrl.isEmpty())
            setSymbols.insert(set.id, set.symbolUrl);
        auto *item = new QTreeWidgetItem(m_setTree, {set.name, formatReleaseMonth(set.releaseDate)});
        item->setData(0, kSetIdRole, set.id);
        item->setData(0, kSetSymbolRole, set.symbolUrl);
        item->setData(0, kSetSearchRole,
                      vx::domain::searchKey(set.name + u' ' + set.serieName + u' ' + set.id));
        applySetIcon(item);
        item->setToolTip(0, set.serieName.isEmpty() ? set.name : set.name + u"\n" + set.serieName);
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        if (set.id == previous)
            toSelect = item;
    }

    m_proxy->setSetOrder(setOrder);
    m_model->setSetSymbols(std::move(setSymbols));

    // Mantém a coleção aberta; na primeira vez, a mais recente (logo abaixo de "Todas")
    if (!toSelect)
        toSelect = m_setTree->topLevelItem(m_setTree->topLevelItemCount() > 1 ? 1 : 0);

    if (toSelect) {
        m_setTree->setCurrentItem(toSelect);
        m_setTree->scrollToItem(toSelect);
    }
    blocker.unblock();
    selectSet(toSelect);
}

void MainWindow::applySetIcon(QTreeWidgetItem *item)
{
    // Coleção sem símbolo (ou ainda baixando): espaço vazio, para os nomes
    // ficarem alinhados
    QPixmap icon(kSetIconSize, kSetIconSize);
    icon.fill(Qt::transparent);
    const QString symbolUrl = item->data(0, kSetSymbolRole).toString();
    QPixmap symbol = symbolUrl.isEmpty() ? QPixmap() : m_images->setSymbol(symbolUrl);
    if (!symbol.isNull() && QUrl(symbolUrl).path().endsWith(QLatin1String(".svg"))) {
        // Símbolo em SVG sem cor (Magic, Scryfall): pinta com a cor do texto,
        // para aparecer no tema claro e no escuro
        QPainter tint(&symbol);
        tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
        tint.fillRect(symbol.rect(), m_setTree->palette().color(QPalette::Text));
    }
    if (!symbol.isNull()) {
        const QPixmap scaled = symbol.scaled(icon.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QPainter painter(&icon);
        painter.drawPixmap((icon.width() - scaled.width()) / 2, (icon.height() - scaled.height()) / 2, scaled);
    }
    item->setIcon(0, QIcon(icon));
}

void MainWindow::refreshSetIcons(const QStringList &symbolUrls)
{
    // Uma passada pelo menu para o lote inteiro de símbolos
    const QSet<QString> ready(symbolUrls.cbegin(), symbolUrls.cend());
    for (int i = 0; i < m_setTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_setTree->topLevelItem(i);
        if (ready.contains(item->data(0, kSetSymbolRole).toString()))
            applySetIcon(item);
    }
}

void MainWindow::selectSet(QTreeWidgetItem *item)
{
    if (!item)
        return;
    const QString setId = item->data(0, kSetIdRole).toString();
    if (setId.isEmpty())
        return;
    applySetFilter(setId);
}

void MainWindow::applySetFilter(const QString &setId)
{
    const bool changed = setId != m_proxy->setId();
    m_proxy->setSetId(setId);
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
