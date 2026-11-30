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

    // Tamanho da célula em escala 1
    static QSize cellSize();

    // Zoom da carta inteira (texto, imagem e contador): 1 = tamanho normal
    void setScale(qreal scale) { m_scale = scale > 0 ? scale : 1.0; }
    qreal scale() const { return m_scale; }
    QSize scaledCellSize() const;

    // Somente leitura: mostra a quantidade sem os botões [-] [+] e ignora
    // cliques no contador ("Minha coleção")
    void setReadOnly(bool readOnly) { m_readOnly = readOnly; }
    bool isReadOnly() const { return m_readOnly; }

private:
    // Desenha a célula no tamanho normal (cellSize) em `option.rect`
    void paintCell(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const;

    ImageCache *m_images;
    bool m_readOnly = false;
    qreal m_scale = 1.0;
};

} // namespace vx::ui
