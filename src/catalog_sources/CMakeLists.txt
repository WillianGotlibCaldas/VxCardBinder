# vx_catalog_sources - importadores de catálogo (API TCGdex)

add_library(vx_catalog_sources STATIC
    tcgdex_client.h
    tcgdex_client.cpp
    pocket_database_client.h
    pocket_database_client.cpp
    pokemon_tcg_data_client.h
    pokemon_tcg_data_client.cpp
    scryfall_client.h
    scryfall_client.cpp
    mtgjson_client.h
    mtgjson_client.cpp
)
target_include_directories(vx_catalog_sources PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(vx_catalog_sources PUBLIC vx_domain Qt6::Core Qt6::Network)
vx_set_warnings(vx_catalog_sources)
