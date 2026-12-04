#pragma once

#include <QColor>
#include <QList>
#include <QString>
#include <QWidget>

namespace vx::ui {

// Gráfico de barras verticais simples: rótulo embaixo, valor em cima.
// Usado na avaliação do deck (curva de mana, composição) e na simulação.
class BarChart : public QWidget
{
    Q_OBJECT

public:
    struct Bar
    {
        QString label;
        double value = 0;
        QColor color;
        QString tip; // dica ao passar o mouse
    };

    explicit BarChart(QWidget *parent = nullptr);

    void setBars(const QList<Bar> &bars);
    const QList<Bar> &bars() const { return m_bars; }
    // Valor máximo do eixo; 0 = o maior valor das barras
    void setMaximum(double maximum);
    // Valores como porcentagem (0 a 1 -> "45%")
    void setPercent(bool percent);
    // Casas decimais do valor mostrado (fora do modo porcentagem)
    void setDecimals(int decimals);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    bool event(QEvent *event) override;

private:
    QRectF barRect(int index) const;
    QString valueText(double value) const;

    QList<Bar> m_bars;
    double m_maximum = 0;
    bool m_percent = false;
    int m_decimals = 0;
};

} // namespace vx::ui
