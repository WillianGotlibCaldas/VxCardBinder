#include "ui/magic_rarity.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>

namespace vx::ui {

namespace {

// Contorno: o comum é preto e precisa de borda clara no tema escuro;
// os demais levam borda escura, como na carta
QColor outlineColor(MagicRarity rarity)
{
    return rarity == MagicRarity::Common ? QColor(0xDA, 0xDA, 0xDA) : QColor(0x14, 0x14, 0x14);
}

QBrush fillBrush(MagicRarity rarity, const QRectF &box)
{
    QLinearGradient gradient(box.topLeft(), box.bottomLeft());
    gradient.setColorAt(0.0, magicRarityLight(rarity));
    gradient.setColorAt(1.0, magicRarityDark(rarity));
    return QBrush(gradient);
}

// Silhueta (canal alfa de `mask`) pintada com `brush`
QPixmap tinted(const QPixmap &mask, const QBrush &brush)
{
    QPixmap out(mask.size());
    out.setDevicePixelRatio(mask.devicePixelRatio());
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.drawPixmap(0, 0, mask);
    p.setCompositionMode(QPainter::CompositionMode_SourceIn);
    p.fillRect(QRectF(QPointF(0, 0), QSizeF(mask.size()) / mask.devicePixelRatio()), brush);
    return out;
}

} // namespace

MagicRarity magicRarity(const QString &name)
{
    const QString key = name.trimmed().toLower();
    if (key == QLatin1String("comum") || key == QLatin1String("common"))
        return MagicRarity::Common;
    if (key == QLatin1String("incomum") || key == QLatin1String("uncommon"))
        return MagicRarity::Uncommon;
    if (key == QLatin1String("rara") || key == QLatin1String("rare"))
        return MagicRarity::Rare;
    if (key == QStringLiteral("rara mítica") || key == QLatin1String("mythic") || key == QLatin1String("mythic rare"))
        return MagicRarity::Mythic;
    if (key == QLatin1String("especial") || key == QLatin1String("special"))
        return MagicRarity::Special;
    if (key == QStringLiteral("bônus") || key == QLatin1String("bonus"))
        return MagicRarity::Bonus;
    return MagicRarity::None;
}

QColor magicRarityLight(MagicRarity rarity)
{
    switch (rarity) {
    case MagicRarity::Common:
        return QColor(0x2A, 0x2A, 0x2A);
    case MagicRarity::Uncommon:
        return QColor(0xDD, 0xE6, 0xEE);
    case MagicRarity::Rare:
        return QColor(0xF6, 0xDA, 0x83);
    case MagicRarity::Mythic:
        return QColor(0xFB, 0xA9, 0x3E);
    case MagicRarity::Special:
    case MagicRarity::Bonus:
        return QColor(0xC9, 0xA2, 0xEE);
    case MagicRarity::None:
        break;
    }
    return {};
}

QColor magicRarityDark(MagicRarity rarity)
{
    switch (rarity) {
    case MagicRarity::Common:
        return QColor(0x0E, 0x0E, 0x0E);
    case MagicRarity::Uncommon:
        return QColor(0x76, 0x86, 0x94);
    case MagicRarity::Rare:
        return QColor(0xA9, 0x7C, 0x1B);
    case MagicRarity::Mythic:
        return QColor(0xC4, 0x33, 0x1B);
    case MagicRarity::Special:
    case MagicRarity::Bonus:
        return QColor(0x66, 0x36, 0x9E);
    case MagicRarity::None:
        break;
    }
    return {};
}

void paintMagicRarity(QPainter *painter, const QPointF &topLeft, qreal size, MagicRarity rarity,
                      const QPixmap &setSymbol)
{
    if (rarity == MagicRarity::None)
        return;
    const QRectF box(topLeft, QSizeF(size, size));
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setRenderHint(QPainter::SmoothPixmapTransform);

    if (setSymbol.isNull()) {
        // Sem símbolo: losango na cor da raridade
        const QPointF c = box.center();
        const qreal r = size * 0.42;
        QPainterPath diamond;
        diamond.moveTo(c.x(), c.y() - r);
        diamond.lineTo(c.x() + r, c.y());
        diamond.lineTo(c.x(), c.y() + r);
        diamond.lineTo(c.x() - r, c.y());
        diamond.closeSubpath();
        painter->setPen(QPen(outlineColor(rarity), 1.0));
        painter->setBrush(fillBrush(rarity, diamond.boundingRect()));
        painter->drawPath(diamond);
        painter->restore();
        return;
    }

    // Símbolo da coleção reduzido à caixa (com margem de 1 px para o contorno),
    // desenhado em resolução maior para ficar nítido
    const qreal ratio = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
    const qreal inner = size - 2.0;
    QPixmap mask = setSymbol.scaled(QSizeF(inner * ratio, inner * ratio).toSize(), Qt::KeepAspectRatio,
                                    Qt::SmoothTransformation);
    mask.setDevicePixelRatio(ratio);
    const QSizeF glyphSize = QSizeF(mask.size()) / ratio;
    const QPointF at(box.center().x() - glyphSize.width() / 2.0, box.center().y() - glyphSize.height() / 2.0);

    const QPixmap outline = tinted(mask, outlineColor(rarity));
    for (const QPointF offset : {QPointF(-1, 0), QPointF(1, 0), QPointF(0, -1), QPointF(0, 1)})
        painter->drawPixmap(at + offset, outline);
    painter->drawPixmap(at, tinted(mask, fillBrush(rarity, QRectF(QPointF(0, 0), glyphSize))));
    painter->restore();
}

} // namespace vx::ui
