#include "deck_editor_page.h"

#include "domain/catalog.h"
#include "domain/deck.h"
#include "storage/deck_repository.h"
#include "ui/card_delegate.h"
#include "ui/card_list_model.h"
#include "ui/deck_card_proxy.h"
#include "ui/deck_contents.h"
#include "ui/image_cache.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QSplitter>
#include <QStackedLayout>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <tuple>
#include <utility>

using vx::ui::CardListModel;
using vx::ui::DeckCardProxy;

namespace {

// Cor de cada grupo nas estatísticas (bolinha ao lado do nome)
const QColor kPokemonColor(0xE5, 0x4B, 0x4B);
const QColor kTrainerColor(0x3B, 0x7D, 0xD8);
const QColor kStadiumColor(0x2E, 0x9E, 0x5B);
const QColor kAceSpecColor(0xC2, 0x4B, 0xD8);
const QColor kEnergyColor(0xF2, 0xB1, 0x1E);
const QColor kUnknownColor(0x8A, 0x8A, 0x8A);

QPixmap dot(const QColor &color)
{
    QPixmap pixmap(12, 12);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(QRectF(1, 1, 10, 10));
    return pixmap;
}

// Grade de cartas com o mesmo desenho da Coleção
QListView *makeCardGrid(vx::ui::ImageCache *images, bool readOnly, QWidget *parent)
{
    auto *view = new QListView(parent);
    view->setViewMode(QListView::IconMode);
    view->setMovement(QListView::Static);
    view->setFlow(QListView::LeftToRight);
    view->setWrapping(true);
    view->setResizeMode(QListView::Adjust);
    view->setLayoutMode(QListView::Batched);
    view->setUniformItemSizes(true);
    view->setGridSize(vx::ui::CardDelegate::cellSize() + QSize(12, 12));
    view->setSelectionMode(QAbstractItemView::SingleSelection);
    view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    view->setMouseTracking(true);
    auto *delegate = new vx::ui::CardDelegate(images, view);
    delegate->setReadOnly(readOnly);
    view->setItemDelegate(delegate);
    return view;
}

QLabel *boldLabel(const QString &text, QWidget *parent, int extraPoints = 0)
{
    auto *label = new QLabel(text, parent);
    QFont font = label->font();
    font.setBold(true);
    font.setPointSize(font.pointSize() + extraPoints);
    label->setFont(font);
    return label;
}

} // namespace

DeckEditorPage::DeckEditorPage(vx::storage::DeckRepository *decks, vx::ui::CardListModel *cards,
                               vx::ui::ImageCache *images, QWidget *parent)
    : QWidget(parent)
    , m_decks(decks)
    , m_cards(cards)
    , m_contents(new vx::ui::DeckContents(this))
    , m_deckProxy(new DeckCardProxy(DeckCardProxy::Mode::Deck, m_contents, this))
    , m_collectionProxy(new DeckCardProxy(DeckCardProxy::Mode::Collection, m_contents, this))
    , m_saveTimer(new QTimer(this))
    , m_noticeTimer(new QTimer(this))
{
    m_deckProxy->setSourceModel(cards);
    m_collectionProxy->setSourceModel(cards);

    // Em cima: cartas do deck (o contador muda a quantidade no deck)
    m_deckView = makeCardGrid(images, false, this);
    m_deckView->setObjectName(QStringLiteral("deckView"));
    m_deckView->setModel(m_deckProxy);
    m_deckView->setToolTip(tr("Use [-] e [+] para tirar ou pôr cópias no deck"));
    connect(m_deckProxy, &DeckCardProxy::stepRequested, this, &DeckEditorPage::step);

    // Deck vazio: dica no lugar da grade
    m_emptyDeckHint = new QLabel(tr("O deck está vazio.\nClique nas cartas da sua coleção, abaixo, para colocá-las aqui."),
                                 this);
    m_emptyDeckHint->setAlignment(Qt::AlignCenter);
    m_emptyDeckHint->setForegroundRole(QPalette::PlaceholderText);
    auto *deckArea = new QWidget(this);
    auto *deckStack = new QStackedLayout(deckArea);
    deckStack->addWidget(m_deckView);
    deckStack->addWidget(m_emptyDeckHint);

    auto *top = new QWidget(this);
    auto *topLayout = new QHBoxLayout(top);
    topLayout->setContentsMargins(0, 0, 0, 0);
    topLayout->setSpacing(8);
    topLayout->addWidget(deckArea, 1);
    topLayout->addWidget(createStatsPanel(), 0);

    // Embaixo: cartas da coleção (clique põe uma cópia no deck)
    m_collectionView = makeCardGrid(images, true, this);
    m_collectionView->setObjectName(QStringLiteral("collectionView"));
    m_collectionView->setModel(m_collectionProxy);
    m_collectionView->setCursor(Qt::PointingHandCursor);
    connect(m_collectionView, &QListView::clicked, this, &DeckEditorPage::addFromCollection);

    auto *bottom = new QWidget(this);
    auto *bottomLayout = new QVBoxLayout(bottom);
    bottomLayout->setContentsMargins(0, 0, 0, 0);
    bottomLayout->setSpacing(4);
    bottomLayout->addWidget(createCollectionBar());
    bottomLayout->addWidget(m_collectionView, 1);

    auto *splitter = new QSplitter(Qt::Vertical, this);
    splitter->addWidget(top);
    splitter->addWidget(bottom);
    splitter->setChildrenCollapsible(false);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 8, 12, 8);
    layout->setSpacing(8);
    layout->addWidget(createHeader());
    layout->addWidget(splitter, 1);

    // Mudanças salvas logo depois, em lote
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(400);
    connect(m_saveTimer, &QTimer::timeout, this, &DeckEditorPage::saveNow);
    m_noticeTimer->setSingleShot(true);
    m_noticeTimer->setInterval(5000);
    connect(m_noticeTimer, &QTimer::timeout, this, [this] { m_notice->clear(); });

    connect(m_contents, &vx::ui::DeckContents::changed, this, &DeckEditorPage::updateStats);
    auto updateCollectionCount = [this] {
        m_collectionCount->setText(tr("%n carta(s)", nullptr, m_collectionProxy->rowCount()));
    };
    connect(m_collectionProxy, &QAbstractItemModel::rowsInserted, this, updateCollectionCount);
    connect(m_collectionProxy, &QAbstractItemModel::rowsRemoved, this, updateCollectionCount);
    connect(m_collectionProxy, &QAbstractItemModel::modelReset, this, updateCollectionCount);
    connect(m_collectionProxy, &QAbstractItemModel::layoutChanged, this, updateCollectionCount);
    updateCollectionCount();
    updateStats();
}

QWidget *DeckEditorPage::createHeader()
{
    auto *header = new QWidget(this);
    auto *layout = new QHBoxLayout(header);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    auto *back = new QPushButton(tr("← Meus Decks"), header);
    back->setCursor(Qt::PointingHandCursor);
    connect(back, &QPushButton::clicked, this, [this] {
        saveNow();
        emit backRequested();
    });

    m_nameEdit = new QLineEdit(header);
    m_nameEdit->setPlaceholderText(tr("Nome do deck"));
    m_nameEdit->setMaxLength(80);
    QFont nameFont = m_nameEdit->font();
    nameFont.setPointSize(nameFont.pointSize() + 4);
    nameFont.setBold(true);
    m_nameEdit->setFont(nameFont);
    m_nameEdit->setFrame(false);
    m_nameEdit->setToolTip(tr("Clique para renomear o deck"));
    connect(m_nameEdit, &QLineEdit::editingFinished, this, &DeckEditorPage::commitName);

    layout->addWidget(back);
    layout->addSpacing(8);
    layout->addWidget(m_nameEdit, 1);
    return header;
}

QWidget *DeckEditorPage::createStatsPanel()
{
    auto *panel = new QFrame(this);
    panel->setObjectName(QStringLiteral("deckStats"));
    panel->setFrameShape(QFrame::StyledPanel);
    panel->setFixedWidth(250);

    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(6);

    layout->addWidget(boldLabel(tr("Estatísticas do deck"), panel, 1));

    m_totalLabel = boldLabel(QString(), panel, 10);
    m_totalLabel->setObjectName(QStringLiteral("stat:total"));
    m_totalLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_totalLabel);

    m_totalBar = new QProgressBar(panel);
    m_totalBar->setRange(0, vx::domain::kDeckSize);
    m_totalBar->setTextVisible(false);
    m_totalBar->setFixedHeight(8);
    layout->addWidget(m_totalBar);
    layout->addSpacing(6);

    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(6);
    grid->setColumnStretch(2, 1);
    int row = 0;
    auto addRow = [&](const QColor &color, const QString &name, const QString &tip, bool indented) {
        auto *icon = new QLabel(panel);
        icon->setPixmap(dot(color));
        auto *label = new QLabel(name, panel);
        label->setToolTip(tip);
        if (indented)
            label->setIndent(12);
        auto *value = boldLabel(QStringLiteral("0"), panel, 1);
        value->setObjectName(QStringLiteral("stat:") + name);
        value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        grid->addWidget(icon, row, 0);
        grid->addWidget(label, row, 1);
        grid->addWidget(value, row, 2);
        ++row;
        return std::pair{label, value};
    };
    m_pokemonValue = addRow(kPokemonColor, tr("Pokémon"), tr("Cartas de Pokémon"), false).second;
    m_trainerValue = addRow(kTrainerColor, tr("Treinadores"),
                            tr("Todas as cartas de Treinador, incluindo Estádios e ACE SPEC"), false)
                         .second;
    m_stadiumValue = addRow(kStadiumColor, tr("Ginásios"), tr("Treinadores do tipo Estádio"), true).second;
    m_aceSpecValue = addRow(kAceSpecColor, tr("ACE SPEC"),
                            tr("Cartas ACE SPEC (máximo de %1 por deck)").arg(vx::domain::kMaxAceSpec), true)
                         .second;
    m_energyValue = addRow(kEnergyColor, tr("Energias"), tr("Cartas de Energia"), false).second;
    std::tie(m_unknownLabel, m_unknownValue) =
        addRow(kUnknownColor, tr("Sem categoria"), tr("Cartas cujo tipo a fonte ainda não informou"), false);
    layout->addLayout(grid);

    m_notice = new QLabel(panel);
    m_notice->setObjectName(QStringLiteral("notice"));
    m_notice->setWordWrap(true);
    QPalette noticePalette = m_notice->palette();
    noticePalette.setColor(QPalette::WindowText, QColor(0xC6, 0x28, 0x28));
    m_notice->setPalette(noticePalette);
    layout->addWidget(m_notice);
    layout->addStretch();
    return panel;
}

QWidget *DeckEditorPage::createCollectionBar()
{
    auto *bar = new QWidget(this);
    auto *layout = new QHBoxLayout(bar);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(8);

    layout->addWidget(boldLabel(tr("Minha coleção"), bar, 2));
    m_collectionCount = new QLabel(bar);
    m_collectionCount->setForegroundRole(QPalette::PlaceholderText);
    layout->addWidget(m_collectionCount);
    layout->addStretch();

    m_search = new QLineEdit(bar);
    m_search->setPlaceholderText(tr("Buscar pelo nome…"));
    m_search->setClearButtonEnabled(true);
    m_search->setMinimumWidth(220);
    // Espera a digitação parar para filtrar o catálogo inteiro
    auto *searchTimer = new QTimer(this);
    searchTimer->setSingleShot(true);
    searchTimer->setInterval(250);
    connect(m_search, &QLineEdit::textChanged, searchTimer, qOverload<>(&QTimer::start));
    connect(searchTimer, &QTimer::timeout, this, [this] { m_collectionProxy->setSearchText(m_search->text()); });

    m_kindFilter = new QComboBox(bar);
    m_kindFilter->addItem(tr("Todos os tipos"), int(DeckCardProxy::KindFilter::All));
    m_kindFilter->addItem(tr("Pokémon"), int(DeckCardProxy::KindFilter::Pokemon));
    m_kindFilter->addItem(tr("Treinadores"), int(DeckCardProxy::KindFilter::Trainer));
    m_kindFilter->addItem(tr("Ginásios"), int(DeckCardProxy::KindFilter::Stadium));
    m_kindFilter->addItem(tr("ACE SPEC"), int(DeckCardProxy::KindFilter::AceSpec));
    m_kindFilter->addItem(tr("Energias"), int(DeckCardProxy::KindFilter::Energy));
    connect(m_kindFilter, &QComboBox::currentIndexChanged, this, [this] {
        m_collectionProxy->setKindFilter(
            static_cast<DeckCardProxy::KindFilter>(m_kindFilter->currentData().toInt()));
    });

    m_showAll = new QCheckBox(tr("Mostrar cartas que não tenho"), bar);
    m_showAll->setToolTip(tr("Inclui todo o catálogo, sem limitar às cópias da sua coleção"));
    connect(m_showAll, &QCheckBox::toggled, this, [this](bool on) { m_collectionProxy->setShowAllCards(on); });

    layout->addWidget(m_search);
    layout->addWidget(m_kindFilter);
    layout->addWidget(m_showAll);
    return bar;
}

void DeckEditorPage::openDeck(qint64 deckId, bool created)
{
    saveNow();
    m_deckId = deckId;
    m_dirty = false;
    m_notice->clear();

    // Tipos lidos a cada abertura: a sincronização pode ter trazido categorias novas
    m_contents->setCardTypes(m_decks->loadCardTypes());

    QString name;
    for (const vx::domain::DeckSummary &deck : m_decks->listDecks()) {
        if (deck.id == deckId) {
            name = deck.name;
            break;
        }
    }
    m_savedName = name;
    m_nameEdit->setText(name);

    QStringList order;
    const vx::domain::DeckQuantities cards = m_decks->loadCards(deckId, &order);
    QHash<QString, QString> names;
    for (auto it = cards.cbegin(); it != cards.cend(); ++it) {
        const qsizetype hash = it.key().lastIndexOf(u'#');
        const QModelIndex card = m_cards->indexOfCard(it.key().left(hash), it.key().mid(hash + 1).toInt());
        names.insert(it.key(), card.data(Qt::DisplayRole).toString());
    }
    m_contents->reset(cards, order, names);

    if (created) {
        m_nameEdit->setFocus();
        m_nameEdit->selectAll();
    } else {
        m_collectionView->setFocus();
    }
}

void DeckEditorPage::addFromCollection(const QModelIndex &index)
{
    if (index.isValid())
        addCard(m_collectionProxy->mapToSource(index));
}

void DeckEditorPage::step(const QModelIndex &index, int delta)
{
    const QModelIndex source = m_deckProxy->mapToSource(index);
    if (delta < 0) {
        m_contents->remove(source.data(CardListModel::CardIdRole).toString(),
                           source.data(CardListModel::VariantRole).toInt());
        scheduleSave();
        return;
    }
    addCard(source);
}

void DeckEditorPage::addCard(const QModelIndex &catalogIndex)
{
    const QString cardId = catalogIndex.data(CardListModel::CardIdRole).toString();
    const int variant = catalogIndex.data(CardListModel::VariantRole).toInt();
    const QString name = catalogIndex.data(Qt::DisplayRole).toString();
    const vx::domain::DeckAddCheck check =
        m_contents->add(cardId, variant, name, m_collectionProxy->available(catalogIndex));
    if (check != vx::domain::DeckAddCheck::Ok) {
        showNotice(vx::ui::deckAddCheckMessage(check, name));
        return;
    }
    m_notice->clear();
    scheduleSave();
}

void DeckEditorPage::updateStats()
{
    const vx::domain::DeckStats stats = m_contents->stats();
    m_totalLabel->setText(QStringLiteral("%1/%2").arg(stats.total).arg(vx::domain::kDeckSize));
    m_totalBar->setValue(std::min(stats.total, vx::domain::kDeckSize));
    m_totalLabel->setToolTip(stats.total == vx::domain::kDeckSize
                                 ? tr("Deck completo")
                                 : tr("Faltam %1 cartas").arg(vx::domain::kDeckSize - stats.total));
    m_pokemonValue->setText(QString::number(stats.pokemon));
    m_trainerValue->setText(QString::number(stats.trainers));
    m_stadiumValue->setText(QString::number(stats.stadiums));
    m_aceSpecValue->setText(QStringLiteral("%1/%2").arg(stats.aceSpecs).arg(vx::domain::kMaxAceSpec));
    m_energyValue->setText(QString::number(stats.energies));
    m_unknownValue->setText(QString::number(stats.unknown));
    m_unknownLabel->setVisible(stats.unknown > 0);
    m_unknownValue->setVisible(stats.unknown > 0);

    auto *stack = qobject_cast<QStackedLayout *>(m_deckView->parentWidget()->layout());
    if (stack)
        stack->setCurrentWidget(stats.total > 0 ? static_cast<QWidget *>(m_deckView) : m_emptyDeckHint);
}

void DeckEditorPage::scheduleSave()
{
    m_dirty = true;
    m_saveTimer->start();
}

void DeckEditorPage::saveNow()
{
    commitName();
    m_saveTimer->stop();
    // Só grava o que mudou (gravar atualiza a data e a ordem da lista de decks)
    if (m_deckId == 0 || !m_dirty)
        return;
    if (!m_decks->saveCards(m_deckId, m_contents->cards(), m_contents->order())) {
        emit statusMessage(tr("Não foi possível salvar o deck: %1").arg(m_decks->lastError()));
        return;
    }
    m_dirty = false;
}

void DeckEditorPage::commitName()
{
    const QString name = m_nameEdit->text().trimmed();
    if (m_deckId == 0 || name.isEmpty() || name == m_savedName) {
        if (name.isEmpty())
            m_nameEdit->setText(m_savedName);
        return;
    }
    if (!m_decks->renameDeck(m_deckId, name)) {
        emit statusMessage(tr("Não foi possível renomear o deck: %1").arg(m_decks->lastError()));
        return;
    }
    m_savedName = name;
}

void DeckEditorPage::showNotice(const QString &text)
{
    m_notice->setText(text);
    m_noticeTimer->start();
}
