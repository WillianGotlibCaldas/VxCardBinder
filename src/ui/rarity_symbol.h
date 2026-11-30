#pragma once

#include <QPointF>
#include <QString>

class QPainter;

namespace vx::ui {

// Símbolo de raridade desenhado pelo próprio app (sem imagens de terceiros),
// seguindo a convenção das cartas: círculo, losango, estrelas e coroa.
struct RaritySymbol
{
    // PikachuBadge: "Pikachu Rare" (30th Celebration). Na carta é um selo
    // amarelo com "XX/30"; aqui, selo amarelo com um raio, legível no rodapé.
    enum class Shape { None, Circle, Diamond, Star, ShinyStar, Crown, PikachuBadge };
    enum class Tone { Black, Silver, Gold };

    Shape shape = Shape::None;
    int count = 0;
    Tone tone = Tone::Black;

    bool isValid() const { return shape != Shape::None && count > 0; }
    bool operator==(const RaritySymbol &) const = default;
};

// Nome da raridade (português, inglês, TCG Pocket ou código da base do
// Pocket) -> símbolo. Raridade sem símbolo conhecido devolve um inválido.
RaritySymbol raritySymbol(const QString &rarity);

// Largura ocupada por `symbol` com glifos de lado `size`.
qreal raritySymbolWidth(const RaritySymbol &symbol, qreal size);

// Desenha a partir de `topLeft`, glifos de lado `size`.
void paintRaritySymbol(QPainter *painter, const QPointF &topLeft, qreal size, const RaritySymbol &symbol);

} // namespace vx::ui
