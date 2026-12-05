#include "library_session.h"

#include "catalog_loader.h"
#include "image_thread.h"
#include "game_services.h"
#include "main_window.h"
#include "sources_page.h"
#include "updater_client.h"

#include "foundation/app_paths.h"
#include "library_database.h"
#include "services/image_library.h"
#include "storage/catalog_repository.h"
#include "storage/collection_repository.h"
#include "storage/database.h"
#include "storage/deck_repository.h"
#include "storage/image_repository.h"
#include "ui/card_list_model.h"
#include "ui/image_cache.h"

#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QSettings>
#include <QThread>
#include <QTimer>

#include <utility>

namespace {

const QString kCurrentLibraryKey = QStringLiteral("library/current");

} // namespace

// A ordem dos membros é a ordem de criação; a destruição é a inversa
// (janela primeiro, base por último).
struct LibrarySession::Parts
{
    explicit Parts(const vx::foundation::LibraryInfo &libraryInfo)
        : info(libraryInfo)
        // Conexão com nome próprio: duas bibliotecas podem estar abertas
        // durante a troca
        , database(QStringLiteral("vx_") + libraryInfo.id)
    {
    }

    vx::foundation::LibraryInfo info;
    vx::storage::Database database;
    QNetworkAccessManager network;
    std::unique_ptr<vx::storage::CatalogRepository> catalog;
    std::unique_ptr<vx::storage::ImageRepository> imageRecords;
    std::unique_ptr<vx::storage::CollectionRepository> collection;
    std::unique_ptr<vx::storage::DeckRepository> decks;
    std::unique_ptr<vx::ui::ImageCache> images;
    std::unique_ptr<GameServices> game;
    // Threads da janela (catálogo e imagens); vivem mais que ela
    std::unique_ptr<CatalogLoader> loader;
    std::unique_ptr<ImageThread> imageThread;
    std::unique_ptr<MainWindow> window;
    // Canal com o atualizador (outro processo). Destruído primeiro: fechar a
    // janela não espera downloads; o atualizador segue sozinho.
    std::unique_ptr<UpdaterClient> updater;
};

LibrarySession::LibrarySession(std::unique_ptr<Parts> parts)
    : m_parts(std::move(parts))
{
}

LibrarySession::~LibrarySession() = default;

std::unique_ptr<LibrarySession> LibrarySession::open(const vx::foundation::LibraryInfo &info, QString *error)
{
    auto parts = std::make_unique<Parts>(info);
    if (!prepareLibrary(info.id, error) || !openLibraryDatabase(parts->database, info.id, error))
        return nullptr;

    const QSqlDatabase db = parts->database.connection();
    parts->catalog = std::make_unique<vx::storage::CatalogRepository>(db);
    parts->imageRecords = std::make_unique<vx::storage::ImageRepository>(db);
    // Coleção do usuário: quantas cópias tem de cada carta e acabamento
    parts->collection = std::make_unique<vx::storage::CollectionRepository>(db);
    // Decks do usuário, montados com as cartas da coleção
    parts->decks = std::make_unique<vx::storage::DeckRepository>(db);

    // Imagens da janela: pedidas aqui, procuradas, baixadas e decodificadas
    // na thread de imagens (regra R4: biblioteca de imagens, uma pasta por jogo)
    parts->images = std::make_unique<vx::ui::ImageCache>();

    LibraryResources resources;
    resources.info = info;
    resources.network = &parts->network;
    resources.catalog = parts->catalog.get();
    resources.imageRecords = parts->imageRecords.get();
    // Antes da janela: o módulo ajusta a prioridade de idiomas do catálogo
    parts->game = createGameServices(resources);
    parts->game->configureCatalog(parts->catalog.get());
    parts->decks->setGame(parts->game->game());

    // A primeira leitura do catálogo começa já, fora da thread da janela
    parts->loader = std::make_unique<CatalogLoader>(parts->game.get(), info);
    parts->loader->start();
    parts->imageThread = std::make_unique<ImageThread>(parts->game.get(), info);
    QObject::connect(parts->images.get(), &vx::ui::ImageCache::imageRequested, parts->imageThread.get(),
                     &ImageThread::request);
    QObject::connect(parts->imageThread.get(), &ImageThread::delivered, parts->images.get(),
                     &vx::ui::ImageCache::deliverImage);
    QObject::connect(parts->loader.get(), &CatalogLoader::loaded, parts->images.get(),
                     &vx::ui::ImageCache::clearUnavailable);
    parts->imageThread->start();

    parts->window = std::make_unique<MainWindow>(info, parts->catalog.get(), parts->collection.get(),
                                                 parts->decks.get(), parts->game->hasSources(), parts->images.get(),
                                                 parts->loader.get());
    // "Fontes de dados": os números são contados na thread de leitura
    SourcesPage *sourcesPage = parts->window->sourcesPage();
    QObject::connect(sourcesPage, &SourcesPage::snapshotRequested, parts->loader.get(),
                     &CatalogLoader::requestSources);
    QObject::connect(parts->loader.get(), &CatalogLoader::sourcesLoaded, sourcesPage, &SourcesPage::showSnapshot);
    return std::unique_ptr<LibrarySession>(new LibrarySession(std::move(parts)));
}

const vx::foundation::LibraryInfo &LibrarySession::info() const
{
    return m_parts->info;
}

MainWindow *LibrarySession::window() const
{
    return m_parts->window.get();
}

void LibrarySession::start()
{
    if (m_parts->updater)
        return;
    MainWindow *window = m_parts->window.get();
    m_parts->updater = std::make_unique<UpdaterClient>(m_parts->info.id);
    UpdaterClient *updater = m_parts->updater.get();

    // Catálogo, detalhes e imagens são baixados e gravados no atualizador,
    // outro processo; aqui só chegam os resultados, já gravados na base
    QObject::connect(updater, &UpdaterClient::catalogChanged, window, &MainWindow::reloadCatalog);
    QObject::connect(updater, &UpdaterClient::raritiesUpdated, window->model(),
                     &vx::ui::CardListModel::applyRarity);
    QObject::connect(updater, &UpdaterClient::raritiesChecked, window->model(),
                     &vx::ui::CardListModel::markRaritiesChecked);
    QObject::connect(updater, &UpdaterClient::cardDetailsSaved, window->model(),
                     &vx::ui::CardListModel::applyCardDetails);
    QObject::connect(window, &MainWindow::priorityCardsChanged, updater, &UpdaterClient::prioritize);
    QObject::connect(window, &MainWindow::updaterProgressRequested, updater, &UpdaterClient::showProgress);

    // "Atualizar" (Fontes de dados) pede a sequência ao atualizador; o botão
    // fica desligado até ela terminar
    SourcesPage *sourcesPage = window->sourcesPage();
    QObject::connect(sourcesPage, &SourcesPage::updateRequested, updater, &UpdaterClient::requestUpdate);
    // Catálogo > Atualizar agora faz o mesmo pelo menu
    QObject::connect(window, &MainWindow::updateRequested, updater, &UpdaterClient::requestUpdate);
    QObject::connect(updater, &UpdaterClient::runningChanged, sourcesPage, &SourcesPage::setUpdating);
    if (m_parts->game->hasSources())
        updater->start();
}

void LibrarySession::stopAsync(std::function<void()> stopped)
{
    Parts &parts = *m_parts;
    parts.updater.reset();
    parts.window->hide();
    // O que as threads ainda entregarem não chega à janela nem às imagens
    parts.loader->disconnect();
    parts.imageThread->disconnect();
    QObject::disconnect(parts.images.get(), nullptr, parts.imageThread.get(), nullptr);

    auto pending = std::make_shared<int>(2);
    auto threadDone = [pending, stopped = std::move(stopped)] {
        if (--*pending == 0)
            stopped();
    };
    for (QThread *thread : {static_cast<QThread *>(parts.loader.get()), static_cast<QThread *>(parts.imageThread.get())}) {
        // Uma vez por thread, mesmo se ela terminar entre a ligação e a checagem
        auto once = std::make_shared<bool>(false);
        auto finish = [once, threadDone] {
            if (!std::exchange(*once, true))
                threadDone();
        };
        QObject::connect(thread, &QThread::finished, thread, finish, Qt::QueuedConnection);
        thread->quit();
        if (thread->isFinished())
            finish();
    }
}

LibrarySwitcher::LibrarySwitcher(QObject *parent)
    : QObject(parent)
{
}

LibrarySwitcher::~LibrarySwitcher() = default;

QString LibrarySwitcher::savedLibraryId()
{
    return vx::foundation::libraryOrDefault(QSettings().value(kCurrentLibraryKey).toString()).id;
}

bool LibrarySwitcher::switchTo(const QString &libraryId, const QByteArray &geometry)
{
    const vx::foundation::LibraryInfo &info = vx::foundation::libraryOrDefault(libraryId);
    MainWindow *oldWindow = m_session ? m_session->window() : nullptr;
    if (m_session && m_session->info().id == info.id)
        return true;
    // Deck não salvo: o usuário pode cancelar a troca
    if (oldWindow && !oldWindow->confirmLeave())
        return false;

    finishClosing(info.id);
    QString error;
    std::unique_ptr<LibrarySession> next = LibrarySession::open(info, &error);
    if (!next) {
        QMessageBox::critical(oldWindow, QStringLiteral("VxCardBinder"),
                              tr("Não foi possível abrir a biblioteca %1.\n%2").arg(info.name, error));
        return false;
    }

    MainWindow *window = next->window();
    if (oldWindow)
        window->restoreGeometry(oldWindow->saveGeometry());
    else if (!geometry.isEmpty())
        window->restoreGeometry(geometry);
    // A troca (e a volta ao início) roda depois que o menu da janela atual
    // terminar o evento, pois a janela atual é destruída nela
    connect(window, &MainWindow::libraryRequested, this, [this](const QString &id) {
        QTimer::singleShot(0, this, [this, id] { switchTo(id); });
    });
    connect(window, &MainWindow::homeRequested, this, [this] {
        QTimer::singleShot(0, this, [this] { goHome(); });
    });
    window->show();
    next->start();
    // A anterior fecha em segundo plano (pode estar no meio de uma leitura)
    std::unique_ptr<LibrarySession> previous = std::exchange(m_session, std::move(next));
    if (previous)
        retire(std::move(previous));
    QSettings().setValue(kCurrentLibraryKey, info.id);
    return true;
}

void LibrarySwitcher::retire(std::unique_ptr<LibrarySession> session)
{
    LibrarySession *raw = session.get();
    m_closing.push_back(std::move(session));
    raw->stopAsync([this, raw] {
        // Destrói fora do sinal da própria thread
        QTimer::singleShot(0, this, [this, raw] {
            std::erase_if(m_closing, [raw](const std::unique_ptr<LibrarySession> &each) { return each.get() == raw; });
        });
    });
}

void LibrarySwitcher::finishClosing(const QString &libraryId)
{
    // Destruir espera as threads terminarem (a leitura em andamento acaba)
    std::erase_if(m_closing, [&libraryId](const std::unique_ptr<LibrarySession> &each) {
        return each->info().id == libraryId;
    });
}

bool LibrarySwitcher::goHome()
{
    if (!m_session)
        return true;
    MainWindow *window = m_session->window();
    if (!window->confirmLeave())
        return false;
    // A tela inicial aparece antes: com ela visível, fechar a última janela
    // da biblioteca não encerra o programa
    emit homeRequested(window->saveGeometry());
    retire(std::move(m_session));
    return true;
}
