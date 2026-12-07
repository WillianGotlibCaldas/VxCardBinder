#pragma once

#include <QAbstractItemView>
#include <QScrollBar>

namespace vx::ui {

// Pixels por "linha" da roda do mouse nas grades e listas rolando por pixel.
// O Windows rola 3 linhas por clique da roda: 3 x 60 = 180 px.
inline constexpr int kWheelStep = 60;

// Em ScrollPerPixel, o QListView usa a altura da grade (ou do item) como passo:
// com blocos de ~300 px, um clique da roda andava quase uma tela inteira.
// Um passo definido aqui fica fixo (o Qt não o troca mais no layout).
inline void setWheelStep(QAbstractItemView *view)
{
    view->verticalScrollBar()->setSingleStep(kWheelStep);
}

} // namespace vx::ui
