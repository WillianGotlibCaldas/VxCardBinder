#pragma once

#include <QStyledItemDelegate>

namespace vx::ui {

class ImageCache;

// Desenha uma carta na grade:
//   topo  : nome da coleção e numeração
//   meio  : imagem da carta, com a TAG do acabamento (B/F/RF) no canto de cima
//   rodapé: raridade
class CardDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    explicit CardDelegate(ImageCache *images, QObject *parent = nullptr);

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

    static QSize cellSize();

private:
    ImageCache *m_images;
};

} // namespace vx::ui
