#include "updater_service.h"

#include "download_thread.h"
#include "game_services.h"
#include "updater_protocol.h"

#include "foundation/app_paths.h"

#include <QDir>
#include <QLocalSocket>

#include <algorithm>

namespace {

// Sem janelas e sem trabalho por tanto tempo: o atualizador fecha
constexpr int kIdleQuitMs = 5000;

QString text(const QJsonObject &message, const char *key)
{
    return message.value(QLatin1StringView(key)).toString();
}

} // namespace

// A ordem dos membros é a de criação; a thread para antes de o jogo sumir
struct UpdaterService::Library
{
    vx::foundation::LibraryInfo info;
    std::unique_ptr<GameServices> game;
    std::unique_ptr<DownloadThread> downloads;
    bool running = false;
};

UpdaterService::UpdaterService(QObject *parent)
    : QObject(parent)
{
    connect(&m_server, &QLocalServer::newConnection, this, &UpdaterService::onNewConnection);
    m_idleCheck.setInterval(1000);
    connect(&m_idleCheck, &QTimer::timeout, this, &UpdaterService::checkIdle);
    m_idleCheck.start();
}

UpdaterService::~UpdaterService()
{
    for (const Client &client : std::as_const(m_clients)) {
        client.socket->disconnect(this);
        client.socket->abort();
        delete client.socket;
    }
    m_clients.clear();
    // Cada DownloadThread espera a etapa em andamento ao ser destruída
    m_libraries.clear();
}

bool UpdaterService::listen(QString *error)
{
    // Um atualizador por pasta de dados. No Windows o mesmo nome de canal pode
    // ser aberto duas vezes, por isso a trava em arquivo (solta sozinha se o
    // processo cair).
    const QString lockDir = vx::foundation::cacheDir();
    QDir().mkpath(lockDir);
    m_lock = std::make_unique<QLockFile>(QDir(lockDir).filePath(QStringLiteral("updater.lock")));
    m_lock->setStaleLockTime(0);
    if (!m_lock->tryLock(0)) {
        m_lock.reset();
        if (error)
            *error = tr("Outro atualizador já está aberto.");
        return false;
    }

    const QString name = updater::serverName();
    // Só o usuário atual conversa com o atualizador
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    if (m_server.listen(name))
        return true;
    // Sobra de um atualizador que caiu
    QLocalServer::removeServer(name);
    if (m_server.listen(name))
        return true;
    if (error)
        *error = m_server.errorString();
    return false;
}

void UpdaterService::ensureLibrary(const QString &libraryId)
{
    if (m_libraries.contains(libraryId))
        return;
    const vx::foundation::LibraryInfo &info = vx::foundation::libraryOrDefault(libraryId);
    if (info.id != libraryId)
        return; // biblioteca desconhecida

    auto library = std::make_shared<Library>();
    library->info = info;
    LibraryResources resources;
    resources.info = info;
    library->game = createGameServices(resources);
    if (!library->game->hasSources())
        return; // jogo ainda sem fontes de dados: nada a atualizar
    library->downloads = std::make_unique<DownloadThread>(library->game.get(), info);
    m_libraries.insert(libraryId, library);
    emit libraryOpened(info);

    DownloadThread *downloads = library->downloads.get();
    Library *raw = library.get();
    const QString id = libraryId;
    connect(downloads, &DownloadThread::statusChanged, this,
            [this, id](const QString &stage, const QString &message) {
                emit statusChanged(id, stage, message);
                broadcast(id, {{QStringLiteral("event"), QStringLiteral("status")},
                               {QStringLiteral("stage"), stage},
                               {QStringLiteral("text"), message}});
            });
    connect(downloads, &DownloadThread::catalogChanged, this,
            [this, id] { broadcast(id, {{QStringLiteral("event"), QStringLiteral("catalogChanged")}}); });
    connect(downloads, &DownloadThread::raritiesUpdated, this,
            [this, id](const QString &language, const QString &rarity, const QStringList &cardIds) {
                broadcast(id, {{QStringLiteral("event"), QStringLiteral("raritiesUpdated")},
                               {QStringLiteral("language"), language},
                               {QStringLiteral("rarity"), rarity},
                               {QStringLiteral("ids"), updater::toJson(cardIds)}});
            });
    connect(downloads, &DownloadThread::raritiesChecked, this, [this, id](const QString &language) {
        broadcast(id, {{QStringLiteral("event"), QStringLiteral("raritiesChecked")},
                       {QStringLiteral("language"), language}});
    });
    connect(downloads, &DownloadThread::cardDetailsSaved, this,
            [this, id](const QList<vx::domain::Card> &cards) {
                broadcast(id, {{QStringLiteral("event"), QStringLiteral("cardDetails")},
                               {QStringLiteral("cards"), updater::cardsToJson(cards)}});
            });
    connect(downloads, &DownloadThread::finished, this, [this, raw] { setRunning(*raw, false); });

    setRunning(*raw, true);
    // Sem disputar CPU com a janela do catálogo
    downloads->start(QThread::LowPriority);
}

void UpdaterService::updateAll()
{
    for (const std::shared_ptr<Library> &library : std::as_const(m_libraries)) {
        if (library->running)
            continue;
        setRunning(*library, true);
        library->downloads->requestUpdate();
    }
}

void UpdaterService::announceQuit()
{
    for (const Client &client : std::as_const(m_clients)) {
        client.socket->write(updater::encode({{QStringLiteral("event"), QStringLiteral("quit")},
                                              {QStringLiteral("library"), client.libraryId}}));
        client.socket->flush();
    }
}

bool UpdaterService::isRunning(const QString &libraryId) const
{
    const auto it = m_libraries.constFind(libraryId);
    return it != m_libraries.cend() && (*it)->running;
}

void UpdaterService::onNewConnection()
{
    while (QLocalSocket *socket = m_server.nextPendingConnection()) {
        m_clients.append({socket, QString()});
        connect(socket, &QLocalSocket::readyRead, this, [this, socket] { onClientMessage(socket); });
        connect(socket, &QLocalSocket::disconnected, this, [this, socket] { onClientGone(socket); });
    }
    emit clientsChanged(int(m_clients.size()));
}

void UpdaterService::onClientMessage(QLocalSocket *socket)
{
    const auto client = std::find_if(m_clients.begin(), m_clients.end(),
                                     [socket](const Client &c) { return c.socket == socket; });
    if (client == m_clients.end())
        return;

    for (const QJsonObject &message : updater::readMessages(socket)) {
        const QString command = text(message, "cmd");
        const QString libraryId = text(message, "library");
        if (command == u"hello") {
            client->libraryId = libraryId;
            ensureLibrary(libraryId);
            socket->write(updater::encode({{QStringLiteral("event"), QStringLiteral("state")},
                                           {QStringLiteral("library"), libraryId},
                                           {QStringLiteral("running"), isRunning(libraryId)}}));
        } else if (command == u"update") {
            ensureLibrary(libraryId);
            const auto it = m_libraries.constFind(libraryId);
            if (it != m_libraries.cend() && !(*it)->running) {
                setRunning(**it, true);
                (*it)->downloads->requestUpdate();
            }
        } else if (command == u"prioritize") {
            const auto it = m_libraries.constFind(libraryId);
            if (it != m_libraries.cend())
                (*it)->downloads->prioritize(updater::toStringList(message.value(QStringLiteral("ids")).toArray()));
        } else if (command == u"show") {
            emit showRequested();
        }
    }
}

void UpdaterService::onClientGone(QLocalSocket *socket)
{
    m_clients.removeIf([socket](const Client &client) { return client.socket == socket; });
    socket->deleteLater();
    emit clientsChanged(int(m_clients.size()));
}

void UpdaterService::broadcast(const QString &libraryId, const QJsonObject &message)
{
    QByteArray data;
    for (const Client &client : std::as_const(m_clients)) {
        if (client.libraryId != libraryId)
            continue;
        if (data.isEmpty()) {
            QJsonObject full = message;
            full.insert(QStringLiteral("library"), libraryId);
            data = updater::encode(full);
        }
        client.socket->write(data);
    }
}

void UpdaterService::setRunning(Library &library, bool running)
{
    if (library.running == running)
        return;
    library.running = running;
    emit runningChanged(library.info.id, running);
    broadcast(library.info.id, {{QStringLiteral("event"), QStringLiteral("state")},
                                {QStringLiteral("running"), running}});
}

void UpdaterService::checkIdle()
{
    const bool busy = std::any_of(m_libraries.cbegin(), m_libraries.cend(),
                                  [](const std::shared_ptr<Library> &library) { return library->running; });
    if (!m_clients.isEmpty() || busy) {
        m_idleSince.invalidate();
        return;
    }
    if (!m_idleSince.isValid()) {
        m_idleSince.start();
        return;
    }
    if (m_idleSince.elapsed() >= kIdleQuitMs)
        emit idle();
}
