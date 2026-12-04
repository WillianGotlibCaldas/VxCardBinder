#pragma once

#include <QColor>
#include <QPixmap>
#include <QSize>
#include <QString>

namespace vx::ui {

// Arquivo de imagem próprio do jogo (logo, fundos do menu), procurado em:
//   <pasta do executável>/games/<id>/<baseName>.svg|png|jpg
//   recurso :/vx/games/<id>/<baseName>.svg|png|jpg
// O primeiro que existir; sem nenhum, vazio.
QString gameAssetFile(const QString &gameId, const QString &baseName);

// O jogo tem logo em arquivo (logo.svg/png/jpg), e não só o emblema desenhado.
bool hasLogoFile(const QString &gameId);

// Logo de um cardgame dentro de uma área de size (pixels lógicos), centrado e
// sem distorcer. Usa o arquivo de logo (gameAssetFile "logo"), se houver.
// Sem arquivo, desenha um emblema quadrado: Pokémon e Magic têm o seu;
// qualquer outro jogo ganha um círculo na cor dele com as iniciais do nome.
// Assim um jogo novo já aparece antes de ter logo próprio.
QPixmap gameLogo(const QString &gameId, const QString &name, const QColor &accent, const QSize &size,
                 qreal devicePixelRatio = 1.0);

// Iniciais para o emblema padrão: "Magic: The Gathering" -> "MT", "Lorcana" -> "L".
QString gameInitials(const QString &name);

} // namespace vx::ui
