#pragma once

#include "domain/deck.h"
#include "foundation/libraries.h"

#include <memory>

class MainWindow;
class QNetworkAccessManager;
class SourcesDescription;

namespace vx::services {
class ImageLibrary;
}
namespace vx::storage {
class CatalogRepository;
class ImageRepository;
}

// Partes comuns de uma biblioteca aberta (base, rede, imagens), entregues ao
// módulo do jogo. Pertencem a LibrarySession e vivem mais que o módulo.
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
class GameServices
{
public:
    virtual ~GameServices() = default;

    // Fontes de dados do jogo para a página "Fontes de dados"; nullptr
    // enquanto o jogo ainda não tem fontes.
    virtual const SourcesDescription *sources() const { return nullptr; }

    // Jogo: regras de deck, formatos, cores e grupos de carta
    virtual vx::domain::Game game() const { return vx::domain::Game::Pokemon; }

    // Liga os serviços à janela recém-criada e começa a atualização.
    virtual void attach(MainWindow *window) = 0;
};

// Módulo do jogo da biblioteca. Jogo sem fontes ainda: módulo vazio.
std::unique_ptr<GameServices> createGameServices(const LibraryResources &resources);

// Módulos de cada jogo (um arquivo .cpp por jogo)
std::unique_ptr<GameServices> createPokemonServices(const LibraryResources &resources);
std::unique_ptr<GameServices> createMagicServices(const LibraryResources &resources);
