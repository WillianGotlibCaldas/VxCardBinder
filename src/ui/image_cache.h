#pragma once

#include <QCache>
#include <QHash>
#include <QObject>
#include <QPixmap>
#include <QSet>
#include <QStringList>

class QNetworkAccessManager;

namespace vx::ui {

// Cache de imagens das cartas: memória -> disco -> download.
// `pixmap()` nunca bloqueia na rede: se a imagem não está pronta, agenda o
// download e retorna um QPixmap vazio. Quando chega, emite imageReady().
class ImageCache : public QObject
{
    Q_OBJECT

public:
    enum class State { Ready, Loading, Unavailable };

    ImageCache(QNetworkAccessManager *network, QString cacheDir, QObject *parent = nullptr);

    // `baseUrl` é a URL da carta sem qualidade/extensão (formato TCGdex).
    QPixmap pixmap(const QString &baseUrl, State *state = nullptr);

signals:
    void imageReady(const QString &baseUrl);

private:
    QString filePathFor(const QString &baseUrl) const;
    void enqueue(const QString &baseUrl);
    void pump();

    QNetworkAccessManager *m_network;
    QString m_cacheDir;
    QCache<QString, QPixmap> m_memory;
    QStringList m_queue; // pilha: o pedido mais recente (visível agora) vai primeiro
    QSet<QString> m_pending;
    QSet<QString> m_failed;
    int m_inFlight = 0;
};

} // namespace vx::ui
