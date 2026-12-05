cmake_minimum_required(VERSION 3.25)

# Versão única do projeto, lida do arquivo VERSION (semver x.y.z)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" VXCARDBINDER_VERSION)
string(STRIP "${VXCARDBINDER_VERSION}" VXCARDBINDER_VERSION)
if(NOT VXCARDBINDER_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "VERSION deve conter uma versão no formato x.y.z")
endif()

project(VxCardBinder
    VERSION ${VXCARDBINDER_VERSION}
    DESCRIPTION "Catálogo e fichário virtual de cartas colecionáveis"
    LANGUAGES CXX
)

# Build sempre fora da pasta de código-fonte
if(PROJECT_SOURCE_DIR STREQUAL PROJECT_BINARY_DIR)
    message(FATAL_ERROR "Build dentro do código-fonte não é permitido. Use: cmake --preset debug")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.12 REQUIRED COMPONENTS Core Gui Widgets Sql Network Svg Test)
qt_standard_project_setup()

# Executáveis ficam juntos em build/<preset>/bin
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# Avisos e opções de compilador comuns a todos os alvos do projeto
function(vx_set_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /Zc:__cplusplus /utf-8)
        target_compile_definitions(${target} PRIVATE NOMINMAX)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

# Camadas, da base para o topo (ver docs/estrutura-inicial.md)
add_subdirectory(src/foundation)
add_subdirectory(src/domain)
add_subdirectory(src/analysis)
add_subdirectory(src/storage)
add_subdirectory(src/catalog_sources)
add_subdirectory(src/services)
add_subdirectory(src/ui)
add_subdirectory(src/app)
add_subdirectory(src/updater)
add_subdirectory(src/tools)

enable_testing()
add_subdirectory(tests)
