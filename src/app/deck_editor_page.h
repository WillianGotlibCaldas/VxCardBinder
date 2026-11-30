#pragma once

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListView;
class QModelIndex;
class QProgressBar;
class QTimer;

namespace vx::storage {
class DeckRepository;
}
namespace vx::ui {
class CardListModel;
class DeckCardProxy;
class DeckContents;
class ImageCache;
}

// Montagem de um deck:
//   em cima, à esquerda : cartas no deck (contador [-] [+] em cada uma)
//   em cima, à direita  : estatísticas (total, Pokémon, Treinadores,
//                         Ginásios/Estádios, ACE SPEC, Energias)
//   embaixo             : cartas da coleção; clique coloca uma cópia no deck
// Cada mudança é salva sozinha, logo depois.
class DeckEditorPage : public QWidget
{
    Q_OBJECT

public:
    DeckEditorPage(vx::storage::DeckRepository *decks, vx::ui::CardListModel *cards, vx::ui::ImageCache *images,
                   QWidget *parent = nullptr);

    // `created`: deck novo; o nome fica selecionado para digitar
    void openDeck(qint64 deckId, bool created);
    // Salva o nome e as cartas pendentes (ao sair da tela)
    void saveNow();

signals:
    void backRequested();
    void statusMessage(const QString &message);

private:
    QWidget *createHeader();
    QWidget *createStatsPanel();
    QWidget *createCollectionBar();
    void addFromCollection(const QModelIndex &index);
    void step(const QModelIndex &index, int delta);
    void addCard(const QModelIndex &catalogIndex);
    void updateStats();
    void scheduleSave();
    void commitName();
    void showNotice(const QString &text);

    vx::storage::DeckRepository *m_decks;
    vx::ui::CardListModel *m_cards;
    vx::ui::DeckContents *m_contents;
    vx::ui::DeckCardProxy *m_deckProxy;
    vx::ui::DeckCardProxy *m_collectionProxy;
    qint64 m_deckId = 0;
    bool m_dirty = false; // cartas mudaram e ainda não foram salvas
    QString m_savedName;

    QLineEdit *m_nameEdit = nullptr;
    QListView *m_deckView = nullptr;
    QListView *m_collectionView = nullptr;
    QLabel *m_emptyDeckHint = nullptr;
    QLabel *m_totalLabel = nullptr;
    QProgressBar *m_totalBar = nullptr;
    QLabel *m_pokemonValue = nullptr;
    QLabel *m_trainerValue = nullptr;
    QLabel *m_stadiumValue = nullptr;
    QLabel *m_aceSpecValue = nullptr;
    QLabel *m_energyValue = nullptr;
    QLabel *m_unknownValue = nullptr;
    QLabel *m_unknownLabel = nullptr;
    QLabel *m_notice = nullptr;
    QLabel *m_collectionCount = nullptr;
    QLineEdit *m_search = nullptr;
    QComboBox *m_kindFilter = nullptr;
    QCheckBox *m_showAll = nullptr;
    QTimer *m_saveTimer = nullptr;
    QTimer *m_noticeTimer = nullptr;
};
