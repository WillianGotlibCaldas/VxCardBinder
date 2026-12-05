#include "services/image_library.h"

#include "storage/catalog_repository.h"
#include "storage/image_pack.h"

#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QTimeZone>
#include <QUrl>

Q_LOGGING_CATEGORY(lcImages, "vx.images")

namespace vx::services {

namespace {

constexpr int kMaxParallelVisible = 6;
constexpr int kMaxParallelBackground = 2;
constexpr int kBackgroundPauseMs = 300;
constexpr int kUnavailableRetryDays = 30;
constexpr int kStatusEvery = 50;
constexpr int kMinBackoffMs = 5'000;
constexpr int kMaxBackoffMs = 120'000;

const QString kTcgdexHost = QStringLiteral("assets.tcgdex.net");
// pokemontcg.io: só PNG; pequena em <base>.png, grande em <base>_hires.png
const QString kPokemonTcgHost = QStringLiteral("images.pokemontcg.io");
// Servidor das coleções novas do pokemontcg.io: PNG em <base>/small e <base>/large
const QString kScrydexHost = QStringLiteral("images.scrydex.com");

bool isPokemonTcgImage(const QUrl &url)
{
    return url.host() == kPokemonTcgHost || url.host() == kScrydexHost;
}

// Scryfall (Magic): JPG; base https://cards.scryfall.io/front/8/4/<uuid>,
// pequena em /normal/front/...jpg e grande em /large/front/...jpg
const QString kScryfallHost = QStringLiteral("cards.scryfall.io");
const QString kStatusOk = QStringLiteral("ok");
const QString kStatusUnavailable = QStringLiteral("unavailable");

bool isCardQuality(const QString &quality)
{
    return quality == u"low" || quality == u"high";
}

// Confere a assinatura do arquivo, sem depender do módulo de imagens do Qt
bool looksLikeImage(const QByteArray &bytes)
{
    if (bytes.size() < 12)
        return false;
    if (bytes.startsWith("RIFF") && bytes.mid(8, 4) == "WEBP")
        return true;
    if (bytes.startsWith("\x89PNG"))
        return true;
    if (bytes.startsWith("\xFF\xD8"))
        return true;
    // SVG (símbolos de Magic): começa com <svg, ou com cabeçalho XML/comentário
    // seguido de <svg (uma página HTML de erro não passa)
    const QByteArray head = bytes.left(1024).trimmed();
    return head.startsWith("<svg")
           || ((head.startsWith("<?xml") || head.startsWith("<!--")) && head.contains("<svg"));
}

// Arquivo já em SVG (símbolos de coleção, mana e tipos de carta de Magic):
// baixado como está, sem qualidade nem extensão a acrescentar
bool isSvgUrl(const QString &baseUrl)
{
    return QUrl(baseUrl).path().endsWith(QLatin1String(".svg"), Qt::CaseInsensitive);
}

// Imagem de pacote instalado na biblioteca (ex.: pacote do TCG Pocket):
// o arquivo é colocado na pasta por quem instala o pacote, nunca baixado aqui
bool isPackUrl(const QString &baseUrl)
{
    return baseUrl.startsWith(u"vxpack:");
}

QStringList pathSegments(const QString &baseUrl)
{
    QString path = QUrl(baseUrl).path();
    path.remove(QStringLiteral(".."));
    return path.split(u'/', Qt::SkipEmptyParts);
}

} // namespace

ImageLibrary::ImageLibrary(QNetworkAccessManager *network,
                           storage::ImageRepository *images,
                           storage::CatalogRepository *catalog,
                           QString libraryDir,
                           QString fallbackLanguage,
                           QObject *parent)
    : QObject(parent)
    , m_network(network)
    , m_images(images)
    , m_catalog(catalog)
    , m_libraryDir(std::move(libraryDir))
    , m_fallbackLanguage(std::move(fallbackLanguage))
{
    for (const storage::ImageRecord &record : m_images->loadAll())
        m_records.insert(recordKey(record.sourceUrl, record.quality), record);

    m_pauseTimer.setSingleShot(true);
    m_maxParallelBackground = kMaxParallelBackground;
    m_backgroundPauseMs = kBackgroundPauseMs;
    m_pauseTimer.setInterval(m_backgroundPauseMs);
    connect(&m_pauseTimer, &QTimer::timeout, this, &ImageLibrary::pump);
}

QByteArray ImageLibrary::packedImage(const QString &baseUrl, const QString &quality) const
{
    return m_pack ? m_pack->read(baseUrl, quality) : QByteArray();
}

void ImageLibrary::setBackgroundPace(int parallel, int pauseMs)
{
    m_maxParallelBackground = qMax(1, parallel);
    m_backgroundPauseMs = qMax(0, pauseMs);
    m_pauseTimer.setInterval(m_backgroundPauseMs);
}

QString ImageLibrary::recordKey(const QString &baseUrl, const QString &quality)
{
    return quality + u'|' + baseUrl;
}

QString ImageLibrary::relativePathFor(const QString &baseUrl, const QString &quality, const QString &extension)
{
    const QUrl url(baseUrl);
    const QString path = pathSegments(baseUrl).join(u'/');
    if (url.host() == kPokemonTcgHost) {
        // pokemontcg/coleção/número/qualidade.png (sempre PNG, em inglês)
        return QStringLiteral("pokemontcg/") + path + u'/' + quality + QStringLiteral(".png");
    }
    if (url.host() == kScrydexHost) {
        // scrydex/pokemon/coleção-número/qualidade.png
        return QStringLiteral("scrydex/") + path + u'/' + quality + QStringLiteral(".png");
    }
    if (url.host() == kScryfallHost) {
        // scryfall/front/8/4/<uuid>/qualidade.jpg (o uuid já é da impressão no idioma)
        return QStringLiteral("scryfall/") + path + u'/' + quality + QStringLiteral(".jpg");
    }
    if (isSvgUrl(baseUrl)) {
        // symbols/servidor/caminho.svg (ex.: symbols/svgs.scryfall.io/sets/dmu.svg)
        return QStringLiteral("symbols/") + url.host() + u'/' + path;
    }
    const QString source = url.host() == kTcgdexHost ? QStringLiteral("tcgdex") : url.host();
    // Cartas: fonte/idioma/série/coleção/número/qualidade.webp
    // Coleções: sets/fonte/idioma/série/coleção/logo.webp
    if (isCardQuality(quality))
        return source + u'/' + path + u'/' + quality + u'.' + extension;
    return QStringLiteral("sets/") + source + u'/' + path + u'.' + extension;
}

QString ImageLibrary::downloadUrlFor(const QString &baseUrl, const QString &quality, const QString &extension)
{
    const QString host = QUrl(baseUrl).host();
    if (host == kPokemonTcgHost)
        return baseUrl + (quality == u"high" ? QStringLiteral("_hires.png") : QStringLiteral(".png"));
    if (host == kScrydexHost)
        return baseUrl + (quality == u"high" ? QStringLiteral("/large") : QStringLiteral("/small"));
    if (isSvgUrl(baseUrl))
        return baseUrl;
    if (host == kScryfallHost) {
        QUrl url(baseUrl);
        url.setPath((quality == u"high" ? QStringLiteral("/large") : QStringLiteral("/normal")) + url.path()
                    + QStringLiteral(".jpg"));
        return url.toString();
    }
    if (isCardQuality(quality))
        return baseUrl + u'/' + quality + u'.' + extension;
    return baseUrl + u'.' + extension;
}

QString ImageLibrary::fallbackUrl(const QString &baseUrl, const QString &fallbackLanguage)
{
    if (fallbackLanguage.isEmpty())
        return {};
    QUrl url(baseUrl);
    if (url.host() != kTcgdexHost)
        return {};
    // O primeiro trecho do caminho é o idioma: /pt/xy/xy6/1
    QStringList segments = url.path().split(u'/', Qt::SkipEmptyParts);
    if (segments.size() < 2 || segments.first() == fallbackLanguage || segments.first() == u"univ")
        return {};
    segments.first() = fallbackLanguage;
    url.setPath(u'/' + segments.join(u'/'));
    return url.toString();
}

bool ImageLibrary::adoptLegacyCache(const QString &legacyDir, const QString &libraryDir)
{
    // O cache antigo espelhava o caminho da URL do TCGdex: pt/xy/xy6/1/low.webp
    const QString target = libraryDir + QStringLiteral("/tcgdex");
    if (!QFileInfo::exists(legacyDir) || QFileInfo::exists(target))
        return false;
    QDir().mkpath(libraryDir);
    return QDir().rename(legacyDir, target);
}

storage::ImageRecord ImageLibrary::makeRecord(const QString &baseUrl, const QString &quality) const
{
    storage::ImageRecord record;
    record.sourceUrl = baseUrl;
    record.quality = quality;
    record.filePath = relativePathFor(baseUrl, quality);
    const QStringList segments = pathSegments(baseUrl);
    if (isPokemonTcgImage(QUrl(baseUrl))) {
        // Em inglês. Dono: carta do pokemontcg.io ("sm75-1", "me55c-4")
        record.language = QStringLiteral("en");
        record.ownerType = QStringLiteral("card");
        if (QUrl(baseUrl).host() == kScrydexHost && !segments.isEmpty())
            record.ownerId = segments.last();
        else if (segments.size() >= 2)
            record.ownerId = segments.at(segments.size() - 2) + u'-' + segments.last();
        return record;
    }
    if (isSvgUrl(baseUrl)) {
        // Símbolo: de coleção (quality "symbol") ou de mana/tipo de carta
        record.ownerType = isCardQuality(quality) ? QStringLiteral("card") : QStringLiteral("set");
        if (!segments.isEmpty())
            record.ownerId = segments.last().section(u'.', 0, 0);
        return record;
    }
    if (QUrl(baseUrl).host() == kScryfallHost) {
        // Dono: a impressão da Scryfall (uuid); o idioma fica no catálogo
        record.ownerType = QStringLiteral("card");
        if (!segments.isEmpty())
            record.ownerId = segments.last();
        return record;
    }
    if (!segments.isEmpty())
        record.language = segments.first();
    if (isCardQuality(quality)) {
        // idioma/série/coleção/número -> carta "coleção-número"
        record.ownerType = QStringLiteral("card");
        if (segments.size() >= 4)
            record.ownerId = segments.at(segments.size() - 2) + u'-' + segments.last();
    } else {
        // idioma/série/coleção/logo -> coleção
        record.ownerType = QStringLiteral("set");
        if (segments.size() >= 2)
            record.ownerId = segments.at(segments.size() - 2);
    }
    return record;
}

bool ImageLibrary::isKnownUnavailable(const QString &key) const
{
    const auto it = m_records.constFind(key);
    if (it == m_records.cend() || it->status != kStatusUnavailable)
        return false;
    // Depois de um tempo, tenta de novo: a fonte pode ter publicado a imagem
    return it->fetchedAt.isValid()
        && it->fetchedAt > QDateTime::currentDateTimeUtc().addDays(-kUnavailableRetryDays);
}

QString ImageLibrary::fileFor(const QString &baseUrl, const QString &quality, State *state)
{
    auto setState = [state](State value) {
        if (state)
            *state = value;
    };
    if (baseUrl.isEmpty()) {
        setState(State::Unavailable);
        return {};
    }

    const QString key = recordKey(baseUrl, quality);
    const auto it = m_records.constFind(key);
    if (it != m_records.cend() && it->status == kStatusOk) {
        const QString file = m_libraryDir + u'/' + it->filePath;
        if (QFileInfo::exists(file)) {
            setState(State::Ready);
            return file;
        }
        m_records.remove(key); // arquivo sumiu da pasta: baixa de novo (R4)
    }
    if (isKnownUnavailable(key)) {
        setState(State::Unavailable);
        return {};
    }

    // Arquivo já na pasta mas sem registro (cache antigo): registra agora
    storage::ImageRecord record = makeRecord(baseUrl, quality);
    const QFileInfo existing(m_libraryDir + u'/' + record.filePath);
    if (existing.exists() && existing.size() > 0) {
        record.bytes = existing.size();
        record.status = kStatusOk;
        record.fetchedAt = QDateTime::currentDateTimeUtc();
        m_images->upsert(record);
        m_records.insert(key, record);
        setState(State::Ready);
        return existing.absoluteFilePath();
    }
    if (isPackUrl(baseUrl)) {
        // Pacote ainda não instalado: sem imagem por enquanto, sem marcar
        // como indisponível (aparece assim que o pacote for instalado)
        setState(State::Unavailable);
        return {};
    }
    if (m_pack && m_pack->contains(baseUrl, quality)) {
        // No pacote do instalador: quem exibe lê com packedImage
        setState(State::Unavailable);
        return {};
    }

    enqueue(baseUrl, quality, true);
    setState(State::Loading);
    return {};
}

void ImageLibrary::enqueue(const QString &baseUrl, const QString &quality, bool visible)
{
    const QString key = recordKey(baseUrl, quality);
    if (m_pending.contains(key)) {
        if (!visible)
            return;
        // Voltou a ficar visível: vai para o topo da pilha de visíveis.
        // Se não está em nenhuma fila, já está em andamento: nada a fazer.
        auto sameKey = [&](const Request &r) { return r.baseUrl == baseUrl && r.quality == quality; };
        const qsizetype queued = m_visible.removeIf(sameKey) + m_background.removeIf(sameKey);
        if (queued > 0) {
            m_visible.append({baseUrl, quality, false});
            pump();
        }
        return;
    }
    m_pending.insert(key);
    if (visible)
        m_visible.append({baseUrl, quality, false});
    else
        m_background.append({baseUrl, quality, false});
    pump();
}

void ImageLibrary::pump()
{
    while (m_inFlight < kMaxParallelVisible && !m_visible.isEmpty())
        start(m_visible.takeLast(), false);

    if (!m_backgroundEnabled || !m_visible.isEmpty())
        return;
    if (m_backgroundInFlight >= m_maxParallelBackground || m_pauseTimer.isActive())
        return;
    if (m_background.isEmpty())
        refillBackground();
    if (m_background.isEmpty())
        return;

    start(m_background.takeFirst(), true);
    m_pauseTimer.start(m_backgroundPauseMs); // intervalo explícito: a espera por 429/503 muda o do timer
}

void ImageLibrary::start(const Request &request, bool background)
{
    ++m_inFlight;
    if (background)
        ++m_backgroundInFlight;
    const QString source = request.useFallback ? fallbackUrl(request.baseUrl, m_fallbackLanguage) : request.baseUrl;

    const QString extension = request.usePng ? QStringLiteral("png") : QStringLiteral("webp");
    QNetworkRequest networkRequest(QUrl(downloadUrlFor(source, request.quality, extension)));
    networkRequest.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("VxCardBinder"));
    networkRequest.setTransferTimeout(30'000);
    QNetworkReply *reply = m_network->get(networkRequest);

    connect(reply, &QNetworkReply::finished, this, [this, reply, request, background] {
        reply->deleteLater();
        --m_inFlight;
        if (background)
            --m_backgroundInFlight;

        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 429 || status == 503) {
            // Fonte pediu para desacelerar: não marca como indisponível;
            // volta para a fila e o segundo plano pausa (regra R3)
            m_backoffMs = qBound(kMinBackoffMs, m_backoffMs * 2, kMaxBackoffMs);
            qCInfo(lcImages) << "fonte sobrecarregada; aguardando" << m_backoffMs << "ms";
            QTimer::singleShot(m_backoffMs, this, [this, request, background] {
                if (background)
                    m_background.prepend(request);
                else
                    m_visible.prepend(request); // fim da pilha: sai por último
                pump();
            });
            m_pauseTimer.start(m_backoffMs);
            return;
        }
        m_backoffMs = 0;

        const QByteArray bytes = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();
        const bool ok = looksLikeImage(bytes);
        if (!ok && !isCardQuality(request.quality) && !request.usePng && !isSvgUrl(request.baseUrl)) {
            // Alguns logos e símbolos de coleção só existem em PNG
            Request retry = request;
            retry.usePng = true;
            start(retry, background);
            return;
        }
        if (!ok && !request.useFallback && !fallbackUrl(request.baseUrl, m_fallbackLanguage).isEmpty()) {
            // Regra R1: imagem que não abre no idioma original vem do idioma de reserva
            Request retry = request;
            retry.useFallback = true;
            retry.usePng = false;
            start(retry, background);
            return;
        }
        finish(request, bytes, ok);
    });
}

void ImageLibrary::finish(const Request &request, const QByteArray &bytes, bool ok)
{
    storage::ImageRecord record = makeRecord(request.baseUrl, request.quality);
    record.fetchedAt = QDateTime::currentDateTimeUtc();
    if (request.usePng)
        record.filePath = relativePathFor(request.baseUrl, request.quality, QStringLiteral("png"));
    if (ok) {
        const QString file = m_libraryDir + u'/' + record.filePath;
        QDir().mkpath(QFileInfo(file).absolutePath());
        QSaveFile out(file);
        if (out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit()) {
            record.status = kStatusOk;
            record.bytes = bytes.size();
        } else {
            qCWarning(lcImages) << "falha ao gravar" << file;
            record.status = kStatusUnavailable;
        }
    } else {
        record.status = kStatusUnavailable;
    }
    if (!m_images->upsert(record))
        qCWarning(lcImages) << "falha ao registrar imagem" << m_images->lastError();

    const QString key = recordKey(request.baseUrl, request.quality);
    m_records.insert(key, record);
    m_pending.remove(key);
    emit imageReady(request.baseUrl, request.quality);

    if (++m_downloadedTotal % kStatusEvery == 0 && m_backgroundEnabled) {
        emit statusChanged(tr("Biblioteca de imagens: %1 baixadas nesta sessão, %2 na fila")
                               .arg(m_downloadedTotal)
                               .arg(m_background.size()));
    }
    pump();
}

void ImageLibrary::startBackground()
{
    m_backgroundEnabled = true;
    // Nova rodada (abertura ou "Atualizar"): fila vazia é montada de novo,
    // com as imagens que chegaram ao catálogo desde a última vez
    if (m_background.isEmpty())
        m_backgroundLoaded = false;
    pump();
}

void ImageLibrary::refillBackground()
{
    if (m_backgroundLoaded)
        return;
    m_backgroundLoaded = true;

    auto add = [this](const QString &baseUrl, const QString &quality) {
        if (baseUrl.isEmpty())
            return;
        const QString key = recordKey(baseUrl, quality);
        const auto it = m_records.constFind(key);
        if (m_pending.contains(key) || (it != m_records.cend() && it->status == kStatusOk) || isKnownUnavailable(key))
            return;
        if (m_pack && m_pack->contains(baseUrl, quality))
            return; // já veio no instalador
        // Arquivo já presente sem registro: registra sem baixar
        storage::ImageRecord record = makeRecord(baseUrl, quality);
        const QFileInfo existing(m_libraryDir + u'/' + record.filePath);
        if (existing.exists() && existing.size() > 0) {
            record.bytes = existing.size();
            record.status = kStatusOk;
            record.fetchedAt = QDateTime::currentDateTimeUtc();
            m_images->upsert(record);
            m_records.insert(key, record);
            return;
        }
        if (isPackUrl(baseUrl))
            return; // vem do pacote, não da rede
        m_pending.insert(key);
        m_background.append({baseUrl, quality, false});
    };

    // Coleções primeiro (poucas), depois as cartas na ordem do catálogo
    for (const domain::CardSet &set : m_catalog->loadDisplaySets()) {
        add(set.logoUrl, QStringLiteral("logo"));
        add(set.symbolUrl, QStringLiteral("symbol"));
    }
    for (const domain::CatalogEntry &entry : m_catalog->loadCatalog())
        add(entry.card.imageUrl, QStringLiteral("low"));

    emit statusChanged(m_background.isEmpty()
                           ? tr("Biblioteca de imagens completa.")
                           : tr("Biblioteca de imagens: %1 imagens na fila de segundo plano").arg(m_background.size()));
}

} // namespace vx::services
