#pragma once

#include <QWidget>

class QLabel;
class QListWidget;
class QListWidgetItem;

namespace vx::storage {
class DeckRepository;
}
namespace vx::ui {
class CardListModel;
class ImageCache;
}

// Tela inicial dos Decks: todos os decks do usuário em blocos e, no começo,
// o bloco "Criar Deck". Clique abre o deck no editor; botão direito
// renomeia ou exclui.
class DeckListPage : public QWidget
{
    Q_OBJECT

public:
    DeckListPage(vx::storage::DeckRepository *decks, vx::ui::CardListModel *cards, vx::ui::ImageCache *images,
                 QWidget *parent = nullptr);

public slots:
    void reload();

signals:
    // `created`: deck acabou de ser criado (o editor já foca o nome)
    void deckOpened(qint64 deckId, bool created);
    void statusMessage(const QString &message);

private:
    void activate(QListWidgetItem *item);
    void createDeck();
    void showContextMenu(const QPoint &pos);
    void renameDeck(QListWidgetItem *item);
    void deleteDeck(QListWidgetItem *item);
    // "Novo deck", "Novo deck 2", ... sem repetir um nome existente
    QString nextDeckName() const;

    vx::storage::DeckRepository *m_decks;
    vx::ui::CardListModel *m_cards;
    QListWidget *m_list;
    QLabel *m_subtitle;
};
