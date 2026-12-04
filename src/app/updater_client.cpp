#include "updater_client.h"

#include "updater_protocol.h"

#include <QFileInfo>
#include <QJsonObject>
#include <QProcess>

namespace {

bool g_launchEnabled = true;

// Atualizador recém-aberto leva um tempo para criar o canal
constexpr int kRetryMs = 250;
// Depois de tantas tentativas seguidas, abre o atualizador de novo
constexpr int kAttemptsBeforeRelaunch = 40;
constexpr int kMissingRetryMs = 5000;

bool launchAllowed()
{
    return g_launchEnabled && qEnvironmentVariableIsEmpty("VX_NO_UPDATER");
}

} // namespace

UpdaterClient::UpdaterClient(QString libraryId, QObject *parent)
    : QObject(parent)
    , m_libraryId(std::move(libraryId))
{
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &UpdaterClient::connectToUpdater);
    connect(&m_socket, &QLocalSocket::connected, this, &UpdaterClient::onConnected);
    connect(&m_socket, &QLocalSocket::disconnected, this, &UpdaterClient::onDisconnected);
    connect(&m_socket, &QLocalSocket::readyRead, this, &UpdaterClient::onReadyRead);
    connect(&m_socket, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError) {
        if (m_socket.state() == QLocalSocket::UnconnectedState)
            retryLater();
    });
}

UpdaterClient::~UpdaterClient()
{
    // Sai sem esperar: o atualizador segue sozinho até terminar
    m_retry.stop();
    m_socket.disconnect(this);
    m_socket.abort();
}

void UpdaterClient::setLaunchEnabled(bool enabled)
{
    g_launchEnabled = enabled;
}

void UpdaterClient::start()
{
    if (!launchAllowed())
        return;
    connectToUpdater();
}

bool UpdaterClient::isConnected() const
{
    return m_socket.state() == QLocalSocket::ConnectedState;
}

void UpdaterClient::requestUpdate()
{
    send({{QStringLiteral("cmd"), QStringLiteral("update")}, {QStringLiteral("library"), m_libraryId}});
    emit runningChanged(true);
    // Atualizador fechado pelo usuário: o pedido explícito o abre de novo
    if (m_stopped) {
        m_stopped = false;
        m_attempts = kAttemptsBeforeRelaunch;
        if (launchAllowed())
            connectToUpdater();
    }
}

void UpdaterClient::prioritize(const QStringList &cardIds)
{
    // Só a última lista importa; a da reconexão é reenviada no hello
    m_priority = cardIds;
    if (isConnected())
        send({{QStringLiteral("cmd"), QStringLiteral("prioritize")},
              {QStringLiteral("library"), m_libraryId},
              {QStringLiteral("ids"), updater::toJson(cardIds)}});
}

void UpdaterClient::showProgress()
{
    if (isConnected()) {
        send({{QStringLiteral("cmd"), QStringLiteral("show")}});
        return;
    }
    // Atualizador fechado: abre já com a janela visível
    m_showRequested = true;
    m_stopped = false;
    m_launched = false;
    m_attempts = kAttemptsBeforeRelaunch;
    if (launchAllowed() && m_socket.state() == QLocalSocket::UnconnectedState)
        connectToUpdater();
}

void UpdaterClient::connectToUpdater()
{
    if (m_socket.state() != QLocalSocket::UnconnectedState)
        return;
    // Primeira tentativa sem abrir nada: o atualizador pode já estar aberto
    if (m_attempts >= kAttemptsBeforeRelaunch || (m_attempts == 1 && !m_launched)) {
        m_launched = launchUpdater();
        m_attempts = 1;
    }
    ++m_attempts;
    m_socket.connectToServer(updater::serverName());
}

void UpdaterClient::retryLater()
{
    if (!launchAllowed() || m_stopped || m_retry.isActive())
        return;
    // Sem o executável (build parcial) só tenta achar um já aberto, devagar
    m_retry.start(QFileInfo::exists(updater::executablePath()) ? kRetryMs : kMissingRetryMs);
}

bool UpdaterClient::launchUpdater()
{
    const QString program = updater::executablePath();
    if (!QFileInfo::exists(program))
        return false;
    QStringList arguments{QStringLiteral("--") + QLatin1StringView(updater::kLibraryOption), m_libraryId};
    if (m_showRequested)
        arguments.append(QStringLiteral("--") + QLatin1StringView(updater::kShowOption));
    // Processo solto: não fecha nem trava com a janela
    return QProcess::startDetached(program, arguments);
}

void UpdaterClient::onConnected()
{
    m_attempts = 0;
    QByteArray hello = updater::encode({{QStringLiteral("cmd"), QStringLiteral("hello")},
                                        {QStringLiteral("library"), m_libraryId}});
    m_socket.write(hello);
    if (!m_priority.isEmpty())
        prioritize(m_priority);
    if (m_showRequested) {
        m_showRequested = false;
        send({{QStringLiteral("cmd"), QStringLiteral("show")}});
    }
    for (const QByteArray &message : std::as_const(m_pending))
        m_socket.write(message);
    m_pending.clear();
}

void UpdaterClient::onDisconnected()
{
    emit runningChanged(false);
    m_launched = false;
    m_attempts = 1;
    retryLater();
}

void UpdaterClient::send(const QJsonObject &message)
{
    const QByteArray data = updater::encode(message);
    if (isConnected())
        m_socket.write(data);
    else if (m_pending.size() < 16)
        m_pending.append(data);
}

void UpdaterClient::onReadyRead()
{
    for (const QJsonObject &message : updater::readMessages(&m_socket)) {
        if (message.value(QStringLiteral("library")).toString() != m_libraryId)
            continue;
        const QString event = message.value(QStringLiteral("event")).toString();
        if (event == u"status") {
            emit statusChanged(message.value(QStringLiteral("stage")).toString(),
                               message.value(QStringLiteral("text")).toString());
        } else if (event == u"catalogChanged") {
            emit catalogChanged();
        } else if (event == u"raritiesUpdated") {
            emit raritiesUpdated(message.value(QStringLiteral("language")).toString(),
                                 message.value(QStringLiteral("rarity")).toString(),
                                 updater::toStringList(message.value(QStringLiteral("ids")).toArray()));
        } else if (event == u"raritiesChecked") {
            emit raritiesChecked(message.value(QStringLiteral("language")).toString());
        } else if (event == u"cardDetails") {
            emit cardDetailsSaved(updater::cardsFromJson(message.value(QStringLiteral("cards")).toArray()));
        } else if (event == u"quit") {
            // Fechado pelo usuário: não reabre sozinho
            m_stopped = true;
        } else if (event == u"state") {
            emit runningChanged(message.value(QStringLiteral("running")).toBool());
        }
    }
}
