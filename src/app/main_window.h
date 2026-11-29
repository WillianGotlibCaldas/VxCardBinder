#pragma once

#include <QMainWindow>

class QLabel;
class QListView;
class QSortFilterProxyModel;
class QSplitter;
class QStackedWidget;
class QTimer;
class QToolBar;
class QTreeWidget;
class QTreeWidgetItem;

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
// "Coleção" (menu lateral com as coleções e, ao lado, a grade com as cartas
// da coleção escolhida, uma por acabamento) ou ao "Deck".
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(vx::storage::CatalogRepository *repository,
               vx::services::CatalogSyncService *sync,
               vx::ui::ImageCache *images,
               QWidget *parent = nullptr);

    vx::ui::CardListModel *model() const { return m_model; }

    // "2024-10-30" -> "10/2024"; sem data válida, "—".
    static QString formatReleaseMonth(const QString &isoDate);

public slots:
    void reloadCatalog();
    void showStatus(const QString &message);
    void showMainMenu();
    void showCollection();
    void showDeck();

signals:
    // Ids das cartas da coleção aberta, para buscar o detalhe (e com ele as
    // variantes B/F/RF) delas primeiro (regra R3).
    void priorityCardsChanged(const QStringList &cardIds);

private:
    void schedulePriorityCards();
    void emitPriorityCards();
    void rebuildSetTree();
    void selectSet(QTreeWidgetItem *item);
    void applySetFilter(const QString &setId);
    void updateCount();
    void updateNavigation();
    QWidget *createDeckPage();

    vx::storage::CatalogRepository *m_repository;
    QStackedWidget *m_pages;
    MainMenu *m_mainMenu;
    QSplitter *m_collectionPage;
    QWidget *m_deckPage;
    QToolBar *m_navigationBar;
    vx::ui::CardListModel *m_model;
    QSortFilterProxyModel *m_proxy;
    QTreeWidget *m_setTree;
    QListView *m_view;
    QLabel *m_countLabel;
    QTimer *m_priorityTimer;
    QString m_currentSetId;
};
