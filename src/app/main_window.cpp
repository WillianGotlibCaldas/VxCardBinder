#include "main_window.h"

#include "services/catalog_sync_service.h"
#include "storage/catalog_repository.h"
#include "ui/card_delegate.h"
#include "ui/card_list_model.h"
#include "ui/image_cache.h"

#include <QComboBox>
#include <QLabel>
#include <QListView>
#include <QRegularExpression>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QStatusBar>
#include <QToolBar>

namespace {

QString languageLabel(const QString &language)
{
    if (language == u"pt")
        return QObject::tr("Português");
    if (language == u"pt-br")
        return QObject::tr("Português (Brasil)");
    return language;
}

} // namespace

MainWindow::MainWindow(vx::storage::CatalogRepository *repository,
                       vx::services::CatalogSyncService *sync,
                       vx::ui::ImageCache *images,
                       QWidget *parent)
    : QMainWindow(parent)
    , m_repository(repository)
    , m_model(new vx::ui::CardListModel(this))
    , m_proxy(new QSortFilterProxyModel(this))
    , m_view(new QListView(this))
    , m_setFilter(new QComboBox(this))
    , m_countLabel(new QLabel(this))
{
    setWindowTitle(QStringLiteral("VxCardBinder"));
    resize(1280, 800);

    // Filtro por coleção: compara a chave inteira (idioma/coleção)
    m_proxy->setSourceModel(m_model);
    m_proxy->setFilterRole(vx::ui::CardListModel::SetKeyRole);

    QToolBar *toolbar = addToolBar(tr("Filtros"));
    toolbar->setMovable(false);
    toolbar->addWidget(new QLabel(tr("Coleção: "), this));
    m_setFilter->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_setFilter->setMaxVisibleItems(30);
    toolbar->addWidget(m_setFilter);
    connect(m_setFilter, &QComboBox::currentIndexChanged, this, &MainWindow::applySetFilter);

    // Grade de cartas: células de tamanho fixo que se reorganizam com a largura
    m_view->setViewMode(QListView::IconMode);
    m_view->setResizeMode(QListView::Adjust);
    m_view->setMovement(QListView::Static);
    m_view->setWrapping(true);
    m_view->setUniformItemSizes(true);
    m_view->setLayoutMode(QListView::Batched);
    m_view->setGridSize(vx::ui::CardDelegate::cellSize() + QSize(12, 12));
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_view->setMouseTracking(true);
    m_view->setItemDelegate(new vx::ui::CardDelegate(images, m_view));
    m_view->setModel(m_proxy);
    setCentralWidget(m_view);

    statusBar()->addPermanentWidget(m_countLabel);

    connect(images, &vx::ui::ImageCache::imageReady, m_model, &vx::ui::CardListModel::notifyImageReady);
    connect(sync, &vx::services::CatalogSyncService::catalogChanged, this, &MainWindow::reloadCatalog);
    connect(sync, &vx::services::CatalogSyncService::raritiesUpdated, m_model, &vx::ui::CardListModel::applyRarity);
    connect(sync, &vx::services::CatalogSyncService::raritiesChecked, m_model, &vx::ui::CardListModel::markRaritiesChecked);
    connect(sync, &vx::services::CatalogSyncService::statusChanged, this, [this](const QString &message) {
        statusBar()->showMessage(message);
    });

    reloadCatalog();
}

void MainWindow::reloadCatalog()
{
    m_model->setEntries(m_repository->loadCatalog());
    rebuildSetFilter();
    updateCount();
}

void MainWindow::rebuildSetFilter()
{
    const QString previous = m_setFilter->currentData().toString();

    // Só coleções que têm cartas no catálogo
    QSet<QString> withCards;
    for (int row = 0; row < m_model->rowCount(); ++row)
        withCards.insert(m_model->index(row).data(vx::ui::CardListModel::SetKeyRole).toString());

    QSignalBlocker blocker(m_setFilter);
    m_setFilter->clear();
    m_setFilter->addItem(tr("Todas as coleções"), QString());

    auto *items = qobject_cast<QStandardItemModel *>(m_setFilter->model());
    QString currentGroup;
    for (const vx::domain::CardSet &set : m_repository->loadSets()) {
        const QString key = vx::domain::catalogKey(set.language, set.id);
        if (!withCards.contains(key))
            continue;

        // Cabeçalho não selecionável por série e idioma
        const QString group = QStringLiteral("%1 · %2").arg(set.serieName, languageLabel(set.language));
        if (group != currentGroup) {
            currentGroup = group;
            m_setFilter->addItem(group);
            if (items) {
                QStandardItem *header = items->item(items->rowCount() - 1);
                header->setFlags(header->flags() & ~(Qt::ItemIsSelectable | Qt::ItemIsEnabled));
                QFont font = header->font();
                font.setBold(true);
                header->setFont(font);
            }
        }
        m_setFilter->addItem(QStringLiteral("    ") + set.name, key);
    }

    const int index = m_setFilter->findData(previous);
    m_setFilter->setCurrentIndex(index >= 0 ? index : 0);
    applySetFilter();
}

void MainWindow::applySetFilter()
{
    const QString key = m_setFilter->currentData().toString();
    if (key.isEmpty())
        m_proxy->setFilterRegularExpression(QRegularExpression());
    else
        m_proxy->setFilterRegularExpression(
            QRegularExpression(QRegularExpression::anchoredPattern(QRegularExpression::escape(key))));
    m_view->scrollToTop();
    updateCount();
}

void MainWindow::updateCount()
{
    m_countLabel->setText(tr("%1 de %2 cartas").arg(m_proxy->rowCount()).arg(m_model->rowCount()));
}
