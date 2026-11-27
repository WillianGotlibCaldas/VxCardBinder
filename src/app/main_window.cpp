#include "main_window.h"

#include "services/catalog_sync_service.h"
#include "storage/catalog_repository.h"
#include "ui/card_delegate.h"
#include "ui/card_list_model.h"
#include "ui/image_cache.h"

#include <QLabel>
#include <QListView>
#include <QStatusBar>

MainWindow::MainWindow(vx::storage::CatalogRepository *repository,
                       vx::services::CatalogSyncService *sync,
                       vx::ui::ImageCache *images,
                       QWidget *parent)
    : QMainWindow(parent)
    , m_repository(repository)
    , m_model(new vx::ui::CardListModel(this))
    , m_view(new QListView(this))
    , m_countLabel(new QLabel(this))
{
    setWindowTitle(QStringLiteral("VxCardBinder"));
    resize(1280, 800);

    // Grade de cartas: células de tamanho fixo que se reorganizam com a largura
    m_view->setViewMode(QListView::IconMode);
    m_view->setResizeMode(QListView::Adjust);
    m_view->setMovement(QListView::Static);
    m_view->setWrapping(true);
    m_view->setUniformItemSizes(true);
    m_view->setGridSize(vx::ui::CardDelegate::cellSize() + QSize(12, 12));
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_view->setMouseTracking(true);
    m_view->setItemDelegate(new vx::ui::CardDelegate(images, m_view));
    m_view->setModel(m_model);
    setCentralWidget(m_view);

    statusBar()->addPermanentWidget(m_countLabel);

    connect(images, &vx::ui::ImageCache::imageReady, m_model, &vx::ui::CardListModel::notifyImageReady);
    connect(sync, &vx::services::CatalogSyncService::catalogChanged, this, &MainWindow::reloadCatalog);
    connect(sync, &vx::services::CatalogSyncService::cardDetailsUpdated, m_model, &vx::ui::CardListModel::applyDetails);
    connect(sync, &vx::services::CatalogSyncService::statusChanged, this, [this](const QString &message) {
        statusBar()->showMessage(message);
    });

    reloadCatalog();
}

void MainWindow::reloadCatalog()
{
    m_model->setEntries(m_repository->loadCatalog());
    updateCount();
}

void MainWindow::updateCount()
{
    m_countLabel->setText(tr("%1 cartas").arg(m_model->rowCount()));
}
