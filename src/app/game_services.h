#pragma once

#include "download_pipeline.h"
#include "sources_page.h"

#include "domain/deck.h"
#include "foundation/libraries.h"

#include <QtGlobal>

#include <memory>

class QNetworkAccessManager;

namespace vx::services {
class ImageLibrary;
}
namespace vx::storage {
class CatalogRepository;
class ImageRepository;
}

// Partes de uma biblioteca aberta (base, rede, imagens) entregues ao módulo do
// jogo. As da janela pertencem a LibrarySession; as dos downloads, à
// DownloadThread (conexão própria à mesma base).
struct LibraryResources
{
    vx::foundation::LibraryInfo info;
    QNetworkAccessManager *network = nullptr;
    vx::storage::CatalogRepository *catalog = nullptr;
    vx::storage::ImageRepository *imageRecords = nullptr;
    vx::services::ImageLibrary *imageLibrary = nullptr;
};

// O que é próprio de cada cardgame: fontes de dados, regras de idioma e a
// sequência de atualização. Criado antes da janela e destruído depois dela.
// Os métodos const são chamados também da thread de downloads.
class GameServices
{
public:
    virtual ~GameServices() = default;

    // O jogo já tem fontes de dados (página "Fontes de dados")
    virtual bool hasSources() const { return false; }
    // Descrição das fontes para a página, com os repositórios da thread que
    // conta (CatalogLoader). nullptr: jogo sem fontes.
    virtual std::unique_ptr<SourcesDescription> createSources(vx::storage::CatalogRepository *catalog,
                                                              vx::storage::ImageRepository *images) const
    {
        Q_UNUSED(catalog)
        Q_UNUSED(images)
        return nullptr;
    }

    // Jogo: regras de deck, formatos, cores e grupos de carta
    virtual vx::domain::Game game() const { return vx::domain::Game::Pokemon; }

    // Regras de idioma do jogo (R1). Aplicada ao catálogo da janela e ao da
    // thread de downloads.
    virtual void configureCatalog(vx::storage::CatalogRepository *catalog) const { Q_UNUSED(catalog) }

    // Sequência de downloads do jogo, montada na thread de downloads com as
    // partes dela. nullptr: jogo sem fontes.
    virtual std::unique_ptr<DownloadPipeline> createDownloads(const LibraryResources &resources) const
    {
        Q_UNUSED(resources)
        return nullptr;
    }
};

// Módulo do jogo da biblioteca. Jogo sem fontes ainda: módulo vazio.
std::unique_ptr<GameServices> createGameServices(const LibraryResources &resources);

// Módulos de cada jogo (um arquivo .cpp por jogo)
std::unique_ptr<GameServices> createPokemonServices(const LibraryResources &resources);
std::unique_ptr<GameServices> createMagicServices(const LibraryResources &resources);
