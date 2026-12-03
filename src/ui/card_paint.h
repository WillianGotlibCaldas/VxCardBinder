#pragma once

#include <QRect>

class QFont;
class QModelIndex;
class QPainter;
class QPalette;

namespace vx::ui {

// Peças desenhadas igual na grade (CardDelegate) e na lista (CardRowDelegate)

constexpr int kCounterButtonWidth = 30;
constexpr int kCounterButtonHeight = 26;
constexpr int kCounterValueWidth = 30;
constexpr int kCounterWidth = 2 * kCounterButtonWidth + kCounterValueWidth;

// Contador [-] quantidade [+]
struct CounterRects
{
    QRect minus;
    QRect value;
    QRect plus;
};

// Contador começando em `left`, centralizado na vertical em `row`
CounterRects counterRectsAt(int left, const QRect &row);
void paintCounter(QPainter *painter, const QPalette &palette, const QFont &font, const CounterRects &rects,
                  int quantity);
// Só a quantidade ("x2"), sem botões: coleção em modo de leitura. Ocupa o
// mesmo espaço do contador.
void paintQuantity(QPainter *painter, const QPalette &palette, const QFont &font, const CounterRects &rects,
                   int quantity);

// Largura da TAG do acabamento ("B", "F", "RF"); 0 sem TAG
int variantTagWidth(const QFont &font, const QString &tag);
// TAG colorida pelo acabamento (CardListModel::VariantRole), à esquerda de
// `row` a partir de `left`, centralizada na vertical
void paintVariantTag(QPainter *painter, const QFont &font, const QModelIndex &index, int left, const QRect &row);

// Clique em [-] ou [+]: -1, +1; fora deles, 0
int counterDelta(const CounterRects &rects, const QPoint &pos);

} // namespace vx::ui
