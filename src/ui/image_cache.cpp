#include "ui/image_cache.h"

#include "services/image_library.h"

#include <QPainter>
#include <QSvgRenderer>

namespace vx::ui {

namespace {

constexpr int kMemoryBudgetKb = 200 * 1024;
constexpr int kSymbolBatchMs = 50;
const QString kGridQuality = QStringLiteral("low");
const QString kSymbolQuality = QStringLiteral("symbol");

int costInKb(const QPixmap &pixmap)
{
    return qMax(1, pixmap.width() * pixmap.height() * pixmap.depth() / 8 / 1024);
}

// SVG desenhado com o maior lado em kSvgSize px, fundo transparente: nítido
// quando reduzido para ícone, sem depender do plugin de imagens do Qt
constexpr int kSvgSize = 128;

// `source`: caminho do arquivo ou o próprio conteúdo SVG
template <typename Source>
QImage renderSvg(const Source &source)
{
    QSvgRenderer renderer(source);
    if (!renderer.isValid())
        return {};
    QSizeF size = renderer.defaultSize();
    if (size.isEmpty())
        size = QSizeF(kSvgSize, kSvgSize);
    size.scale(kSvgSize, kSvgSize, Qt::KeepAspectRatio);
    QImage image(size.toSize(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    renderer.render(&painter);
    return image;
}

// Cartas usam a URL como chave; outras qualidades levam o prefixo
QString cacheKeyFor(const QString &baseUrl, const QString &quality)
{
    return quality == kGridQuality ? baseUrl : quality + u'|' + baseUrl;
}

} // namespace

ImageCache::ImageCache(QObject *parent)
    : ImageCache(nullptr, parent)
{
}

ImageCache::ImageCache(services::ImageLibrary *library, QObject *parent)
    : QObject(parent)
    , m_library(library)
{
    m_memory.setMaxCost(kMemoryBudgetKb);
    m_symbolFlush.setSingleShot(true);
    m_symbolFlush.setInterval(kSymbolBatchMs);
    connect(&m_symbolFlush, &QTimer::timeout, this, [this] {
        emit setSymbolsReady(std::exchange(m_readySymbols, {}));
    });
    if (!m_library)
        return;
    connect(m_library, &services::ImageLibrary::imageReady, this,
            [this](const QString &baseUrl, const QString &quality) {
                m_memory.remove(cacheKeyFor(baseUrl, quality));
                notifyReady(baseUrl, quality);
            });
}

QImage ImageCache::decodeFile(const QString &file)
{
    if (file.isEmpty())
        return {};
    if (file.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive))
        return renderSvg(file);
    return QImage(file);
}

QImage ImageCache::decodeBytes(const QByteArray &bytes)
{
    if (bytes.isEmpty())
        return {};
    const QByteArray head = bytes.left(256).trimmed();
    if (head.startsWith("<svg") || head.startsWith("<?xml") || head.startsWith("<!--"))
        return renderSvg(bytes);
    return QImage::fromData(bytes);
}

QPixmap ImageCache::pixmap(const QString &baseUrl, State *state)
{
    return load(baseUrl, kGridQuality, state);
}

QPixmap ImageCache::setSymbol(const QString &symbolUrl, State *state)
{
    return load(symbolUrl, kSymbolQuality, state);
}

void ImageCache::notifyReady(const QString &baseUrl, const QString &quality)
{
    if (quality == kGridQuality) {
        emit imageReady(baseUrl);
    } else if (quality == kSymbolQuality) {
        emit setSymbolReady(baseUrl);
        m_readySymbols << baseUrl;
        if (!m_symbolFlush.isActive())
            m_symbolFlush.start();
    }
}

QPixmap ImageCache::load(const QString &baseUrl, const QString &quality, State *state)
{
    auto setState = [state](State value) {
        if (state)
            *state = value;
    };

    const QString cacheKey = cacheKeyFor(baseUrl, quality);
    if (const QPixmap *cached = m_memory.object(cacheKey)) {
        setState(State::Ready);
        return *cached;
    }

    if (!m_library) {
        // Assíncrono: a thread de imagens responde em deliverImage
        if (baseUrl.isEmpty() || m_unavailable.contains(cacheKey)) {
            setState(State::Unavailable);
            return {};
        }
        if (!m_requested.contains(cacheKey)) {
            m_requested.insert(cacheKey);
            emit imageRequested(baseUrl, quality);
        }
        setState(State::Loading);
        return {};
    }

    // Pacote do instalador primeiro; depois a biblioteca (que baixa o que falta)
    const QByteArray packed = m_library->packedImage(baseUrl, quality);
    QImage image;
    if (!packed.isEmpty()) {
        image = decodeBytes(packed);
    } else {
        services::ImageLibrary::State libraryState = services::ImageLibrary::State::Unavailable;
        const QString file = m_library->fileFor(baseUrl, quality, &libraryState);
        if (libraryState == services::ImageLibrary::State::Loading) {
            setState(State::Loading);
            return {};
        }
        image = decodeFile(file);
    }

    const QPixmap loaded = QPixmap::fromImage(image);
    if (loaded.isNull()) {
        setState(State::Unavailable);
        return {};
    }
    m_memory.insert(cacheKey, new QPixmap(loaded), costInKb(loaded));
    setState(State::Ready);
    return loaded;
}

void ImageCache::deliverImage(const QString &baseUrl, const QString &quality, const QImage &image)
{
    const QString cacheKey = cacheKeyFor(baseUrl, quality);
    m_requested.remove(cacheKey);
    if (image.isNull()) {
        m_unavailable.insert(cacheKey);
    } else {
        m_unavailable.remove(cacheKey);
        const QPixmap pixmap = QPixmap::fromImage(image);
        m_memory.insert(cacheKey, new QPixmap(pixmap), costInKb(pixmap));
    }
    notifyReady(baseUrl, quality);
}

void ImageCache::clearUnavailable()
{
    m_unavailable.clear();
}

} // namespace vx::ui
