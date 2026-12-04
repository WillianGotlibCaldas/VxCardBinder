#pragma once

#include <QColor>
#include <QPixmap>
#include <QSize>
#include <QString>

namespace vx::ui {

// Áreas do menu de um jogo que têm imagem de fundo
enum class MenuArt
{
    Decks,      // leque de cartas
    Collection, // fichário aberto com as páginas de cartas
};

// Imagem de fundo de uma área do menu, do tamanho pedido (pixels lógicos).
// Usa o arquivo do jogo, se houver (gameAssetFile "decks" ou "collection"),
// recortado para cobrir a área; sem arquivo, um desenho na cor do jogo.
// Desenhada opaca: quem pinta aplica a transparência.
QPixmap menuArt(MenuArt art, const QString &gameId, const QColor &accent, const QSize &size,
                qreal devicePixelRatio = 1.0);

} // namespace vx::ui
