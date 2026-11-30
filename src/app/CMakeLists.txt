# VxCardBinder - executável principal

qt_add_executable(VxCardBinder WIN32
    main.cpp
    main_window.h
    main_window.cpp
    main_menu.h
    main_menu.cpp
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
