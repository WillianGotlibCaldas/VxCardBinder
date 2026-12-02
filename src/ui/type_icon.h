#pragma once

#include "domain/deck.h"
#include "ui/deck_card_proxy.h"

#include <QColor>
#include <QIcon>

namespace vx::ui {

// Ícones dos filtros da coleção no editor de deck, desenhados pelo próprio
// app (sem imagens de terceiros):
//   tipo elemental : círculo na cor do tipo com um glifo (chama, gota...)
//   grupo da carta : quadrado arredondado com um glifo (Treinador, Estádio...)

QColor elementColor(domain::ElementType element);
QString elementName(domain::ElementType element); // "Fogo", "Água"...
QIcon elementIcon(domain::ElementType element);

QString kindFilterName(DeckCardProxy::KindFilter kind); // "Treinadores", "Estádios"...
QIcon kindFilterIcon(DeckCardProxy::KindFilter kind);

} // namespace vx::ui
