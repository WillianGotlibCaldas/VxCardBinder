#pragma once

#include "foundation/libraries.h"

#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QLocalServer>
#include <QLockFile>
#include <QObject>
#include <QTimer>

#include <memory>

class QLocalSocket;

// Coração do atualizador (VxCardBinderUpdater): uma sequência de downloads por
// biblioteca, cada uma na sua thread, e o canal local com as janelas do
// catálogo. Os resultados vão para as janelas assinantes da biblioteca; o
// progresso, para a janela de progresso (sinais abaixo).
//
// O atualizador fecha sozinho quando nenhuma janela está conectada e nenhuma
// sequência está em andamento.
class UpdaterService : public QObject
{
    Q_OBJECT

public:
    explicit UpdaterService(QObject *parent = nullptr);
    ~UpdaterService() override;

    // Abre o canal. false: outro atualizador já atende esta pasta de dados.
    bool listen(QString *error);

    // Abre a biblioteca (se ainda não estiver aberta) e começa a sequência
    void ensureLibrary(const QString &libraryId);
    // "Atualizar agora": todas as bibliotecas abertas
    void updateAll();
    // Avisa as janelas que o usuário fechou o atualizador
    void announceQuit();

    bool isRunning(const QString &libraryId) const;
    int clientCount() const { return int(m_clients.size()); }

signals:
    void libraryOpened(const vx::foundation::LibraryInfo &info);
    void statusChanged(const QString &libraryId, const QString &stage, const QString &message);
    void runningChanged(const QString &libraryId, bool running);
    void clientsChanged(int count);
    // Nada a fazer e ninguém conectado
    void idle();
    // Pedido de uma janela para mostrar o progresso
    void showRequested();

private:
    struct Library;
    struct Client
    {
        QLocalSocket *socket = nullptr;
        QString libraryId;
    };

    void onNewConnection();
    void onClientMessage(QLocalSocket *socket);
    void onClientGone(QLocalSocket *socket);
    void broadcast(const QString &libraryId, const QJsonObject &message);
    void setRunning(Library &library, bool running);
    void checkIdle();

    std::unique_ptr<QLockFile> m_lock;
    QLocalServer m_server;
    QHash<QString, std::shared_ptr<Library>> m_libraries;
    QList<Client> m_clients;
    QTimer m_idleCheck;
    QElapsedTimer m_idleSince;
};
