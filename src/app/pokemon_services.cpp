#include "game_services.h"
#include "sources_page.h"

#include "catalog_sources/pocket_database_client.h"
#include "catalog_sources/pokemon_tcg_data_client.h"
#include "catalog_sources/tcgdex_client.h"
#include "foundation/app_paths.h"
#include "services/card_detail_collector.h"
#include "services/catalog_sync_service.h"
#include "services/image_library.h"
#include "services/pocket_database_import_service.h"
#include "services/pocket_image_pack_service.h"
#include "services/pokemon_tcg_image_service.h"
#include "storage/catalog_repository.h"
#include "storage/image_repository.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

namespace {

// Regra R1 (docs/regras-catalogo.md): português primeiro, inglês como reserva.
//   pt-br       : TCGdex, TCG Pocket (com imagens)
//   pt-pocketdb : base comunitária do TCG Pocket (nomes em português; imagens
//                 em inglês do pacote da versão, só quando nenhuma outra existe)
//   pt          : TCGdex, TCG físico
//   en          : TCGdex, cartas, coleções e imagens que faltam
const QString kPocketDbLanguage = QStringLiteral("pt-pocketdb");

// Detalhe mais velho que isto é buscado de novo (CardDetailCollector::kStaleDays)
constexpr int kDetailStaleDays = 30;

QStringList tcgdexLanguages()
{
    return {QStringLiteral("pt-br"), QStringLiteral("pt"), QStringLiteral("en")};
}

QString tr(const char *text)
{
    return QCoreApplication::translate("PokemonSources", text);
}

// Fontes do Pokémon na página "Fontes de dados"
class PokemonSources final : public SourcesDescription
{
public:
    PokemonSources(vx::storage::CatalogRepository *catalog, vx::storage::ImageRepository *images)
        : m_catalog(catalog)
        , m_images(images)
    {
    }

    QString notice() const override
    {
        return tr("Pokémon e os nomes e imagens das cartas pertencem à Nintendo, Creatures Inc. e GAME FREAK. "
                  "O VxCardBinder não é afiliado a eles nem às fontes acima.");
    }

    QList<SourceRow> rows() const override
    {
        using Page = SourcesPage;
        const vx::storage::CatalogRepository::SourceStatistics stats = m_catalog->sourceStatistics();
        const QHash<QString, int> images = m_images->countCardImagesBySource();

        // Cartas, coleções e imagens já baixadas de um idioma do catálogo
        auto catalogCount = [&](const QString &language, const QString &imageKey) {
            QString text = tr("%1 cartas, %2 coleções")
                               .arg(Page::formatNumber(stats.cardsByLanguage.value(language)),
                                    Page::formatNumber(stats.setsByLanguage.value(language)));
            if (!imageKey.isEmpty())
                text += tr("\n%1 imagens baixadas").arg(Page::formatNumber(images.value(imageKey)));
            return text;
        };

        // Pacote de imagens do TCG Pocket: versão e quantidade instaladas
        const QJsonObject pack = QJsonDocument::fromJson(m_catalog->sourceDocument(
            QStringLiteral("pocketdb-images"), QStringLiteral("en"), QStringLiteral("installed"), {})).object();
        const QDateTime packDate = m_catalog->sourceDocumentFetchedAt(
            QStringLiteral("pocketdb-images"), QStringLiteral("en"), QStringLiteral("installed"), {});
        const QString packCount = pack.isEmpty()
            ? tr("Ainda não instalado")
            : tr("Versão %1, %2 imagens instaladas")
                  .arg(pack.value(u"tag").toString(), Page::formatNumber(pack.value(u"images").toInt()));

        const QString tcgdexUrl = QStringLiteral("https://tcgdex.dev");
        const QString pocketDbUrl = QStringLiteral("https://github.com/flibustier/pokemon-tcg-pocket-database");
        return {
            {QStringLiteral("1"), tr("TCGdex (pt-br)"), tcgdexUrl,
             tr("Cartas e coleções do TCG Pocket em português, com imagens."), QStringLiteral("MIT"),
             catalogCount(QStringLiteral("pt-br"), QStringLiteral("tcgdex/pt-br")),
             Page::formatFetchDate(stats.lastFetchByLanguage.value(QStringLiteral("pt-br")))},
            {QStringLiteral("2"), tr("Base comunitária do TCG Pocket"), pocketDbUrl,
             tr("Cartas, coleções e raridades do TCG Pocket em português, mais completa que o TCGdex."),
             QStringLiteral("MIT"), catalogCount(kPocketDbLanguage, {}),
             Page::formatFetchDate(stats.lastFetchByLanguage.value(kPocketDbLanguage))},
            {QStringLiteral("3"), tr("TCGdex (pt)"), tcgdexUrl,
             tr("Cartas e coleções do TCG físico em português, com imagens, detalhes e acabamentos."),
             QStringLiteral("MIT"), catalogCount(QStringLiteral("pt"), QStringLiteral("tcgdex/pt")),
             Page::formatFetchDate(stats.lastFetchByLanguage.value(QStringLiteral("pt")))},
            {QStringLiteral("4"), tr("TCGdex (en)"), tcgdexUrl,
             tr("Inglês, para o que falta em português. Também os preços do TCGplayer, usados para saber os "
                "acabamentos (B/F/RF) quando o TCGdex não os informa."),
             QStringLiteral("MIT"), catalogCount(QStringLiteral("en"), QStringLiteral("tcgdex/en")),
             Page::formatFetchDate(stats.lastFetchByLanguage.value(QStringLiteral("en")))},
            {QStringLiteral("5"), tr("pokemontcg.io"), QStringLiteral("https://github.com/PokemonTCG/pokemon-tcg-data"),
             tr("Imagens (em inglês) de cartas físicas que o TCGdex não tem."), tr("Sem licença declarada"),
             tr("%1 cartas ligadas\n%2 imagens baixadas")
                 .arg(Page::formatNumber(stats.extraImagesBySource.value(QStringLiteral("pokemontcg"))),
                      Page::formatNumber(images.value(QStringLiteral("pokemontcg/en"))
                                         + images.value(QStringLiteral("scrydex/en")))),
             Page::formatFetchDate(stats.lastDocumentBySource.value(QStringLiteral("pokemontcg")))},
            {QStringLiteral("6"), tr("Pacote de imagens do TCG Pocket"), pocketDbUrl + QStringLiteral("/releases"),
             tr("Imagens (em inglês) das cartas do TCG Pocket que nenhuma outra fonte tem. Baixado uma vez "
                "por versão da base comunitária."),
             QStringLiteral("MIT"), packCount,
             packDate.isValid() ? packDate.toLocalTime().toString(QStringLiteral("dd/MM/yyyy HH:mm"))
                                : QStringLiteral("—")},
        };
    }

    QStringList pending() const override
    {
        int setsToSync = 0;
        for (const QString &language : tcgdexLanguages())
            setsToSync += int(m_catalog->setsNeedingCardSync(language).size());
        const int detailsMissing = m_catalog->countCardsNeedingDetail(tcgdexLanguages(), kDetailStaleDays);
        const int withoutImage = m_catalog->countCardsWithoutAnyImage();

        QStringList lines;
        if (setsToSync > 0)
            lines << tr("• %1 coleções com cartas novas ou incompletas").arg(SourcesPage::formatNumber(setsToSync));
        if (detailsMissing > 0)
            lines << tr("• %1 cartas sem o detalhe completo (raridade, acabamentos, preços)")
                         .arg(SourcesPage::formatNumber(detailsMissing));
        if (withoutImage > 0)
            lines << tr("• %1 cartas sem imagem em nenhuma fonte").arg(SourcesPage::formatNumber(withoutImage));
        return lines;
    }

private:
    vx::storage::CatalogRepository *m_catalog;
    vx::storage::ImageRepository *m_images;
};

// Sequência de downloads do Pokémon, na thread de downloads:
// catálogo do TCGdex -> base do Pocket -> segundo plano (detalhes e imagens).
// As cartas visíveis são atendidas a qualquer momento.
class PokemonDownloads final : public DownloadPipeline
{
public:
    explicit PokemonDownloads(const LibraryResources &resources)
        : m_resources(resources)
        , m_tcgdex(resources.network)
        , m_sync(&m_tcgdex, resources.catalog, tcgdexLanguages())
        , m_pocketDb(resources.network, QStringLiteral("pt"), kPocketDbLanguage)
        , m_pocketImport(&m_pocketDb, resources.catalog)
        // Regras R2/R3: detalhe completo de cada carta, aos poucos
        , m_details(&m_tcgdex, resources.catalog, tcgdexLanguages())
        // Imagens do TCG Pocket: pacote da base comunitária, uma vez por versão
        , m_pocketImages(resources.network, resources.catalog, vx::foundation::imageLibraryDir(resources.info.id),
                         vx::foundation::libraryCacheDir(resources.info.id) + QStringLiteral("/downloads/pocketdb"))
        // Imagens de cartas físicas que o TCGdex não tem: pokemontcg.io (última reserva)
        , m_pokemonTcg(resources.network)
        , m_pokemonTcgImages(&m_pokemonTcg, resources.catalog)
    {
        using namespace vx::services;
        connect(&m_sync, &CatalogSyncService::catalogChanged, this, &DownloadPipeline::catalogChanged);
        connect(&m_sync, &CatalogSyncService::raritiesUpdated, this, &DownloadPipeline::raritiesUpdated);
        connect(&m_sync, &CatalogSyncService::raritiesChecked, this, &DownloadPipeline::raritiesChecked);
        forwardStatus(&m_sync, &CatalogSyncService::statusChanged, stages::catalog());
        connect(&m_pocketImport, &PocketDatabaseImportService::catalogChanged,
                this, &DownloadPipeline::catalogChanged);
        forwardStatus(&m_pocketImport, &PocketDatabaseImportService::statusChanged,
                      QStringLiteral("Base do TCG Pocket"));
        connect(&m_details, &CardDetailCollector::cardDetailsSaved, this, &DownloadPipeline::cardDetailsSaved);
        forwardStatus(&m_details, &CardDetailCollector::statusChanged, stages::details());
        forwardStatus(&m_pocketImages, &PocketImagePackService::statusChanged,
                      QStringLiteral("Imagens do TCG Pocket"));
        // Imagens novas na pasta: recarrega a grade para exibi-las
        connect(&m_pocketImages, &PocketImagePackService::imagesInstalled, this, &DownloadPipeline::catalogChanged);
        forwardStatus(&m_pokemonTcgImages, &PokemonTcgImageService::statusChanged, stages::extraImages());
        connect(&m_pokemonTcgImages, &PokemonTcgImageService::imagesFound, this, &DownloadPipeline::catalogChanged);
        connect(&m_pokemonTcgImages, &PokemonTcgImageService::setSymbolsFound,
                this, &DownloadPipeline::catalogChanged);

        connect(&m_sync, &CatalogSyncService::finished, &m_pocketImport, &PocketDatabaseImportService::start);
        connect(&m_pocketImport, &PocketDatabaseImportService::finished,
                &m_details, &CardDetailCollector::startBackground);
        connect(&m_pocketImport, &PocketDatabaseImportService::finished,
                m_resources.imageLibrary, &ImageLibrary::startBackground);
        connect(&m_pocketImport, &PocketDatabaseImportService::finished,
                &m_pocketImages, &PocketImagePackService::start);
        connect(&m_pocketImages, &PocketImagePackService::finished,
                &m_pokemonTcgImages, &PokemonTcgImageService::start);
        // "Atualizar" (Fontes de dados) roda a mesma sequência; o botão fica
        // desligado até a última etapa (pokemontcg.io) terminar
        connect(&m_pokemonTcgImages, &PokemonTcgImageService::finished, this, &DownloadPipeline::finished);
    }

    void start() override { m_sync.start(); }
    void prioritize(const QStringList &cardIds) override { m_details.prioritize(cardIds); }

private:
    LibraryResources m_resources;
    vx::catalog_sources::TcgdexClient m_tcgdex;
    vx::services::CatalogSyncService m_sync;
    vx::catalog_sources::PocketDatabaseClient m_pocketDb;
    vx::services::PocketDatabaseImportService m_pocketImport;
    vx::services::CardDetailCollector m_details;
    vx::services::PocketImagePackService m_pocketImages;
    vx::catalog_sources::PokemonTcgDataClient m_pokemonTcg;
    vx::services::PokemonTcgImageService m_pokemonTcgImages;
};

class PokemonServices final : public GameServices
{
public:
    bool hasSources() const override { return true; }
    std::unique_ptr<SourcesDescription> createSources(vx::storage::CatalogRepository *catalog,
                                                      vx::storage::ImageRepository *images) const override
    {
        return std::make_unique<PokemonSources>(catalog, images);
    }

    void configureCatalog(vx::storage::CatalogRepository *catalog) const override
    {
        catalog->setLanguagePriority(
            {QStringLiteral("pt-br"), kPocketDbLanguage, QStringLiteral("pt"), QStringLiteral("en")});
        // TCG Pocket é digital: só existe a versão básica (B)
        catalog->setNormalOnlyLanguages({kPocketDbLanguage});
    }

    std::unique_ptr<DownloadPipeline> createDownloads(const LibraryResources &resources) const override
    {
        return std::make_unique<PokemonDownloads>(resources);
    }
};

} // namespace

std::unique_ptr<GameServices> createPokemonServices(const LibraryResources &resources)
{
    Q_UNUSED(resources) // a janela e as threads montam as próprias partes
    return std::make_unique<PokemonServices>();
}
