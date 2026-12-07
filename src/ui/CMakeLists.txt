# vx_ui - widgets, modelos e delegates da interface

add_library(vx_ui STATIC
    card_delegate.h
    card_delegate.cpp
    card_paint.h
    card_paint.cpp
    card_row_delegate.h
    card_row_delegate.cpp
    card_filter_proxy.h
    card_filter_proxy.cpp
    card_list_model.h
    card_list_model.cpp
    deck_card_proxy.h
    deck_card_proxy.cpp
    deck_contents.h
    deck_contents.cpp
    deck_tile_delegate.h
    wheel_step.h
    deck_tile_delegate.cpp
    image_cache.h
    image_cache.cpp
    rarity_symbol.h
    rarity_symbol.cpp
    magic_rarity.h
    magic_rarity.cpp
    type_icon.h
    type_icon.cpp
    game_emblem.h
    game_emblem.cpp
    menu_art.h
    menu_art.cpp
    bar_chart.h
    bar_chart.cpp
    deck_analysis_view.h
    deck_analysis_view.cpp
)
target_include_directories(vx_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
# Svg: símbolos de coleção, mana e tipos de carta (Magic) vêm em SVG
target_link_libraries(vx_ui PUBLIC vx_domain vx_analysis vx_services Qt6::Widgets Qt6::Svg)
vx_set_warnings(vx_ui)

# Logos e fundos próprios de cada jogo (ver game_emblem.h: games/<id>/...)
# e a marca do programa (branding/: logo da tela inicial e ícone da janela)
qt_add_resources(vx_ui "vx_ui_games"
    PREFIX "/vx"
    FILES
        games/pokemon/logo.png
        games/magic/logo.png
        games/pokemon/types/planta.png
        games/pokemon/types/fogo.png
        games/pokemon/types/agua.png
        games/pokemon/types/eletrico.png
        games/pokemon/types/psiquico.png
        games/pokemon/types/lutador.png
        games/pokemon/types/sombrio.png
        games/pokemon/types/metal.png
        games/pokemon/types/fada.png
        games/pokemon/types/dragao.png
        games/pokemon/types/incolor.png
        branding/app_logo.png
        branding/app_icon.png
)
