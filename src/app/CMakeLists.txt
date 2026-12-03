# VxCardBinder - executável principal

qt_add_executable(VxCardBinder WIN32
    main.cpp
    game_services.h
    pokemon_services.cpp
    magic_services.cpp
    library_session.h
    library_session.cpp
    main_window.h
    main_window.cpp
    main_menu.h
    main_menu.cpp
    deck_list_page.h
    deck_list_page.cpp
    deck_editor_page.h
    deck_editor_page.cpp
    sources_page.h
    sources_page.cpp
)

target_compile_definitions(VxCardBinder PRIVATE
    VXCARDBINDER_VERSION="${PROJECT_VERSION}"
)
vx_set_warnings(VxCardBinder)

target_link_libraries(VxCardBinder PRIVATE
    vx_foundation
    vx_storage
    vx_catalog_sources
    vx_services
    vx_ui
    Qt6::Widgets
)
