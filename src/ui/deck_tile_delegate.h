#pragma once

#include <QStyledItemDelegate>

namespace vx::ui {

class ImageCache;

// Bloco da lista de decks, como uma caixa de deck:
//   deck        : capa (arte da primeira carta), nome e "N/60 cartas"
//   Criar Deck  : bloco dourado com "+" (DeckIdRole = 0)
class DeckTileDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    enum Role {
        DeckIdRole = Qt::UserRole + 1, // 0 = bloco "Criar Deck"
        CardCountRole,
        CoverImageRole, // URL base da imagem da capa (formato TCGdex)
    };

    explicit DeckTileDelegate(ImageCache *images, QObject *parent = nullptr);

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

    static QSize tileSize();

private:
    void paintCreateTile(QPainter *painter, const QStyleOptionViewItem &option) const;
    void paintDeckTile(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const;

    ImageCache *m_images;
};

} // namespace vx::ui
