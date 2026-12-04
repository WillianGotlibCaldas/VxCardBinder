# Análise de deck sem IA: métricas, probabilidades, simulação e sugestões
add_library(vx_analysis STATIC
    deck_analysis.h
    deck_analysis.cpp
    goldfish.h
    goldfish.cpp
    deck_recommender.h
    deck_recommender.cpp
)
target_include_directories(vx_analysis PUBLIC "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(vx_analysis PUBLIC vx_domain Qt6::Core)
vx_set_warnings(vx_analysis)
