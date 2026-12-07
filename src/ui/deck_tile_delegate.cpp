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
constexpr int kTileHeight = 280; // proporção de uma carta (63 x 88 mm)
constexpr int kMargin = 6;       // espaço entre blocos
constexpr int kPadding = 10;
constexpr int kInfoInset = 8;   // caixa de informações: distância da borda
constexpr int kInfoPadding = 7;
constexpr float kInfoOpacity = 0.50f;
constexpr qreal kCoverScale = 0.90; // carta da capa: 10% menor que o bloco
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

    QPainterPath tilePath;
    tilePath.addRoundedRect(tile, kRadius, kRadius);

    // Cores do deck (tipo elemental): uma cor ou duas divididas na diagonal.
    // São o fundo do bloco, visível em volta da carta da capa.
    QList<QColor> colors;
    for (const QVariant &value : index.data(ColorsRole).toList())
        colors << elementColor(static_cast<domain::ElementType>(value.toInt()));
    auto colorBrush = [&]() -> QBrush {
        if (colors.isEmpty()) {
            QLinearGradient box(tile.topLeft(), tile.bottomLeft());
            box.setColorAt(0.0, hovered ? kBoxTop.lighter(125) : kBoxTop);
            box.setColorAt(1.0, kBoxBottom);
            return box;
        }
        const QColor first = colors.first();
        const QColor second = colors.size() > 1 ? colors.at(1) : first;
        QLinearGradient box(tile.topLeft(), tile.bottomRight());
        box.setColorAt(0.0, first);
        box.setColorAt(0.47, first);
        box.setColorAt(0.53, second);
        box.setColorAt(1.0, second);
        return box;
    };

    // Fundo: as cores do deck (ou o cinza neutro)
    painter->setPen(Qt::NoPen);
    painter->setBrush(colorBrush());
    painter->drawPath(tilePath);

    // Por cima, a carta da capa inteira, 10% menor que o bloco: as cores do
    // deck aparecem em volta
    const QString imageUrl = index.data(CoverImageRole).toString();
    ImageCache::State state = ImageCache::State::Unavailable;
    const QPixmap pixmap = imageUrl.isEmpty() ? QPixmap() : m_images->pixmap(imageUrl, &state);
    if (!pixmap.isNull()) {
        const QSizeF scaled = QSizeF(pixmap.size()).scaled(tile.size() * kCoverScale, Qt::KeepAspectRatio);
        const QRectF target(tile.center().x() - scaled.width() / 2, tile.center().y() - scaled.height() / 2,
                            scaled.width(), scaled.height());
        QPainterPath cardPath;
        cardPath.addRoundedRect(target, 8, 8);
        painter->save();
        painter->setClipPath(cardPath);
        painter->drawPixmap(target, pixmap, QRectF(pixmap.rect()));
        if (hovered)
            painter->fillRect(target, QColor(255, 255, 255, 22));
        painter->restore();
    } else {
        const QRectF placeholder = tile.adjusted(kPadding, kPadding + 40, -kPadding, -tile.height() / 2);
        painter->setPen(QColor(255, 255, 255, 160));
        painter->drawText(placeholder, Qt::AlignCenter,
                          imageUrl.isEmpty() ? tr("Sem cartas")
                                             : (state == ImageCache::State::Loading ? tr("Carregando…") : QString()));
    }

    // Borda: cor do deck escurecida ou cinza; seleção por cima
    painter->setBrush(Qt::NoBrush);
    if (selected)
        painter->setPen(QPen(option.palette.highlight().color(), 3.0));
    else if (!colors.isEmpty())
        painter->setPen(QPen(colors.first().darker(160), 1.5));
    else
        painter->setPen(QPen(kBoxBorder, 1.5));
    painter->drawPath(tilePath);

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
        const QRectF badge(tile.left() + kPadding + 4, button.top(), button.width(), button.height());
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

    // Informações sobre a carta: caixa na cor do app com 50% de opacidade,
    // com nome, formato e contagem
    QFont nameFont = option.font;
    nameFont.setPointSize(nameFont.pointSize() + 2);
    nameFont.setBold(true);
    const QFontMetrics nameMetrics(nameFont);
    QFont smallFont = option.font;
    smallFont.setPointSize(qMax(7, smallFont.pointSize() - 1));
    const QFontMetrics smallMetrics(smallFont);
    const qreal pillHeight = smallMetrics.height() + 6;
    const qreal boxHeight = kInfoPadding + nameMetrics.height() + 6 + pillHeight + kInfoPadding;
    const QRectF box(tile.left() + kInfoInset, tile.bottom() - kInfoInset - boxHeight, tile.width() - 2 * kInfoInset,
                     boxHeight);
    QColor boxColor = option.palette.window().color();
    boxColor.setAlphaF(kInfoOpacity);
    painter->setPen(QPen(QColor(255, 255, 255, 50), 1.0));
    painter->setBrush(boxColor);
    painter->drawRoundedRect(box, 10, 10);

    // Texto com sombra: legível sobre artes claras
    auto shadowedText = [painter](const QRectF &rect, int flags, const QString &text) {
        painter->setPen(QColor(0, 0, 0, 190));
        painter->drawText(rect.translated(1, 1), flags, text);
        painter->setPen(Qt::white);
        painter->drawText(rect, flags, text);
    };

    const QRectF nameRect(box.left() + kInfoPadding, box.top() + kInfoPadding, box.width() - 2 * kInfoPadding,
                          nameMetrics.height());
    painter->setFont(nameFont);
    shadowedText(nameRect, Qt::AlignHCenter | Qt::AlignVCenter,
                 nameMetrics.elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight,
                                        static_cast<int>(nameRect.width())));

    const int count = index.data(CardCountRole).toInt();
    const QVariant sizeData = index.data(DeckSizeRole);
    const int deckSize = sizeData.isValid() ? sizeData.toInt() : domain::kDeckSize;
    const QVariant exactData = index.data(ExactSizeRole);
    const bool exact = exactData.isValid() ? exactData.toBool() : true;
    const bool complete = exact ? count == deckSize : count >= deckSize;
    QString countText = exact ? tr("%1/%2 cartas").arg(count).arg(deckSize) : tr("%1 cartas").arg(count);
    const QString formatText = index.data(FormatRole).toString();

    // Formato (contorno) e contagem (verde quando completo), lado a lado
    painter->setFont(smallFont);
    const qreal gap = 6;
    const qreal available = box.width() - 2 * kInfoPadding;
    const qreal formatWidth = formatText.isEmpty() ? 0 : smallMetrics.horizontalAdvance(formatText) + 16;
    const qreal formatSpace = formatText.isEmpty() ? 0 : formatWidth + gap;
    // Sem espaço para os dois: a contagem perde a palavra "cartas"
    if (formatSpace + smallMetrics.horizontalAdvance(countText) + 16 > available)
        countText = exact ? QStringLiteral("%1/%2").arg(count).arg(deckSize) : QString::number(count);
    const qreal countWidth = smallMetrics.horizontalAdvance(countText) + 16;
    const qreal rowWidth = countWidth + formatSpace;
    qreal x = box.center().x() - rowWidth / 2;
    const qreal y = nameRect.bottom() + 6;
    if (!formatText.isEmpty()) {
        const QRectF formatPill(x, y, formatWidth, pillHeight);
        painter->setPen(QPen(QColor(255, 255, 255, 170), 1.0));
        painter->setBrush(QColor(0, 0, 0, 90));
        painter->drawRoundedRect(formatPill, pillHeight / 2, pillHeight / 2);
        painter->setPen(Qt::white);
        painter->drawText(formatPill, Qt::AlignCenter, formatText);
        x += formatWidth + gap;
    }
    const QRectF countPill(x, y, countWidth, pillHeight);
    painter->setPen(Qt::NoPen);
    painter->setBrush(complete ? QColor(0x2E, 0x9E, 0x5B) : QColor(0, 0, 0, 120));
    painter->drawRoundedRect(countPill, pillHeight / 2, pillHeight / 2);
    painter->setPen(Qt::white);
    painter->drawText(countPill, Qt::AlignCenter, countText);
}

} // namespace vx::ui
