#pragma once

#include "storage/image_repository.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>

class QNetworkAccessManager;

namespace vx::storage {
class CatalogRepository;
class ImagePack;
}

namespace vx::services {

// Biblioteca de imagens (regra R4): arquivos em disco, registrados na tabela
// `images`. Não é cache: nada é apagado automaticamente.
//   - Quem está na tela pede pela imagem (fileFor) e ela vem primeiro.
//   - Em segundo plano, devagar, baixa as imagens que faltam (regra R3).
//   - Imagem que não abre no idioma original vem do idioma de reserva (R1).
class ImageLibrary : public QObject
{
    Q_OBJECT

public:
    enum class State { Ready, Loading, Unavailable };

    ImageLibrary(QNetworkAccessManager *network,
                 storage::ImageRepository *images,
                 storage::CatalogRepository *catalog,
                 QString libraryDir,
                 QString fallbackLanguage,
                 QObject *parent = nullptr);

    // Caminho absoluto do arquivo, se já estiver na biblioteca. Se não estiver,
    // agenda o download com prioridade e devolve vazio com State::Loading.
    QString fileFor(const QString &baseUrl, const QString &quality, State *state = nullptr);

    QString libraryDir() const { return m_libraryDir; }

    // Pacote de imagens do instalador (pode não haver). O que está nele nunca
    // é baixado; quem exibe pede primeiro packedImage.
    void setImagePack(const storage::ImagePack *pack) { m_pack = pack; }
    // Bytes da imagem no pacote (WebP, PNG ou SVG); vazio se não estiver lá.
    QByteArray packedImage(const QString &baseUrl, const QString &quality) const;

    // Ritmo do download em segundo plano: downloads simultâneos e pausa entre
    // eles (padrão: 2 e 300 ms, regra R3). A ferramenta da semente acelera.
    void setBackgroundPace(int parallel, int pauseMs);
    // Rodada de segundo plano montada, fila vazia e nada em andamento
    bool backgroundDone() const
    {
        return m_backgroundLoaded && m_background.isEmpty() && m_visible.isEmpty() && m_inFlight == 0;
    }

    // Copia a pasta de cache antiga (images/) para a biblioteca, uma vez.
    static bool adoptLegacyCache(const QString &legacyDir, const QString &libraryDir);

    // Regras de nome e URL. Públicas para teste.
    static QString relativePathFor(const QString &baseUrl, const QString &quality,
                                   const QString &extension = QStringLiteral("webp"));
    static QString downloadUrlFor(const QString &baseUrl, const QString &quality,
                                  const QString &extension = QStringLiteral("webp"));
    static QString fallbackUrl(const QString &baseUrl, const QString &fallbackLanguage);

public slots:
    void startBackground();

signals:
    void imageReady(const QString &baseUrl, const QString &quality);
    void statusChanged(const QString &message);

private:
    struct Request
    {
        QString baseUrl;
        QString quality;
        bool useFallback = false; // idioma de reserva (regra R1)
        bool usePng = false;      // logos/símbolos que só existem em PNG
    };

    static QString recordKey(const QString &baseUrl, const QString &quality);
    bool isKnownUnavailable(const QString &key) const;
    void enqueue(const QString &baseUrl, const QString &quality, bool visible);
    void pump();
    void start(const Request &request, bool background);
    void finish(const Request &request, const QByteArray &bytes, bool ok);
    void refillBackground();
    storage::ImageRecord makeRecord(const QString &baseUrl, const QString &quality) const;

    QNetworkAccessManager *m_network;
    storage::ImageRepository *m_images;
    storage::CatalogRepository *m_catalog;
    QString m_libraryDir;
    QString m_fallbackLanguage;
    const storage::ImagePack *m_pack = nullptr;
    int m_maxParallelBackground = 2;
    int m_backgroundPauseMs = 300;

    QHash<QString, storage::ImageRecord> m_records;
    QList<Request> m_visible;    // pilha: o pedido mais recente primeiro
    QList<Request> m_background; // fila
    QSet<QString> m_pending;     // na fila ou em andamento
    int m_inFlight = 0;
    int m_backgroundInFlight = 0;
    bool m_backgroundEnabled = false;
    bool m_backgroundLoaded = false;
    int m_downloadedTotal = 0;
    int m_backoffMs = 0; // espera quando a fonte responde 429/503
    QTimer m_pauseTimer;
};

} // namespace vx::services
