#pragma once

#include <QCache>
#include <QObject>
#include <QPixmap>

namespace vx::services {
class ImageLibrary;
}

namespace vx::ui {

// Imagens das cartas já decodificadas, em memória, para a grade.
// Os arquivos e downloads são da biblioteca de imagens (services::ImageLibrary,
// regra R4). `pixmap()` nunca bloqueia na rede.
class ImageCache : public QObject
{
    Q_OBJECT

public:
    enum class State { Ready, Loading, Unavailable };

    explicit ImageCache(services::ImageLibrary *library, QObject *parent = nullptr);

    // `baseUrl` é a URL da carta sem qualidade/extensão (formato TCGdex).
    QPixmap pixmap(const QString &baseUrl, State *state = nullptr);

signals:
    void imageReady(const QString &baseUrl);

private:
    services::ImageLibrary *m_library;
    QCache<QString, QPixmap> m_memory;
};

} // namespace vx::ui
