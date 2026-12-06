#include "deck_editor_page.h"

#include "domain/catalog.h"
#include "domain/deck.h"
#include "storage/deck_repository.h"
#include "ui/card_delegate.h"
#include "ui/card_list_model.h"
#include "ui/deck_card_proxy.h"
#include "ui/deck_analysis_view.h"
#include "ui/deck_contents.h"
#include "ui/image_cache.h"
#include "ui/type_icon.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMessageBox>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QShortcut>
#include <QSlider>
#include <QSplitter>
#include <QStyle>
#include <QStackedLayout>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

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
const QColor kRadiantColor(0xF5, 0x7C, 0x2A);
const QColor kUnknownColor(0x8A, 0x8A, 0x8A);

// Tamanho das cartas escolhido por último (vale para todos os decks)
const QString kCardScaleKey = QStringLiteral("decks/cardScale");
const QString kCollectionOrderKey = QStringLiteral("decks/collectionNewestFirst");
const QString kColumnsKey = QStringLiteral("decks/editorColumns"); // largura do painel de análise
constexpr int kScaleWheelStep = 5; // % por "dente" da roda com Ctrl
constexpr int kGridSpacing = 12;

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
QListView *makeCardGrid(vx::ui::CardDelegate *delegate, QWidget *parent)
{
    auto *view = new QListView(parent);
    view->setViewMode(QListView::IconMode);
    view->setMovement(QListView::Static);
    view->setFlow(QListView::LeftToRight);
    view->setWrapping(true);
    view->setResizeMode(QListView::Adjust);
    view->setLayoutMode(QListView::Batched);
    view->setUniformItemSizes(true);
    view->setSelectionMode(QAbstractItemView::SingleSelection);
    view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    view->setMouseTracking(true);
    delegate->setParent(view);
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

// Nome do formato no seletor e nas mensagens
QString formatName(vx::domain::DeckFormat format)
{
    using vx::domain::DeckFormat;
    switch (format) {
    case DeckFormat::Standard:
        return QCoreApplication::translate("DeckEditorPage", "Padrão");
    case DeckFormat::Expanded:
        return QCoreApplication::translate("DeckEditorPage", "Expandido");
    case DeckFormat::Pioneer:
        return QStringLiteral("Pioneer");
    case DeckFormat::Modern:
        return QStringLiteral("Modern");
    case DeckFormat::Legacy:
        return QStringLiteral("Legacy");
    case DeckFormat::Vintage:
        return QStringLiteral("Vintage");
    case DeckFormat::Pauper:
        return QStringLiteral("Pauper");
    case DeckFormat::Commander:
        return QStringLiteral("Commander");
    case DeckFormat::Unlimited:
        break;
    }
    return QCoreApplication::translate("DeckEditorPage", "Livre");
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
    , m_deckDelegate(new vx::ui::CardDelegate(images))
    , m_collectionDelegate(new vx::ui::CardDelegate(images))
    , m_noticeTimer(new QTimer(this))
{
    m_images = images;
    // Jogo da biblioteca: regras, formatos, filtros e estatísticas
    m_contents->setGame(decks->game());
    // Símbolos de Magic chegam depois do primeiro desenho dos filtros
    if (m_contents->game() == vx::domain::Game::Magic && images)
        connect(images, &vx::ui::ImageCache::setSymbolsReady, this, &DeckEditorPage::refreshIconFilters);
    m_deckProxy->setSourceModel(cards);
    m_collectionProxy->setSourceModel(cards);

    // Em cima: cartas do deck (o contador muda a quantidade no deck)
    m_deckView = makeCardGrid(m_deckDelegate, this);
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

    // À direita, a altura toda: Resumo, Avaliação, Simulação e Sugestões
    m_analysisView = new vx::ui::DeckAnalysisView(m_contents->game(), createStatsPanel(), this);
    m_analysisView->setMinimumWidth(300);
    m_analysisView->setCandidateProvider([this]() -> const QList<vx::analysis::Candidate> & {
        return suggestionCandidates();
    });
    m_analysisView->setCoOccurrenceProvider([this] {
        vx::analysis::CoOccurrence co;
        suggestionCandidates(); // garante o mapa id -> nome
        for (const QStringList &ids : m_decks->loadDeckCardIds(m_deckId)) {
            QStringList names;
            for (const QString &id : ids)
                names << m_candidateNames.value(id);
            co.addDeck(names);
        }
        return co;
    });
    connect(m_analysisView, &vx::ui::DeckAnalysisView::addCardRequested, this,
            [this](const QString &cardId, int variant) {
                const QModelIndex index = m_cards->indexOfCard(cardId, variant);
                if (index.isValid())
                    addCard(index);
            });
    // Catálogo recarregado: novas cartas para sugerir
    auto invalidateCandidates = [this] {
        m_candidatesValid = false;
        m_analysisView->invalidateSuggestions();
    };
    connect(cards, &QAbstractItemModel::modelReset, this, invalidateCandidates);
    connect(cards, &QAbstractItemModel::rowsInserted, this, invalidateCandidates);
    connect(cards, &QAbstractItemModel::rowsRemoved, this, invalidateCandidates);

    auto *top = new QWidget(this);
    auto *topLayout = new QHBoxLayout(top);
    topLayout->setContentsMargins(0, 0, 0, 0);
    topLayout->setSpacing(8);
    topLayout->addWidget(deckArea, 1);

    // Embaixo: cartas da coleção (clique põe uma cópia no deck)
    m_collectionDelegate->setReadOnly(true);
    m_collectionView = makeCardGrid(m_collectionDelegate, this);
    m_collectionView->setObjectName(QStringLiteral("collectionView"));
    m_collectionView->setModel(m_collectionProxy);
    m_collectionView->setCursor(Qt::PointingHandCursor);
    connect(m_collectionView, &QListView::clicked, this, &DeckEditorPage::addFromCollection);

    // Ctrl + roda do mouse sobre qualquer grade muda o tamanho das cartas
    m_deckView->viewport()->installEventFilter(this);
    m_collectionView->viewport()->installEventFilter(this);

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

    // Esquerda: deck em cima, coleção embaixo. Direita: painel de análise.
    auto *columns = new QSplitter(Qt::Horizontal, this);
    columns->setObjectName(QStringLiteral("deckColumns"));
    columns->addWidget(splitter);
    columns->addWidget(m_analysisView);
    columns->setChildrenCollapsible(false);
    columns->setStretchFactor(0, 1);
    columns->setStretchFactor(1, 0);
    columns->setSizes({900, 380});
    const QByteArray columnState = QSettings().value(kColumnsKey).toByteArray();
    if (!columnState.isEmpty())
        columns->restoreState(columnState);
    connect(columns, &QSplitter::splitterMoved, this,
            [columns] { QSettings().setValue(kColumnsKey, columns->saveState()); });

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 8, 12, 8);
    layout->setSpacing(8);
    layout->addWidget(createHeader());
    layout->addWidget(columns, 1);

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

    const int savedScale = QSettings().value(kCardScaleKey, kDefaultCardScale).toInt();
    setCardScale(savedScale);
    setCollectionNewestFirst(QSettings().value(kCollectionOrderKey, false).toBool());
    setDirty(false);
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
        if (confirmLeave())
            emit backRequested();
    });

    m_nameEdit = new QLineEdit(header);
    m_nameEdit->setObjectName(QStringLiteral("deckName"));
    m_nameEdit->setPlaceholderText(tr("Nome do deck"));
    m_nameEdit->setMaxLength(80);
    QFont nameFont = m_nameEdit->font();
    nameFont.setPointSize(nameFont.pointSize() + 4);
    nameFont.setBold(true);
    m_nameEdit->setFont(nameFont);
    m_nameEdit->setFrame(false);
    m_nameEdit->setToolTip(tr("Clique para renomear o deck"));
    connect(m_nameEdit, &QLineEdit::textEdited, this, [this] { setDirty(true); });

    // Tamanho das cartas: barra deslizante entre "A" pequeno e "A" grande
    auto *sizeLabel = new QLabel(tr("Tamanho das cartas"), header);
    sizeLabel->setForegroundRole(QPalette::PlaceholderText);
    auto *smaller = new QLabel(QStringLiteral("A"), header);
    auto *larger = new QLabel(QStringLiteral("A"), header);
    QFont small = smaller->font();
    small.setPointSize(std::max(small.pointSize() - 2, 6));
    smaller->setFont(small);
    QFont big = larger->font();
    big.setPointSize(big.pointSize() + 6);
    big.setBold(true);
    larger->setFont(big);
    m_scaleSlider = new QSlider(Qt::Horizontal, header);
    m_scaleSlider->setObjectName(QStringLiteral("cardScale"));
    m_scaleSlider->setRange(kMinCardScale, kMaxCardScale);
    m_scaleSlider->setSingleStep(kScaleWheelStep);
    m_scaleSlider->setPageStep(10);
    m_scaleSlider->setFixedWidth(160);
    m_scaleSlider->setToolTip(tr("Tamanho das cartas (Ctrl + roda do mouse sobre as cartas)"));
    m_scaleValue = new QLabel(header);
    m_scaleValue->setMinimumWidth(QFontMetrics(m_scaleValue->font()).horizontalAdvance(QStringLiteral("130%")));
    m_scaleValue->setForegroundRole(QPalette::PlaceholderText);
    connect(m_scaleSlider, &QSlider::valueChanged, this, &DeckEditorPage::setCardScale);

    m_unsavedLabel = new QLabel(tr("● Não salvo"), header);
    m_unsavedLabel->setObjectName(QStringLiteral("unsaved"));
    QPalette unsavedPalette = m_unsavedLabel->palette();
    unsavedPalette.setColor(QPalette::WindowText, QColor(0xD9, 0x7A, 0x00));
    m_unsavedLabel->setPalette(unsavedPalette);
    m_unsavedLabel->setToolTip(tr("Há alterações que ainda não foram salvas"));

    m_saveButton = new QPushButton(tr("Salvar"), header);
    m_saveButton->setObjectName(QStringLiteral("saveDeck"));
    m_saveButton->setCursor(Qt::PointingHandCursor);
    m_saveButton->setDefault(true);
    m_saveButton->setToolTip(tr("Salvar o deck (Ctrl+S)"));
    m_saveButton->setMinimumWidth(110);
    connect(m_saveButton, &QPushButton::clicked, this, &DeckEditorPage::save);
    auto *saveShortcut = new QShortcut(QKeySequence::Save, this);
    saveShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(saveShortcut, &QShortcut::activated, this, [this] {
        if (m_dirty)
            save();
    });

    layout->addWidget(back);
    layout->addSpacing(8);
    layout->addWidget(m_nameEdit, 1);
    layout->addSpacing(16);
    layout->addWidget(sizeLabel);
    layout->addWidget(smaller);
    layout->addWidget(m_scaleSlider);
    layout->addWidget(larger);
    layout->addWidget(m_scaleValue);
    layout->addSpacing(16);
    layout->addWidget(m_unsavedLabel);
    layout->addWidget(m_saveButton);
    return header;
}

QWidget *DeckEditorPage::createStatsPanel()
{
    // Painel com rolagem: com o deck pequeno na tela, nada fica cortado
    auto *scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("deckStats"));
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFrameShape(QFrame::NoFrame); // fica dentro da aba "Resumo"
    auto *panel = new QWidget(scroll);
    scroll->setWidget(panel);

    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(6);

    layout->addWidget(boldLabel(tr("Estatísticas do deck"), panel, 1));

    // Formato: decide quais cartas valem (legalidade vem da fonte)
    auto *formatRow = new QHBoxLayout;
    formatRow->addWidget(new QLabel(tr("Formato"), panel));
    m_formatBox = new QComboBox(panel);
    m_formatBox->setObjectName(QStringLiteral("deckFormat"));
    const bool magic = m_contents->game() == vx::domain::Game::Magic;
    for (const vx::domain::DeckFormat format : vx::domain::gameFormats(m_contents->game()))
        m_formatBox->addItem(formatName(format), int(format));
    m_formatBox->setToolTip(magic ? tr("Cada formato segue a lista de cartas permitidas; Commander tem 100 "
                                       "cartas, uma de cada; Livre aceita qualquer carta")
                                  : tr("Padrão e Expandido seguem a lista de cartas permitidas de cada formato; "
                                       "Livre aceita qualquer carta"));
    connect(m_formatBox, &QComboBox::activated, this, [this] {
        m_contents->setFormat(static_cast<vx::domain::DeckFormat>(m_formatBox->currentData().toInt()));
        setDirty(true);
    });
    formatRow->addWidget(m_formatBox, 1);
    layout->addLayout(formatRow);
    layout->addSpacing(4);

    m_totalLabel = boldLabel(QString(), panel, 10);
    m_totalLabel->setObjectName(QStringLiteral("stat:total"));
    m_totalLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_totalLabel);

    m_totalBar = new QProgressBar(panel);
    m_totalBar->setRange(0, m_contents->rules().deckSize);
    m_totalBar->setTextVisible(false);
    m_totalBar->setFixedHeight(8);
    layout->addWidget(m_totalBar);

    // Situação: "Deck válido" em verde ou "Deck incompleto" em laranja
    m_statusLabel = boldLabel(QString(), panel);
    m_statusLabel->setObjectName(QStringLiteral("deckStatus"));
    m_statusLabel->setAlignment(Qt::AlignCenter);
    m_statusLabel->setAutoFillBackground(true);
    m_statusLabel->setContentsMargins(6, 3, 6, 3);
    layout->addWidget(m_statusLabel);
    layout->addSpacing(6);

    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(4);
    grid->setColumnStretch(1, 1);
    int row = 0;
    // Linha: bolinha (só nos grupos), nome e valor. Os detalhes ficam recuados.
    auto addRow = [&](const QString &key, const QColor &color, const QString &name, const QString &tip,
                      bool detail) {
        auto *icon = new QLabel(panel);
        if (!detail)
            icon->setPixmap(dot(color));
        auto *label = new QLabel(name, panel);
        label->setToolTip(tip);
        if (detail) {
            label->setIndent(14);
            label->setForegroundRole(QPalette::PlaceholderText);
        }
        auto *value = detail ? new QLabel(QStringLiteral("0"), panel) : boldLabel(QStringLiteral("0"), panel, 1);
        value->setObjectName(QStringLiteral("stat:") + key);
        value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        value->setToolTip(tip);
        grid->addWidget(icon, row, 0);
        grid->addWidget(label, row, 1);
        grid->addWidget(value, row, 2);
        m_statValues.insert(key, value);
        m_statRows.insert(key, {icon, label, value});
        ++row;
    };
    auto addHeading = [&](const QString &text) {
        auto *heading = new QLabel(text, panel);
        heading->setForegroundRole(QPalette::PlaceholderText);
        QFont font = heading->font();
        font.setPointSize(std::max(font.pointSize() - 1, 7));
        font.setCapitalization(QFont::AllUppercase);
        heading->setFont(font);
        grid->addWidget(heading, row++, 0, 1, 3);
    };

    if (magic) {
        // Magic: grupos pelo tipo principal da carta
        const QColor permanent(0x7F, 0x8C, 0x8D);
        addRow(QStringLiteral("creatures"), QColor(0xB0, 0x5A, 0x2C), tr("Criaturas"), tr("Cartas de Criatura"), false);
        addRow(QStringLiteral("planeswalkers"), QColor(0x7A, 0x4E, 0xA8), tr("Planeswalkers"),
               tr("Planeswalkers"), false);
        addRow(QStringLiteral("battles"), QColor(0x7A, 0x4E, 0xA8), tr("Batalhas"), tr("Batalhas"), false);
        addRow(QStringLiteral("instants"), QColor(0x2F, 0x7F, 0xC8), tr("Mágicas Instantâneas"),
               tr("Mágicas Instantâneas"), false);
        addRow(QStringLiteral("sorceries"), QColor(0xC0, 0x39, 0x2B), tr("Feitiços"), tr("Feitiços"), false);
        addRow(QStringLiteral("artifacts"), permanent, tr("Artefatos"), tr("Artefatos sem outro tipo principal"),
               false);
        addRow(QStringLiteral("enchantments"), QColor(0x16, 0xA0, 0x85), tr("Encantamentos"),
               tr("Encantamentos sem outro tipo principal"), false);
        addRow(QStringLiteral("lands"), QColor(0x8B, 0x6B, 0x3D), tr("Terrenos"), tr("Cartas de Terreno"), false);
        addRow(QStringLiteral("basicLands"), QColor(0x8B, 0x6B, 0x3D), tr("Básicos"),
               tr("Terrenos básicos: sem limite de cópias"), true);
        addRow(QStringLiteral("unknown"), kUnknownColor, tr("Sem tipo"),
               tr("Cartas cujo tipo a fonte ainda não informou"), false);
        addRow(QStringLiteral("averageMana"), QColor(0x3B, 0x7D, 0xD8), tr("Custo médio de mana"),
               tr("Média dos custos de mana das mágicas do deck (terrenos não entram). "
                  "Mais detalhes na aba Curva."),
               false);
        layout->addLayout(grid);
        refreshStatIcons();
    } else {
    addRow(QStringLiteral("pokemon"), kPokemonColor, tr("Pokémon"), tr("Cartas de Pokémon"), false);
    addRow(QStringLiteral("basic"), kPokemonColor, tr("Básicos"),
           tr("Pokémon Básicos: o deck precisa de pelo menos %1").arg(vx::domain::kMinBasicPokemon), true);
    addRow(QStringLiteral("stage1"), kPokemonColor, tr("Estágio 1"), tr("Pokémon de Estágio 1"), true);
    addRow(QStringLiteral("stage2"), kPokemonColor, tr("Estágio 2"), tr("Pokémon de Estágio 2"), true);
    addRow(QStringLiteral("otherStages"), kPokemonColor, tr("Outras formas"),
           tr("VMAX, V-ASTRO, BREAK, Restaurado e Pokémon sem estágio informado"), true);
    addRow(QStringLiteral("trainers"), kTrainerColor, tr("Treinadores"), tr("Cartas de Treinador"), false);
    addRow(QStringLiteral("supporters"), kTrainerColor, tr("Apoiadores"),
           tr("Só um Apoiador pode ser jogado por turno"), true);
    addRow(QStringLiteral("items"), kTrainerColor, tr("Itens"), tr("Itens e Máquinas Técnicas"), true);
    addRow(QStringLiteral("tools"), kTrainerColor, tr("Ferramentas"), tr("Ferramentas Pokémon"), true);
    addRow(QStringLiteral("stadiums"), kStadiumColor, tr("Ginásios"), tr("Treinadores do tipo Estádio"), true);
    addRow(QStringLiteral("energies"), kEnergyColor, tr("Energias"), tr("Cartas de Energia"), false);
    addRow(QStringLiteral("basicEnergies"), kEnergyColor, tr("Básicas"), tr("Energias básicas: sem limite de cópias"),
           true);
    addRow(QStringLiteral("specialEnergies"), kEnergyColor, tr("Especiais"),
           tr("Energias especiais: máximo de %1 cópias com o mesmo nome").arg(vx::domain::kMaxCopies), true);
    addRow(QStringLiteral("unknown"), kUnknownColor, tr("Sem categoria"),
           tr("Cartas cujo tipo a fonte ainda não informou"), false);
    addHeading(tr("Regras especiais"));
    addRow(QStringLiteral("aceSpec"), kAceSpecColor, tr("ACE SPEC"),
           tr("Cartas ACE SPEC: máximo de %1 por deck").arg(vx::domain::kMaxAceSpec), false);
    addRow(QStringLiteral("radiant"), kRadiantColor, tr("Radiante"),
           tr("Pokémon Radiantes: máximo de %1 por deck").arg(vx::domain::kMaxRadiant), false);
    addHeading(tr("Ataques"));
    addRow(QStringLiteral("averageAttackCost"), QColor(0xF2, 0xB1, 0x1E), tr("Custo médio de ataque"),
           tr("Energias do ataque principal (o de maior dano) de cada Pokémon, na média das cópias. "
              "Mais detalhes na aba Energia."),
           false);
    layout->addLayout(grid);
    }

    // O que falta para o deck valer, um item por linha
    m_problemsLabel = new QLabel(panel);
    m_problemsLabel->setObjectName(QStringLiteral("deckProblems"));
    m_problemsLabel->setWordWrap(true);
    m_problemsLabel->setTextFormat(Qt::RichText);
    layout->addSpacing(4);
    layout->addWidget(m_problemsLabel);

    m_notice = new QLabel(panel);
    m_notice->setObjectName(QStringLiteral("notice"));
    m_notice->setWordWrap(true);
    QPalette noticePalette = m_notice->palette();
    noticePalette.setColor(QPalette::WindowText, QColor(0xC6, 0x28, 0x28));
    m_notice->setPalette(noticePalette);
    layout->addWidget(m_notice);
    layout->addStretch();
    return scroll;
}

QWidget *DeckEditorPage::createCollectionBar()
{
    auto *bar = new QWidget(this);
    auto *column = new QVBoxLayout(bar);
    column->setContentsMargins(0, 4, 0, 0);
    column->setSpacing(4);
    auto *layout = new QHBoxLayout;
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);
    column->addLayout(layout);
    column->addWidget(createIconFilterBar(bar));

    layout->addWidget(boldLabel(tr("Minha coleção"), bar, 2));
    m_collectionCount = new QLabel(bar);
    m_collectionCount->setForegroundRole(QPalette::PlaceholderText);
    layout->addWidget(m_collectionCount);
    layout->addStretch();

    m_search = new QLineEdit(bar);
    m_search->setPlaceholderText(tr("Buscar pelo nome…"));
    m_search->setClearButtonEnabled(true);
    m_search->setMinimumWidth(150);
    // Espera a digitação parar para filtrar o catálogo inteiro
    auto *searchTimer = new QTimer(this);
    searchTimer->setSingleShot(true);
    searchTimer->setInterval(250);
    connect(m_search, &QLineEdit::textChanged, searchTimer, qOverload<>(&QTimer::start));
    connect(searchTimer, &QTimer::timeout, this, [this] { m_collectionProxy->setSearchText(m_search->text()); });

    m_showAll = new QCheckBox(tr("Mostrar cartas que não tenho"), bar);
    m_showAll->setToolTip(tr("Inclui todo o catálogo, sem limitar às cópias da sua coleção"));
    connect(m_showAll, &QCheckBox::toggled, this, [this](bool on) { m_collectionProxy->setShowAllCards(on); });

    m_onlyFormat = new QCheckBox(tr("Só do formato"), bar);
    m_onlyFormat->setObjectName(QStringLiteral("onlyFormat"));
    m_onlyFormat->setToolTip(tr("Esconde as cartas que não valem no formato do deck"));
    connect(m_onlyFormat, &QCheckBox::toggled, this,
            [this](bool on) { m_collectionProxy->setOnlyDeckFormat(on); });

    layout->addWidget(m_search);
    layout->addWidget(m_onlyFormat);
    layout->addWidget(m_showAll);
    return bar;
}

QWidget *DeckEditorPage::createIconFilterBar(QWidget *parent)
{
    // Ícones marcáveis: dentro de cada grupo basta casar um; entre os grupos
    // (tipo elemental e grupo da carta) valem os dois
    auto *bar = new QWidget(parent);
    bar->setObjectName(QStringLiteral("iconFilters"));
    auto *layout = new QHBoxLayout(bar);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);

    auto makeButton = [this, bar](const QIcon &icon, const QString &name, const QString &objectName) {
        auto *button = new QToolButton(bar);
        button->setObjectName(objectName);
        button->setIcon(icon);
        button->setIconSize(QSize(22, 22));
        button->setCheckable(true);
        button->setAutoRaise(true);
        button->setToolTip(name);
        button->setAccessibleName(name);
        connect(button, &QToolButton::toggled, this, &DeckEditorPage::updateIconFilters);
        return button;
    };

    const vx::domain::Game game = m_contents->game();
    layout->addWidget(new QLabel(game == vx::domain::Game::Magic ? tr("Cor:") : tr("Tipo:"), bar));
    for (const vx::domain::ElementType element : vx::domain::gameElements(game)) {
        auto *button = makeButton(vx::ui::elementIcon(element, m_images), vx::ui::elementName(element),
                                  QStringLiteral("element%1").arg(int(element)));
        button->setProperty("filterBit", int(vx::domain::elementBit(element)));
        button->setProperty("element", int(element));
        m_elementButtons.append(button);
        layout->addWidget(button);
    }

    auto *separator = new QFrame(bar);
    separator->setFrameShape(QFrame::VLine);
    separator->setFrameShadow(QFrame::Sunken);
    layout->addSpacing(6);
    layout->addWidget(separator);
    layout->addSpacing(6);

    layout->addWidget(new QLabel(tr("Carta:"), bar));
    for (const DeckCardProxy::KindFilter kind : DeckCardProxy::kindFilters(game)) {
        auto *button = makeButton(vx::ui::kindFilterIcon(kind, m_images), vx::ui::kindFilterName(kind),
                                  QStringLiteral("kind%1").arg(int(kind)));
        button->setProperty("filterBit", qlonglong(DeckCardProxy::kindBit(kind)));
        button->setProperty("kind", int(kind));
        m_kindButtons.append(button);
        layout->addWidget(button);
    }

    layout->addSpacing(6);
    auto *separator2 = new QFrame(bar);
    separator2->setFrameShape(QFrame::VLine);
    separator2->setFrameShadow(QFrame::Sunken);
    layout->addWidget(separator2);
    layout->addSpacing(6);

    // Ordem da coleção: um clique alterna entre mais antigas e mais novas
    m_orderButton = new QToolButton(bar);
    m_orderButton->setObjectName(QStringLiteral("collectionOrder"));
    m_orderButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_orderButton->setAutoRaise(true);
    connect(m_orderButton, &QToolButton::clicked, this, [this] {
        const bool newest = m_collectionProxy->collectionOrder() != DeckCardProxy::CollectionOrder::NewestFirst;
        setCollectionNewestFirst(newest);
        QSettings().setValue(kCollectionOrderKey, newest);
    });
    layout->addWidget(m_orderButton);

    layout->addSpacing(6);
    m_clearFilters = new QToolButton(bar);
    m_clearFilters->setObjectName(QStringLiteral("clearIconFilters"));
    m_clearFilters->setText(tr("Limpar filtros"));
    m_clearFilters->setAutoRaise(true);
    m_clearFilters->setVisible(false);
    connect(m_clearFilters, &QToolButton::clicked, this, [this] {
        for (QToolButton *button : std::as_const(m_elementButtons)) {
            const QSignalBlocker block(button);
            button->setChecked(false);
        }
        for (QToolButton *button : std::as_const(m_kindButtons)) {
            const QSignalBlocker block(button);
            button->setChecked(false);
        }
        updateIconFilters();
    });
    layout->addWidget(m_clearFilters);
    layout->addStretch();
    return bar;
}

void DeckEditorPage::setCollectionNewestFirst(bool newest)
{
    m_collectionProxy->setCollectionOrder(newest ? DeckCardProxy::CollectionOrder::NewestFirst
                                                 : DeckCardProxy::CollectionOrder::OldestFirst);
    m_orderButton->setText(newest ? tr("Mais novas primeiro") : tr("Mais antigas primeiro"));
    m_orderButton->setIcon(style()->standardIcon(newest ? QStyle::SP_ArrowDown : QStyle::SP_ArrowUp));
    m_orderButton->setToolTip(newest ? tr("Coleções da mais nova para a mais antiga. Clique para inverter.")
                                     : tr("Coleções da mais antiga para a mais nova. Clique para inverter."));
}

void DeckEditorPage::refreshIconFilters()
{
    for (QToolButton *button : std::as_const(m_elementButtons))
        button->setIcon(vx::ui::elementIcon(static_cast<vx::domain::ElementType>(button->property("element").toInt()),
                                            m_images));
    for (QToolButton *button : std::as_const(m_kindButtons))
        button->setIcon(vx::ui::kindFilterIcon(static_cast<DeckCardProxy::KindFilter>(button->property("kind").toInt()),
                                               m_images));
    refreshStatIcons();
    // Raridade de Magic usa o símbolo da coleção: redesenha as grades
    for (QListView *view : {m_deckView, m_collectionView}) {
        if (view)
            view->viewport()->update();
    }
}

void DeckEditorPage::refreshStatIcons()
{
    if (m_contents->game() != vx::domain::Game::Magic)
        return;
    using Kind = DeckCardProxy::KindFilter;
    const std::pair<const char *, Kind> rows[] = {
        {"creatures", Kind::Creature},     {"planeswalkers", Kind::Planeswalker}, {"battles", Kind::Planeswalker},
        {"instants", Kind::Instant},       {"sorceries", Kind::Sorcery},          {"artifacts", Kind::Artifact},
        {"enchantments", Kind::Enchantment}, {"lands", Kind::Land}};
    for (const auto &[key, kind] : rows) {
        const QList<QWidget *> widgets = m_statRows.value(QString::fromLatin1(key));
        if (auto *icon = widgets.isEmpty() ? nullptr : qobject_cast<QLabel *>(widgets.first()))
            icon->setPixmap(vx::ui::kindFilterIcon(kind, m_images).pixmap(14, 14));
    }
}

void DeckEditorPage::updateIconFilters()
{
    quint16 elements = 0;
    for (const QToolButton *button : std::as_const(m_elementButtons)) {
        if (button->isChecked())
            elements |= quint16(button->property("filterBit").toUInt());
    }
    quint32 kinds = 0;
    for (const QToolButton *button : std::as_const(m_kindButtons)) {
        if (button->isChecked())
            kinds |= quint32(button->property("filterBit").toULongLong());
    }
    m_collectionProxy->setElementFilters(elements);
    m_collectionProxy->setKindFilters(kinds);
    m_clearFilters->setVisible(elements != 0 || kinds != 0);
}

void DeckEditorPage::setCardScale(int percent)
{
    percent = std::clamp(percent, kMinCardScale, kMaxCardScale);
    if (m_scaleSlider->value() != percent) {
        m_scaleSlider->setValue(percent); // volta aqui pelo valueChanged
        return;
    }
    m_scaleValue->setText(QStringLiteral("%1%").arg(percent));

    const qreal scale = percent / 100.0;
    const int spacing = qRound(kGridSpacing * scale);
    for (auto [view, delegate] : {std::pair{m_deckView, m_deckDelegate},
                                  std::pair{m_collectionView, m_collectionDelegate}}) {
        delegate->setScale(scale);
        view->setGridSize(delegate->scaledCellSize() + QSize(spacing, spacing));
        // Tamanho uniforme fica guardado na grade: refaz o layout com o novo
        view->doItemsLayout();
        view->viewport()->update();
    }
    QSettings().setValue(kCardScaleKey, percent);
}

int DeckEditorPage::cardScale() const
{
    return m_scaleSlider->value();
}

bool DeckEditorPage::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Wheel
        && (watched == m_deckView->viewport() || watched == m_collectionView->viewport())) {
        auto *wheel = static_cast<QWheelEvent *>(event);
        if (wheel->modifiers() & Qt::ControlModifier) {
            const int notches = wheel->angleDelta().y() / 120;
            if (notches != 0)
                setCardScale(cardScale() + notches * kScaleWheelStep);
            return true; // com Ctrl a roda não rola a grade
        }
    }
    return QWidget::eventFilter(watched, event);
}

void DeckEditorPage::openDeck(qint64 deckId, bool created)
{
    m_deckId = deckId;
    m_notice->clear();

    // Tipos atualizados: a sincronização pode ter trazido categorias novas.
    // Com leitor, já chegam prontos a cada recarga do catálogo; sem ele
    // (testes), lidos a cada abertura.
    m_candidatesValid = false; // aponta para os tipos antigos
    m_contents->setCardTypes(m_cardTypesFromLoader ? m_cardTypes : m_decks->loadCardTypes());
    m_analysisView->invalidateSuggestions(); // outros decks podem ter mudado

    QString name;
    vx::domain::DeckFormat format = vx::domain::DeckFormat::Standard;
    for (const vx::domain::DeckSummary &deck : m_decks->listDecks()) {
        if (deck.id == deckId) {
            name = deck.name;
            format = deck.format;
            break;
        }
    }
    m_savedName = name;
    m_nameEdit->setText(name);
    m_savedFormat = format;
    m_formatBox->setCurrentIndex(m_formatBox->findData(int(format)));
    m_contents->setFormat(format);

    QStringList order;
    const vx::domain::DeckQuantities cards = m_decks->loadCards(deckId, &order);
    QHash<QString, QString> names;
    QStringList cardIds;
    for (auto it = cards.cbegin(); it != cards.cend(); ++it) {
        const qsizetype hash = it.key().lastIndexOf(u'#');
        const QModelIndex card = m_cards->indexOfCard(it.key().left(hash), it.key().mid(hash + 1).toInt());
        names.insert(it.key(), card.data(Qt::DisplayRole).toString());
        cardIds << it.key().left(hash);
    }
    // A leitura completa dos tipos pode demorar (catálogo grande): as cartas
    // do deck não esperam por ela
    ensureCardTypes(cardIds);
    m_contents->reset(cards, order, names);
    setDirty(false);

    if (created) {
        m_nameEdit->setFocus();
        m_nameEdit->selectAll();
    } else {
        m_collectionView->setFocus();
    }
}

void DeckEditorPage::setCardTypes(const vx::domain::DeckCardTypes &types)
{
    m_cardTypes = types;
    m_cardTypesFromLoader = true;
    // Deck aberto: estatísticas e filtros passam a usar os tipos novos
    if (m_deckId > 0) {
        m_candidatesValid = false; // aponta para os tipos antigos
        m_contents->setCardTypes(m_cardTypes);
        m_analysisView->invalidateSuggestions();
    }
}

void DeckEditorPage::ensureCardTypes(const QStringList &cardIds)
{
    const vx::domain::DeckCardTypes &known = m_contents->cardTypes();
    QStringList missing;
    for (const QString &id : cardIds) {
        if (!id.isEmpty() && !known.contains(id) && !missing.contains(id))
            missing << id;
    }
    if (missing.isEmpty())
        return;
    const vx::domain::DeckCardTypes found = m_decks->loadCardTypes(missing);
    if (found.isEmpty())
        return;
    vx::domain::DeckCardTypes merged = known;
    merged.insert(found);
    if (m_cardTypesFromLoader)
        m_cardTypes.insert(found); // vale para os próximos decks até a leitura completa chegar
    m_candidatesValid = false;     // aponta para os tipos antigos
    m_contents->setCardTypes(std::move(merged));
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
        if (m_contents->remove(source.data(CardListModel::CardIdRole).toString(),
                               source.data(CardListModel::VariantRole).toInt()))
            setDirty(true);
        return;
    }
    addCard(source);
}

void DeckEditorPage::addCard(const QModelIndex &catalogIndex)
{
    const QString cardId = catalogIndex.data(CardListModel::CardIdRole).toString();
    const int variant = catalogIndex.data(CardListModel::VariantRole).toInt();
    const QString name = catalogIndex.data(Qt::DisplayRole).toString();
    ensureCardTypes({cardId}); // as regras de cópias dependem do tipo
    const vx::domain::DeckAddCheck check =
        m_contents->add(cardId, variant, name, m_collectionProxy->available(catalogIndex));
    if (check != vx::domain::DeckAddCheck::Ok) {
        showNotice(vx::ui::deckAddCheckMessage(check, name, m_contents->rules()));
        return;
    }
    m_notice->clear();
    setDirty(true);
}

void DeckEditorPage::updateStats()
{
    const vx::domain::DeckStats stats = m_contents->stats();
    const vx::domain::DeckRules rules = m_contents->rules();
    const int deckSize = rules.deckSize;
    const bool magic = m_contents->game() == vx::domain::Game::Magic;
    m_totalLabel->setText(rules.exactSize ? QStringLiteral("%1/%2").arg(stats.total).arg(deckSize)
                                          : tr("%1 (mín. %2)").arg(stats.total).arg(deckSize));
    m_totalBar->setRange(0, deckSize);
    m_totalBar->setValue(std::min(stats.total, deckSize));

    auto setValue = [this](const QString &key, const QString &text) {
        if (QLabel *label = m_statValues.value(key))
            label->setText(text);
    };
    auto setCount = [&](const QString &key, int value) { setValue(key, QString::number(value)); };
    // Linhas que só aparecem com alguma carta (as três peças da linha)
    auto showRow = [this](const QString &key, bool visible) {
        for (QWidget *widget : m_statRows.value(key))
            widget->setVisible(visible);
    };
    // Magic
    setCount(QStringLiteral("creatures"), stats.creatures);
    setCount(QStringLiteral("planeswalkers"), stats.planeswalkers);
    showRow(QStringLiteral("planeswalkers"), magic && stats.planeswalkers > 0);
    setCount(QStringLiteral("battles"), stats.battles);
    showRow(QStringLiteral("battles"), magic && stats.battles > 0);
    setCount(QStringLiteral("instants"), stats.instants);
    setCount(QStringLiteral("sorceries"), stats.sorceries);
    setCount(QStringLiteral("artifacts"), stats.artifacts);
    setCount(QStringLiteral("enchantments"), stats.enchantments);
    setCount(QStringLiteral("lands"), stats.lands);
    setCount(QStringLiteral("basicLands"), stats.basicLands);
    // Pokémon
    setCount(QStringLiteral("pokemon"), stats.pokemon);
    setCount(QStringLiteral("basic"), stats.basicPokemon);
    setCount(QStringLiteral("stage1"), stats.stage1);
    setCount(QStringLiteral("stage2"), stats.stage2);
    setCount(QStringLiteral("otherStages"), stats.otherStages);
    showRow(QStringLiteral("otherStages"), stats.otherStages > 0);
    setCount(QStringLiteral("trainers"), stats.trainers);
    setCount(QStringLiteral("supporters"), stats.supporters);
    setCount(QStringLiteral("items"), stats.items);
    setCount(QStringLiteral("tools"), stats.tools);
    setCount(QStringLiteral("stadiums"), stats.stadiums);
    setCount(QStringLiteral("energies"), stats.energies);
    setCount(QStringLiteral("basicEnergies"), stats.basicEnergies);
    setCount(QStringLiteral("specialEnergies"), stats.specialEnergies);
    setCount(QStringLiteral("unknown"), stats.unknown);
    showRow(QStringLiteral("unknown"), stats.unknown > 0);
    setValue(QStringLiteral("aceSpec"), QStringLiteral("%1/%2").arg(stats.aceSpecs).arg(vx::domain::kMaxAceSpec));
    setValue(QStringLiteral("radiant"), QStringLiteral("%1/%2").arg(stats.radiants).arg(vx::domain::kMaxRadiant));

    // O que falta para o deck valer no formato escolhido
    const QString formatName = m_formatBox->itemText(m_formatBox->findData(int(m_contents->format())));
    QStringList problems;
    QStringList notes;
    if (stats.total < deckSize)
        problems << tr("Faltam %n carta(s) para %1.", nullptr, deckSize - stats.total).arg(deckSize);
    if (rules.exactSize && stats.total > deckSize)
        problems << tr("O deck tem %n carta(s) a mais.", nullptr, stats.total - deckSize);
    if (rules.pokemonLimits && stats.basicPokemon < vx::domain::kMinBasicPokemon)
        problems << tr("O deck precisa de pelo menos 1 Pokémon Básico.");
    if (stats.notLegal > 0)
        problems << tr("%n carta(s) não vale(m) no formato %1.", nullptr, stats.notLegal).arg(formatName);
    if (stats.legalityUnknown > 0 && m_contents->format() != vx::domain::DeckFormat::Unlimited)
        notes << tr("%n carta(s) sem informação de formato na fonte.", nullptr, stats.legalityUnknown);
    if (stats.unknown > 0)
        notes << tr("%n carta(s) sem categoria não entram nas contas de tipo.", nullptr, stats.unknown);

    QString html;
    for (const QString &problem : std::as_const(problems))
        html += QStringLiteral("<div style='color:#C62828'>• %1</div>").arg(problem.toHtmlEscaped());
    for (const QString &note : std::as_const(notes))
        html += QStringLiteral("<div style='color:#8A8A8A'>• %1</div>").arg(note.toHtmlEscaped());
    m_problemsLabel->setText(html);
    m_problemsLabel->setVisible(!html.isEmpty());

    const bool valid = stats.isValid(rules);
    m_statusLabel->setText(valid ? tr("✓ Deck válido (%1)").arg(formatName) : tr("Deck incompleto"));
    QPalette statusPalette = m_statusLabel->palette();
    statusPalette.setColor(QPalette::Window, valid ? QColor(0x2E, 0x9E, 0x5B) : QColor(0xD9, 0x7A, 0x00));
    statusPalette.setColor(QPalette::WindowText, Qt::white);
    m_statusLabel->setPalette(statusPalette);
    const QString validTip = magic ? (rules.exactSize ? tr("%1 cartas, todas permitidas no formato").arg(deckSize)
                                                      : tr("%1 cartas ou mais, todas permitidas no formato")
                                                            .arg(deckSize))
                                   : tr("60 cartas, com Pokémon Básico e todas permitidas no formato");
    m_statusLabel->setToolTip(valid ? validTip : problems.join(u'\n'));

    auto *stack = qobject_cast<QStackedLayout *>(m_deckView->parentWidget()->layout());
    if (stack)
        stack->setCurrentWidget(stats.total > 0 ? static_cast<QWidget *>(m_deckView) : m_emptyDeckHint);

    // Avaliação, simulação e sugestões acompanham o deck
    if (m_analysisView) {
        m_analysisView->setDeck(deckEntries(), rules, m_contents->format());
        // Custo médio de mana (Magic): vem da avaliação do deck
        if (magic) {
            const vx::analysis::DeckAnalysis &analysis = m_analysisView->analysis();
            int spells = 0;
            for (const int count : analysis.manaCurve)
                spells += count;
            setValue(QStringLiteral("averageMana"),
                     spells > 0 ? QLocale().toString(analysis.averageManaValue, 'f', 2) : QStringLiteral("—"));
        } else {
            // Custo médio de ataque (Pokémon): ataque principal de cada atacante
            const vx::analysis::DeckAnalysis &analysis = m_analysisView->analysis();
            setValue(QStringLiteral("averageAttackCost"),
                     analysis.attackerCopies > 0 ? QLocale().toString(analysis.averageAttackCost, 'f', 2)
                                                 : QStringLiteral("—"));
        }
    }
}

QList<vx::analysis::DeckEntry> DeckEditorPage::deckEntries() const
{
    // Uma entrada por carta: as cópias de todos os acabamentos somadas
    QList<vx::analysis::DeckEntry> entries;
    QHash<QString, int> indexById;
    const vx::domain::DeckQuantities &cards = m_contents->cards();
    for (const QString &key : m_contents->order()) {
        const int quantity = cards.value(key);
        if (quantity <= 0)
            continue;
        const QString cardId = key.left(key.lastIndexOf(u'#'));
        auto it = indexById.constFind(cardId);
        if (it != indexById.constEnd()) {
            entries[it.value()].quantity += quantity;
            continue;
        }
        indexById.insert(cardId, int(entries.size()));
        entries.append(vx::analysis::DeckEntry{cardId, m_contents->nameOf(key), quantity,
                                               m_contents->cardType(cardId)});
    }
    return entries;
}

const QList<vx::analysis::Candidate> &DeckEditorPage::suggestionCandidates()
{
    if (m_candidatesValid)
        return m_candidates;
    // Todas as linhas do catálogo (uma por acabamento), com o tipo da carta.
    // Os ponteiros apontam para os tipos do DeckContents: a lista é refeita
    // quando os tipos ou o catálogo mudam.
    m_candidates.clear();
    m_candidateNames.clear();
    const vx::domain::DeckCardTypes &types = m_contents->cardTypes();
    const int rows = m_cards->rowCount();
    m_candidates.reserve(rows);
    for (int row = 0; row < rows; ++row) {
        const QModelIndex index = m_cards->index(row, 0);
        const QString cardId = index.data(CardListModel::CardIdRole).toString();
        auto type = types.constFind(cardId);
        if (type == types.constEnd())
            continue;
        const QString name = index.data(Qt::DisplayRole).toString();
        m_candidateNames.insert(cardId, name);
        m_candidates.append(vx::analysis::Candidate{cardId, index.data(CardListModel::VariantRole).toInt(), name,
                                                    index.data(CardListModel::QuantityRole).toInt(), &type.value()});
    }
    m_candidatesValid = true;
    return m_candidates;
}

void DeckEditorPage::setDirty(bool dirty)
{
    m_dirty = dirty;
    m_saveButton->setEnabled(dirty);
    m_unsavedLabel->setVisible(dirty);
}

bool DeckEditorPage::save()
{
    if (m_deckId == 0)
        return true;

    // Nome vazio volta ao último salvo
    QString name = m_nameEdit->text().trimmed();
    if (name.isEmpty()) {
        name = m_savedName;
        m_nameEdit->setText(name);
    }
    if (name != m_savedName) {
        if (!m_decks->renameDeck(m_deckId, name)) {
            emit statusMessage(tr("Não foi possível renomear o deck: %1").arg(m_decks->lastError()));
            return false;
        }
        m_savedName = name;
    }
    if (m_contents->format() != m_savedFormat) {
        if (!m_decks->setFormat(m_deckId, m_contents->format())) {
            emit statusMessage(tr("Não foi possível salvar o formato: %1").arg(m_decks->lastError()));
            return false;
        }
        m_savedFormat = m_contents->format();
    }
    if (!m_decks->saveCards(m_deckId, m_contents->cards(), m_contents->order())) {
        emit statusMessage(tr("Não foi possível salvar o deck: %1").arg(m_decks->lastError()));
        return false;
    }
    setDirty(false);
    emit statusMessage(tr("Deck \"%1\" salvo.").arg(name));
    return true;
}

DeckEditorPage::LeaveChoice DeckEditorPage::askToSave()
{
    if (m_leavePrompt)
        return m_leavePrompt();

    QMessageBox box(QMessageBox::Question, tr("Deck não salvo"),
                    tr("O deck \"%1\" tem alterações que não foram salvas.\nDeseja salvar antes de sair?")
                        .arg(m_nameEdit->text().trimmed().isEmpty() ? m_savedName : m_nameEdit->text().trimmed()),
                    QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
    box.button(QMessageBox::Save)->setText(tr("Salvar"));
    box.button(QMessageBox::Discard)->setText(tr("Sair sem salvar"));
    box.button(QMessageBox::Cancel)->setText(tr("Cancelar"));
    box.setDefaultButton(QMessageBox::Save);
    switch (box.exec()) {
    case QMessageBox::Save:
        return LeaveChoice::Save;
    case QMessageBox::Discard:
        return LeaveChoice::Discard;
    default:
        return LeaveChoice::Cancel;
    }
}

bool DeckEditorPage::confirmLeave()
{
    if (!m_dirty)
        return true;
    switch (askToSave()) {
    case LeaveChoice::Save:
        return save();
    case LeaveChoice::Discard:
        // Ao abrir de novo, o deck vem do banco como estava salvo
        setDirty(false);
        return true;
    case LeaveChoice::Cancel:
        break;
    }
    return false;
}

void DeckEditorPage::showNotice(const QString &text)
{
    m_notice->setText(text);
    m_noticeTimer->start();
}
