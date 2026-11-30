#pragma once

#include <QPersistentModelIndex>
#include <QPointer>
#include <QRect>
#include <QStyledItemDelegate>
#include <QWidget>

class QAbstractItemView;
class QLabel;

namespace vx::ui {

class ImageCache;

// Miniatura da carta que aparece ao lado do mouse parado sobre uma linha da
// lista, no lugar do tooltip de texto. Some ao sair da linha, rolar ou clicar.
class CardPreviewPopup : public QWidget
{
    Q_OBJECT

public:
    CardPreviewPopup(ImageCache *images, QAbstractItemView *view);

    // Mostra a carta de `index` perto de `globalPos`
    void showFor(const QModelIndex &index, const QPoint &globalPos);
    QPersistentModelIndex index() const { return m_index; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void refresh();
    void onImageReady(const QString &baseUrl);

    ImageCache *m_images;
    QAbstractItemView *m_view;
    QLabel *m_label;
    QPersistentModelIndex m_index;
    QString m_imageUrl;
    QPoint m_anchor;
};

// Desenha uma carta como linha da lista, sem a imagem:
//   Nº | Carta | Coleção | Acabamento (TAG) | Raridade | Idioma | [-] qtd [+]
// A coluna "Carta" ocupa a sobra da largura; as outras têm largura fixa.
// Com o mouse parado sobre a linha, mostra a miniatura (CardPreviewPopup).
class CardRowDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    // Sem `images`, a linha mostra o tooltip de texto do modelo
    explicit CardRowDelegate(ImageCache *images, QObject *parent = nullptr);

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    // Largura da área visível da lista, para a linha ir de ponta a ponta
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    // Botões do contador alteram CardListModel::QuantityRole
    bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
                     const QModelIndex &index) override;
    // Tooltip: miniatura da carta
    bool helpEvent(QHelpEvent *event, QAbstractItemView *view, const QStyleOptionViewItem &option,
                   const QModelIndex &index) override;

    CardPreviewPopup *preview() const { return m_preview; }

    // Somente leitura: mostra a quantidade sem os botões [-] [+] e ignora
    // cliques no contador ("Minha coleção")
    void setReadOnly(bool readOnly) { m_readOnly = readOnly; }
    bool isReadOnly() const { return m_readOnly; }

    static constexpr int kRowHeight = 36;
    static constexpr int kMinimumWidth = 720;

    // Colunas de uma linha com o retângulo `row`; a lista e o cabeçalho usam
    // a mesma divisão
    struct Columns
    {
        QRect number;
        QRect name;
        QRect set;
        QRect variant;
        QRect rarity;
        QRect language;
        QRect quantity;
    };
    static Columns columns(const QRect &row);

private:
    ImageCache *m_images;
    QPointer<CardPreviewPopup> m_preview; // criado no primeiro tooltip, filho da lista
    bool m_readOnly = false;
};

// Títulos das colunas acima da lista, alinhados com CardRowDelegate::columns
class CardRowHeader : public QWidget
{
    Q_OBJECT

public:
    explicit CardRowHeader(QAbstractItemView *view, QWidget *parent = nullptr);

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QAbstractItemView *m_view;
};

} // namespace vx::ui
