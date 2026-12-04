#include "ui/menu_art.h"

#include "ui/game_emblem.h"

#include <QImageReader>
#include <QLinearGradient>
#include <QPainter>
#include <QSvgRenderer>

namespace vx::ui {

namespace {

// Arquivo do jogo cobrindo a área inteira (corta as sobras, sem distorcer)
bool paintCover(QPainter &painter, const QString &path, const QRectF &box)
{
    if (path.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)) {
        QSvgRenderer renderer(path);
        if (!renderer.isValid())
            return false;
        QSizeF size = renderer.defaultSize();
        if (size.isEmpty())
            size = box.size();
        size.scale(box.size(), Qt::KeepAspectRatioByExpanding);
        renderer.render(&painter, QRectF(box.center() - QPointF(size.width() / 2, size.height() / 2), size));
        return true;
    }
    const QImage image = QImageReader(path).read();
    if (image.isNull())
        return false;
    QSizeF size = image.size();
    size.scale(box.size(), Qt::KeepAspectRatioByExpanding);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(QRectF(box.center() - QPointF(size.width() / 2, size.height() / 2), size), image);
    return true;
}

// Verso de carta: degradê na cor do jogo, borda clara e uma elipse no centro
void paintCardBack(QPainter &painter, const QRectF &card, const QColor &accent)
{
    const qreal radius = card.width() * 0.08;
    QLinearGradient fill(card.topLeft(), card.bottomRight());
    fill.setColorAt(0, accent.lighter(135));
    fill.setColorAt(1, accent.darker(150));
    painter.setPen(QPen(QColor(255, 255, 255, 220), card.width() * 0.035));
    painter.setBrush(fill);
    painter.drawRoundedRect(card, radius, radius);

    const qreal inset = card.width() * 0.1;
    painter.setPen(QPen(QColor(255, 255, 255, 140), card.width() * 0.02));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(card.adjusted(inset, inset, -inset, -inset), radius * 0.6, radius * 0.6);
    const QSizeF oval(card.width() * 0.5, card.height() * 0.3);
    painter.drawEllipse(QRectF(card.center() - QPointF(oval.width() / 2, oval.height() / 2), oval));
}

// Decks: cinco cartas em leque, abertas a partir de baixo
void paintDecks(QPainter &painter, const QRectF &box, const QColor &accent)
{
    const qreal cardHeight = box.height() * 0.78;
    const qreal cardWidth = cardHeight * 0.715;
    const QPointF pivot(box.center().x(), box.bottom() + cardHeight * 0.55);
    const QRectF card(-cardWidth / 2, -(pivot.y() - box.top() - box.height() * 0.12), cardWidth, cardHeight);
    for (const qreal angle : {-28.0, -14.0, 0.0, 14.0, 28.0}) {
        painter.save();
        painter.translate(pivot);
        painter.rotate(angle);
        paintCardBack(painter, card, accent);
        painter.restore();
    }
}

// Coleção: fichário aberto, duas páginas com bolsos 3 x 3, alguns com carta
void paintCollection(QPainter &painter, const QRectF &box, const QColor &accent)
{
    const qreal pageHeight = box.height() * 0.84;
    const qreal pageWidth = pageHeight * 0.78;
    const qreal gap = pageWidth * 0.12;
    const qreal top = box.center().y() - pageHeight / 2;
    const qreal left = box.center().x() - pageWidth - gap / 2;
    const QColor paper = QColor(255, 255, 255, 235);

    for (int page = 0; page < 2; ++page) {
        const QRectF sheet(left + page * (pageWidth + gap), top, pageWidth, pageHeight);
        painter.setPen(QPen(paper, pageWidth * 0.02));
        painter.setBrush(accent.darker(170));
        painter.drawRoundedRect(sheet, pageWidth * 0.04, pageWidth * 0.04);

        const qreal margin = pageWidth * 0.07;
        const QRectF area = sheet.adjusted(margin, margin, -margin, -margin);
        const qreal pocketWidth = (area.width() - margin) / 3;
        const qreal pocketHeight = (area.height() - margin) / 3;
        for (int row = 0; row < 3; ++row) {
            for (int column = 0; column < 3; ++column) {
                const QRectF pocket(area.left() + column * (pocketWidth + margin / 2),
                                    area.top() + row * (pocketHeight + margin / 2), pocketWidth, pocketHeight);
                // Bolsos alternados com carta, como uma página quase cheia
                const bool filled = (row * 3 + column + page) % 4 != 3;
                painter.setPen(QPen(QColor(255, 255, 255, 170), pageWidth * 0.012));
                painter.setBrush(filled ? accent.lighter(120) : Qt::NoBrush);
                painter.drawRoundedRect(pocket, pocketWidth * 0.08, pocketWidth * 0.08);
            }
        }
    }

    // Argolas do fichário entre as páginas
    painter.setPen(QPen(paper, pageWidth * 0.03));
    painter.setBrush(Qt::NoBrush);
    const qreal ring = gap * 0.9;
    for (int i = 1; i <= 3; ++i) {
        const QPointF center(box.center().x(), top + pageHeight * i / 4.0);
        painter.drawEllipse(center, ring / 2, ring / 2);
    }
}

} // namespace

QPixmap menuArt(MenuArt art, const QString &gameId, const QColor &accent, const QSize &size,
                qreal devicePixelRatio)
{
    const qreal ratio = qMax(1.0, devicePixelRatio);
    QPixmap pixmap(size * ratio);
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);
    if (size.isEmpty())
        return pixmap;

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box(QPointF(0, 0), QSizeF(size));

    const QString file =
        gameAssetFile(gameId, art == MenuArt::Decks ? QStringLiteral("decks") : QStringLiteral("collection"));
    if (!file.isEmpty() && paintCover(painter, file, box))
        return pixmap;

    if (art == MenuArt::Decks)
        paintDecks(painter, box, accent);
    else
        paintCollection(painter, box, accent);
    return pixmap;
}

} // namespace vx::ui
