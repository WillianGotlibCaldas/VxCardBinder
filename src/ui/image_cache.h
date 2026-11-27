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
// Se o download falha, tenta a mesma imagem no idioma de reserva (regra R1).
class ImageCache : public QObject
{
    Q_OBJECT

public:
    enum class State { Ready, Loading, Unavailable };

    ImageCache(QNetworkAccessManager *network, QString cacheDir, QString fallbackLanguage = {},
               QObject *parent = nullptr);

    // "https://.../pt/xy/xy6/1" -> "https://.../en/xy/xy6/1"; vazio se não houver troca.
    static QString fallbackUrl(const QString &baseUrl, const QString &fallbackLanguage);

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
    QString m_fallbackLanguage;
    QSet<QString> m_usingFallback; // já falhou no idioma original
    QCache<QString, QPixmap> m_memory;
    QStringList m_queue; // pilha: o pedido mais recente (visível agora) vai primeiro
    QSet<QString> m_pending;
    QSet<QString> m_failed;
    int m_inFlight = 0;
};

} // namespace vx::ui
