#include "ui/card_delegate.h"

#include "ui/card_list_model.h"
#include "ui/image_cache.h"
#include "ui/rarity_symbol.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

namespace vx::ui {

namespace {

constexpr int kImageWidth = 180;
constexpr int kImageHeight = 251; // proporção da carta física (63 x 88 mm)
constexpr int kPadding = 8;
constexpr int kHeaderHeight = 38;
// Linha de baixo: TAG + raridade à esquerda, contador à direita
constexpr int kFooterHeight = 30;
constexpr int kGap = 6;
constexpr qreal kRadius = 8.0;
// Imagem da carta que o usuário não tem: 60% de opacidade
constexpr qreal kMissingOpacity = 0.60;

constexpr int kButtonWidth = 30;
constexpr int kButtonHeight = 26;
constexpr int kValueWidth = 30;

// Contador da linha de baixo: [-] quantidade [+], alinhado à direita da célula
struct CounterRects
{
    QRect minus;
    QRect value;
    QRect plus;
};

CounterRects counterRects(const QRect &cellRect)
{
    const QRect content = cellRect.adjusted(kPadding, kPadding, -kPadding, -kPadding);
    const int top = content.bottom() + 1 - kFooterHeight;
    const int y = top + (kFooterHeight - kButtonHeight) / 2;
    const int left = content.right() + 1 - 2 * kButtonWidth - kValueWidth;
    CounterRects rects;
    rects.minus = QRect(left, y, kButtonWidth, kButtonHeight);
    rects.value = QRect(rects.minus.right() + 1, top, kValueWidth, kFooterHeight);
    rects.plus = QRect(rects.value.right() + 1, y, kButtonWidth, kButtonHeight);
    return rects;
}

} // namespace

CardDelegate::CardDelegate(ImageCache *images, QObject *parent)
    : QStyledItemDelegate(parent)
    , m_images(images)
{
}

QSize CardDelegate::cellSize()
{
    return {kImageWidth + 2 * kPadding,
            kPadding + kHeaderHeight + kGap + kImageHeight + kGap + kFooterHeight + kPadding};
}

QSize CardDelegate::sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const
{
    return cellSize();
}

void CardDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setRenderHint(QPainter::SmoothPixmapTransform);

    const QPalette &palette = option.palette;
    const QRectF cell = QRectF(option.rect).adjusted(2, 2, -2, -2);
    const bool selected = option.state & QStyle::State_Selected;
    const bool hovered = option.state & QStyle::State_MouseOver;

    // Fundo do bolso
    painter->setPen(QPen(selected ? palette.highlight().color() : palette.mid().color(), selected ? 2.0 : 1.0));
    painter->setBrush(hovered ? palette.alternateBase() : palette.base());
    painter->drawRoundedRect(cell, kRadius, kRadius);

    const int quantity = index.data(CardListModel::QuantityRole).toInt();

    const QRect content = option.rect.adjusted(kPadding, kPadding, -kPadding, -kPadding);
    const QRect header(content.left(), content.top(), content.width(), kHeaderHeight);
    const QRect imageRect(content.left(), header.bottom() + 1 + kGap, content.width(), kImageHeight);
    const QRect footer(content.left(), imageRect.bottom() + 1 + kGap, content.width(), kFooterHeight);

    // Topo: coleção (negrito, centralizada); abaixo, numeração + nome da carta
    QFont setFont = option.font;
    setFont.setBold(true);
    const QFontMetrics setMetrics(setFont);
    const QString setName = setMetrics.elidedText(index.data(CardListModel::SetNameRole).toString(),
                                                  Qt::ElideRight, header.width());
    painter->setFont(setFont);
    painter->setPen(palette.text().color());
    painter->drawText(QRect(header.left(), header.top(), header.width(), header.height() / 2),
                      Qt::AlignHCenter | Qt::AlignVCenter, setName);

    const QRect infoRow(header.left(), header.top() + header.height() / 2, header.width(), header.height() / 2);
    const QString number = index.data(CardListModel::NumberRole).toString();
    const int numberWidth = option.fontMetrics.horizontalAdvance(number);
    painter->setFont(option.font);
    painter->setPen(palette.placeholderText().color());
    painter->drawText(infoRow, Qt::AlignLeft | Qt::AlignVCenter, number);

    const int nameLeft = infoRow.left() + numberWidth + (number.isEmpty() ? 0 : 6);
    const QRect nameRect(nameLeft, infoRow.top(), infoRow.right() + 1 - nameLeft, infoRow.height());
    const QString cardName =
        option.fontMetrics.elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight, nameRect.width());
    painter->setPen(palette.text().color());
    painter->drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter, cardName);

    // Meio: imagem
    ImageCache::State state = ImageCache::State::Unavailable;
    const QPixmap pixmap = m_images->pixmap(index.data(CardListModel::ImageUrlRole).toString(), &state);
    if (!pixmap.isNull()) {
        const QSize scaled = pixmap.size().scaled(imageRect.size(), Qt::KeepAspectRatio);
        const QRect target(imageRect.left() + (imageRect.width() - scaled.width()) / 2,
                           imageRect.top() + (imageRect.height() - scaled.height()) / 2,
                           scaled.width(), scaled.height());
        QPainterPath clip;
        clip.addRoundedRect(target, 6, 6);
        painter->setClipPath(clip);
        // Carta que o usuário não tem: só a imagem fica mais apagada
        painter->setOpacity(quantity > 0 ? 1.0 : kMissingOpacity);
        painter->drawPixmap(target, pixmap);
        painter->setOpacity(1.0);
        painter->setClipping(false);
    } else {
        painter->setPen(QPen(palette.mid().color(), 1.0, Qt::DashLine));
        painter->setBrush(palette.window());
        painter->drawRoundedRect(QRectF(imageRect).adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
        painter->setPen(palette.placeholderText().color());
        const QString text = state == ImageCache::State::Loading ? tr("Carregando...") : tr("Sem imagem");
        painter->drawText(imageRect.adjusted(6, 6, -6, -6), Qt::AlignCenter | Qt::TextWordWrap,
                          index.data(Qt::DisplayRole).toString() + u"\n\n" + text);
    }

    // Selo de idioma: carta sem versão em português (regra R1)
    const QString language = index.data(CardListModel::LanguageRole).toString();
    if (!language.isEmpty() && !language.startsWith(u"pt")) {
        QFont badgeFont = option.font;
        badgeFont.setBold(true);
        badgeFont.setPointSizeF(qMax(7.0, option.font.pointSizeF() - 1));
        const QString badgeText = language.toUpper();
        const QFontMetrics badgeMetrics(badgeFont);
        const QRect badge(imageRect.right() - badgeMetrics.horizontalAdvance(badgeText) - 14,
                          imageRect.top() + 6,
                          badgeMetrics.horizontalAdvance(badgeText) + 10,
                          badgeMetrics.height() + 2);
        painter->setPen(Qt::NoPen);
        painter->setBrush(palette.highlight());
        painter->drawRoundedRect(badge, 4, 4);
        painter->setFont(badgeFont);
        painter->setPen(palette.highlightedText().color());
        painter->drawText(badge, Qt::AlignCenter, badgeText);
    }

    // Rodapé: TAG do acabamento (B, F, RF) + ícone da raridade à esquerda; contador à direita
    const CounterRects counter = counterRects(option.rect);
    const QString rarityName = index.data(CardListModel::RarityRole).toString();
    const bool loaded = index.data(CardListModel::DetailsLoadedRole).toBool();
    const RaritySymbol symbol = loaded ? raritySymbol(rarityName) : RaritySymbol{};
    const qreal symbolSize = 16.0;

    const QString tag = index.data(CardListModel::VariantTagRole).toString();
    QFont tagFont = option.font;
    tagFont.setBold(true);
    const QFontMetrics tagMetrics(tagFont);
    const int tagWidth = tag.isEmpty() ? 0 : qMax(tagMetrics.horizontalAdvance(tag) + 14, kButtonHeight + 6);
    const int tagHeight = kButtonHeight;
    const int gap = tag.isEmpty() ? 0 : 8;

    int x = footer.left();
    if (!tag.isEmpty()) {
        const QRect tagRect(x, footer.top() + (footer.height() - tagHeight) / 2, tagWidth, tagHeight);
        QColor fill;
        switch (index.data(CardListModel::VariantRole).toInt()) {
        case domain::VariantHolo:
            fill = QColor(0xB8, 0x86, 0x0B); // dourado
            break;
        case domain::VariantReverse:
            fill = QColor(0x6A, 0x4C, 0xB8); // violeta
            break;
        default:
            fill = QColor(0x4A, 0x55, 0x60); // cinza
            break;
        }
        painter->setPen(Qt::NoPen);
        painter->setBrush(fill);
        painter->drawRoundedRect(tagRect, 5, 5);
        painter->setFont(tagFont);
        painter->setPen(Qt::white);
        painter->drawText(tagRect, Qt::AlignCenter, tag);
    }
    x += tagWidth + gap;

    // Sem ícone conhecido: texto (carregando, sem raridade ou nome da fonte)
    const int rarityRoom = qMax(0, counter.minus.left() - 6 - x);
    if (symbol.isValid()) {
        paintRaritySymbol(painter, QPointF(x, footer.center().y() - symbolSize / 2.0 + 0.5), symbolSize, symbol);
    } else {
        QString rarityText;
        if (!loaded)
            rarityText = tr("...");
        else if (rarityName.isEmpty() || rarityName == u"None")
            rarityText = tr("Sem raridade");
        else
            rarityText = rarityName;
        rarityText = option.fontMetrics.elidedText(rarityText, Qt::ElideRight, rarityRoom);
        painter->setFont(option.font);
        painter->setPen(palette.text().color());
        painter->drawText(QRect(x, footer.top(), rarityRoom, footer.height()), Qt::AlignLeft | Qt::AlignVCenter,
                          rarityText);
    }

    // Contador: [-] quantidade [+]
    auto drawButton = [&](const QRect &rect, bool plus, bool enabled) {
        painter->setPen(QPen(palette.mid().color(), 1.0));
        painter->setBrush(enabled ? palette.button() : palette.window());
        painter->drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), 5, 5);
        const QColor sign = enabled ? palette.buttonText().color() : palette.placeholderText().color();
        painter->setPen(QPen(sign, 2.0, Qt::SolidLine, Qt::RoundCap));
        const QPointF c = QRectF(rect).center();
        painter->drawLine(QPointF(c.x() - 5, c.y()), QPointF(c.x() + 5, c.y()));
        if (plus)
            painter->drawLine(QPointF(c.x(), c.y() - 5), QPointF(c.x(), c.y() + 5));
    };
    drawButton(counter.minus, false, quantity > 0);
    drawButton(counter.plus, true, quantity < CardListModel::kMaxQuantity);

    QFont valueFont = option.font;
    valueFont.setBold(quantity > 0);
    painter->setFont(valueFont);
    painter->setPen(quantity > 0 ? palette.text().color() : palette.placeholderText().color());
    painter->drawText(counter.value, Qt::AlignCenter, QString::number(quantity));

    painter->restore();
}

bool CardDelegate::editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
                               const QModelIndex &index)
{
    // Clique nos botões do contador (o duplo clique conta como dois cliques)
    if (event->type() != QEvent::MouseButtonPress && event->type() != QEvent::MouseButtonDblClick)
        return QStyledItemDelegate::editorEvent(event, model, option, index);
    const auto *mouse = static_cast<QMouseEvent *>(event);
    if (mouse->button() != Qt::LeftButton)
        return QStyledItemDelegate::editorEvent(event, model, option, index);

    const CounterRects counter = counterRects(option.rect);
    const QPoint pos = mouse->position().toPoint();
    int delta = 0;
    if (counter.minus.contains(pos))
        delta = -1;
    else if (counter.plus.contains(pos))
        delta = 1;
    else
        return QStyledItemDelegate::editorEvent(event, model, option, index);

    const int quantity = index.data(CardListModel::QuantityRole).toInt();
    model->setData(index, quantity + delta, CardListModel::QuantityRole);
    return true;
}

} // namespace vx::ui
