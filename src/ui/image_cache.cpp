#include "ui/image_cache.h"

#include "services/image_library.h"

namespace vx::ui {

namespace {

constexpr int kMemoryBudgetKb = 200 * 1024;
const QString kGridQuality = QStringLiteral("low");

int costInKb(const QPixmap &pixmap)
{
    return qMax(1, pixmap.width() * pixmap.height() * pixmap.depth() / 8 / 1024);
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
                }
            });
}

QPixmap ImageCache::pixmap(const QString &baseUrl, State *state)
{
    auto setState = [state](State value) {
        if (state)
            *state = value;
    };

    if (const QPixmap *cached = m_memory.object(baseUrl)) {
        setState(State::Ready);
        return *cached;
    }

    services::ImageLibrary::State libraryState = services::ImageLibrary::State::Unavailable;
    const QString file = m_library->fileFor(baseUrl, kGridQuality, &libraryState);
    if (libraryState == services::ImageLibrary::State::Loading) {
        setState(State::Loading);
        return {};
    }

    QPixmap loaded;
    if (file.isEmpty() || !loaded.load(file)) {
        setState(State::Unavailable);
        return {};
    }
    m_memory.insert(baseUrl, new QPixmap(loaded), costInKb(loaded));
    setState(State::Ready);
    return loaded;
}

} // namespace vx::ui
