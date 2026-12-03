#include "ui/card_paint.h"

#include "domain/catalog.h"
#include "ui/card_list_model.h"

#include <QFontMetrics>
#include <QModelIndex>
#include <QPainter>
#include <QPalette>

namespace vx::ui {

CounterRects counterRectsAt(int left, const QRect &row)
{
    const int y = row.top() + (row.height() - kCounterButtonHeight) / 2;
    CounterRects rects;
    rects.minus = QRect(left, y, kCounterButtonWidth, kCounterButtonHeight);
    rects.value = QRect(rects.minus.right() + 1, row.top(), kCounterValueWidth, row.height());
    rects.plus = QRect(rects.value.right() + 1, y, kCounterButtonWidth, kCounterButtonHeight);
    return rects;
}

void paintCounter(QPainter *painter, const QPalette &palette, const QFont &font, const CounterRects &rects,
                  int quantity)
{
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
    drawButton(rects.minus, false, quantity > 0);
    drawButton(rects.plus, true, quantity < CardListModel::kMaxQuantity);

    QFont valueFont = font;
    valueFont.setBold(quantity > 0);
    painter->setFont(valueFont);
    painter->setPen(quantity > 0 ? palette.text().color() : palette.placeholderText().color());
    painter->drawText(rects.value, Qt::AlignCenter, QString::number(quantity));
}

void paintQuantity(QPainter *painter, const QPalette &palette, const QFont &font, const CounterRects &rects,
                   int quantity)
{
    QFont valueFont = font;
    valueFont.setBold(quantity > 0);
    painter->setFont(valueFont);
    painter->setPen(quantity > 0 ? palette.text().color() : palette.placeholderText().color());
    const QRect area(rects.minus.left(), rects.value.top(), rects.plus.right() - rects.minus.left() + 1,
                     rects.value.height());
    painter->drawText(area, Qt::AlignCenter, QStringLiteral("x%1").arg(quantity));
}

int variantTagWidth(const QFont &font, const QString &tag)
{
    if (tag.isEmpty())
        return 0;
    QFont tagFont = font;
    tagFont.setBold(true);
    return qMax(QFontMetrics(tagFont).horizontalAdvance(tag) + 14, kCounterButtonHeight + 6);
}

void paintVariantTag(QPainter *painter, const QFont &font, const QModelIndex &index, int left, const QRect &row)
{
    const QString tag = index.data(CardListModel::VariantTagRole).toString();
    if (tag.isEmpty())
        return;
    const QRect tagRect(left, row.top() + (row.height() - kCounterButtonHeight) / 2, variantTagWidth(font, tag),
                        kCounterButtonHeight);
    QColor fill;
    switch (index.data(CardListModel::VariantRole).toInt()) {
    case domain::VariantHolo:
        fill = QColor(0xB8, 0x86, 0x0B); // dourado
        break;
    case domain::VariantReverse:
        fill = QColor(0x6A, 0x4C, 0xB8); // violeta
        break;
    case domain::VariantEtched:
        fill = QColor(0x2E, 0x7D, 0x6B); // verde-azulado
        break;
    default:
        fill = QColor(0x4A, 0x55, 0x60); // cinza
        break;
    }
    QFont tagFont = font;
    tagFont.setBold(true);
    painter->setPen(Qt::NoPen);
    painter->setBrush(fill);
    painter->drawRoundedRect(tagRect, 5, 5);
    painter->setFont(tagFont);
    painter->setPen(Qt::white);
    painter->drawText(tagRect, Qt::AlignCenter, tag);
}

int counterDelta(const CounterRects &rects, const QPoint &pos)
{
    if (rects.minus.contains(pos))
        return -1;
    if (rects.plus.contains(pos))
        return 1;
    return 0;
}

} // namespace vx::ui
