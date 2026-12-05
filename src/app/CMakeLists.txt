# Partes comuns à janela do catálogo e ao atualizador: módulos de cada jogo,
# sequência de downloads, threads de leitura e o canal local entre os dois
qt_add_library(vx_app_core STATIC
    game_services.h
    game_services.cpp
    download_pipeline.h
    download_thread.h
    download_thread.cpp
    library_database.h
    library_database.cpp
    catalog_loader.h
    catalog_loader.cpp
    image_thread.h
    image_thread.cpp
    pokemon_services.cpp
    magic_services.cpp
    sources_page.h
    sources_page.cpp
    help_dialogs.h
    help_dialogs.cpp
    updater_protocol.h
    updater_protocol.cpp
)
target_include_directories(vx_app_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# Novidades de cada versão (janela de Novidades): :/vx/CHANGELOG.md
qt_add_resources(vx_app_core "vx_changelog"
    PREFIX "/vx"
    BASE "${PROJECT_SOURCE_DIR}"
    FILES
        ${PROJECT_SOURCE_DIR}/CHANGELOG.md
)
vx_set_warnings(vx_app_core)
target_link_libraries(vx_app_core PUBLIC
    vx_foundation
    vx_storage
    vx_catalog_sources
    vx_services
    vx_ui
    Qt6::Widgets
    Qt6::Network
)

# VxCardBinder - executável principal (janela do catálogo)
qt_add_executable(VxCardBinder WIN32
    main.cpp
    updater_client.h
    updater_client.cpp
    library_session.h
    library_session.cpp
    main_window.h
    main_window.cpp
    main_menu.h
    main_menu.cpp
    home_window.h
    home_window.cpp
    deck_list_page.h
    deck_list_page.cpp
    deck_editor_page.h
    deck_editor_page.cpp
    VxCardBinder.rc
)

target_compile_definitions(VxCardBinder PRIVATE
    VXCARDBINDER_VERSION="${PROJECT_VERSION}"
)
vx_set_warnings(VxCardBinder)

target_link_libraries(VxCardBinder PRIVATE
    vx_app_core
    Qt6::Widgets
)
