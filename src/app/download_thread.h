#pragma once

#include "domain/catalog.h"
#include "foundation/libraries.h"

#include <QList>
#include <QStringList>
#include <QThread>

class GameServices;

// Fluxo de downloads de uma biblioteca: uma thread com conexão própria à base,
// rede própria e a sequência de downloads do jogo. Roda no atualizador
// (VxCardBinderUpdater), um processo separado da janela do catálogo.
//
// O objeto vive na thread principal do atualizador; os métodos públicos são
// chamados dela.
// Destruir o objeto encerra a thread e espera a etapa em andamento acabar.
class DownloadThread : public QThread
{
    Q_OBJECT

public:
    // game precisa viver mais que este objeto.
    DownloadThread(const GameServices *game, vx::foundation::LibraryInfo info, QObject *parent = nullptr);
    ~DownloadThread() override;

    // "Atualizar" (Fontes de dados)
    void requestUpdate();
    // Cartas visíveis na janela: os detalhes delas vêm primeiro
    void prioritize(const QStringList &cardIds);

signals:
    void statusChanged(const QString &stage, const QString &message);
    void catalogChanged();
    void raritiesUpdated(const QString &language, const QString &rarity, const QStringList &cardIds);
    void raritiesChecked(const QString &language);
    void cardDetailsSaved(const QList<vx::domain::Card> &cards);
    void finished();

    // Pedidos da janela para a sequência (entregues na thread de downloads)
    void updateRequested(QPrivateSignal);
    void priorityRequested(const QStringList &cardIds, QPrivateSignal);

protected:
    void run() override;

private:
    void onPipelineReady();

    const GameServices *m_game;
    const vx::foundation::LibraryInfo m_info;
    // Usados só na thread da janela
    bool m_ready = false;
    QStringList m_priority;
};
