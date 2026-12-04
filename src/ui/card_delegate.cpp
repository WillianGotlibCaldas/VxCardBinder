#include "ui/card_delegate.h"

#include "ui/card_list_model.h"
#include "ui/card_paint.h"
#include "ui/image_cache.h"
#include "ui/magic_rarity.h"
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

// Contador da linha de baixo: [-] quantidade [+], alinhado à direita da célula
CounterRects counterRects(const QRect &cellRect)
{
    const QRect content = cellRect.adjusted(kPadding, kPadding, -kPadding, -kPadding);
    const QRect footer(content.left(), content.bottom() + 1 - kFooterHeight, content.width(), kFooterHeight);
    return counterRectsAt(content.right() + 1 - kCounterWidth, footer);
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

QSize CardDelegate::scaledCellSize() const
{
    const QSize base = cellSize();
    return {qRound(base.width() * m_scale), qRound(base.height() * m_scale)};
}

QSize CardDelegate::sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const
{
    return scaledCellSize();
}

void CardDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    if (qFuzzyCompare(m_scale, 1.0)) {
        paintCell(painter, option, index);
        return;
    }
    // Com zoom: desenha no tamanho normal e o pintor encolhe ou amplia tudo
    painter->save();
    painter->translate(option.rect.topLeft());
    painter->scale(m_scale, m_scale);
    QStyleOptionViewItem base(option);
    base.rect = QRect(QPoint(0, 0), cellSize());
    paintCell(painter, base, index);
    painter->restore();
}

void CardDelegate::paintCell(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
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
    // Cada jogo com os seus ícones: Magic usa o símbolo da coleção na cor da raridade
    const bool magic = index.data(CardListModel::GameRole).toInt() == int(domain::Game::Magic);
    const MagicRarity magicKind = magic && loaded ? magicRarity(rarityName) : MagicRarity::None;
    const RaritySymbol symbol = loaded && !magic ? raritySymbol(rarityName) : RaritySymbol{};
    const qreal symbolSize = 16.0;

    const QString tag = index.data(CardListModel::VariantTagRole).toString();
    const int tagWidth = variantTagWidth(option.font, tag);
    const int gap = tag.isEmpty() ? 0 : 8;

    int x = footer.left();
    paintVariantTag(painter, option.font, index, x, footer);
    x += tagWidth + gap;

    // Sem ícone conhecido: texto (carregando ou nome da fonte). Carta sem
    // raridade fica sem nada no lugar do ícone.
    const int rarityRoom = qMax(0, counter.minus.left() - 6 - x);
    const bool noRarity = loaded && (rarityName.isEmpty() || rarityName == u"None");
    if (magicKind != MagicRarity::None) {
        const QString symbolUrl = index.data(CardListModel::SetSymbolRole).toString();
        const QPixmap setSymbol = symbolUrl.isEmpty() ? QPixmap() : m_images->setSymbol(symbolUrl);
        paintMagicRarity(painter, QPointF(x, footer.center().y() - symbolSize / 2.0 + 0.5), symbolSize, magicKind,
                         setSymbol);
    } else if (symbol.isValid()) {
        paintRaritySymbol(painter, QPointF(x, footer.center().y() - symbolSize / 2.0 + 0.5), symbolSize, symbol);
    } else if (!noRarity) {
        QString rarityText = loaded ? rarityName : tr("...");
        rarityText = option.fontMetrics.elidedText(rarityText, Qt::ElideRight, rarityRoom);
        painter->setFont(option.font);
        painter->setPen(palette.text().color());
        painter->drawText(QRect(x, footer.top(), rarityRoom, footer.height()), Qt::AlignLeft | Qt::AlignVCenter,
                          rarityText);
    }

    // Contador: [-] quantidade [+]
    if (m_readOnly)
        paintQuantity(painter, palette, option.font, counter, quantity);
    else
        paintCounter(painter, palette, option.font, counter, quantity);

    painter->restore();
}

bool CardDelegate::editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
                               const QModelIndex &index)
{
    // Clique nos botões do contador (o duplo clique conta como dois cliques)
    // Somente leitura: nada muda a quantidade
    if (m_readOnly || (event->type() != QEvent::MouseButtonPress && event->type() != QEvent::MouseButtonDblClick))
        return QStyledItemDelegate::editorEvent(event, model, option, index);
    const auto *mouse = static_cast<QMouseEvent *>(event);
    if (mouse->button() != Qt::LeftButton)
        return QStyledItemDelegate::editorEvent(event, model, option, index);

    // Clique volta para a escala normal antes de comparar com os botões
    const QPointF local = (mouse->position() - QPointF(option.rect.topLeft())) / m_scale;
    const int delta = counterDelta(counterRects(QRect(QPoint(0, 0), cellSize())), local.toPoint());
    if (delta == 0)
        return QStyledItemDelegate::editorEvent(event, model, option, index);

    const int quantity = index.data(CardListModel::QuantityRole).toInt();
    model->setData(index, quantity + delta, CardListModel::QuantityRole);
    return true;
}

} // namespace vx::ui
