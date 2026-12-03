#include "ui/image_cache.h"

#include "services/image_library.h"

#include <QPainter>
#include <QSvgRenderer>

namespace vx::ui {

namespace {

constexpr int kMemoryBudgetKb = 200 * 1024;
const QString kGridQuality = QStringLiteral("low");
const QString kSymbolQuality = QStringLiteral("symbol");

int costInKb(const QPixmap &pixmap)
{
    return qMax(1, pixmap.width() * pixmap.height() * pixmap.depth() / 8 / 1024);
}

// SVG desenhado com o maior lado em kSvgSize px, fundo transparente: nítido
// quando reduzido para ícone, sem depender do plugin de imagens do Qt
constexpr int kSvgSize = 128;

QPixmap renderSvg(const QString &file)
{
    QSvgRenderer renderer(file);
    if (!renderer.isValid())
        return {};
    QSizeF size = renderer.defaultSize();
    if (size.isEmpty())
        size = QSizeF(kSvgSize, kSvgSize);
    size.scale(kSvgSize, kSvgSize, Qt::KeepAspectRatio);
    QPixmap pixmap(size.toSize());
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    renderer.render(&painter);
    return pixmap;
}

} // namespace

ImageCache::ImageCache(services::ImageLibrary *library, QObject *parent)
    : QObject(parent)
    , m_library(library)
{
    m_memory.setMaxCost(kMemoryBudgetKb);
    connect(m_library, &services::ImageLibrary::imageReady, this,
            [this](const QString &baseUrl, const QString &quality) {
                if (quality == kGridQuality) {
                    m_memory.remove(baseUrl);
                    emit imageReady(baseUrl);
                } else if (quality == kSymbolQuality) {
                    m_memory.remove(kSymbolQuality + u'|' + baseUrl);
                    emit setSymbolReady(baseUrl);
                }
            });
}

QPixmap ImageCache::pixmap(const QString &baseUrl, State *state)
{
    return load(baseUrl, kGridQuality, state);
}

QPixmap ImageCache::setSymbol(const QString &symbolUrl, State *state)
{
    return load(symbolUrl, kSymbolQuality, state);
}

QPixmap ImageCache::load(const QString &baseUrl, const QString &quality, State *state)
{
    auto setState = [state](State value) {
        if (state)
            *state = value;
    };

    // Cartas usam a URL como chave; outras qualidades levam o prefixo
    const QString cacheKey = quality == kGridQuality ? baseUrl : quality + u'|' + baseUrl;
    if (const QPixmap *cached = m_memory.object(cacheKey)) {
        setState(State::Ready);
        return *cached;
    }

    services::ImageLibrary::State libraryState = services::ImageLibrary::State::Unavailable;
    const QString file = m_library->fileFor(baseUrl, quality, &libraryState);
    if (libraryState == services::ImageLibrary::State::Loading) {
        setState(State::Loading);
        return {};
    }

    QPixmap loaded;
    if (file.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive))
        loaded = renderSvg(file);
    else if (!file.isEmpty())
        loaded.load(file);
    if (loaded.isNull()) {
        setState(State::Unavailable);
        return {};
    }
    m_memory.insert(cacheKey, new QPixmap(loaded), costInKb(loaded));
    setState(State::Ready);
    return loaded;
}

} // namespace vx::ui
