#include "game_services.h"
#include "sources_page.h"

#include "catalog_sources/mtgjson_client.h"
#include "catalog_sources/scryfall_client.h"
#include "services/image_library.h"
#include "services/magic_catalog_sync.h"
#include "services/mtgjson_import_service.h"
#include "storage/catalog_repository.h"
#include "storage/image_repository.h"

#include <QCoreApplication>

namespace {

// Regra R1 (docs/regras-catalogo.md) para Magic: português primeiro, inglês como reserva.
//   pt         : Scryfall, impressões em português (com imagens)
//   pt-mtgjson : MTGJSON, nomes e tipos em português que a Scryfall não tem (sem imagens)
//   en         : Scryfall, impressão padrão (normalmente em inglês, com imagens)
const QString kScryfallPortuguese = QStringLiteral("pt");
const QString kDefaultLanguage = QStringLiteral("en");

QString tr(const char *text)
{
    return QCoreApplication::translate("MagicSources", text);
}

// Fontes de Magic na página "Fontes de dados"
class MagicSources final : public SourcesDescription
{
public:
    MagicSources(vx::storage::CatalogRepository *catalog, vx::storage::ImageRepository *images)
        : m_catalog(catalog)
        , m_images(images)
    {
    }

    QString notice() const override
    {
        return tr("Magic: The Gathering e os nomes e imagens das cartas pertencem à Wizards of the Coast. "
                  "Dados e imagens da Scryfall e do MTGJSON. O VxCardBinder não é afiliado a eles.");
    }

    QList<SourceRow> rows() const override
    {
        using Page = SourcesPage;
        const vx::storage::CatalogRepository::SourceStatistics stats = m_catalog->sourceStatistics();
        const QHash<QString, int> images = m_images->countCardImagesBySource();
        auto catalogCount = [&](const QString &language) {
            return tr("%1 cartas, %2 coleções")
                .arg(Page::formatNumber(stats.cardsByLanguage.value(language)),
                     Page::formatNumber(stats.setsByLanguage.value(language)));
        };
        const QString scryfallUrl = QStringLiteral("https://scryfall.com/docs/api");
        return {
            {QStringLiteral("1"), tr("Scryfall (pt)"), scryfallUrl,
             tr("Cartas impressas em português, com imagens, raridade, tipo e acabamentos."),
             tr("Uso livre, conforme as regras da Scryfall"), catalogCount(kScryfallPortuguese),
             Page::formatFetchDate(stats.lastFetchByLanguage.value(kScryfallPortuguese))},
            {QStringLiteral("2"), tr("MTGJSON (pt)"), QStringLiteral("https://mtgjson.com"),
             tr("Nomes e tipos em português das cartas que a Scryfall só tem em inglês, e nomes das "
                "coleções em português. Sem imagens."),
             QStringLiteral("MIT"), catalogCount(vx::services::MtgjsonImportService::kLanguage),
             Page::formatFetchDate(stats.lastDocumentBySource.value(QStringLiteral("mtgjson")))},
            {QStringLiteral("3"), tr("Scryfall (impressão padrão)"), scryfallUrl,
             tr("Todas as coleções físicas, normalmente em inglês, para o que falta em português."),
             tr("Uso livre, conforme as regras da Scryfall"),
             catalogCount(kDefaultLanguage) + tr("\n%1 imagens baixadas")
                                                  .arg(Page::formatNumber(images.value(QStringLiteral("scryfall/")))),
             Page::formatFetchDate(stats.lastFetchByLanguage.value(kDefaultLanguage))},
        };
    }

    QStringList pending() const override
    {
        QStringList lines;
        const int setsToSync = int(m_catalog->setsNeedingCardSync(kDefaultLanguage).size());
        if (setsToSync > 0)
            lines << tr("• %1 coleções com cartas novas ou incompletas").arg(SourcesPage::formatNumber(setsToSync));
        const int withoutImage = m_catalog->countCardsWithoutAnyImage();
        if (withoutImage > 0)
            lines << tr("• %1 cartas sem imagem em nenhuma fonte").arg(SourcesPage::formatNumber(withoutImage));
        return lines;
    }

private:
    vx::storage::CatalogRepository *m_catalog;
    vx::storage::ImageRepository *m_images;
};

// Sequência de downloads de Magic, na thread de downloads:
// Scryfall -> MTGJSON (português que falta) -> imagens em segundo plano.
// As cartas visíveis têm imagem a qualquer momento.
class MagicDownloads final : public DownloadPipeline
{
public:
    explicit MagicDownloads(const LibraryResources &resources)
        : m_scryfall(resources.network)
        , m_sync(&m_scryfall, resources.catalog)
        , m_mtgjson(resources.network)
        , m_mtgjsonImport(&m_mtgjson, resources.catalog)
    {
        using namespace vx::services;
        connect(&m_sync, &MagicCatalogSync::catalogChanged, this, &DownloadPipeline::catalogChanged);
        forwardStatus(&m_sync, &MagicCatalogSync::statusChanged, stages::catalog());
        connect(&m_mtgjsonImport, &MtgjsonImportService::catalogChanged, this, &DownloadPipeline::catalogChanged);
        forwardStatus(&m_mtgjsonImport, &MtgjsonImportService::statusChanged, stages::translations());

        connect(&m_sync, &MagicCatalogSync::finished, &m_mtgjsonImport, &MtgjsonImportService::start);
        connect(&m_mtgjsonImport, &MtgjsonImportService::finished, resources.imageLibrary,
                &ImageLibrary::startBackground);
        // "Atualizar" volta a ficar disponível quando o MTGJSON termina
        connect(&m_mtgjsonImport, &MtgjsonImportService::finished, this, &DownloadPipeline::finished);
    }

    void start() override { m_sync.start(); }

private:
    vx::catalog_sources::ScryfallClient m_scryfall;
    vx::services::MagicCatalogSync m_sync;
    vx::catalog_sources::MtgjsonClient m_mtgjson;
    vx::services::MtgjsonImportService m_mtgjsonImport;
};

class MagicServices final : public GameServices
{
public:
    bool hasSources() const override { return true; }
    std::unique_ptr<SourcesDescription> createSources(vx::storage::CatalogRepository *catalog,
                                                      vx::storage::ImageRepository *images) const override
    {
        return std::make_unique<MagicSources>(catalog, images);
    }
    vx::domain::Game game() const override { return vx::domain::Game::Magic; }

    void configureCatalog(vx::storage::CatalogRepository *catalog) const override
    {
        catalog->setLanguagePriority(
            {kScryfallPortuguese, vx::services::MtgjsonImportService::kLanguage, kDefaultLanguage});
        catalog->setNormalOnlyLanguages({});
    }

    std::unique_ptr<DownloadPipeline> createDownloads(const LibraryResources &resources) const override
    {
        return std::make_unique<MagicDownloads>(resources);
    }
};

} // namespace

std::unique_ptr<GameServices> createMagicServices(const LibraryResources &resources)
{
    Q_UNUSED(resources) // a janela e as threads montam as próprias partes
    return std::make_unique<MagicServices>();
}
