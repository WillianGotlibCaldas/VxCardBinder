#pragma once

#include <QColor>
#include <QPixmap>
#include <QPointF>
#include <QString>

class QPainter;

namespace vx::ui {

// Raridade de Magic: The Gathering. Nas cartas de Magic a raridade aparece
// na cor do símbolo da coleção (comum preto, incomum prata, rara dourada,
// mítica laranja-avermelhada, especial roxa). Separado do símbolo de
// raridade do Pokémon (rarity_symbol.h).
enum class MagicRarity { None, Common, Uncommon, Rare, Mythic, Special, Bonus };

// Nome gravado no catálogo ("Comum", "Rara Mítica"...) ou código da
// Scryfall ("common", "mythic"...). Desconhecido = None.
MagicRarity magicRarity(const QString &name);

// Cor principal (clara) e cor da base do degradê
QColor magicRarityLight(MagicRarity rarity);
QColor magicRarityDark(MagicRarity rarity);

// Desenha numa caixa quadrada de lado `size` a partir de `topLeft`: o símbolo
// da coleção pintado na cor da raridade; sem símbolo (ainda baixando ou
// coleção sem símbolo), um losango na mesma cor.
void paintMagicRarity(QPainter *painter, const QPointF &topLeft, qreal size, MagicRarity rarity,
                      const QPixmap &setSymbol);

} // namespace vx::ui
