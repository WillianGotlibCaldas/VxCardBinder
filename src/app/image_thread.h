#pragma once

#include "foundation/libraries.h"

#include <QImage>
#include <QList>
#include <QPair>
#include <QThread>

class GameServices;

// Imagens que a janela exibe, em thread própria: procura o arquivo na
// biblioteca de imagens (regra R4), baixa o que falta, grava arquivo e
// registro na base (conexão própria) e decodifica (WebP, PNG, SVG). A janela
// recebe a imagem pronta e só a desenha.
//
// O objeto vive na thread da janela; request é chamado dela.
class ImageThread : public QThread
{
    Q_OBJECT

public:
    // game precisa viver mais que este objeto.
    ImageThread(const GameServices *game, vx::foundation::LibraryInfo info, QObject *parent = nullptr);
    ~ImageThread() override;

    // Pedido da janela (ImageCache::imageRequested). A resposta vem em
    // delivered, com imagem nula se não houver imagem.
    void request(const QString &baseUrl, const QString &quality);

signals:
    void delivered(const QString &baseUrl, const QString &quality, const QImage &image);

    // Pedido entregue na thread de imagens
    void requested(const QString &baseUrl, const QString &quality, QPrivateSignal);

protected:
    void run() override;

private:
    void onReady();

    const GameServices *m_game;
    const vx::foundation::LibraryInfo m_info;
    // Usados só na thread da janela: pedidos feitos antes de a thread ficar pronta
    bool m_ready = false;
    QList<QPair<QString, QString>> m_early;
};
