#pragma once

#include <QStyledItemDelegate>

namespace vx::ui {

class ImageCache;

// Bloco da lista de decks, como uma caixa de deck:
//   deck        : carta da capa inteira no fundo; por cima, numa caixa
//                 translúcida, nome, formato e "N/60 cartas";
//                 botão de opções (⋮) à direita e estrela se for favorito
//   Criar Deck  : bloco dourado com "+" (DeckIdRole = 0)
class DeckTileDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    enum Role {
        DeckIdRole = Qt::UserRole + 1, // 0 = bloco "Criar Deck"
        CardCountRole,
        CoverImageRole, // URL base da imagem da capa (formato TCGdex)
        FavoriteRole,   // bool: estrela no canto superior esquerdo
        ColorsRole,     // QVariantList de domain::ElementType (int): cor da caixa;
                        // vazio = azul padrão, 1 = uma cor, 2 = dividida na diagonal
        DeckSizeRole,   // int: tamanho do deck nas regras do jogo/formato (padrão 60)
        ExactSizeRole,  // bool: exatamente DeckSizeRole (padrão) ou no mínimo
        FormatRole,     // QString: nome do formato ("Padrão", "Expandido", "Livre"...)
    };

    explicit DeckTileDelegate(ImageCache *images, QObject *parent = nullptr);

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

    static QSize tileSize();
    // Botão de opções (três pontos) no canto superior direito do bloco do deck
    static QRect menuButtonRect(const QRect &itemRect);

private:
    void paintCreateTile(QPainter *painter, const QStyleOptionViewItem &option) const;
    void paintDeckTile(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const;

    ImageCache *m_images;
};

} // namespace vx::ui
