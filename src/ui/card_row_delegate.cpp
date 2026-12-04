#include "ui/card_row_delegate.h"

#include "ui/card_list_model.h"
#include "ui/card_paint.h"
#include "ui/image_cache.h"
#include "ui/magic_rarity.h"
#include "ui/rarity_symbol.h"

#include <QAbstractItemView>
#include <QEvent>
#include <QGuiApplication>
#include <QHelpEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QScrollBar>
#include <QVBoxLayout>
#include <QtMath>

namespace vx::ui {

namespace {

constexpr int kPadding = 8;
constexpr int kColumnGap = 12;
constexpr int kNumberWidth = 80;
constexpr int kMinNameWidth = 160;
constexpr int kSetWidth = 220;
constexpr int kVariantWidth = 70;
constexpr int kRarityWidth = 170;
constexpr int kLanguageWidth = 50;
constexpr qreal kSymbolSize = 16.0;
// Miniatura do tooltip: um pouco maior que a da grade
constexpr int kPreviewWidth = 200;
constexpr int kPreviewMargin = 4;

int rowWidth(const QWidget *widget)
{
    const auto *view = qobject_cast<const QAbstractItemView *>(widget);
    const int width = view ? view->viewport()->width() : 0;
    return qMax(width, CardRowDelegate::kMinimumWidth);
}

void drawElided(QPainter *painter, const QFontMetrics &metrics, const QRect &rect, const QString &text,
                Qt::Alignment alignment = Qt::AlignLeft)
{
    painter->drawText(rect, alignment | Qt::AlignVCenter, metrics.elidedText(text, Qt::ElideRight, rect.width()));
}

} // namespace

CardPreviewPopup::CardPreviewPopup(ImageCache *images, QAbstractItemView *view)
    : QWidget(view, Qt::ToolTip | Qt::FramelessWindowHint)
    , m_images(images)
    , m_view(view)
    , m_label(new QLabel(this))
{
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAutoFillBackground(true);
    setBackgroundRole(QPalette::ToolTipBase);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(kPreviewMargin, kPreviewMargin, kPreviewMargin, kPreviewMargin);
    layout->addWidget(m_label);
    m_label->setAlignment(Qt::AlignCenter);
    m_label->setForegroundRole(QPalette::ToolTipText);

    // Some ao sair da linha, rolar, clicar ou trocar de visualização
    view->viewport()->installEventFilter(this);
    view->installEventFilter(this);
    connect(images, &ImageCache::imageReady, this, &CardPreviewPopup::onImageReady);
}

void CardPreviewPopup::showFor(const QModelIndex &index, const QPoint &globalPos)
{
    m_index = index;
    m_imageUrl = index.data(CardListModel::ImageUrlRole).toString();
    m_anchor = globalPos;
    refresh();
    show();
    raise();
}

void CardPreviewPopup::refresh()
{
    ImageCache::State state = ImageCache::State::Unavailable;
    const QPixmap pixmap = m_imageUrl.isEmpty() ? QPixmap() : m_images->pixmap(m_imageUrl, &state);
    if (!pixmap.isNull()) {
        m_label->setPixmap(pixmap.scaledToWidth(kPreviewWidth, Qt::SmoothTransformation));
    } else {
        m_label->setPixmap({});
        m_label->setText(state == ImageCache::State::Loading ? tr("Carregando...") : tr("Sem imagem"));
        m_label->setFixedSize(kPreviewWidth, kPreviewWidth * 88 / 63); // proporção da carta física
    }
    if (!pixmap.isNull())
        m_label->setFixedSize(m_label->pixmap().size());
    adjustSize();

    // Abaixo e à direita do mouse; perto da borda da tela, do outro lado
    QPoint pos = m_anchor + QPoint(16, 16);
    if (const QScreen *screen = QGuiApplication::screenAt(m_anchor)) {
        const QRect available = screen->availableGeometry();
        if (pos.x() + width() > available.right())
            pos.setX(m_anchor.x() - width() - 16);
        if (pos.y() + height() > available.bottom())
            pos.setY(available.bottom() - height());
        pos.setX(qMax(pos.x(), available.left()));
        pos.setY(qMax(pos.y(), available.top()));
    }
    move(pos);
}

void CardPreviewPopup::onImageReady(const QString &baseUrl)
{
    if (isVisible() && baseUrl == m_imageUrl)
        refresh();
}

bool CardPreviewPopup::eventFilter(QObject *watched, QEvent *event)
{
    if (isVisible()) {
        switch (event->type()) {
        case QEvent::MouseMove:
            if (watched == m_view->viewport()
                && m_view->indexAt(static_cast<QMouseEvent *>(event)->position().toPoint()) != m_index)
                hide();
            break;
        case QEvent::Leave:
        case QEvent::Wheel:
        case QEvent::MouseButtonPress:
        case QEvent::Hide:
        case QEvent::KeyPress:
            hide();
            break;
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

CardRowDelegate::CardRowDelegate(ImageCache *images, QObject *parent)
    : QStyledItemDelegate(parent)
    , m_images(images)
{
}

bool CardRowDelegate::helpEvent(QHelpEvent *event, QAbstractItemView *view, const QStyleOptionViewItem &option,
                                const QModelIndex &index)
{
    if (!m_images || !view || !index.isValid() || event->type() != QEvent::ToolTip)
        return QStyledItemDelegate::helpEvent(event, view, option, index);
    // Sobre o contador, nada: a miniatura cobriria os botões
    const QRect quantityColumn = columns(option.rect).quantity;
    if (quantityColumn.contains(event->pos())) {
        if (m_preview)
            m_preview->hide();
        return true;
    }
    if (!m_preview)
        m_preview = new CardPreviewPopup(m_images, view);
    if (!m_preview->isVisible() || m_preview->index() != index)
        m_preview->showFor(index, event->globalPos());
    return true;
}

CardRowDelegate::Columns CardRowDelegate::columns(const QRect &row)
{
    const QRect content = row.adjusted(kPadding, 0, -kPadding, 0);
    const int fixed = kNumberWidth + kSetWidth + kVariantWidth + kRarityWidth + kLanguageWidth + kCounterWidth
                      + 6 * kColumnGap;
    const int nameWidth = qMax(kMinNameWidth, content.width() - fixed);

    Columns c;
    int x = content.left();
    auto take = [&](int width) {
        const QRect rect(x, content.top(), width, content.height());
        x += width + kColumnGap;
        return rect;
    };
    c.number = take(kNumberWidth);
    c.name = take(nameWidth);
    c.set = take(kSetWidth);
    c.variant = take(kVariantWidth);
    c.rarity = take(kRarityWidth);
    c.language = take(kLanguageWidth);
    c.quantity = take(kCounterWidth);
    return c;
}

QSize CardRowDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const
{
    return {rowWidth(option.widget), kRowHeight};
}

void CardRowDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);

    const QPalette &palette = option.palette;
    const QRect row = option.rect;
    const bool selected = option.state & QStyle::State_Selected;
    const bool hovered = option.state & QStyle::State_MouseOver;

    // Fundo: linhas alternadas, destaque ao passar o mouse e na seleção
    QColor background = index.row() % 2 ? palette.alternateBase().color() : palette.base().color();
    if (hovered)
        background = background.darker(106);
    painter->fillRect(row, background);
    if (selected) {
        painter->setPen(QPen(palette.highlight().color(), 2.0));
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(QRectF(row).adjusted(1, 1, -1, -1));
    }
    painter->setPen(palette.mid().color());
    painter->drawLine(row.bottomLeft(), row.bottomRight());

    const Columns c = columns(row);
    const int quantity = index.data(CardListModel::QuantityRole).toInt();
    const QFontMetrics metrics(option.font);

    // Carta que o usuário não tem: texto mais apagado, como a imagem na grade
    const QColor textColor = quantity > 0 ? palette.text().color() : palette.placeholderText().color();
    painter->setFont(option.font);
    painter->setPen(textColor);
    drawElided(painter, metrics, c.number, index.data(CardListModel::NumberRole).toString());

    QFont nameFont = option.font;
    nameFont.setBold(true);
    painter->setFont(nameFont);
    drawElided(painter, QFontMetrics(nameFont), c.name, index.data(Qt::DisplayRole).toString());

    painter->setFont(option.font);
    drawElided(painter, metrics, c.set, index.data(CardListModel::SetNameRole).toString());

    paintVariantTag(painter, option.font, index, c.variant.left(), c.variant);

    // Raridade: ícone e nome; carta sem raridade fica vazia
    const QString rarityName = index.data(CardListModel::RarityRole).toString();
    const bool loaded = index.data(CardListModel::DetailsLoadedRole).toBool();
    const bool noRarity = loaded && (rarityName.isEmpty() || rarityName == u"None");
    if (!noRarity) {
        QRect text = c.rarity;
        // Cada jogo com os seus ícones: Magic usa o símbolo da coleção na cor da raridade
        const bool magic = index.data(CardListModel::GameRole).toInt() == int(domain::Game::Magic);
        const MagicRarity magicKind = magic && loaded ? magicRarity(rarityName) : MagicRarity::None;
        const RaritySymbol symbol = loaded && !magic ? raritySymbol(rarityName) : RaritySymbol{};
        if (magicKind != MagicRarity::None) {
            const QString symbolUrl = index.data(CardListModel::SetSymbolRole).toString();
            const QPixmap setSymbol = symbolUrl.isEmpty() ? QPixmap() : m_images->setSymbol(symbolUrl);
            paintMagicRarity(painter, QPointF(text.left(), text.center().y() - kSymbolSize / 2.0 + 0.5),
                             kSymbolSize, magicKind, setSymbol);
            text.setLeft(text.left() + qCeil(kSymbolSize) + 6);
        } else if (symbol.isValid()) {
            paintRaritySymbol(painter, QPointF(text.left(), text.center().y() - kSymbolSize / 2.0 + 0.5),
                              kSymbolSize, symbol);
            text.setLeft(text.left() + qCeil(raritySymbolWidth(symbol, kSymbolSize)) + 6);
        }
        painter->setFont(option.font);
        painter->setPen(textColor);
        drawElided(painter, metrics, text, loaded ? rarityName : tr("..."));
    }

    // Idioma da versão exibida (regra R1)
    painter->setFont(option.font);
    painter->setPen(textColor);
    drawElided(painter, metrics, c.language, index.data(CardListModel::LanguageRole).toString().toUpper(),
               Qt::AlignHCenter);

    if (m_readOnly)
        paintQuantity(painter, palette, option.font, counterRectsAt(c.quantity.left(), c.quantity), quantity);
    else
        paintCounter(painter, palette, option.font, counterRectsAt(c.quantity.left(), c.quantity), quantity);

    painter->restore();
}

bool CardRowDelegate::editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
                                  const QModelIndex &index)
{
    // Clique nos botões do contador (o duplo clique conta como dois cliques).
    // Somente leitura: nada muda a quantidade
    if (m_readOnly || (event->type() != QEvent::MouseButtonPress && event->type() != QEvent::MouseButtonDblClick))
        return QStyledItemDelegate::editorEvent(event, model, option, index);
    const auto *mouse = static_cast<QMouseEvent *>(event);
    if (mouse->button() != Qt::LeftButton)
        return QStyledItemDelegate::editorEvent(event, model, option, index);

    const QRect quantityColumn = columns(option.rect).quantity;
    const int delta = counterDelta(counterRectsAt(quantityColumn.left(), quantityColumn), mouse->position().toPoint());
    if (delta == 0)
        return QStyledItemDelegate::editorEvent(event, model, option, index);

    const int quantity = index.data(CardListModel::QuantityRole).toInt();
    model->setData(index, quantity + delta, CardListModel::QuantityRole);
    return true;
}

CardRowHeader::CardRowHeader(QAbstractItemView *view, QWidget *parent)
    : QWidget(parent)
    , m_view(view)
{
    // Acompanha a largura e a rolagem horizontal da lista
    view->viewport()->installEventFilter(this);
    connect(view->horizontalScrollBar(), &QScrollBar::valueChanged, this, qOverload<>(&QWidget::update));
}

QSize CardRowHeader::sizeHint() const
{
    return {CardRowDelegate::kMinimumWidth, fontMetrics().height() + 12};
}

bool CardRowHeader::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_view->viewport() && event->type() == QEvent::Resize)
        update();
    return QWidget::eventFilter(watched, event);
}

void CardRowHeader::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.fillRect(rect(), palette().window());
    painter.setPen(palette().mid().color());
    painter.drawLine(rect().bottomLeft(), rect().bottomRight());

    // Mesmo x da área visível da lista (borda da moldura) e da rolagem
    const QWidget *viewport = m_view->viewport();
    const int left = viewport->mapTo(parentWidget(), QPoint(0, 0)).x() - x() - m_view->horizontalScrollBar()->value();
    const auto c = CardRowDelegate::columns(QRect(left, 0, rowWidth(m_view), height()));

    QFont font = this->font();
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(palette().windowText().color());
    const QFontMetrics metrics(font);
    drawElided(&painter, metrics, c.number, tr("Nº"));
    drawElided(&painter, metrics, c.name, tr("Carta"));
    drawElided(&painter, metrics, c.set, tr("Coleção"));
    drawElided(&painter, metrics, c.variant, tr("Acabamento"));
    drawElided(&painter, metrics, c.rarity, tr("Raridade"));
    drawElided(&painter, metrics, c.language, tr("Idioma"), Qt::AlignHCenter);
    drawElided(&painter, metrics, c.quantity, tr("Quantidade"), Qt::AlignHCenter);
}

} // namespace vx::ui
