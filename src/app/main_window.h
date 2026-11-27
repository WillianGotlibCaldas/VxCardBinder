#pragma once

#include <QMainWindow>

class QComboBox;
class QLabel;
class QListView;
class QSortFilterProxyModel;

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

// Janela principal do VxCardBinder: grade com as cartas do catálogo,
// filtrável por coleção.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(vx::storage::CatalogRepository *repository,
               vx::services::CatalogSyncService *sync,
               vx::ui::ImageCache *images,
               QWidget *parent = nullptr);

public slots:
    void reloadCatalog();
    void showStatus(const QString &message);

private:
    void rebuildSetFilter();
    void applySetFilter();
    void updateCount();

    vx::storage::CatalogRepository *m_repository;
    vx::ui::CardListModel *m_model;
    QSortFilterProxyModel *m_proxy;
    QListView *m_view;
    QComboBox *m_setFilter;
    QLabel *m_countLabel;
};
