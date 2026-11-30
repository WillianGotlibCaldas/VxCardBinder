#pragma once

#include <QMainWindow>

class QComboBox;
class QLabel;
class QListView;
class QSortFilterProxyModel;
class QStackedWidget;
class QTimer;
class QToolBar;

class MainMenu;

namespace vx::services {
class CatalogSyncService;
}
namespace vx::storage {
class CatalogRepository;
}
namespace vx::ui {
class CardListModel;
class ImageCache;
}

// Janela principal do VxCardBinder. Abre no menu principal, que leva à
// "Coleção" (grade com as cartas do catálogo, filtrável por coleção) ou
// ao "Deck".
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(vx::storage::CatalogRepository *repository,
               vx::services::CatalogSyncService *sync,
               vx::ui::ImageCache *images,
               QWidget *parent = nullptr);

    vx::ui::CardListModel *model() const { return m_model; }

public slots:
    void reloadCatalog();
    void showStatus(const QString &message);
    void showMainMenu();
    void showCollection();
    void showDeck();

signals:
    // Ids das cartas na tela (mais uma tela à frente), para buscar o detalhe
    // delas primeiro (regra R3).
    void visibleCardsChanged(const QStringList &cardIds);

private:
    void scheduleVisibleCards();
    void emitVisibleCards();
    void rebuildSetFilter();
    void applySetFilter();
    void updateCount();
    void updateNavigation();
    QWidget *createDeckPage();

    vx::storage::CatalogRepository *m_repository;
    QStackedWidget *m_pages;
    MainMenu *m_mainMenu;
    QWidget *m_deckPage;
    QToolBar *m_navigationBar;
    QToolBar *m_filterBar;
    vx::ui::CardListModel *m_model;
    QSortFilterProxyModel *m_proxy;
    QListView *m_view;
    QComboBox *m_setFilter;
    QLabel *m_countLabel;
    QTimer *m_visibleTimer;
};
