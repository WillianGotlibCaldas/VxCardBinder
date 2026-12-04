#pragma once

#include "sources_page.h"

#include "domain/catalog.h"
#include "foundation/libraries.h"
#include "ui/card_list_model.h"

#include <QElapsedTimer>
#include <QList>
#include <QThread>
#include <QTimer>

class GameServices;

// Leitura do catálogo para a janela, em thread própria com conexão própria à
// base. A consulta do catálogo inteiro leva segundos em bibliotecas grandes
// (Magic); feita na thread da janela, ela travava a tela ao abrir e a cada
// atualização vinda dos downloads.
//
// O objeto vive na thread da janela; os métodos públicos são chamados dela.
// Pedidos feitos durante uma leitura viram uma única leitura nova no fim.
class CatalogLoader : public QThread
{
    Q_OBJECT

public:
    // game precisa viver mais que este objeto. A primeira leitura começa em
    // start().
    CatalogLoader(const GameServices *game, vx::foundation::LibraryInfo info, QObject *parent = nullptr);
    ~CatalogLoader() override;

    // Lê de novo (catálogo alterado pelos downloads). Entre duas leituras há
    // pelo menos kMinIntervalMs: aplicar o catálogo na janela custa uma pausa
    // curta, que não deve se repetir a cada lote baixado.
    void requestLoad();
    static constexpr int kMinIntervalMs = 60000;
    void setMinInterval(int ms) { m_minIntervalMs = ms; } // testes
    // Ainda não terminou a primeira leitura
    bool isFirstLoadPending() const { return !m_loadedOnce; }
    // Números da página "Fontes de dados" (SourcesPage::snapshotRequested)
    void requestSources();

signals:
    // Catálogo, coleções do menu lateral e índices do modelo, prontos para a
    // janela
    void loaded(const QList<vx::domain::CatalogEntry> &entries, const QList<vx::domain::CardSet> &sets,
                const vx::ui::CatalogIndex &index);
    void sourcesLoaded(const SourcesSnapshot &snapshot);
    // Tipos das cartas para o editor de decks, lidos do JSON de todas as
    // cartas. Logo depois de cada catálogo novo (loaded).
    void cardTypesLoaded(const vx::domain::DeckCardTypes &types);
    void failed(const QString &message);

    // Pedidos da janela, entregues na thread de leitura
    void loadRequested(QPrivateSignal);
    void sourcesRequested(QPrivateSignal);
    // Resultado da thread de leitura, entregue na thread da janela. changed
    // false: igual ao anterior (listas vazias)
    void readFinished(const QList<vx::domain::CatalogEntry> &entries, const QList<vx::domain::CardSet> &sets,
                      const vx::ui::CatalogIndex &index, bool changed, QPrivateSignal);

protected:
    void run() override;

private:
    void onReadFinished(const QList<vx::domain::CatalogEntry> &entries, const QList<vx::domain::CardSet> &sets,
                        const vx::ui::CatalogIndex &index, bool changed);
    void startRead();

    const GameServices *m_game;
    const vx::foundation::LibraryInfo m_info;
    // Usados só na thread da janela
    bool m_reading = true; // a primeira leitura começa sozinha
    bool m_pending = false;
    bool m_loadedOnce = false;
    bool m_sourcesPending = false; // pedido antes de a thread ficar pronta
    int m_minIntervalMs = kMinIntervalMs;
    QElapsedTimer m_sinceRead; // desde o fim da última leitura
    QTimer m_delay;            // próxima leitura adiada pelo intervalo mínimo
};
