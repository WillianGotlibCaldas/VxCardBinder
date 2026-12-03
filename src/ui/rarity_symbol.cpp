#include "ui/rarity_symbol.h"

#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

namespace vx::ui {

namespace {

using Shape = RaritySymbol::Shape;
using Tone = RaritySymbol::Tone;

constexpr qreal kSpacing = 2.0;

const QHash<QString, RaritySymbol> &symbolTable()
{
    static const QHash<QString, RaritySymbol> table = [] {
        QHash<QString, RaritySymbol> t;
        auto add = [&t](std::initializer_list<const char *> names, Shape shape, int count, Tone tone) {
            for (const char *name : names)
                t.insert(QString::fromUtf8(name), RaritySymbol{shape, count, tone});
        };

        // TCG físico (TCGdex em português e em inglês)
        add({"comum", "common"}, Shape::Circle, 1, Tone::Black);
        add({"incomum", "uncommon"}, Shape::Diamond, 1, Tone::Black);
        add({"rara", "rare", "rara holo", "rare holo", "rara holo v", "rare holo v", "rara holo vmax",
             "rare holo vmax", "rara holo vstar", "rare holo vstar", "rara radiante", "radiant rare",
             "raras incríveis", "amazing rare"},
            Shape::Star, 1, Tone::Black);
        add({"rara dupla", "double rare"}, Shape::Star, 2, Tone::Black);
        add({"ultra rara", "ultra rare"}, Shape::Star, 2, Tone::Silver);
        add({"ilustração rara", "illustration rare"}, Shape::Star, 1, Tone::Gold);
        add({"ilustração rara especial", "special illustration rare"}, Shape::Star, 2, Tone::Gold);
        add({"hiper rara", "hyper rare", "rare secreta", "rara secreta", "secret rare", "mega hiper raro",
             "mega hyper rare"},
            Shape::Star, 3, Tone::Gold);
        add({"shiny rara", "shiny rare", "shiny rara v", "shiny rara vmax"}, Shape::ShinyStar, 1, Tone::Gold);
        add({"brilhante ultra rara", "shiny ultra rare"}, Shape::ShinyStar, 2, Tone::Gold);

        // TCG Pocket (TCGdex)
        add({"one diamond"}, Shape::Diamond, 1, Tone::Silver);
        add({"two diamond"}, Shape::Diamond, 2, Tone::Silver);
        add({"three diamond"}, Shape::Diamond, 3, Tone::Silver);
        add({"four diamond"}, Shape::Diamond, 4, Tone::Silver);
        add({"one star"}, Shape::Star, 1, Tone::Gold);
        add({"two star"}, Shape::Star, 2, Tone::Gold);
        add({"three star"}, Shape::Star, 3, Tone::Gold);
        add({"one shiny"}, Shape::ShinyStar, 1, Tone::Gold);
        add({"two shiny"}, Shape::ShinyStar, 2, Tone::Gold);
        add({"crown"}, Shape::Crown, 1, Tone::Gold);
        add({"pikachu rare", "pikachu rara", "rara pikachu"}, Shape::PikachuBadge, 1, Tone::Gold);

        // TCG Pocket (códigos da base comunitária)
        add({"c"}, Shape::Diamond, 1, Tone::Silver);
        add({"u"}, Shape::Diamond, 2, Tone::Silver);
        add({"r"}, Shape::Diamond, 3, Tone::Silver);
        add({"rr"}, Shape::Diamond, 4, Tone::Silver);
        add({"ar"}, Shape::Star, 1, Tone::Gold);
        add({"sr", "sar"}, Shape::Star, 2, Tone::Gold);
        add({"im"}, Shape::Star, 3, Tone::Gold);
        add({"s"}, Shape::ShinyStar, 1, Tone::Gold);
        add({"ssr"}, Shape::ShinyStar, 2, Tone::Gold);
        add({"ur"}, Shape::Crown, 1, Tone::Gold);
        return t;
    }();
    return table;
}

QPainterPath starPath(const QRectF &box, qreal innerRatio = 0.45)
{
    const QPointF c = box.center();
    const qreal outer = box.width() / 2.0;
    const qreal inner = outer * innerRatio;
    QPainterPath path;
    for (int i = 0; i < 10; ++i) {
        const qreal r = (i % 2 == 0) ? outer : inner;
        const qreal a = qDegreesToRadians(-90.0 + i * 36.0);
        const QPointF p(c.x() + r * qCos(a), c.y() + r * qSin(a) + outer * 0.06);
        i == 0 ? path.moveTo(p) : path.lineTo(p);
    }
    path.closeSubpath();
    return path;
}

QPainterPath sparklePath(const QPointF &c, qreal r)
{
    QPainterPath path;
    const qreal k = r * 0.28;
    path.moveTo(c.x(), c.y() - r);
    path.lineTo(c.x() + k, c.y() - k);
    path.lineTo(c.x() + r, c.y());
    path.lineTo(c.x() + k, c.y() + k);
    path.lineTo(c.x(), c.y() + r);
    path.lineTo(c.x() - k, c.y() + k);
    path.lineTo(c.x() - r, c.y());
    path.lineTo(c.x() - k, c.y() - k);
    path.closeSubpath();
    return path;
}

QPainterPath glyphPath(Shape shape, const QRectF &box)
{
    QPainterPath path;
    const QRectF b = box.adjusted(1, 1, -1, -1);
    switch (shape) {
    case Shape::Circle:
        path.addEllipse(b.adjusted(1.5, 1.5, -1.5, -1.5));
        break;
    case Shape::Diamond:
        path.moveTo(b.center().x(), b.top());
        path.lineTo(b.right() - b.width() * 0.12, b.center().y());
        path.lineTo(b.center().x(), b.bottom());
        path.lineTo(b.left() + b.width() * 0.12, b.center().y());
        path.closeSubpath();
        break;
    case Shape::Star:
    case Shape::ShinyStar:
        path = starPath(b);
        break;
    case Shape::Crown: {
        const qreal w = b.width();
        const qreal h = b.height();
        const qreal top = b.top() + h * 0.15;
        const qreal base = b.top() + h * 0.80;
        path.moveTo(b.left(), top + h * 0.15);
        path.lineTo(b.left() + w * 0.28, top + h * 0.38);
        path.lineTo(b.left() + w * 0.50, top);
        path.lineTo(b.left() + w * 0.72, top + h * 0.38);
        path.lineTo(b.right(), top + h * 0.15);
        path.lineTo(b.right() - w * 0.08, base);
        path.lineTo(b.left() + w * 0.08, base);
        path.closeSubpath();
        break;
    }
    case Shape::PikachuBadge:
        // Desenhado à parte em paintPikachuBadge
    case Shape::None:
        break;
    }
    return path;
}

// Selo do "Pikachu Rare": retângulo arredondado amarelo com um raio preto
constexpr qreal kPikachuBadgeRatio = 1.7; // largura / altura

void paintPikachuBadge(QPainter *painter, const QRectF &box)
{
    const QRectF badge = box.adjusted(0.5, 1.0, -0.5, -1.0);
    const qreal radius = badge.height() * 0.35;
    painter->setPen(QPen(QColor(0x8A, 0x64, 0x10), 1.0));
    painter->setBrush(QColor(0xF7, 0xD0, 0x2C));
    painter->drawRoundedRect(badge, radius, radius);

    const qreal w = badge.height() * 0.55;
    const qreal h = badge.height() * 0.78;
    const QRectF b(badge.center().x() - w / 2.0, badge.center().y() - h / 2.0, w, h);
    QPainterPath bolt;
    bolt.moveTo(b.left() + w * 0.62, b.top());
    bolt.lineTo(b.left(), b.top() + h * 0.56);
    bolt.lineTo(b.left() + w * 0.45, b.top() + h * 0.56);
    bolt.lineTo(b.left() + w * 0.35, b.bottom());
    bolt.lineTo(b.right(), b.top() + h * 0.42);
    bolt.lineTo(b.left() + w * 0.55, b.top() + h * 0.42);
    bolt.closeSubpath();
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0x22, 0x22, 0x22));
    painter->drawPath(bolt);
}

void toneColors(Tone tone, QColor *fill, QColor *outline)
{
    switch (tone) {
    case Tone::Black:
        *fill = QColor(0x22, 0x22, 0x22);
        *outline = QColor(0xFF, 0xFF, 0xFF, 140);
        break;
    case Tone::Silver:
        *fill = QColor(0xD5, 0xDA, 0xE1);
        *outline = QColor(0x5F, 0x67, 0x73);
        break;
    case Tone::Gold:
        *fill = QColor(0xF0, 0xC0, 0x3A);
        *outline = QColor(0x8A, 0x64, 0x10);
        break;
    }
}

} // namespace

RaritySymbol raritySymbol(const QString &rarity)
{
    return symbolTable().value(rarity.trimmed().toLower());
}

qreal raritySymbolWidth(const RaritySymbol &symbol, qreal size)
{
    if (!symbol.isValid())
        return 0.0;
    if (symbol.shape == Shape::PikachuBadge)
        return size * kPikachuBadgeRatio;
    return symbol.count * size + (symbol.count - 1) * kSpacing;
}

void paintRaritySymbol(QPainter *painter, const QPointF &topLeft, qreal size, const RaritySymbol &symbol)
{
    if (!symbol.isValid())
        return;
    QColor fill;
    QColor outline;
    toneColors(symbol.tone, &fill, &outline);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    if (symbol.shape == Shape::PikachuBadge) {
        paintPikachuBadge(painter, QRectF(topLeft.x(), topLeft.y(), size * kPikachuBadgeRatio, size));
        painter->restore();
        return;
    }
    for (int i = 0; i < symbol.count; ++i) {
        const QRectF box(topLeft.x() + i * (size + kSpacing), topLeft.y(), size, size);
        painter->setPen(QPen(outline, 1.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->setBrush(fill);
        painter->drawPath(glyphPath(symbol.shape, box));

        // Shiny: brilho branco no canto da estrela
        if (symbol.shape == Shape::ShinyStar) {
            painter->setPen(QPen(QColor(0x8A, 0x64, 0x10), 0.8));
            painter->setBrush(Qt::white);
            painter->drawPath(sparklePath(QPointF(box.right() - size * 0.18, box.top() + size * 0.2), size * 0.26));
        }
    }
    painter->restore();
}

} // namespace vx::ui
