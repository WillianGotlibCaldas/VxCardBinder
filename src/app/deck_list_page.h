#pragma once

#include <QStringList>
#include <QWidget>

#include <functional>
#include <optional>

class QLabel;
class QListWidget;
class QListWidgetItem;
class QMenu;

namespace vx::storage {
class DeckRepository;
}
namespace vx::ui {
class CardListModel;
class ImageCache;
}

// Tela inicial dos Decks: todos os decks do usuário em blocos (favoritos
// primeiro) e, no começo, o bloco "Criar Deck". Clique abre o deck no editor.
// O botão de opções (⋮) no canto do bloco e o botão direito oferecem
// Favorito, Cor, Carta da capa, Duplicar e Remover (o botão direito também
// Abrir e Renomear).
class DeckListPage : public QWidget
{
    Q_OBJECT

public:
    DeckListPage(vx::storage::DeckRepository *decks, vx::ui::CardListModel *cards, vx::ui::ImageCache *images,
                 QWidget *parent = nullptr);

    // Testes: trocam a exibição do menu e a confirmação de remover
    void setMenuRunner(std::function<void(QMenu *, const QPoint &)> runner) { m_menuRunner = std::move(runner); }
    void setDeleteConfirmation(std::function<bool(const QString &)> confirm) { m_confirmDelete = std::move(confirm); }
    // Testes: trocam o diálogo da capa. Recebe os ids das cartas do deck (na
    // ordem em que entraram) e a capa atual; devolve o id escolhido, vazio
    // para capa automática ou nullopt se cancelou.
    using CoverChooser = std::function<std::optional<QString>(const QStringList &, const QString &)>;
    void setCoverChooser(CoverChooser chooser) { m_chooseCover = std::move(chooser); }

public slots:
    void reload();

signals:
    // `created`: deck acabou de ser criado (o editor já foca o nome)
    void deckOpened(qint64 deckId, bool created);
    void statusMessage(const QString &message);

protected:
    // Clique no botão ⋮ abre o menu de opções em vez de abrir o deck
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void activate(QListWidgetItem *item);
    void createDeck();
    void showContextMenu(const QPoint &pos);
    // Favorito, Duplicar e Remover; `full` acrescenta Abrir e Renomear
    void fillDeckMenu(QMenu *menu, QListWidgetItem *item, bool full);
    void runMenu(QMenu *menu, const QPoint &globalPos);
    void toggleFavorite(QListWidgetItem *item);
    // Marca/desmarca uma cor do deck (até duas; a terceira troca a segunda)
    void toggleDeckColor(qint64 deckId, int element);
    void clearDeckColors(qint64 deckId);
    // Escolhe a carta da capa entre as cartas do deck
    void chooseCover(QListWidgetItem *item);
    std::optional<QString> runCoverDialog(const QStringList &cardIds, const QString &current);
    void duplicateDeck(QListWidgetItem *item);
    void renameDeck(QListWidgetItem *item);
    void deleteDeck(QListWidgetItem *item);
    // "Novo deck", "Novo deck 2", ... sem repetir um nome existente
    QString uniqueName(const QString &base) const;

    vx::storage::DeckRepository *m_decks;
    vx::ui::CardListModel *m_cards;
    vx::ui::ImageCache *m_images = nullptr; // símbolos de cor (Magic) no menu
    QListWidget *m_list;
    QLabel *m_subtitle;
    std::function<void(QMenu *, const QPoint &)> m_menuRunner;
    std::function<bool(const QString &)> m_confirmDelete;
    CoverChooser m_chooseCover;
};
