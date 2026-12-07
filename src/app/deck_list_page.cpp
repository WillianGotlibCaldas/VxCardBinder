#include "deck_list_page.h"

#include "storage/deck_repository.h"
#include "ui/card_list_model.h"
#include "ui/deck_tile_delegate.h"
#include "ui/image_cache.h"
#include "ui/type_icon.h"
#include "ui/wheel_step.h"

#include <QAction>
#include <QDialog>
#include <QDialogButtonBox>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QMultiHash>
#include <QPushButton>
#include <QSet>
#include <QVBoxLayout>

using vx::ui::DeckTileDelegate;

namespace {

// Id da carta da capa atual (sem acabamento); só a lista usa
constexpr int kCoverCardIdRole = Qt::UserRole + 50;

qint64 deckIdOf(const QListWidgetItem *item)
{
    return item ? item->data(DeckTileDelegate::DeckIdRole).toLongLong() : 0;
}

} // namespace

DeckListPage::DeckListPage(vx::storage::DeckRepository *decks, vx::ui::CardListModel *cards,
                           vx::ui::ImageCache *images, QWidget *parent)
    : QWidget(parent)
    , m_decks(decks)
    , m_cards(cards)
    , m_list(new QListWidget(this))
    , m_subtitle(new QLabel(this))
{
    m_images = images;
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
    vx::ui::setWheelStep(m_list);
    m_list->setMouseTracking(true);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_list->setItemDelegate(new DeckTileDelegate(images, m_list));
    m_list->setCursor(Qt::PointingHandCursor);
    m_list->viewport()->installEventFilter(this);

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
    const qint64 current = deckIdOf(m_list->currentItem());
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
        item->setData(DeckTileDelegate::FavoriteRole, deck.favorite);
        const vx::domain::DeckRules rules = vx::domain::deckRules(m_decks->game(), deck.format);
        item->setData(DeckTileDelegate::DeckSizeRole, rules.deckSize);
        item->setData(DeckTileDelegate::ExactSizeRole, rules.exactSize);
        item->setData(DeckTileDelegate::FormatRole, vx::domain::deckFormatName(deck.format));
        QVariantList colors;
        for (const vx::domain::ElementType color : deck.colors)
            colors << int(color);
        item->setData(DeckTileDelegate::ColorsRole, colors);
        item->setData(kCoverCardIdRole, deck.coverCardId);
        if (!deck.coverCardId.isEmpty()) {
            const QModelIndex card = m_cards->indexOfCard(deck.coverCardId, 0);
            if (card.isValid())
                item->setData(DeckTileDelegate::CoverImageRole, card.data(vx::ui::CardListModel::ImageUrlRole));
        }
        item->setToolTip(tr("%1 — %2 — %3 cartas")
                             .arg(deck.name, vx::domain::deckFormatName(deck.format))
                             .arg(deck.cardCount));
        if (deck.id == current)
            m_list->setCurrentItem(item);
    }

    m_subtitle->setText(decks.isEmpty() ? tr("Você ainda não tem decks. Clique em \"Criar Deck\" para começar.")
                                        : tr("%n deck(s)", nullptr, static_cast<int>(decks.size())));
}

bool DeckListPage::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_list->viewport())
        return QWidget::eventFilter(watched, event);

    switch (event->type()) {
    case QEvent::MouseMove:
        // Destaque do botão ⋮ acompanha o mouse
        m_list->viewport()->update();
        break;
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick: {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        const QPoint pos = mouse->position().toPoint();
        QListWidgetItem *item = m_list->itemAt(pos);
        if (deckIdOf(item) == 0
            || !DeckTileDelegate::menuButtonRect(m_list->visualItemRect(item)).contains(pos))
            break;
        // Sobre o ⋮: o clique não abre o deck; o menu abre ao soltar o botão
        if (event->type() == QEvent::MouseButtonRelease && mouse->button() == Qt::LeftButton) {
            QMenu menu(this);
            fillDeckMenu(&menu, item, false);
            const QRect button = DeckTileDelegate::menuButtonRect(m_list->visualItemRect(item));
            runMenu(&menu, m_list->viewport()->mapToGlobal(button.bottomLeft()));
        }
        return true;
    }
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

void DeckListPage::activate(QListWidgetItem *item)
{
    if (!item)
        return;
    const qint64 deckId = deckIdOf(item);
    if (deckId == 0)
        createDeck();
    else
        emit deckOpened(deckId, false);
}

QString DeckListPage::uniqueName(const QString &base) const
{
    QSet<QString> names;
    for (const vx::domain::DeckSummary &deck : m_decks->listDecks())
        names.insert(deck.name);
    QString name = base;
    for (int n = 2; names.contains(name); ++n)
        name = QStringLiteral("%1 %2").arg(base).arg(n);
    return name;
}

void DeckListPage::createDeck()
{
    const qint64 deckId = m_decks->createDeck(uniqueName(tr("Novo deck")));
    if (deckId == 0) {
        emit statusMessage(tr("Não foi possível criar o deck: %1").arg(m_decks->lastError()));
        return;
    }
    emit deckOpened(deckId, true);
}

void DeckListPage::showContextMenu(const QPoint &pos)
{
    QListWidgetItem *item = m_list->itemAt(pos);
    if (deckIdOf(item) == 0)
        return;
    QMenu menu(this);
    fillDeckMenu(&menu, item, true);
    runMenu(&menu, m_list->viewport()->mapToGlobal(pos));
}

void DeckListPage::fillDeckMenu(QMenu *menu, QListWidgetItem *item, bool full)
{
    // O item some no reload(); as ações guardam o id e procuram o item de novo
    const qint64 deckId = deckIdOf(item);
    auto withItem = [this, deckId](void (DeckListPage::*action)(QListWidgetItem *)) {
        return [this, deckId, action] {
            for (int row = 0; row < m_list->count(); ++row) {
                if (deckIdOf(m_list->item(row)) == deckId) {
                    (this->*action)(m_list->item(row));
                    return;
                }
            }
        };
    };

    if (full) {
        menu->addAction(tr("Abrir"), this, withItem(&DeckListPage::activate));
        menu->addAction(tr("Renomear…"), this, withItem(&DeckListPage::renameDeck));
        menu->addSeparator();
    }
    const bool favorite = item->data(DeckTileDelegate::FavoriteRole).toBool();
    menu->addAction(favorite ? tr("☆ Remover dos favoritos") : tr("★ Favoritar"), this,
                    withItem(&DeckListPage::toggleFavorite));

    // Cor do deck: até duas, pelo tipo elemental (ex.: Elétrico + Psíquico)
    QList<int> current;
    for (const QVariant &value : item->data(DeckTileDelegate::ColorsRole).toList())
        current << value.toInt();
    QMenu *colorMenu = menu->addMenu(tr("Cor do deck"));
    colorMenu->setObjectName(QStringLiteral("deckColorMenu"));
    auto *hint = colorMenu->addAction(tr("Escolha até %1 cores").arg(vx::domain::kMaxDeckColors));
    hint->setEnabled(false);
    QAction *none = colorMenu->addAction(tr("Sem cor"), this, [this, deckId] { clearDeckColors(deckId); });
    none->setCheckable(true);
    none->setChecked(current.isEmpty());
    colorMenu->addSeparator();
    for (const vx::domain::ElementType element : vx::domain::gameElements(m_decks->game())) {
        const int i = int(element);
        QAction *action = colorMenu->addAction(vx::ui::elementIcon(element, m_images), vx::ui::elementName(element), this,
                                               [this, deckId, i] { toggleDeckColor(deckId, i); });
        action->setObjectName(QStringLiteral("color:") + vx::domain::elementKey(element));
        action->setCheckable(true);
        action->setChecked(current.contains(i));
    }

    QAction *cover = menu->addAction(tr("Carta da capa…"), this, withItem(&DeckListPage::chooseCover));
    cover->setObjectName(QStringLiteral("deckCoverAction"));
    cover->setEnabled(item->data(DeckTileDelegate::CardCountRole).toInt() > 0);

    menu->addAction(tr("Duplicar"), this, withItem(&DeckListPage::duplicateDeck));
    menu->addSeparator();
    menu->addAction(tr("Remover…"), this, withItem(&DeckListPage::deleteDeck));
}

void DeckListPage::runMenu(QMenu *menu, const QPoint &globalPos)
{
    if (m_menuRunner)
        m_menuRunner(menu, globalPos);
    else
        menu->exec(globalPos);
}

void DeckListPage::toggleFavorite(QListWidgetItem *item)
{
    const bool favorite = !item->data(DeckTileDelegate::FavoriteRole).toBool();
    if (!m_decks->setFavorite(deckIdOf(item), favorite)) {
        emit statusMessage(tr("Não foi possível mudar o favorito: %1").arg(m_decks->lastError()));
        return;
    }
    reload();
}

void DeckListPage::toggleDeckColor(qint64 deckId, int element)
{
    QList<vx::domain::ElementType> colors;
    for (int row = 0; row < m_list->count(); ++row) {
        if (deckIdOf(m_list->item(row)) != deckId)
            continue;
        for (const QVariant &value : m_list->item(row)->data(DeckTileDelegate::ColorsRole).toList())
            colors << static_cast<vx::domain::ElementType>(value.toInt());
    }
    const auto chosen = static_cast<vx::domain::ElementType>(element);
    if (colors.contains(chosen))
        colors.removeAll(chosen);
    else if (colors.size() < vx::domain::kMaxDeckColors)
        colors << chosen;
    else
        colors.last() = chosen; // já tem duas: troca a segunda
    if (!m_decks->setColors(deckId, colors)) {
        emit statusMessage(tr("Não foi possível mudar a cor do deck: %1").arg(m_decks->lastError()));
        return;
    }
    reload();
}

void DeckListPage::clearDeckColors(qint64 deckId)
{
    if (!m_decks->setColors(deckId, {})) {
        emit statusMessage(tr("Não foi possível mudar a cor do deck: %1").arg(m_decks->lastError()));
        return;
    }
    reload();
}

void DeckListPage::chooseCover(QListWidgetItem *item)
{
    const qint64 deckId = deckIdOf(item);
    QStringList order;
    const vx::domain::DeckQuantities cards = m_decks->loadCards(deckId, &order);
    // Ids sem acabamento, sem repetição, na ordem em que entraram
    QStringList cardIds;
    for (const QString &key : order) {
        if (cards.value(key) <= 0)
            continue;
        const QString cardId = key.left(key.lastIndexOf(u'#'));
        if (!cardId.isEmpty() && !cardIds.contains(cardId))
            cardIds << cardId;
    }
    if (cardIds.isEmpty())
        return;

    const QString current = item->data(kCoverCardIdRole).toString();
    const std::optional<QString> chosen =
        m_chooseCover ? m_chooseCover(cardIds, current) : runCoverDialog(cardIds, current);
    if (!chosen)
        return;
    if (!m_decks->setCover(deckId, *chosen)) {
        emit statusMessage(tr("Não foi possível mudar a capa: %1").arg(m_decks->lastError()));
        return;
    }
    reload();
}

std::optional<QString> DeckListPage::runCoverDialog(const QStringList &cardIds, const QString &current)
{
    const QSize iconSize(126, 176);
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Carta da capa"));
    dialog.resize(720, 520);

    auto *hint = new QLabel(tr("Escolha a carta que aparece na capa do deck."), &dialog);
    auto *list = new QListWidget(&dialog);
    list->setViewMode(QListView::IconMode);
    list->setMovement(QListView::Static);
    list->setResizeMode(QListView::Adjust);
    list->setUniformItemSizes(true);
    list->setWordWrap(true);
    list->setIconSize(iconSize);
    list->setGridSize(iconSize + QSize(24, 48));
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    vx::ui::setWheelStep(list);

    // Imagem ainda não baixada: cartão cinza do mesmo tamanho; chega depois
    auto iconFor = [this, iconSize](const QString &url) {
        const QPixmap pixmap = url.isEmpty() ? QPixmap() : m_images->pixmap(url);
        if (!pixmap.isNull())
            return QIcon(pixmap.scaled(iconSize, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        QPixmap blank(iconSize);
        blank.fill(QColor(0x3C, 0x3E, 0x44));
        return QIcon(blank);
    };
    QMultiHash<QString, QListWidgetItem *> itemsByUrl;
    for (const QString &cardId : cardIds) {
        const QModelIndex card = m_cards->indexOfCard(cardId, 0);
        const QString name = card.isValid() ? card.data(Qt::DisplayRole).toString() : cardId;
        const QString url = card.isValid() ? card.data(vx::ui::CardListModel::ImageUrlRole).toString() : QString();
        auto *cardItem = new QListWidgetItem(iconFor(url), name, list);
        cardItem->setData(Qt::UserRole, cardId);
        cardItem->setToolTip(name);
        if (!url.isEmpty())
            itemsByUrl.insert(url, cardItem);
        if (cardId == current)
            list->setCurrentItem(cardItem);
    }
    connect(m_images, &vx::ui::ImageCache::imageReady, &dialog, [&itemsByUrl, iconFor](const QString &url) {
        const QList<QListWidgetItem *> items = itemsByUrl.values(url);
        for (QListWidgetItem *cardItem : items)
            cardItem->setIcon(iconFor(url));
    });

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Usar como capa"));
    QPushButton *automatic = buttons->addButton(tr("Automática (primeira carta)"), QDialogButtonBox::ResetRole);
    bool useAutomatic = false;
    connect(automatic, &QPushButton::clicked, &dialog, [&dialog, &useAutomatic] {
        useAutomatic = true;
        dialog.accept();
    });
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(list, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    auto updateOk = [list, buttons] { buttons->button(QDialogButtonBox::Ok)->setEnabled(list->currentItem()); };
    connect(list, &QListWidget::currentItemChanged, &dialog, updateOk);
    updateOk();

    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(hint);
    layout->addWidget(list, 1);
    layout->addWidget(buttons);

    if (dialog.exec() != QDialog::Accepted)
        return std::nullopt;
    if (useAutomatic)
        return QString();
    if (!list->currentItem())
        return std::nullopt;
    return list->currentItem()->data(Qt::UserRole).toString();
}

void DeckListPage::duplicateDeck(QListWidgetItem *item)
{
    const QString name = uniqueName(tr("%1 (cópia)").arg(item->text()));
    const qint64 copyId = m_decks->duplicateDeck(deckIdOf(item), name);
    if (copyId == 0) {
        emit statusMessage(tr("Não foi possível duplicar o deck: %1").arg(m_decks->lastError()));
        return;
    }
    reload();
    emit statusMessage(tr("Deck \"%1\" criado.").arg(name));
}

void DeckListPage::renameDeck(QListWidgetItem *item)
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Renomear deck"), tr("Nome do deck:"), QLineEdit::Normal,
                                               item->text(), &ok)
                             .trimmed();
    if (!ok || name.isEmpty() || name == item->text())
        return;
    if (!m_decks->renameDeck(deckIdOf(item), name)) {
        emit statusMessage(tr("Não foi possível renomear o deck: %1").arg(m_decks->lastError()));
        return;
    }
    reload();
}

void DeckListPage::deleteDeck(QListWidgetItem *item)
{
    const QString name = item->text();
    bool confirmed = false;
    if (m_confirmDelete) {
        confirmed = m_confirmDelete(name);
    } else {
        confirmed = QMessageBox::question(
                        this, tr("Remover deck"),
                        tr("Remover o deck \"%1\"? As cartas continuam na sua coleção; só o deck é apagado. "
                           "Isso não pode ser desfeito.")
                            .arg(name),
                        QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
                    == QMessageBox::Yes;
    }
    if (!confirmed)
        return;
    if (!m_decks->deleteDeck(deckIdOf(item))) {
        emit statusMessage(tr("Não foi possível remover o deck: %1").arg(m_decks->lastError()));
        return;
    }
    reload();
}
