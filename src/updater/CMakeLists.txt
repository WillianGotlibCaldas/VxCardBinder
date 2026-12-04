# VxCardBinderUpdater - atualizador de catálogo e imagens, processo separado
# da janela do catálogo (ver docs/estrutura-inicial.md)

qt_add_executable(VxCardBinderUpdater WIN32
    main.cpp
    updater_service.h
    updater_service.cpp
    progress_window.h
    progress_window.cpp
    VxCardBinderUpdater.rc
)

target_compile_definitions(VxCardBinderUpdater PRIVATE
    VXCARDBINDER_VERSION="${PROJECT_VERSION}"
)
vx_set_warnings(VxCardBinderUpdater)

target_link_libraries(VxCardBinderUpdater PRIVATE
    vx_app_core
    Qt6::Widgets
)

# O programa principal abre o atualizador; compilar um compila o outro
add_dependencies(VxCardBinder VxCardBinderUpdater)
