#pragma once

#include "domain/deck.h"
#include "ui/deck_card_proxy.h"

#include <QColor>
#include <QIcon>

namespace vx::ui {

// Ícones dos filtros da coleção no editor de deck:
//   tipo elemental : Pokémon usa os símbolos de tipo em PNG dos recursos
//                    (games/pokemon/types/); os demais, círculo na cor do
//                    tipo com um glifo desenhado pelo app
//   grupo da carta : quadrado arredondado com um glifo preto (Treinador, Estádio...)

QColor elementColor(domain::ElementType element);
QString elementName(domain::ElementType element); // "Fogo", "Água"...
QIcon elementIcon(domain::ElementType element);

QString kindFilterName(DeckCardProxy::KindFilter kind); // "Treinadores", "Estádios"...
QIcon kindFilterIcon(DeckCardProxy::KindFilter kind);

class ImageCache;

// Magic: símbolos oficiais em SVG, baixados para a biblioteca de imagens
// (como as cartas; não vêm no programa). Vazio = sem símbolo (desenho próprio).
//   cores (W U B R G C): Scryfall, svgs.scryfall.io/card-symbols
//   tipos de carta     : projeto Mana (github.com/andrewgioia/mana)
QString magicSymbolUrl(domain::ElementType element);
QString magicSymbolUrl(DeckCardProxy::KindFilter kind);

// Com o símbolo já baixado, o ícone usa o símbolo (grupo: em branco sobre o
// quadrado colorido); senão, pede o download e devolve o desenho próprio.
// Quando o símbolo chega, ImageCache::setSymbolReady(url) avisa.
QIcon elementIcon(domain::ElementType element, ImageCache *images);
QIcon kindFilterIcon(DeckCardProxy::KindFilter kind, ImageCache *images);

} // namespace vx::ui
