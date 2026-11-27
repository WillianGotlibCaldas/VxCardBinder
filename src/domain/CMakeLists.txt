# vx_domain - tipos puros do domínio (só QtCore)

add_library(vx_domain INTERFACE)
target_include_directories(vx_domain INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(vx_domain INTERFACE Qt6::Core)
