#pragma once

#include "domain/catalog.h"
#include "foundation/libraries.h"

#include <QList>
#include <QMainWindow>

class QAction;
class QButtonGroup;
class QIcon;
class QLabel;
class QLineEdit;
class QListView;
class QSplitter;
class QStackedWidget;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

class CatalogLoader;
class DeckEditorPage;
class DeckListPage;
class MainMenu;
class SourcesPage;

namespace vx::storage {
class CatalogRepository;
class CollectionRepository;
class DeckRepository;
class ImageRepository;
}
namespace vx::ui {
class CardDelegate;
class CardFilterProxy;
class CardRowDelegate;
class CardRowHeader;
class CardListModel;
class ImageCache;
struct CatalogIndex;
}

// Janela principal do VxCardBinder. Abre no menu principal, que leva aos
// "Decks" ou à "Coleção" (menu lateral com as coleções e, ao lado, a grade
// com as cartas da coleção escolhida, uma por acabamento).
// A Coleção tem dois modos na mesma página:
//   Minha coleção : só as cartas que o usuário tem, sem alterar quantidades
//   Biblioteca    : todo o catálogo, com os contadores [-] [+]
//                   ("Editar Coleção"; o botão "Minha coleção" volta)
// Cada janela mostra uma biblioteca (um cardgame); o menu Arquivo pede a troca.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    // hasSources false: jogo ainda sem fontes de dados ("Fontes de dados" some).
    // loader: lê o catálogo em outra thread; nullptr lê na thread da janela.
    MainWindow(const vx::foundation::LibraryInfo &library,
               vx::storage::CatalogRepository *repository,
               vx::storage::CollectionRepository *collection,
               vx::storage::DeckRepository *decks,
               bool hasSources,
               vx::ui::ImageCache *images,
               CatalogLoader *loader = nullptr,
               QWidget *parent = nullptr);

    vx::ui::CardListModel *model() const { return m_model; }
    SourcesPage *sourcesPage() const { return m_sourcesPage; }
    const vx::foundation::LibraryInfo &library() const { return m_library; }

    // Antes de trocar de biblioteca: deck não salvo pergunta se quer salvar.
    // false = o usuário cancelou.
    bool confirmLeave() { return leaveDeckEditor(); }

    // "2024-10-30" -> "10/2024"; sem data válida, "—".
    static QString formatReleaseMonth(const QString &isoDate);

public slots:
    void reloadCatalog();
    void showStatus(const QString &message);
    void showMainMenu();
    // Coleção em "Minha coleção" (somente leitura)
    void showCollection();
    // Coleção em modo de edição: a biblioteca de cartas
    void showLibrary();
    // Decks: lista com "Criar Deck"; abrir um deck leva ao editor
    void showDeck();
    void openDeck(qint64 deckId, bool created);
    void showSources();

protected:
    // Fechar a janela com um deck não salvo também pergunta
    void closeEvent(QCloseEvent *event) override;

signals:
    // Ids das cartas da coleção aberta, para buscar o detalhe (e com ele as
    // variantes B/F/RF) delas primeiro (regra R3).
    void priorityCardsChanged(const QStringList &cardIds);
    // Menu Arquivo > Biblioteca: o usuário escolheu outra biblioteca
    void libraryRequested(const QString &libraryId);
    // Arquivo > Início ou o ícone de casa no menu: volta à escolha do cardgame
    void homeRequested();
    // Catálogo > Progresso da atualização: mostra a janela do atualizador
    void updaterProgressRequested();
    // Catálogo > Atualizar agora: pede ao atualizador uma atualização já
    void updateRequested();

private:
    void createMenuBar();
    void schedulePriorityCards();
    void emitPriorityCards();
    void applyCatalog(const QList<vx::domain::CatalogEntry> &entries, const QList<vx::domain::CardSet> &sets,
                      const vx::ui::CatalogIndex &index);
    void rebuildSetTree(const QList<vx::domain::CardSet> &sets);
    void selectSet(QTreeWidgetItem *item);
    void applySetIcon(QTreeWidgetItem *item);
    void refreshSetIcons(const QStringList &symbolUrls);
    void applySetFilter(const QString &setId);
    void updateCount();
    void updateNavigation();
    // Saindo do editor de deck com alterações: pergunta se quer salvar.
    // false = o usuário cancelou e continua no editor.
    bool leaveDeckEditor();
    // Barra acima das cartas: botão à esquerda, título, visualização à direita
    QWidget *createCollectionBar();
    // Troca entre "Minha coleção" (false) e a biblioteca (true)
    void setCollectionEditing(bool editing);
    // Em "Minha coleção", o menu lateral só mostra coleções com cartas do usuário
    void updateSetVisibility();

    // Cartas em grade de miniaturas (com imagem) ou em lista (sem imagem)
    enum class CardViewMode { Thumbnails, List };
    QWidget *createViewToggle(QWidget *parent);
    QIcon viewModeIcon(CardViewMode mode) const;
    void setCardViewMode(CardViewMode mode);
    void saveQuantity(const QString &cardId, int variant, int quantity);

    vx::foundation::LibraryInfo m_library;
    CatalogLoader *m_loader = nullptr; // leitura do catálogo fora da thread da janela
    bool m_hasSources = false; // o jogo já tem fontes de dados
    QAction *m_sourcesAction = nullptr;
    vx::storage::CatalogRepository *m_repository;
    vx::storage::CollectionRepository *m_collection;
    vx::ui::ImageCache *m_images;
    bool m_editingCollection = false;
    QLabel *m_myCollectionTitle = nullptr;   // título de "Minha coleção"
    QLineEdit *m_collectionSearch = nullptr; // busca por nome (português ou inglês)
    QWidget *m_editCollectionButton = nullptr; // abre a biblioteca
    QWidget *m_myCollectionButton = nullptr;   // volta da biblioteca para "Minha coleção"
    QButtonGroup *m_viewButtons = nullptr;
    vx::ui::CardDelegate *m_gridDelegate = nullptr;
    vx::ui::CardRowDelegate *m_rowDelegate = nullptr;
    vx::ui::CardRowHeader *m_rowHeader = nullptr;
    QStackedWidget *m_pages;
    MainMenu *m_mainMenu;
    QSplitter *m_collectionPage;
    DeckListPage *m_deckListPage = nullptr;
    DeckEditorPage *m_deckEditorPage = nullptr;
    SourcesPage *m_sourcesPage;
    vx::ui::CardListModel *m_model;
    vx::ui::CardFilterProxy *m_proxy;
    QTreeWidget *m_setTree;
    QLineEdit *m_setSearch = nullptr; // busca no menu de coleções (nome, série, código)
    QTimer *m_setSearchTimer = nullptr;
    QListView *m_view;
    QLabel *m_countLabel;
    QTimer *m_priorityTimer;
    QTimer *m_countTimer;
    // Coleções do último menu lateral montado: igual, o menu não é refeito
    QStringList m_setTreeSignature;
};
