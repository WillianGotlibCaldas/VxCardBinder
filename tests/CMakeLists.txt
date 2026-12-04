# Testes automatizados (Qt Test + CTest)

function(vx_add_test name)
    qt_add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE Qt6::Test)
    vx_set_warnings(${name})
    add_test(NAME ${name} COMMAND ${name})
endfunction()

vx_add_test(tst_crash_log foundation/tst_crash_log.cpp)
target_link_libraries(tst_crash_log PRIVATE vx_foundation)

# Bibliotecas por jogo: pastas e migração do layout antigo
vx_add_test(tst_app_paths foundation/tst_app_paths.cpp)
target_link_libraries(tst_app_paths PRIVATE vx_foundation)

vx_add_test(tst_catalog_repository storage/tst_catalog_repository.cpp)
target_link_libraries(tst_catalog_repository PRIVATE vx_storage)

# Decks: regras do domínio, estado do editor e repositório
vx_add_test(tst_magic_decks storage/tst_magic_decks.cpp)
target_link_libraries(tst_magic_decks PRIVATE vx_storage)

# Análise de deck sem IA: etiquetas, probabilidades, simulação e sugestões
vx_add_test(tst_deck_analysis analysis/tst_deck_analysis.cpp)
target_link_libraries(tst_deck_analysis PRIVATE vx_analysis)

vx_add_test(tst_deck_repository storage/tst_deck_repository.cpp)
target_link_libraries(tst_deck_repository PRIVATE vx_storage vx_ui)

# Telas de Decks (lista + editor), compiladas direto das fontes do app
vx_add_test(tst_deck_pages app/tst_deck_pages.cpp
    ${PROJECT_SOURCE_DIR}/src/app/deck_list_page.cpp
    ${PROJECT_SOURCE_DIR}/src/app/deck_editor_page.cpp)
target_include_directories(tst_deck_pages PRIVATE ${PROJECT_SOURCE_DIR}/src/app)
target_link_libraries(tst_deck_pages PRIVATE vx_storage vx_services vx_ui Qt6::Widgets Qt6::Network)
set_tests_properties(tst_deck_pages PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Bibliotecas por jogo: troca pelo menu Arquivo, com a janela inteira do app
vx_add_test(tst_library_switch app/tst_library_switch.cpp
    ${PROJECT_SOURCE_DIR}/src/app/library_session.cpp
    ${PROJECT_SOURCE_DIR}/src/app/updater_client.cpp
    ${PROJECT_SOURCE_DIR}/src/app/main_window.cpp
    ${PROJECT_SOURCE_DIR}/src/app/main_menu.cpp
    ${PROJECT_SOURCE_DIR}/src/app/home_window.cpp
    ${PROJECT_SOURCE_DIR}/src/app/deck_list_page.cpp
    ${PROJECT_SOURCE_DIR}/src/app/deck_editor_page.cpp)
target_link_libraries(tst_library_switch PRIVATE vx_app_core)
# Confere que o CHANGELOG.md tem a seção da versão atual
target_compile_definitions(tst_library_switch PRIVATE VXCARDBINDER_VERSION="${PROJECT_VERSION}")
# Sem abrir o atualizador de verdade (baixaria da internet)
set_tests_properties(tst_library_switch PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;VX_NO_UPDATER=1")

# Atualizador em processo separado: canal local, progresso pelo texto de status
vx_add_test(tst_updater app/tst_updater.cpp
    ${PROJECT_SOURCE_DIR}/src/app/updater_client.cpp
    ${PROJECT_SOURCE_DIR}/src/updater/updater_service.cpp
    ${PROJECT_SOURCE_DIR}/src/updater/progress_window.cpp)
target_include_directories(tst_updater PRIVATE ${PROJECT_SOURCE_DIR}/src/updater)
target_link_libraries(tst_updater PRIVATE vx_app_core)
set_tests_properties(tst_updater PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

vx_add_test(tst_tcgdex_parser catalog_sources/tst_tcgdex_parser.cpp)
target_link_libraries(tst_tcgdex_parser PRIVATE vx_catalog_sources)

vx_add_test(tst_pocket_database_parser catalog_sources/tst_pocket_database_parser.cpp)
target_link_libraries(tst_pocket_database_parser PRIVATE vx_catalog_sources)

vx_add_test(tst_pokemon_tcg_data catalog_sources/tst_pokemon_tcg_data.cpp)
target_link_libraries(tst_pokemon_tcg_data PRIVATE vx_catalog_sources)

# Magic: Scryfall e MTGJSON
vx_add_test(tst_magic_sources catalog_sources/tst_magic_sources.cpp)
target_link_libraries(tst_magic_sources PRIVATE vx_catalog_sources vx_services)

vx_add_test(tst_image_library services/tst_image_library.cpp)
target_link_libraries(tst_image_library PRIVATE vx_services)

vx_add_test(tst_card_list_model ui/tst_card_list_model.cpp)
target_link_libraries(tst_card_list_model PRIVATE vx_ui)

# Raridade de Magic (símbolo da coleção na cor), separada da do Pokémon
vx_add_test(tst_magic_rarity ui/tst_magic_rarity.cpp)
target_link_libraries(tst_magic_rarity PRIVATE vx_ui)
set_tests_properties(tst_magic_rarity PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Desenha widgets: roda sem janela visível
vx_add_test(tst_card_row_delegate ui/tst_card_row_delegate.cpp)
target_link_libraries(tst_card_row_delegate PRIVATE vx_ui)
set_tests_properties(tst_card_row_delegate PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Threads da janela: leitura do catálogo e das fontes fora da janela, imagens por sinal
vx_add_test(tst_window_threads app/tst_window_threads.cpp)
target_link_libraries(tst_window_threads PRIVATE vx_app_core)
set_tests_properties(tst_window_threads PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
