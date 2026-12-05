# VxSeedBuilder - gera a semente do instalador (catálogo + pacote de imagens)
# a partir da biblioteca deste computador. Não vai no instalador.
qt_add_executable(VxSeedBuilder seed_builder.cpp)
vx_set_warnings(VxSeedBuilder)
target_link_libraries(VxSeedBuilder PRIVATE
    vx_app_core
    Qt6::Gui
    Qt6::Network
)
