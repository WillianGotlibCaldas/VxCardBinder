# vx_foundation - caminhos e utilidades gerais (só QtCore)

add_library(vx_foundation STATIC
    app_paths.h
    app_paths.cpp
)
target_include_directories(vx_foundation PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(vx_foundation PUBLIC Qt6::Core)
vx_set_warnings(vx_foundation)
