#include "ui/card_delegate.h"

#include "ui/card_list_model.h"
#include "ui/image_cache.h"
#include "ui/rarity_symbol.h"

#include <QPainter>
#include <QPainterPath>
#include <QtMath>

namespace vx::ui {

namespace {

constexpr int kImageWidth = 180;
constexpr int kImageHeight = 251; // proporção da carta física (63 x 88 mm)
constexpr int kPadding = 8;
constexpr int kHeaderHeight = 38;
constexpr int kFooterHeight = 24;
constexpr int kGap = 4;
constexpr qreal kRadius = 8.0;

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

    const QRect content = option.rect.adjusted(kPadding, kPadding, -kPadding, -kPadding);
    const QRect header(content.left(), content.top(), content.width(), kHeaderHeight);
    const QRect imageRect(content.left(), header.bottom() + 1 + kGap, content.width(), kImageHeight);
    const QRect footer(content.left(), imageRect.bottom() + 1 + kGap, content.width(), kFooterHeight);

    // Topo: coleção (negrito) + numeração
    QFont setFont = option.font;
    setFont.setBold(true);
    const QFontMetrics setMetrics(setFont);
    const QString setName = setMetrics.elidedText(index.data(CardListModel::SetNameRole).toString(),
                                                  Qt::ElideRight, header.width());
    painter->setFont(setFont);
    painter->setPen(palette.text().color());
    painter->drawText(QRect(header.left(), header.top(), header.width(), header.height() / 2),
                      Qt::AlignHCenter | Qt::AlignVCenter, setName);

    painter->setFont(option.font);
    painter->setPen(palette.placeholderText().color());
    painter->drawText(QRect(header.left(), header.top() + header.height() / 2, header.width(), header.height() / 2),
                      Qt::AlignHCenter | Qt::AlignVCenter, index.data(CardListModel::NumberRole).toString());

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
        painter->drawPixmap(target, pixmap);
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

    // Rodapé: ícone da raridade + TAG do acabamento (B, F, RF), centralizados
    const QString rarityName = index.data(CardListModel::RarityRole).toString();
    const bool loaded = index.data(CardListModel::DetailsLoadedRole).toBool();
    const RaritySymbol symbol = loaded ? raritySymbol(rarityName) : RaritySymbol{};
    const qreal symbolSize = 14.0;

    const QString tag = index.data(CardListModel::VariantTagRole).toString();
    QFont tagFont = option.font;
    tagFont.setBold(true);
    const QFontMetrics tagMetrics(tagFont);
    const int tagWidth = tag.isEmpty() ? 0 : qMax(tagMetrics.horizontalAdvance(tag) + 12, tagMetrics.height() + 6);
    const int tagHeight = tagMetrics.height() + 2;
    const int gap = tag.isEmpty() ? 0 : 6;

    // Sem ícone conhecido: texto (carregando, sem raridade ou nome da fonte)
    QString rarityText;
    if (!symbol.isValid()) {
        if (!loaded)
            rarityText = tr("...");
        else if (rarityName.isEmpty() || rarityName == u"None")
            rarityText = tr("Sem raridade");
        else
            rarityText = rarityName;
        rarityText = option.fontMetrics.elidedText(rarityText, Qt::ElideRight, footer.width() - tagWidth - gap);
    }
    const int rarityWidth = symbol.isValid() ? qCeil(raritySymbolWidth(symbol, symbolSize))
                                             : option.fontMetrics.horizontalAdvance(rarityText);

    int x = footer.left() + (footer.width() - rarityWidth - gap - tagWidth) / 2;
    if (symbol.isValid()) {
        paintRaritySymbol(painter, QPointF(x, footer.center().y() - symbolSize / 2.0 + 0.5), symbolSize, symbol);
    } else {
        painter->setFont(option.font);
        painter->setPen(palette.text().color());
        painter->drawText(QRect(x, footer.top(), rarityWidth, footer.height()), Qt::AlignCenter, rarityText);
    }
    x += rarityWidth + gap;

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
        painter->drawRoundedRect(tagRect, 4, 4);
        painter->setFont(tagFont);
        painter->setPen(Qt::white);
        painter->drawText(tagRect, Qt::AlignCenter, tag);
    }

    painter->restore();
}

} // namespace vx::ui
