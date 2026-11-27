#pragma once

#include <QMainWindow>

class QListView;
class QLabel;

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

// Janela principal do VxCardBinder: grade com todas as cartas do catálogo.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(vx::storage::CatalogRepository *repository,
               vx::services::CatalogSyncService *sync,
               vx::ui::ImageCache *images,
               QWidget *parent = nullptr);

private:
    void reloadCatalog();
    void updateCount();

    vx::storage::CatalogRepository *m_repository;
    vx::ui::CardListModel *m_model;
    QListView *m_view;
    QLabel *m_countLabel;
};
