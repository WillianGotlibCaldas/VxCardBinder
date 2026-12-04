#pragma once

#include "domain/catalog.h"

#include <QList>
#include <QLocalSocket>
#include <QObject>
#include <QStringList>
#include <QTimer>

// Lado da janela do canal com o atualizador (VxCardBinderUpdater). O
// atualizador é outro processo: baixa e grava o catálogo e as imagens sem
// dividir CPU, memória ou thread com a janela. Este objeto só abre o
// atualizador (se ainda não estiver aberto), manda pedidos e recebe resultados.
//
// Se o atualizador fechar ou cair, a janela continua funcionando; a conexão é
// refeita sozinha, abrindo o atualizador de novo.
class UpdaterClient : public QObject
{
    Q_OBJECT

public:
    explicit UpdaterClient(QString libraryId, QObject *parent = nullptr);
    ~UpdaterClient() override;

    // Testes: não abre o atualizador (variável VX_NO_UPDATER também desliga)
    static void setLaunchEnabled(bool enabled);

    // Conecta (abrindo o atualizador se preciso) e assina a biblioteca
    void start();
    bool isConnected() const;

public slots:
    // "Atualizar" (Fontes de dados)
    void requestUpdate();
    // Cartas visíveis: os detalhes delas vêm primeiro
    void prioritize(const QStringList &cardIds);
    // Mostra a janela de progresso do atualizador
    void showProgress();

signals:
    void statusChanged(const QString &stage, const QString &message);
    void catalogChanged();
    void raritiesUpdated(const QString &language, const QString &rarity, const QStringList &cardIds);
    void raritiesChecked(const QString &language);
    void cardDetailsSaved(const QList<vx::domain::Card> &cards);
    // Sequência de atualização em andamento (true) ou terminada (false)
    void runningChanged(bool running);

private:
    void connectToUpdater();
    void onConnected();
    void onDisconnected();
    void onReadyRead();
    void retryLater();
    void send(const QJsonObject &message);
    bool launchUpdater();

    const QString m_libraryId;
    QLocalSocket m_socket;
    QTimer m_retry;
    QList<QByteArray> m_pending;
    QStringList m_priority;
    int m_attempts = 0;
    bool m_launched = false;
    bool m_showRequested = false;
    // O usuário fechou o atualizador: só abre de novo se pedir
    bool m_stopped = false;
};
