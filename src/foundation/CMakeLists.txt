# vx_foundation - caminhos e utilidades gerais (só QtCore)

add_library(vx_foundation STATIC
    app_paths.h
    app_paths.cpp
    crash_log.h
    crash_log.cpp
    libraries.h
    libraries.cpp
)
target_include_directories(vx_foundation PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(vx_foundation PUBLIC Qt6::Core)
if(WIN32)
    # Pilha e minidump do registro de travamento
    target_link_libraries(vx_foundation PRIVATE dbghelp)
endif()
vx_set_warnings(vx_foundation)
