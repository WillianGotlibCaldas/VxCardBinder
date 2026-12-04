#pragma once

#include <QColor>
#include <QPixmap>
#include <QString>

namespace vx::ui {

// Logo de um cardgame, quadrado de size x size (pixels lógicos).
// Procura primeiro um arquivo de logo:
//   <pasta do executável>/games/<id>/logo.svg (ou logo.png)
//   recurso :/vx/games/<id>/logo.svg (ou logo.png)
// Sem arquivo, desenha um emblema: Pokémon e Magic têm o seu; qualquer outro
// jogo ganha um círculo na cor dele com as iniciais do nome. Assim um jogo
// novo já aparece na tela inicial antes de ter logo próprio.
QPixmap gameLogo(const QString &gameId, const QString &name, const QColor &accent, int size,
                 qreal devicePixelRatio = 1.0);

// Iniciais para o emblema padrão: "Magic: The Gathering" -> "MT", "Lorcana" -> "L".
QString gameInitials(const QString &name);

} // namespace vx::ui
