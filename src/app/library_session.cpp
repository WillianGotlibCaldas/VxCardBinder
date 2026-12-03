#include "library_session.h"

#include "game_services.h"
#include "main_window.h"

#include "foundation/app_paths.h"
#include "services/image_library.h"
#include "storage/catalog_repository.h"
#include "storage/collection_repository.h"
#include "storage/database.h"
#include "storage/deck_repository.h"
#include "storage/image_repository.h"
#include "ui/image_cache.h"

#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QSettings>
#include <QTimer>

namespace {

const QString kCurrentLibraryKey = QStringLiteral("library/current");

// Jogo cujas fontes de dados ainda não existem: catálogo vazio, sem atualização
class EmptyGameServices final : public GameServices
{
public:
    void attach(MainWindow *) override {}
};

} // namespace

std::unique_ptr<GameServices> createGameServices(const LibraryResources &resources)
{
    if (resources.info.id == QStringLiteral("pokemon"))
        return createPokemonServices(resources);
    if (resources.info.id == QStringLiteral("magic"))
        return createMagicServices(resources);
    return std::make_unique<EmptyGameServices>();
}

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
    std::unique_ptr<vx::services::ImageLibrary> imageLibrary;
    std::unique_ptr<vx::ui::ImageCache> images;
    std::unique_ptr<GameServices> game;
    std::unique_ptr<MainWindow> window;
};

LibrarySession::LibrarySession(std::unique_ptr<Parts> parts)
    : m_parts(std::move(parts))
{
}

LibrarySession::~LibrarySession() = default;

std::unique_ptr<LibrarySession> LibrarySession::open(const vx::foundation::LibraryInfo &info, QString *error)
{
    auto parts = std::make_unique<Parts>(info);
    if (!parts->database.open(vx::foundation::databaseFilePath(info.id), error))
        return nullptr;

    const QSqlDatabase db = parts->database.connection();
    parts->catalog = std::make_unique<vx::storage::CatalogRepository>(db);
    parts->imageRecords = std::make_unique<vx::storage::ImageRepository>(db);
    // Coleção do usuário: quantas cópias tem de cada carta e acabamento
    parts->collection = std::make_unique<vx::storage::CollectionRepository>(db);
    // Decks do usuário, montados com as cartas da coleção
    parts->decks = std::make_unique<vx::storage::DeckRepository>(db);

    // Regra R4: biblioteca de imagens, uma pasta por jogo
    parts->imageLibrary = std::make_unique<vx::services::ImageLibrary>(
        &parts->network, parts->imageRecords.get(), parts->catalog.get(),
        vx::foundation::imageLibraryDir(info.id), QStringLiteral("en"));
    parts->images = std::make_unique<vx::ui::ImageCache>(parts->imageLibrary.get());

    LibraryResources resources;
    resources.info = info;
    resources.network = &parts->network;
    resources.catalog = parts->catalog.get();
    resources.imageRecords = parts->imageRecords.get();
    resources.imageLibrary = parts->imageLibrary.get();
    // Antes da janela: o módulo ajusta a prioridade de idiomas do catálogo
    parts->game = createGameServices(resources);
    parts->decks->setGame(parts->game->game());

    parts->window = std::make_unique<MainWindow>(info, parts->catalog.get(), parts->collection.get(),
                                                 parts->decks.get(), parts->game->sources(), parts->images.get());
    QObject::connect(parts->imageLibrary.get(), &vx::services::ImageLibrary::statusChanged,
                     parts->window.get(), &MainWindow::showStatus);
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
    m_parts->game->attach(m_parts->window.get());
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

bool LibrarySwitcher::switchTo(const QString &libraryId)
{
    const vx::foundation::LibraryInfo &info = vx::foundation::libraryOrDefault(libraryId);
    MainWindow *oldWindow = m_session ? m_session->window() : nullptr;
    if (m_session && m_session->info().id == info.id)
        return true;
    // Deck não salvo: o usuário pode cancelar a troca
    if (oldWindow && !oldWindow->confirmLeave())
        return false;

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
    // A troca roda depois que o menu da janela atual terminar o evento,
    // pois a janela atual é destruída nela
    connect(window, &MainWindow::libraryRequested, this, [this](const QString &id) {
        QTimer::singleShot(0, this, [this, id] { switchTo(id); });
    });
    window->show();
    next->start();
    m_session = std::move(next); // fecha a biblioteca anterior
    QSettings().setValue(kCurrentLibraryKey, info.id);
    return true;
}
