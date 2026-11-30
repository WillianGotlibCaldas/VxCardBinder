#include "deck_list_page.h"

#include "storage/deck_repository.h"
#include "ui/card_list_model.h"
#include "ui/deck_tile_delegate.h"
#include "ui/image_cache.h"

#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QSet>
#include <QVBoxLayout>

using vx::ui::DeckTileDelegate;

DeckListPage::DeckListPage(vx::storage::DeckRepository *decks, vx::ui::CardListModel *cards,
                           vx::ui::ImageCache *images, QWidget *parent)
    : QWidget(parent)
    , m_decks(decks)
    , m_cards(cards)
    , m_list(new QListWidget(this))
    , m_subtitle(new QLabel(this))
{
    auto *title = new QLabel(tr("Meus Decks"), this);
    QFont titleFont = title->font();
    titleFont.setPointSize(titleFont.pointSize() + 8);
    titleFont.setBold(true);
    title->setFont(titleFont);
    m_subtitle->setForegroundRole(QPalette::PlaceholderText);

    m_list->setViewMode(QListView::IconMode);
    m_list->setMovement(QListView::Static);
    m_list->setResizeMode(QListView::Adjust);
    m_list->setFlow(QListView::LeftToRight);
    m_list->setWrapping(true);
    m_list->setUniformItemSizes(true);
    m_list->setGridSize(DeckTileDelegate::tileSize() + QSize(8, 8));
    m_list->setSpacing(0);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setMouseTracking(true);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_list->setItemDelegate(new DeckTileDelegate(images, m_list));
    m_list->setCursor(Qt::PointingHandCursor);

    // Só o clique abre (itemActivated repetiria no duplo clique e criaria dois decks)
    connect(m_list, &QListWidget::itemClicked, this, &DeckListPage::activate);
    connect(m_list, &QWidget::customContextMenuRequested, this, &DeckListPage::showContextMenu);
    // Capa chegou da biblioteca de imagens: redesenha os blocos
    connect(images, &vx::ui::ImageCache::imageReady, m_list->viewport(), qOverload<>(&QWidget::update));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 20, 24, 12);
    layout->setSpacing(4);
    layout->addWidget(title);
    layout->addWidget(m_subtitle);
    layout->addSpacing(12);
    layout->addWidget(m_list, 1);
}

void DeckListPage::reload()
{
    const qint64 current = m_list->currentItem() ? m_list->currentItem()->data(DeckTileDelegate::DeckIdRole).toLongLong()
                                                 : 0;
    m_list->clear();

    // Primeiro bloco: "Criar Deck"
    auto *create = new QListWidgetItem(tr("Criar Deck"), m_list);
    create->setData(DeckTileDelegate::DeckIdRole, qint64(0));
    create->setToolTip(tr("Monte um deck novo com as cartas da sua coleção"));

    const QList<vx::domain::DeckSummary> decks = m_decks->listDecks();
    for (const vx::domain::DeckSummary &deck : decks) {
        auto *item = new QListWidgetItem(deck.name, m_list);
        item->setData(DeckTileDelegate::DeckIdRole, deck.id);
        item->setData(DeckTileDelegate::CardCountRole, deck.cardCount);
        if (!deck.coverCardId.isEmpty()) {
            const QModelIndex card = m_cards->indexOfCard(deck.coverCardId, 0);
            if (card.isValid())
                item->setData(DeckTileDelegate::CoverImageRole, card.data(vx::ui::CardListModel::ImageUrlRole));
        }
        item->setToolTip(tr("%1 — %2 cartas").arg(deck.name).arg(deck.cardCount));
        if (deck.id == current)
            m_list->setCurrentItem(item);
    }

    m_subtitle->setText(decks.isEmpty() ? tr("Você ainda não tem decks. Clique em \"Criar Deck\" para começar.")
                                        : tr("%n deck(s)", nullptr, static_cast<int>(decks.size())));
}

void DeckListPage::activate(QListWidgetItem *item)
{
    if (!item)
        return;
    const qint64 deckId = item->data(DeckTileDelegate::DeckIdRole).toLongLong();
    if (deckId == 0)
        createDeck();
    else
        emit deckOpened(deckId, false);
}

QString DeckListPage::nextDeckName() const
{
    QSet<QString> names;
    for (const vx::domain::DeckSummary &deck : m_decks->listDecks())
        names.insert(deck.name);
    const QString base = tr("Novo deck");
    QString name = base;
    for (int n = 2; names.contains(name); ++n)
        name = QStringLiteral("%1 %2").arg(base).arg(n);
    return name;
}

void DeckListPage::createDeck()
{
    const qint64 deckId = m_decks->createDeck(nextDeckName());
    if (deckId == 0) {
        emit statusMessage(tr("Não foi possível criar o deck: %1").arg(m_decks->lastError()));
        return;
    }
    emit deckOpened(deckId, true);
}

void DeckListPage::showContextMenu(const QPoint &pos)
{
    QListWidgetItem *item = m_list->itemAt(pos);
    if (!item || item->data(DeckTileDelegate::DeckIdRole).toLongLong() == 0)
        return;
    QMenu menu(this);
    menu.addAction(tr("Abrir"), this, [this, item] { activate(item); });
    menu.addAction(tr("Renomear…"), this, [this, item] { renameDeck(item); });
    menu.addSeparator();
    menu.addAction(tr("Excluir…"), this, [this, item] { deleteDeck(item); });
    menu.exec(m_list->viewport()->mapToGlobal(pos));
}

void DeckListPage::renameDeck(QListWidgetItem *item)
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Renomear deck"), tr("Nome do deck:"), QLineEdit::Normal,
                                               item->text(), &ok)
                             .trimmed();
    if (!ok || name.isEmpty() || name == item->text())
        return;
    if (!m_decks->renameDeck(item->data(DeckTileDelegate::DeckIdRole).toLongLong(), name)) {
        emit statusMessage(tr("Não foi possível renomear o deck: %1").arg(m_decks->lastError()));
        return;
    }
    reload();
}

void DeckListPage::deleteDeck(QListWidgetItem *item)
{
    const auto answer = QMessageBox::question(
        this, tr("Excluir deck"),
        tr("Excluir o deck \"%1\"? As cartas continuam na sua coleção; só o deck é apagado. "
           "Isso não pode ser desfeito.")
            .arg(item->text()),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;
    if (!m_decks->deleteDeck(item->data(DeckTileDelegate::DeckIdRole).toLongLong())) {
        emit statusMessage(tr("Não foi possível excluir o deck: %1").arg(m_decks->lastError()));
        return;
    }
    reload();
}
