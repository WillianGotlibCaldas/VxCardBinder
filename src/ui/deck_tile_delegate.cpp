#include "ui/deck_tile_delegate.h"

#include "domain/deck.h"
#include "ui/image_cache.h"
#include "ui/type_icon.h"

#include <QAbstractItemView>
#include <QCursor>
#include <QLinearGradient>
#include <QtMath>
#include <QPainter>
#include <QPainterPath>

namespace vx::ui {

namespace {

constexpr int kTileWidth = 200;
constexpr int kTileHeight = 300;
constexpr int kMargin = 6;       // espaço entre blocos
constexpr int kPadding = 10;
constexpr int kCoverHeight = 200;
constexpr qreal kRadius = 14.0;

// Caixa do deck sem cor e "Criar Deck": cinzas neutros do modo escuro
const QColor kBoxTop(0x3C, 0x3E, 0x44);
const QColor kBoxBorder(0x55, 0x58, 0x60);
const QColor kBoxBottom(0x25, 0x26, 0x2A);
const QColor kCreateTop(0x34, 0x36, 0x3B);
const QColor kCreateBottom(0x2A, 0x2B, 0x30);
const QColor kCreateInk(0xC8, 0xCB, 0xD2);
// Estrela do favorito
const QColor kGoldTop(0xFF, 0xE0, 0x6E);

QRectF tileRect(const QStyleOptionViewItem &option)
{
    return QRectF(option.rect).adjusted(kMargin, kMargin, -kMargin, -kMargin);
}

} // namespace

DeckTileDelegate::DeckTileDelegate(ImageCache *images, QObject *parent)
    : QStyledItemDelegate(parent)
    , m_images(images)
{
}

QSize DeckTileDelegate::tileSize()
{
    return {kTileWidth + 2 * kMargin, kTileHeight + 2 * kMargin};
}

QRect DeckTileDelegate::menuButtonRect(const QRect &itemRect)
{
    constexpr int kButton = 28;
    const int right = itemRect.right() - kMargin - kPadding - 4;
    const int top = itemRect.top() + kMargin + kPadding + 4;
    return {right - kButton + 1, top, kButton, kButton};
}

QSize DeckTileDelegate::sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const
{
    return tileSize();
}

void DeckTileDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    if (index.data(DeckIdRole).toLongLong() == 0)
        paintCreateTile(painter, option);
    else
        paintDeckTile(painter, option, index);
    painter->restore();
}

void DeckTileDelegate::paintCreateTile(QPainter *painter, const QStyleOptionViewItem &option) const
{
    const QRectF tile = tileRect(option);
    const bool hovered = option.state & QStyle::State_MouseOver;
    const bool pressed = (option.state & QStyle::State_Selected) && (option.state & QStyle::State_HasFocus)
                         && hovered;

    // Sombra discreta embaixo, depois o bloco cinza com borda tracejada
    // (lugar vazio para um deck novo)
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0, 0, 0, 50));
    painter->drawRoundedRect(tile.translated(0, 3), kRadius, kRadius);

    QLinearGradient box(tile.topLeft(), tile.bottomLeft());
    box.setColorAt(0.0, hovered ? kCreateTop.lighter(125) : kCreateTop);
    box.setColorAt(1.0, pressed ? kCreateBottom.darker(115) : (hovered ? kCreateBottom.lighter(120) : kCreateBottom));
    painter->setBrush(box);
    QPen border(hovered ? kCreateInk : kBoxBorder, 2.0, Qt::DashLine);
    painter->setPen(border);
    painter->drawRoundedRect(tile, kRadius, kRadius);

    // Círculo com "+"
    const QColor ink = hovered ? kCreateInk.lighter(115) : kCreateInk;
    const QPointF center(tile.center().x(), tile.top() + tile.height() * 0.42);
    const qreal radius = 38.0;
    painter->setBrush(QColor(255, 255, 255, hovered ? 22 : 12));
    painter->setPen(QPen(ink, 3.0));
    painter->drawEllipse(center, radius, radius);
    QPen plus(ink, 9.0, Qt::SolidLine, Qt::RoundCap);
    painter->setPen(plus);
    const qreal arm = radius * 0.5;
    painter->drawLine(QPointF(center.x() - arm, center.y()), QPointF(center.x() + arm, center.y()));
    painter->drawLine(QPointF(center.x(), center.y() - arm), QPointF(center.x(), center.y() + arm));

    // "Criar Deck"
    QFont font = option.font;
    font.setPointSize(font.pointSize() + 6);
    font.setBold(true);
    painter->setFont(font);
    painter->setPen(ink);
    const QRectF label(tile.left(), center.y() + radius + 14, tile.width(), 40);
    painter->drawText(label, Qt::AlignHCenter | Qt::AlignTop, tr("Criar Deck"));
}

void DeckTileDelegate::paintDeckTile(QPainter *painter, const QStyleOptionViewItem &option,
                                     const QModelIndex &index) const
{
    const QRectF tile = tileRect(option);
    const bool hovered = option.state & QStyle::State_MouseOver;
    const bool selected = option.state & QStyle::State_Selected;

    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0, 0, 0, 50));
    painter->drawRoundedRect(tile.translated(0, 3), kRadius, kRadius);

    // Cores do deck (tipo elemental): uma cor ou duas divididas na diagonal;
    // sem cor, o cinza neutro
    QList<QColor> colors;
    for (const QVariant &value : index.data(ColorsRole).toList())
        colors << elementColor(static_cast<domain::ElementType>(value.toInt()));
    QColor border = kBoxBorder;
    if (colors.isEmpty()) {
        QLinearGradient box(tile.topLeft(), tile.bottomLeft());
        box.setColorAt(0.0, hovered ? kBoxTop.lighter(125) : kBoxTop);
        box.setColorAt(1.0, kBoxBottom);
        painter->setBrush(box);
    } else {
        const QColor first = hovered ? colors.first().lighter(112) : colors.first();
        const QColor second = colors.size() > 1 ? (hovered ? colors.at(1).lighter(112) : colors.at(1)) : first;
        QLinearGradient box(tile.topLeft(), tile.bottomRight());
        box.setColorAt(0.0, first);
        box.setColorAt(0.47, first);
        box.setColorAt(0.53, second);
        box.setColorAt(1.0, second);
        painter->setBrush(box);
        border = colors.first().darker(160);
    }
    painter->setPen(QPen(selected ? option.palette.highlight().color() : border, selected ? 3.0 : 1.5));
    painter->drawRoundedRect(tile, kRadius, kRadius);
    if (!colors.isEmpty()) {
        // Escurece embaixo: nome e contagem em branco seguem legíveis em
        // cores claras (Elétrico, Incolor)
        QLinearGradient shade(tile.topLeft(), tile.bottomLeft());
        shade.setColorAt(0.0, QColor(0, 0, 0, 0));
        shade.setColorAt(0.55, QColor(0, 0, 0, 40));
        shade.setColorAt(1.0, QColor(0, 0, 0, 150));
        painter->setPen(Qt::NoPen);
        painter->setBrush(shade);
        painter->drawRoundedRect(tile, kRadius, kRadius);
    }

    // Capa: parte de cima da primeira carta (a arte), recortada
    const QRectF cover(tile.left() + kPadding, tile.top() + kPadding, tile.width() - 2 * kPadding, kCoverHeight);
    QPainterPath coverPath;
    coverPath.addRoundedRect(cover, 8, 8);
    const QString imageUrl = index.data(CoverImageRole).toString();
    ImageCache::State state = ImageCache::State::Unavailable;
    const QPixmap pixmap = imageUrl.isEmpty() ? QPixmap() : m_images->pixmap(imageUrl, &state);
    if (!pixmap.isNull()) {
        painter->save();
        painter->setClipPath(coverPath);
        const QSizeF scaled = QSizeF(pixmap.size()).scaled(QSizeF(cover.width(), 10000), Qt::KeepAspectRatio);
        // A arte fica a ~12% do topo da carta
        const QRectF target(cover.left(), cover.top() - scaled.height() * 0.10, scaled.width(), scaled.height());
        painter->drawPixmap(target, pixmap, QRectF(pixmap.rect()));
        painter->restore();
    } else {
        painter->setBrush(QColor(255, 255, 255, 18));
        painter->setPen(QPen(QColor(255, 255, 255, 90), 1.5, Qt::DashLine));
        painter->drawPath(coverPath);
        painter->setPen(QColor(255, 255, 255, 160));
        painter->drawText(cover, Qt::AlignCenter,
                          imageUrl.isEmpty() ? tr("Sem cartas")
                                             : (state == ImageCache::State::Loading ? tr("Carregando…") : QString()));
    }

    // Opções (⋮): círculo escuro com três pontos, sobre a capa
    const QRectF button = menuButtonRect(option.rect);
    // Retângulos dos itens estão em coordenadas do viewport da lista
    const auto *view = qobject_cast<const QAbstractItemView *>(option.widget);
    const bool overButton = hovered && view
                            && button.contains(QPointF(view->viewport()->mapFromGlobal(QCursor::pos())));
    painter->setPen(QPen(QColor(255, 255, 255, 120), 1.0));
    painter->setBrush(overButton ? QColor(0, 0, 0, 200) : QColor(0, 0, 0, 140));
    painter->drawEllipse(button);
    painter->setPen(Qt::NoPen);
    painter->setBrush(Qt::white);
    const qreal dotRadius = 2.2;
    for (int i = -1; i <= 1; ++i)
        painter->drawEllipse(QPointF(button.center().x(), button.center().y() + i * 6.0), dotRadius, dotRadius);

    // Favorito: estrela dourada no canto oposto
    if (index.data(FavoriteRole).toBool()) {
        const QRectF badge(cover.left() + 4, button.top(), button.width(), button.height());
        painter->setPen(QPen(QColor(255, 255, 255, 120), 1.0));
        painter->setBrush(QColor(0, 0, 0, 140));
        painter->drawEllipse(badge);
        QPolygonF star;
        const QPointF c = badge.center();
        for (int i = 0; i < 10; ++i) {
            const qreal radius = (i % 2 == 0) ? 9.0 : 3.8;
            const qreal angle = qDegreesToRadians(-90.0 + i * 36.0);
            star << QPointF(c.x() + radius * qCos(angle), c.y() + radius * qSin(angle));
        }
        painter->setPen(Qt::NoPen);
        painter->setBrush(kGoldTop);
        painter->drawPolygon(star);
    }

    // Nome e contagem
    const int count = index.data(CardCountRole).toInt();
    QFont nameFont = option.font;
    nameFont.setPointSize(nameFont.pointSize() + 2);
    nameFont.setBold(true);
    const QFontMetrics nameMetrics(nameFont);
    const QRectF nameRect(cover.left(), cover.bottom() + 10, cover.width(), nameMetrics.height());
    painter->setFont(nameFont);
    painter->setPen(Qt::white);
    painter->drawText(nameRect, Qt::AlignHCenter | Qt::AlignVCenter,
                      nameMetrics.elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight,
                                             static_cast<int>(nameRect.width())));

    const QVariant sizeData = index.data(DeckSizeRole);
    const int deckSize = sizeData.isValid() ? sizeData.toInt() : domain::kDeckSize;
    const QVariant exactData = index.data(ExactSizeRole);
    const bool exact = exactData.isValid() ? exactData.toBool() : true;
    const bool complete = exact ? count == deckSize : count >= deckSize;
    const QRectF countRect(cover.left(), nameRect.bottom() + 6, cover.width(), option.fontMetrics.height() + 6);
    const QString countText = exact ? tr("%1/%2 cartas").arg(count).arg(deckSize) : tr("%1 cartas").arg(count);
    const qreal pillWidth = option.fontMetrics.horizontalAdvance(countText) + 20;
    const QRectF pill(countRect.center().x() - pillWidth / 2, countRect.top(), pillWidth, countRect.height());
    painter->setPen(Qt::NoPen);
    painter->setBrush(complete ? QColor(0x2E, 0x9E, 0x5B) : QColor(255, 255, 255, 40));
    painter->drawRoundedRect(pill, pill.height() / 2, pill.height() / 2);
    painter->setFont(option.font);
    painter->setPen(Qt::white);
    painter->drawText(pill, Qt::AlignCenter, countText);
}

} // namespace vx::ui
