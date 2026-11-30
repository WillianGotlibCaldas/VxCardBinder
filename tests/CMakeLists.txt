# Testes automatizados (Qt Test + CTest)

function(vx_add_test name)
    qt_add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE Qt6::Test)
    vx_set_warnings(${name})
    add_test(NAME ${name} COMMAND ${name})
endfunction()

vx_add_test(tst_crash_log foundation/tst_crash_log.cpp)
target_link_libraries(tst_crash_log PRIVATE vx_foundation)

vx_add_test(tst_catalog_repository storage/tst_catalog_repository.cpp)
target_link_libraries(tst_catalog_repository PRIVATE vx_storage)

vx_add_test(tst_tcgdex_parser catalog_sources/tst_tcgdex_parser.cpp)
target_link_libraries(tst_tcgdex_parser PRIVATE vx_catalog_sources)

vx_add_test(tst_pocket_database_parser catalog_sources/tst_pocket_database_parser.cpp)
target_link_libraries(tst_pocket_database_parser PRIVATE vx_catalog_sources)

vx_add_test(tst_pokemon_tcg_data catalog_sources/tst_pokemon_tcg_data.cpp)
target_link_libraries(tst_pokemon_tcg_data PRIVATE vx_catalog_sources)

vx_add_test(tst_image_library services/tst_image_library.cpp)
target_link_libraries(tst_image_library PRIVATE vx_services)

vx_add_test(tst_card_list_model ui/tst_card_list_model.cpp)
target_link_libraries(tst_card_list_model PRIVATE vx_ui)

# Desenha widgets: roda sem janela visível
vx_add_test(tst_card_row_delegate ui/tst_card_row_delegate.cpp)
target_link_libraries(tst_card_row_delegate PRIVATE vx_ui)
set_tests_properties(tst_card_row_delegate PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
