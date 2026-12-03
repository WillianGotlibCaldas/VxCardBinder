#include "game_services.h"
#include "main_window.h"
#include "sources_page.h"

#include "catalog_sources/mtgjson_client.h"
#include "catalog_sources/scryfall_client.h"
#include "services/image_library.h"
#include "services/magic_catalog_sync.h"
#include "services/mtgjson_import_service.h"
#include "storage/catalog_repository.h"
#include "storage/image_repository.h"

#include <QCoreApplication>
#include <QTimer>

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

class MagicServices final : public GameServices
{
public:
    explicit MagicServices(const LibraryResources &resources)
        : m_resources(resources)
        , m_sources(resources.catalog, resources.imageRecords)
        , m_scryfall(resources.network)
        , m_sync(&m_scryfall, resources.catalog)
        , m_mtgjson(resources.network)
        , m_mtgjsonImport(&m_mtgjson, resources.catalog)
    {
        resources.catalog->setLanguagePriority(
            {kScryfallPortuguese, vx::services::MtgjsonImportService::kLanguage, kDefaultLanguage});
        resources.catalog->setNormalOnlyLanguages({});
    }

    const SourcesDescription *sources() const override { return &m_sources; }
    vx::domain::Game game() const override { return vx::domain::Game::Magic; }

    void attach(MainWindow *window) override
    {
        using namespace vx::services;
        QObject::connect(&m_sync, &MagicCatalogSync::catalogChanged, window, &MainWindow::reloadCatalog);
        QObject::connect(&m_sync, &MagicCatalogSync::statusChanged, window, &MainWindow::showStatus);
        QObject::connect(&m_mtgjsonImport, &MtgjsonImportService::catalogChanged, window, &MainWindow::reloadCatalog);
        QObject::connect(&m_mtgjsonImport, &MtgjsonImportService::statusChanged, window, &MainWindow::showStatus);

        // Ordem: Scryfall -> MTGJSON (português que falta) -> imagens em segundo plano.
        // As cartas visíveis têm imagem a qualquer momento.
        QObject::connect(&m_sync, &MagicCatalogSync::finished, &m_mtgjsonImport, &MtgjsonImportService::start);
        QObject::connect(&m_mtgjsonImport, &MtgjsonImportService::finished, m_resources.imageLibrary,
                         &ImageLibrary::startBackground);

        SourcesPage *sourcesPage = window->sourcesPage();
        QObject::connect(sourcesPage, &SourcesPage::updateRequested, &m_sync, &MagicCatalogSync::start);
        QObject::connect(&m_mtgjsonImport, &MtgjsonImportService::finished, sourcesPage,
                         [sourcesPage] { sourcesPage->setUpdating(false); });
        sourcesPage->setUpdating(true);
        QTimer::singleShot(0, &m_sync, &MagicCatalogSync::start);
    }

private:
    LibraryResources m_resources;
    MagicSources m_sources;
    vx::catalog_sources::ScryfallClient m_scryfall;
    vx::services::MagicCatalogSync m_sync;
    vx::catalog_sources::MtgjsonClient m_mtgjson;
    vx::services::MtgjsonImportService m_mtgjsonImport;
};

} // namespace

std::unique_ptr<GameServices> createMagicServices(const LibraryResources &resources)
{
    return std::make_unique<MagicServices>(resources);
}
