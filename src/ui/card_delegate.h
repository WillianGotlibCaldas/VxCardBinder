#pragma once

#include <QStyledItemDelegate>

namespace vx::ui {

class ImageCache;

// Desenha uma carta na grade:
//   topo  : nome da coleção; abaixo, numeração + nome da carta
//   meio  : imagem da carta
//   rodapé: TAG do acabamento (B/F/RF) e ícone da raridade à esquerda,
//           contador [-] quantidade [+] da coleção do usuário à direita
// A imagem da carta que o usuário não tem aparece mais apagada.
class CardDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    explicit CardDelegate(ImageCache *images, QObject *parent = nullptr);

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    // Botões do contador alteram CardListModel::QuantityRole
    bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
                     const QModelIndex &index) override;

    static QSize cellSize();

private:
    ImageCache *m_images;
};

} // namespace vx::ui
