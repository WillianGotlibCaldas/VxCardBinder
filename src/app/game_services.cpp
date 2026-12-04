#include "game_services.h"

namespace {

// Jogo cujas fontes de dados ainda não existem: catálogo vazio, sem atualização
class EmptyGameServices final : public GameServices
{
};

} // namespace

std::unique_ptr<GameServices> createGameServices(const LibraryResources &resources)
{
    if (resources.info.id == QStringLiteral("pokemon"))
        return createPokemonServices(resources);
    if (resources.info.id == QStringLiteral("magic"))
        return createMagicServices(resources);
    return std::make_unique<EmptyGameServices>();
}
