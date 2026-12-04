# vx_services - casos de uso (sem GUI)

add_library(vx_services STATIC
    catalog_sync_service.h
    catalog_sync_service.cpp
    pocket_database_import_service.h
    pocket_database_import_service.cpp
    card_detail_collector.h
    card_detail_collector.cpp
    image_library.h
    image_library.cpp
    pocket_image_pack_service.h
    pocket_image_pack_service.cpp
    pokemon_tcg_image_service.h
    pokemon_tcg_image_service.cpp
    magic_catalog_sync.h
    magic_catalog_sync.cpp
    mtgjson_import_service.h
    mtgjson_import_service.cpp
)
target_include_directories(vx_services PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(vx_services PUBLIC vx_domain vx_storage vx_catalog_sources Qt6::Core Qt6::Network)
vx_set_warnings(vx_services)
