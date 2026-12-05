#pragma once

#include <QCache>
#include <QImage>
#include <QObject>
#include <QPixmap>
#include <QSet>
#include <QStringList>
#include <QTimer>

namespace vx::services {
class ImageLibrary;
}

namespace vx::ui {

// Imagens das cartas já decodificadas, em memória, para a grade.
// Os arquivos e downloads são da biblioteca de imagens (services::ImageLibrary,
// regra R4). `pixmap()` nunca bloqueia na rede.
//
// Dois modos:
//   - Assíncrono (sem biblioteca): o pedido sai por imageRequested e a imagem
//     já decodificada volta por deliverImage. Disco, banco, rede e
//     decodificação ficam fora da thread da janela (ImageThread, no app).
//   - Síncrono (com biblioteca): lê e decodifica na hora (testes).
class ImageCache : public QObject
{
    Q_OBJECT

public:
    enum class State { Ready, Loading, Unavailable };

    explicit ImageCache(QObject *parent = nullptr);
    explicit ImageCache(services::ImageLibrary *library, QObject *parent = nullptr);

    // `baseUrl` é a URL da carta sem qualidade/extensão (formato TCGdex).
    QPixmap pixmap(const QString &baseUrl, State *state = nullptr);
    // Símbolo da coleção (`CardSet::symbolUrl`), para a lista de coleções.
    // Também os símbolos de mana e de tipo de carta (Magic, SVG).
    QPixmap setSymbol(const QString &symbolUrl, State *state = nullptr);

    // Decodifica um arquivo da biblioteca (WebP, PNG, SVG). Pode ser chamada
    // de qualquer thread; arquivo vazio ou inválido devolve imagem nula.
    static QImage decodeFile(const QString &file);
    // O mesmo para os bytes de uma imagem do pacote do instalador.
    static QImage decodeBytes(const QByteArray &bytes);

public slots:
    // Modo assíncrono: resposta a imageRequested. Imagem nula = indisponível.
    void deliverImage(const QString &baseUrl, const QString &quality, const QImage &image);
    // Esquece as imagens marcadas como indisponíveis (catálogo recarregado:
    // pode ter chegado imagem nova, ex.: pacote do Pocket instalado).
    void clearUnavailable();

signals:
    void imageReady(const QString &baseUrl);
    void setSymbolReady(const QString &symbolUrl);
    // Símbolos que chegaram nos últimos instantes, juntos: para quem refaz
    // ícones (centenas de símbolos chegam de uma vez ao abrir a biblioteca)
    void setSymbolsReady(const QStringList &symbolUrls);
    // Modo assíncrono: imagem que ainda não está na memória (um pedido por
    // imagem até a resposta)
    void imageRequested(const QString &baseUrl, const QString &quality);

private:
    QPixmap load(const QString &baseUrl, const QString &quality, State *state);
    void notifyReady(const QString &baseUrl, const QString &quality);

    services::ImageLibrary *m_library = nullptr;
    QCache<QString, QPixmap> m_memory;
    QSet<QString> m_requested;   // pedidos sem resposta (modo assíncrono)
    QSet<QString> m_unavailable; // respostas sem imagem (modo assíncrono)
    QStringList m_readySymbols;  // símbolos a avisar em setSymbolsReady
    QTimer m_symbolFlush;
};

} // namespace vx::ui
