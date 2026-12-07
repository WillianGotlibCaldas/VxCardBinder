#include "ui/deck_analysis_view.h"

#include "ui/bar_chart.h"
#include "ui/type_icon.h"
#include "ui/wheel_step.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace vx::ui {

using analysis::Severity;

namespace {

const QString kOnlyOwnedKey = QStringLiteral("decks/suggestOnlyOwned");
const QString kSimulationGamesKey = QStringLiteral("decks/simulationGames");

QColor scoreColor(int value)
{
    if (value < 40)
        return QColor(0xC6, 0x28, 0x28);
    if (value < 70)
        return QColor(0xD9, 0x7A, 0x00);
    return QColor(0x2E, 0x9E, 0x5B);
}

QString scoreCaption(int value)
{
    if (value < 40)
        return QCoreApplication::translate("DeckAnalysisView", "Precisa de ajustes");
    if (value < 60)
        return QCoreApplication::translate("DeckAnalysisView", "Regular");
    if (value < 80)
        return QCoreApplication::translate("DeckAnalysisView", "Bom");
    return QCoreApplication::translate("DeckAnalysisView", "Ótimo");
}

QLabel *heading(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    QFont font = label->font();
    font.setBold(true);
    label->setFont(font);
    label->setContentsMargins(0, 8, 0, 2);
    return label;
}

QLabel *hint(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setWordWrap(true);
    label->setForegroundRole(QPalette::PlaceholderText);
    return label;
}

void clearLayout(QLayout *layout)
{
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *widget = item->widget())
            widget->deleteLater();
        if (QLayout *child = item->layout())
            clearLayout(child);
        delete item;
    }
}

QWidget *scrollPage(QWidget *content, QWidget *parent)
{
    auto *scroll = new QScrollArea(parent);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(content);
    return scroll;
}

// Barra fina com rótulo à esquerda e valor à direita
QWidget *meterRow(const QString &name, int value, const QString &valueText, const QColor &color,
                  const QString &tip, const QString &objectName, QWidget *parent)
{
    auto *row = new QWidget(parent);
    row->setToolTip(tip);
    auto *layout = new QVBoxLayout(row);
    layout->setContentsMargins(0, 2, 0, 2);
    layout->setSpacing(2);
    auto *top = new QHBoxLayout;
    top->addWidget(new QLabel(name, row), 1);
    auto *valueLabel = new QLabel(valueText, row);
    valueLabel->setObjectName(objectName);
    QFont bold = valueLabel->font();
    bold.setBold(true);
    valueLabel->setFont(bold);
    top->addWidget(valueLabel);
    layout->addLayout(top);
    auto *bar = new QProgressBar(row);
    bar->setRange(0, 100);
    bar->setValue(std::clamp(value, 0, 100));
    bar->setTextVisible(false);
    bar->setFixedHeight(6);
    QPalette pal = bar->palette();
    pal.setColor(QPalette::Highlight, color);
    bar->setPalette(pal);
    layout->addWidget(bar);
    return row;
}

QString percent(double value)
{
    return QStringLiteral("%1%").arg(int(std::lround(value * 100)));
}

QColor magicColor(int index)
{
    static const QColor colors[] = {QColor(0xE8, 0xDF, 0xB0), QColor(0x2F, 0x7F, 0xC8), QColor(0x55, 0x4A, 0x4A),
                                    QColor(0xC0, 0x39, 0x2B), QColor(0x2E, 0x9E, 0x5B)};
    return colors[std::clamp(index, 0, 4)];
}

} // namespace

DeckAnalysisView::DeckAnalysisView(domain::Game game, QWidget *summary, QWidget *parent)
    : QTabWidget(parent)
    , m_game(game)
    , m_suggestionTimer(new QTimer(this))
{
    setObjectName(QStringLiteral("deckAnalysis"));
    setDocumentMode(true);
    // Ordem: Resumo, Avaliação, Curva (só Magic), Simulação, Sugestões
    auto add = [this](Tab tab, QWidget *page, const QString &title, const QString &tip) {
        m_tabPages[tab] = page;
        setTabToolTip(addTab(page, title), tip);
    };
    add(SummaryTab, summary, tr("Resumo"), tr("Contagem por tipo e regras do formato"));
    add(EvaluationTab, createEvaluationPage(), tr("Avaliação"),
        tr("Notas, gráficos, probabilidades e pontos fortes e fracos do deck"));
    if (m_game == domain::Game::Magic) {
        add(CurveTab, createCurvePage(), tr("Curva"),
            tr("Custo médio de mana, curva por custo e chance de jogar cada carta no turno"));
    } else {
        add(EnergyTab, createEnergyPage(), tr("Energia"),
            tr("Custo dos ataques, Energias por turno, tipos pedidos e turno do primeiro ataque"));
        add(AttackersTab, createAttackersPage(), tr("Atacantes"),
            tr("Dano por Energia, prêmios, fraquezas, recuo, HP dos Básicos e linhas de evolução"));
    }
    add(SimulationTab, createSimulationPage(), tr("Simulação"),
        tr("Joga o deck sozinho milhares de vezes para medir os primeiros turnos"));
    add(SuggestionsTab, createSuggestionsPage(), tr("Sugestões"), tr("Cartas que combinam com o deck"));
    connect(this, &QTabWidget::currentChanged, this, &DeckAnalysisView::onTabChanged);

    // Sugestões refeitas pouco depois da última mudança (cliques seguidos)
    m_suggestionTimer->setSingleShot(true);
    m_suggestionTimer->setInterval(350);
    connect(m_suggestionTimer, &QTimer::timeout, this, &DeckAnalysisView::refreshSuggestions);
    updateEvaluation();
    updateCurveView();
    updateEnergyView();
    updateAttackersView();
    updateSimulationView();
    updateSuggestionsView();
}

QWidget *DeckAnalysisView::createEvaluationPage()
{
    auto *content = new QWidget(this);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(4);

    m_evaluationEmpty = hint(tr("Coloque cartas no deck para ver a avaliação."), content);
    m_evaluationEmpty->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_evaluationEmpty);

    m_evaluationBody = new QWidget(content);
    auto *body = new QVBoxLayout(m_evaluationBody);
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(4);

    auto *overallRow = new QHBoxLayout;
    m_overallLabel = new QLabel(m_evaluationBody);
    m_overallLabel->setObjectName(QStringLiteral("overallScore"));
    QFont big = m_overallLabel->font();
    big.setPointSize(big.pointSize() + 14);
    big.setBold(true);
    m_overallLabel->setFont(big);
    overallRow->addWidget(m_overallLabel);
    auto *overallText = new QVBoxLayout;
    m_overallCaption = new QLabel(m_evaluationBody);
    QFont captionFont = m_overallCaption->font();
    captionFont.setBold(true);
    captionFont.setPointSize(captionFont.pointSize() + 2);
    m_overallCaption->setFont(captionFont);
    overallText->addWidget(m_overallCaption);
    overallText->addWidget(hint(tr("Nota geral (média das notas abaixo)"), m_evaluationBody));
    overallRow->addLayout(overallText, 1);
    body->addLayout(overallRow);

    m_scoresLayout = new QVBoxLayout;
    m_scoresLayout->setSpacing(2);
    body->addLayout(m_scoresLayout);

    m_mainChartTitle = heading(QString(), m_evaluationBody);
    body->addWidget(m_mainChartTitle);
    m_mainChart = new BarChart(m_evaluationBody);
    m_mainChart->setObjectName(QStringLiteral("mainChart"));
    body->addWidget(m_mainChart);
    m_colorsLabel = new QLabel(m_evaluationBody);
    m_colorsLabel->setObjectName(QStringLiteral("colorSources"));
    m_colorsLabel->setWordWrap(true);
    m_colorsLabel->setTextFormat(Qt::RichText);
    body->addWidget(m_colorsLabel);

    body->addWidget(heading(tr("Probabilidades"), m_evaluationBody));
    m_probabilityLayout = new QVBoxLayout;
    m_probabilityLayout->setSpacing(2);
    body->addLayout(m_probabilityLayout);

    body->addWidget(heading(tr("Pontos fortes e fracos"), m_evaluationBody));
    m_findingsLabel = new QLabel(m_evaluationBody);
    m_findingsLabel->setObjectName(QStringLiteral("findings"));
    m_findingsLabel->setWordWrap(true);
    m_findingsLabel->setTextFormat(Qt::RichText);
    m_findingsLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    body->addWidget(m_findingsLabel);

    layout->addWidget(m_evaluationBody);
    layout->addStretch();
    return scrollPage(content, this);
}

QWidget *DeckAnalysisView::createSimulationPage()
{
    auto *content = new QWidget(this);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(6);
    layout->addWidget(hint(m_game == domain::Game::Magic
                               ? tr("Embaralha e joga o deck sozinho, sem oponente: um terreno por turno e as "
                                    "mágicas mais caras que couberem na mana. Mede travamento de mana, excesso "
                                    "de terrenos e uso da mana nos primeiros turnos.")
                               : tr("Embaralha e joga o deck sozinho, sem oponente: Básicos no Banco, evoluções, "
                                    "um Apoiador e uma Energia por turno. Mede mulligans, Banco montado e em que "
                                    "turno o Ativo consegue atacar."),
                           content));

    auto *controls = new QHBoxLayout;
    controls->addWidget(new QLabel(tr("Partidas"), content));
    m_gamesBox = new QComboBox(content);
    m_gamesBox->setObjectName(QStringLiteral("simulationGames"));
    for (const int games : {1000, 4000, 10000})
        m_gamesBox->addItem(QLocale().toString(games), games);
    const int savedGames = QSettings().value(kSimulationGamesKey, 4000).toInt();
    m_gamesBox->setCurrentIndex(std::max(0, m_gamesBox->findData(savedGames)));
    connect(m_gamesBox, &QComboBox::activated, this, [this] {
        QSettings().setValue(kSimulationGamesKey, m_gamesBox->currentData().toInt());
    });
    controls->addWidget(m_gamesBox);
    controls->addStretch();
    m_simulateButton = new QPushButton(tr("Simular"), content);
    m_simulateButton->setObjectName(QStringLiteral("simulate"));
    m_simulateButton->setCursor(Qt::PointingHandCursor);
    connect(m_simulateButton, &QPushButton::clicked, this, &DeckAnalysisView::runSimulation);
    controls->addWidget(m_simulateButton);
    layout->addLayout(controls);

    m_simulationStatus = hint(QString(), content);
    m_simulationStatus->setObjectName(QStringLiteral("simulationStatus"));
    layout->addWidget(m_simulationStatus);

    m_simulationLabel = new QLabel(content);
    m_simulationLabel->setObjectName(QStringLiteral("simulationResult"));
    m_simulationLabel->setWordWrap(true);
    m_simulationLabel->setTextFormat(Qt::RichText);
    layout->addWidget(m_simulationLabel);

    m_simulationChartTitle = heading(QString(), content);
    layout->addWidget(m_simulationChartTitle);
    m_simulationChart = new BarChart(content);
    m_simulationChart->setObjectName(QStringLiteral("simulationChart"));
    layout->addWidget(m_simulationChart);
    layout->addStretch();
    return scrollPage(content, this);
}

QWidget *DeckAnalysisView::createSuggestionsPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(6);
    m_onlyOwned = new QCheckBox(tr("Só cartas que eu tenho"), page);
    m_onlyOwned->setObjectName(QStringLiteral("suggestOnlyOwned"));
    m_onlyOwned->setChecked(QSettings().value(kOnlyOwnedKey, false).toBool());
    connect(m_onlyOwned, &QCheckBox::toggled, this, [this](bool checked) {
        QSettings().setValue(kOnlyOwnedKey, checked);
        refreshSuggestions();
    });
    layout->addWidget(m_onlyOwned);
    m_suggestionsStatus = hint(QString(), page);
    m_suggestionsStatus->setObjectName(QStringLiteral("suggestionsStatus"));
    layout->addWidget(m_suggestionsStatus);
    m_suggestionList = new QListWidget(page);
    m_suggestionList->setObjectName(QStringLiteral("suggestions"));
    m_suggestionList->setSelectionMode(QAbstractItemView::NoSelection);
    m_suggestionList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setWheelStep(m_suggestionList);
    m_suggestionList->setFrameShape(QFrame::NoFrame);
    layout->addWidget(m_suggestionList, 1);
    return page;
}

void DeckAnalysisView::setDeck(const QList<analysis::DeckEntry> &entries, const domain::DeckRules &rules,
                               domain::DeckFormat format)
{
    m_entries = entries;
    m_rules = rules;
    m_format = format;
    m_analysis = analysis::analyzeDeck(entries, m_game, rules);
    updateEvaluation();
    updateCurveView();
    updateEnergyView();
    updateAttackersView();
    m_simulationStale = true;
    updateSimulationView();
    m_suggestionsStale = true;
    if (currentIndex() == tabIndex(SuggestionsTab))
        m_suggestionTimer->start();
}

void DeckAnalysisView::invalidateSuggestions()
{
    m_suggestionsStale = true;
    if (currentIndex() == tabIndex(SuggestionsTab))
        m_suggestionTimer->start();
}

int DeckAnalysisView::tabIndex(Tab tab) const
{
    QWidget *page = m_tabPages[tab];
    return page ? indexOf(page) : -1;
}

void DeckAnalysisView::onTabChanged(int index)
{
    if (index == tabIndex(SuggestionsTab) && m_suggestionsStale)
        refreshSuggestions();
}

void DeckAnalysisView::updateEvaluation()
{
    const bool empty = m_analysis.total == 0;
    m_evaluationEmpty->setVisible(empty);
    m_evaluationBody->setVisible(!empty);
    if (empty)
        return;

    m_overallLabel->setText(QString::number(m_analysis.overall));
    QPalette pal = m_overallLabel->palette();
    pal.setColor(QPalette::WindowText, scoreColor(m_analysis.overall));
    m_overallLabel->setPalette(pal);
    // Deck ainda incompleto: as notas mudam conforme as cartas entram
    m_overallCaption->setText(m_analysis.total < m_rules.deckSize
                                  ? tr("%1 (parcial: %2 de %3 cartas)")
                                        .arg(scoreCaption(m_analysis.overall))
                                        .arg(m_analysis.total)
                                        .arg(m_rules.deckSize)
                                  : scoreCaption(m_analysis.overall));

    clearLayout(m_scoresLayout);
    for (const analysis::Score &score : std::as_const(m_analysis.scores)) {
        m_scoresLayout->addWidget(meterRow(score.name, score.value, QString::number(score.value),
                                           scoreColor(score.value), score.tip,
                                           QStringLiteral("score:") + score.key, m_evaluationBody));
    }

    // Gráfico principal: composição (Pokémon). Em Magic a curva de mana fica
    // na aba Curva; aqui só as fontes de cor.
    QList<BarChart::Bar> bars;
    QString colors;
    const bool magic = m_game == domain::Game::Magic;
    m_mainChartTitle->setVisible(!magic);
    m_mainChart->setVisible(!magic);
    if (magic) {
        static const char *names[] = {QT_TR_NOOP("Branco"), QT_TR_NOOP("Azul"), QT_TR_NOOP("Preto"),
                                      QT_TR_NOOP("Vermelho"), QT_TR_NOOP("Verde")};
        for (int c = 0; c < analysis::MagicColorCount; ++c) {
            if (m_analysis.colorDemand[c] == 0 && m_analysis.colorSources[c] == 0)
                continue;
            colors += QStringLiteral("<div><span style='color:%1'>●</span> %2: %3 fonte(s) para %4 mágica(s)</div>")
                          .arg(magicColor(c).darker(c == 0 ? 160 : 100).name(), tr(names[c]))
                          .arg(m_analysis.colorSources[c])
                          .arg(m_analysis.colorDemand[c]);
        }
        colors += tr("<div style='color:#8A8A8A'>Terrenos: %1 (recomendado ~%2)</div>")
                      .arg(m_analysis.lands)
                      .arg(m_analysis.recommendedLands);
    } else {
        m_mainChartTitle->setText(tr("Composição do deck"));
        const int trainers = [this] {
            int count = 0;
            for (const analysis::DeckEntry &e : std::as_const(m_entries)) {
                if (e.type.kind == domain::DeckCardKind::Trainer && e.type.trainer != domain::TrainerKind::Supporter)
                    count += e.quantity;
            }
            return count;
        }();
        const QColor pokemon(0xE5, 0x4B, 0x4B), trainer(0x3B, 0x7D, 0xD8), energy(0xF2, 0xB1, 0x1E);
        bars << BarChart::Bar{tr("Básicos"), double(m_analysis.basics), pokemon, tr("Pokémon Básicos")}
             << BarChart::Bar{tr("Est. 1"), double(m_analysis.stage1), pokemon, tr("Pokémon de Estágio 1")}
             << BarChart::Bar{tr("Est. 2"), double(m_analysis.stage2), pokemon, tr("Pokémon de Estágio 2")}
             << BarChart::Bar{tr("Apoiad."), double(m_analysis.supporters), trainer, tr("Apoiadores")}
             << BarChart::Bar{tr("Outros T."), double(trainers), trainer, tr("Itens, Ferramentas e Estádios")}
             << BarChart::Bar{tr("Energias"), double(m_analysis.energies), energy, tr("Energias")};
        if (!m_analysis.brokenLines.isEmpty())
            colors = tr("<div style='color:#C62828'>Linhas incompletas: %1</div>")
                         .arg(m_analysis.brokenLines.join(QStringLiteral(", ")).toHtmlEscaped());
    }
    m_mainChart->setBars(bars);
    m_colorsLabel->setText(colors);
    m_colorsLabel->setVisible(!colors.isEmpty());

    clearLayout(m_probabilityLayout);
    int index = 0;
    for (const analysis::Probability &probability : std::as_const(m_analysis.probabilities)) {
        const int value = int(std::lround(probability.value * 100));
        m_probabilityLayout->addWidget(meterRow(probability.label, value, percent(probability.value),
                                                scoreColor(value), probability.tip,
                                                QStringLiteral("probability:%1").arg(index++), m_evaluationBody));
    }

    QString html;
    for (const analysis::Finding &finding : std::as_const(m_analysis.findings)) {
        QString icon, color;
        switch (finding.severity) {
        case Severity::Problem:
            icon = QStringLiteral("✖");
            color = QStringLiteral("#C62828");
            break;
        case Severity::Warning:
            icon = QStringLiteral("▲");
            color = QStringLiteral("#D97A00");
            break;
        case Severity::Info:
            icon = QStringLiteral("ℹ");
            color = QStringLiteral("#3B7DD8");
            break;
        case Severity::Good:
            icon = QStringLiteral("✔");
            color = QStringLiteral("#2E9E5B");
            break;
        }
        html += QStringLiteral("<p style='margin:0 0 6px 0'><span style='color:%1'>%2</span> <b>%3</b><br>"
                               "<span style='color:#8A8A8A'>%4</span></p>")
                    .arg(color, icon, finding.title.toHtmlEscaped(), finding.detail.toHtmlEscaped());
    }
    if (html.isEmpty())
        html = tr("<span style='color:#8A8A8A'>Nada a apontar por enquanto.</span>");
    m_findingsLabel->setText(html);
}

void DeckAnalysisView::runSimulation()
{
    const int games = m_gamesBox->currentData().toInt();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    m_simulation = analysis::simulateGoldfish(m_entries, m_game, games);
    QApplication::restoreOverrideCursor();
    m_simulationStale = false;
    updateSimulationView();
}

void DeckAnalysisView::updateSimulationView()
{
    const int total = m_analysis.total;
    m_simulateButton->setEnabled(total >= 8);
    if (total < 8) {
        m_simulationStatus->setText(tr("Coloque pelo menos 8 cartas no deck para simular."));
    } else if (m_simulation.games == 0) {
        m_simulationStatus->setText(tr("Clique em \"Simular\" para jogar o deck."));
    } else if (m_simulationStale) {
        m_simulationStatus->setText(tr("O deck mudou desde a última simulação. Clique em \"Simular\" de novo."));
    } else {
        m_simulationStatus->setText(tr("%1 partidas simuladas, alternando quem começa.")
                                        .arg(QLocale().toString(m_simulation.games)));
    }
    const bool show = m_simulation.games > 0;
    m_simulationLabel->setVisible(show);
    m_simulationChart->setVisible(show);
    m_simulationChartTitle->setVisible(show);
    if (!show)
        return;

    const analysis::SimulationResult &s = m_simulation;
    auto row = [](const QString &name, const QString &value, const QString &tip) {
        return QStringLiteral("<tr><td style='padding:2px 8px 2px 0' title='%3'>%1</td>"
                              "<td align='right'><b>%2</b></td></tr>")
            .arg(name.toHtmlEscaped(), value, tip.toHtmlEscaped());
    };
    QString html = QStringLiteral("<table width='100%'>");
    QList<BarChart::Bar> bars;
    if (s.game == domain::Game::Magic) {
        html += row(tr("Mulligans por partida"), QLocale().toString(s.mulligansPerGame, 'f', 2),
                    tr("Mãos com menos de 2 ou mais de 5 terrenos"));
        html += row(tr("Travou na mana (≤ 2 terrenos no turno 4)"), percent(s.screwRate), QString());
        html += row(tr("Excesso de terrenos no turno 6"), percent(s.floodRate),
                    tr("6+ terrenos em jogo e nenhuma mágica na mão"));
        html += row(tr("Jogou mágica nos turnos 2, 3 e 4"), percent(s.curveOutRate), QString());
        html += row(tr("Turno médio da 1ª mágica"), QLocale().toString(s.firstSpellTurn, 'f', 1), QString());
        if (s.manaUsed.size() >= 4)
            html += row(tr("Mana usada no turno 4"), percent(s.manaUsed.at(3)),
                        tr("Parte da mana disponível gasta em mágicas"));
        m_simulationChartTitle->setText(tr("Terrenos em jogo por turno (média)"));
        for (int t = 0; t < s.landsInPlay.size(); ++t)
            bars << BarChart::Bar{tr("T%1").arg(t + 1), s.landsInPlay.at(t), QColor(0x8B, 0x6B, 0x3D),
                                  tr("Turno %1: %2 terreno(s) e %3 da mana usada")
                                      .arg(t + 1)
                                      .arg(QLocale().toString(s.landsInPlay.at(t), 'f', 1), percent(s.manaUsed.at(t)))};
        m_simulationChart->setPercent(false);
        m_simulationChart->setDecimals(1);
    } else {
        html += row(tr("Mulligans por partida"), QLocale().toString(s.mulligansPerGame, 'f', 2),
                    tr("Mãos sem Pokémon Básico"));
        html += row(tr("Turno médio do 1º ataque"),
                    s.firstAttackTurn > 0 ? QLocale().toString(s.firstAttackTurn, 'f', 1) : QStringLiteral("—"),
                    tr("Ativo com Energia suficiente para atacar"));
        html += row(tr("Nunca atacou em %1 turnos").arg(s.turns), percent(s.neverAttackedRate), QString());
        html += row(tr("Pokémon no Banco no turno 2"), QLocale().toString(s.benchTurn2, 'f', 1), QString());
        if (s.stage2ByTurn4 >= 0)
            html += row(tr("Estágio 2 em jogo até o turno 4"), percent(s.stage2ByTurn4), QString());
        m_simulationChartTitle->setText(tr("Partidas com ataque possível até cada turno"));
        for (int t = 0; t < s.attackReady.size(); ++t)
            bars << BarChart::Bar{tr("T%1").arg(t + 1), s.attackReady.at(t), QColor(0xE5, 0x4B, 0x4B),
                                  tr("Até o turno %1: %2 das partidas").arg(t + 1).arg(percent(s.attackReady.at(t)))};
        m_simulationChart->setPercent(true);
        m_simulationChart->setMaximum(1.0);
    }
    html += QStringLiteral("</table>");
    m_simulationLabel->setText(html);
    m_simulationChart->setBars(bars);
}

void DeckAnalysisView::refreshSuggestions()
{
    m_suggestionTimer->stop();
    m_suggestionsStale = false;
    m_suggestions.clear();
    if (m_entries.isEmpty() || !m_candidates) {
        updateSuggestionsView();
        return;
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const analysis::CoOccurrence co = m_coOccurrence ? m_coOccurrence() : analysis::CoOccurrence();
    analysis::RecommendOptions options;
    options.game = m_game;
    options.format = m_format;
    options.onlyOwned = m_onlyOwned->isChecked();
    m_suggestions = analysis::recommendCards(m_entries, m_analysis, m_candidates(), co, options);
    QApplication::restoreOverrideCursor();
    m_suggestionsStatus->setProperty("decks", co.deckCount());
    updateSuggestionsView();
}

void DeckAnalysisView::updateSuggestionsView()
{
    m_suggestionList->clear();
    if (m_entries.isEmpty()) {
        m_suggestionsStatus->setText(tr("Coloque cartas no deck para receber sugestões."));
        return;
    }
    const int decks = m_suggestionsStatus->property("decks").toInt();
    QString status = m_suggestions.isEmpty()
                         ? tr("Nenhuma sugestão agora: o deck não tem lacunas claras ou faltam cartas que combinem.")
                         : tr("%n carta(s) que combinam com o deck, da mais indicada para a menos.", nullptr,
                              int(m_suggestions.size()));
    status += u' ' + (decks > 0 ? tr("Inclui o que aparece junto nos seus outros %n deck(s).", nullptr, decks)
                                : tr("Com mais decks salvos, as sugestões também usam o que você costuma "
                                     "jogar junto."));
    m_suggestionsStatus->setText(status);

    for (const analysis::Suggestion &suggestion : std::as_const(m_suggestions)) {
        auto *item = new QListWidgetItem(m_suggestionList);
        auto *row = new QFrame(m_suggestionList);
        row->setFrameShape(QFrame::StyledPanel);
        auto *layout = new QHBoxLayout(row);
        layout->setContentsMargins(8, 6, 6, 6);
        layout->setSpacing(6);
        auto *text = new QLabel(row);
        text->setWordWrap(true);
        text->setTextFormat(Qt::RichText);
        QString reasons;
        for (const QString &reason : suggestion.reasons)
            reasons += QStringLiteral("<br><span style='color:#8A8A8A'>• %1</span>").arg(reason.toHtmlEscaped());
        const QString owned = suggestion.owned > 0
                                  ? tr(" <span style='color:#2E9E5B'>(você tem %1)</span>").arg(suggestion.owned)
                                  : QString();
        text->setText(QStringLiteral("<b>%1</b>%2%3").arg(suggestion.name.toHtmlEscaped(), owned, reasons));
        layout->addWidget(text, 1);
        auto *add = new QToolButton(row);
        add->setText(QStringLiteral("+"));
        add->setObjectName(QStringLiteral("addSuggestion"));
        add->setToolTip(tr("Pôr uma cópia no deck"));
        add->setCursor(Qt::PointingHandCursor);
        add->setFixedSize(28, 28);
        const QString cardId = suggestion.cardId;
        const int variant = suggestion.variant;
        connect(add, &QToolButton::clicked, this, [this, cardId, variant] { emit addCardRequested(cardId, variant); });
        layout->addWidget(add, 0, Qt::AlignTop);
        row->adjustSize();
        item->setSizeHint(QSize(0, row->sizeHint().height() + 4));
        m_suggestionList->setItemWidget(item, row);
    }
}

QWidget *DeckAnalysisView::createCurvePage()
{
    auto *content = new QWidget(this);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(4);

    m_curveEmpty = hint(tr("Coloque mágicas (cartas que não são terreno) no deck para ver a curva de mana."), content);
    m_curveEmpty->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_curveEmpty);

    m_curveBody = new QWidget(content);
    auto *body = new QVBoxLayout(m_curveBody);
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(4);

    // Custo médio em destaque, com mediana, média com terrenos e soma ao lado
    auto *averageRow = new QHBoxLayout;
    m_curveAverage = new QLabel(m_curveBody);
    m_curveAverage->setObjectName(QStringLiteral("curveAverage"));
    QFont big = m_curveAverage->font();
    big.setPointSize(big.pointSize() + 14);
    big.setBold(true);
    m_curveAverage->setFont(big);
    m_curveAverage->setToolTip(tr("Custo de mana médio das mágicas (terrenos não entram)"));
    averageRow->addWidget(m_curveAverage);
    auto *averageText = new QVBoxLayout;
    auto *averageCaption = new QLabel(tr("Custo médio de mana"), m_curveBody);
    QFont captionFont = averageCaption->font();
    captionFont.setBold(true);
    captionFont.setPointSize(captionFont.pointSize() + 2);
    averageCaption->setFont(captionFont);
    averageText->addWidget(averageCaption);
    m_curveSummary = hint(QString(), m_curveBody);
    m_curveSummary->setObjectName(QStringLiteral("curveSummary"));
    averageText->addWidget(m_curveSummary);
    averageRow->addLayout(averageText, 1);
    body->addLayout(averageRow);

    m_curveProfile = new QLabel(m_curveBody);
    m_curveProfile->setObjectName(QStringLiteral("curveProfile"));
    m_curveProfile->setWordWrap(true);
    m_curveProfile->setTextFormat(Qt::RichText);
    body->addWidget(m_curveProfile);

    body->addWidget(heading(tr("Mágicas por custo"), m_curveBody));
    m_curveChart = new BarChart(m_curveBody);
    m_curveChart->setObjectName(QStringLiteral("curveChart"));
    body->addWidget(m_curveChart);

    body->addWidget(heading(tr("Criaturas por custo"), m_curveBody));
    m_creatureCurveChart = new BarChart(m_curveBody);
    m_creatureCurveChart->setObjectName(QStringLiteral("creatureCurveChart"));
    body->addWidget(m_creatureCurveChart);

    body->addWidget(heading(tr("Custo a custo"), m_curveBody));
    m_curveTable = new QLabel(m_curveBody);
    m_curveTable->setObjectName(QStringLiteral("curveTable"));
    m_curveTable->setTextFormat(Qt::RichText);
    m_curveTable->setWordWrap(true);
    body->addWidget(m_curveTable);
    body->addWidget(hint(tr("\"Terrenos no turno\": chance de ter, jogando primeiro, terrenos suficientes "
                            "para pagar o custo no turno igual a ele (sem contar aceleradores)."),
                         m_curveBody));

    body->addWidget(heading(tr("Custo médio por tipo"), m_curveBody));
    m_curveByType = new QLabel(m_curveBody);
    m_curveByType->setObjectName(QStringLiteral("curveByType"));
    m_curveByType->setTextFormat(Qt::RichText);
    m_curveByType->setWordWrap(true);
    body->addWidget(m_curveByType);

    layout->addWidget(m_curveBody);
    layout->addStretch();
    return scrollPage(content, this);
}

void DeckAnalysisView::updateCurveView()
{
    if (!m_curveBody)
        return; // Pokémon: a aba não existe
    const analysis::DeckAnalysis &a = m_analysis;
    int spells = 0;
    for (const int count : a.manaCurve)
        spells += count;
    const bool empty = spells == 0;
    m_curveEmpty->setVisible(empty);
    m_curveBody->setVisible(!empty);
    if (empty)
        return;

    const QLocale locale;
    auto twoDecimals = [&](double value) { return locale.toString(value, 'f', 2); };
    const bool wholeMedian = a.medianManaValue == std::floor(a.medianManaValue);
    m_curveAverage->setText(twoDecimals(a.averageManaValue));
    m_curveSummary->setText(tr("Mediana %1 · com terrenos %2 · soma %3 em %n mágica(s)", nullptr, spells)
                                .arg(locale.toString(a.medianManaValue, 'f', wholeMedian ? 0 : 1))
                                .arg(twoDecimals(a.averageManaValueWithLands))
                                .arg(a.totalManaValue));

    // Perfil pela média: Commander tem curva naturalmente mais alta
    const double shift = m_rules.deckSize >= 100 ? 0.5 : 0.0;
    QString profile;
    QColor profileColor;
    if (a.averageManaValue < 2.5 + shift) {
        profile = tr("Curva baixa (agressiva): o deck joga cedo e pressiona nos primeiros turnos.");
        profileColor = QColor(0xC0, 0x39, 0x2B);
    } else if (a.averageManaValue <= 3.5 + shift) {
        profile = tr("Curva média (midrange): equilíbrio entre jogadas cedo e cartas fortes no meio do jogo.");
        profileColor = QColor(0x2E, 0x9E, 0x5B);
    } else {
        profile = tr("Curva alta (controle ou rampa): precisa sobreviver ao começo ou acelerar a mana.");
        profileColor = QColor(0x2F, 0x7F, 0xC8);
    }
    m_curveProfile->setText(QStringLiteral("<span style='color:%1'>●</span> %2")
                                .arg(profileColor.name(), profile.toHtmlEscaped()));

    auto costLabel = [](int i) { return i == 7 ? QStringLiteral("7+") : QString::number(i); };
    QList<BarChart::Bar> bars;
    QList<BarChart::Bar> creatureBars;
    for (int i = 0; i < int(a.manaCurve.size()); ++i) {
        const QString label = costLabel(i);
        bars << BarChart::Bar{label, double(a.manaCurve[i]), QColor(0x3B, 0x7D, 0xD8),
                              tr("%n mágica(s) de custo %1", nullptr, a.manaCurve[i]).arg(label)};
        creatureBars << BarChart::Bar{label, double(a.creatureCurve[i]), QColor(0xB0, 0x5A, 0x2C),
                                      tr("%n criatura(s) de custo %1", nullptr, a.creatureCurve[i]).arg(label)};
    }
    m_curveChart->setBars(bars);
    m_creatureCurveChart->setBars(creatureBars);

    // Tabela: quantidade, fatia, acumulado e chance de ter os terrenos no turno
    QString table = QStringLiteral("<table width='100%' cellspacing='0' cellpadding='2'>"
                                   "<tr style='color:#8A8A8A'><td>%1</td><td align='right'>%2</td>"
                                   "<td align='right'>%3</td><td align='right'>%4</td>"
                                   "<td align='right'>%5</td></tr>")
                        .arg(tr("Custo"), tr("Qtd."), tr("%"), tr("Acum."), tr("Terrenos no turno"));
    int cumulative = 0;
    for (int i = 0; i < int(a.manaCurve.size()); ++i) {
        cumulative += a.manaCurve[i];
        QString lands = QStringLiteral("—");
        if (i > 0) {
            // Jogando primeiro: 7 cartas + 1 por turno a partir do 2º
            const double chance = analysis::hypergeometricAtLeast(a.total, a.lands, 7 + i - 1, i);
            lands = percent(chance);
        }
        table += QStringLiteral("<tr><td>%1</td><td align='right'><b>%2</b></td><td align='right'>%3</td>"
                                "<td align='right'>%4</td><td align='right'>%5</td></tr>")
                     .arg(costLabel(i))
                     .arg(a.manaCurve[i])
                     .arg(percent(double(a.manaCurve[i]) / spells), percent(double(cumulative) / spells), lands);
    }
    table += QStringLiteral("</table>");
    m_curveTable->setText(table);

    // Custo médio por tipo principal
    struct KindSum
    {
        domain::DeckCardKind kind;
        const char *name;
        int count = 0;
        int sum = 0;
    };
    KindSum kinds[] = {{domain::DeckCardKind::Creature, QT_TR_NOOP("Criaturas")},
                       {domain::DeckCardKind::Planeswalker, QT_TR_NOOP("Planeswalkers")},
                       {domain::DeckCardKind::Battle, QT_TR_NOOP("Batalhas")},
                       {domain::DeckCardKind::Instant, QT_TR_NOOP("Mágicas Instantâneas")},
                       {domain::DeckCardKind::Sorcery, QT_TR_NOOP("Feitiços")},
                       {domain::DeckCardKind::Artifact, QT_TR_NOOP("Artefatos")},
                       {domain::DeckCardKind::Enchantment, QT_TR_NOOP("Encantamentos")}};
    for (const analysis::DeckEntry &e : std::as_const(m_entries)) {
        if (e.type.manaValue < 0)
            continue;
        for (KindSum &k : kinds) {
            if (k.kind == e.type.kind) {
                k.count += e.quantity;
                k.sum += e.type.manaValue * e.quantity;
            }
        }
    }
    QString byType;
    for (const KindSum &k : kinds) {
        if (k.count == 0)
            continue;
        byType += QStringLiteral("<div>%1: <b>%2</b> <span style='color:#8A8A8A'>(%3)</span></div>")
                      .arg(tr(k.name), twoDecimals(double(k.sum) / k.count),
                           tr("%n carta(s)", nullptr, k.count));
    }
    m_curveByType->setText(byType);
}

namespace {

// Rótulo de texto rico com quebra de linha (tabelas e listas das abas)
QLabel *richLabel(const QString &objectName, QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setObjectName(objectName);
    label->setTextFormat(Qt::RichText);
    label->setWordWrap(true);
    return label;
}

// Página com dica de vazio e corpo; o corpo recebe o leiaute
QWidget *emptyAndBody(const QString &emptyText, QLabel **empty, QWidget **body, QVBoxLayout **bodyLayout,
                      QWidget *parent)
{
    auto *content = new QWidget(parent);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(4);
    *empty = hint(emptyText, content);
    (*empty)->setAlignment(Qt::AlignCenter);
    layout->addWidget(*empty);
    *body = new QWidget(content);
    *bodyLayout = new QVBoxLayout(*body);
    (*bodyLayout)->setContentsMargins(0, 0, 0, 0);
    (*bodyLayout)->setSpacing(4);
    layout->addWidget(*body);
    layout->addStretch();
    return content;
}

QString stageShortName(domain::PokemonStage stage)
{
    switch (stage) {
    case domain::PokemonStage::Basic:
        return QCoreApplication::translate("DeckAnalysisView", "Básico");
    case domain::PokemonStage::Stage1:
        return QCoreApplication::translate("DeckAnalysisView", "Est. 1");
    case domain::PokemonStage::Stage2:
        return QCoreApplication::translate("DeckAnalysisView", "Est. 2");
    default:
        return QCoreApplication::translate("DeckAnalysisView", "Outro");
    }
}

const QString kTableStart = QStringLiteral("<table width='100%' cellspacing='0' cellpadding='2'>");
const QString kMuted = QStringLiteral("#8A8A8A");

} // namespace

QWidget *DeckAnalysisView::createEnergyPage()
{
    QVBoxLayout *body = nullptr;
    QWidget *content = emptyAndBody(tr("Coloque Pokémon com ataques no deck para ver a análise de Energia."),
                                    &m_energyEmpty, &m_energyBody, &body, this);

    // Custo médio de ataque em destaque
    auto *averageRow = new QHBoxLayout;
    m_energyAverage = new QLabel(m_energyBody);
    m_energyAverage->setObjectName(QStringLiteral("attackCostAverage"));
    QFont big = m_energyAverage->font();
    big.setPointSize(big.pointSize() + 14);
    big.setBold(true);
    m_energyAverage->setFont(big);
    m_energyAverage->setToolTip(tr("Energias do ataque principal (o de maior dano), na média das cópias"));
    averageRow->addWidget(m_energyAverage);
    auto *averageText = new QVBoxLayout;
    auto *caption = new QLabel(tr("Custo médio de ataque"), m_energyBody);
    QFont captionFont = caption->font();
    captionFont.setBold(true);
    captionFont.setPointSize(captionFont.pointSize() + 2);
    caption->setFont(captionFont);
    averageText->addWidget(caption);
    m_energySummary = hint(QString(), m_energyBody);
    m_energySummary->setObjectName(QStringLiteral("energySummary"));
    averageText->addWidget(m_energySummary);
    averageRow->addLayout(averageText, 1);
    body->addLayout(averageRow);

    body->addWidget(heading(tr("Atacantes por custo"), m_energyBody));
    m_attackCostChart = new BarChart(m_energyBody);
    m_attackCostChart->setObjectName(QStringLiteral("attackCostChart"));
    body->addWidget(m_attackCostChart);

    body->addWidget(heading(tr("Energias até o turno"), m_energyBody));
    m_energyTurns = richLabel(QStringLiteral("energyTurns"), m_energyBody);
    body->addWidget(m_energyTurns);
    body->addWidget(hint(tr("Chance de ter comprado Energias para ligar uma por turno, jogando primeiro "
                            "(sem contar aceleradores e busca)."),
                         m_energyBody));

    body->addWidget(heading(tr("Pedido × oferta por tipo"), m_energyBody));
    m_energyTypes = richLabel(QStringLiteral("energyTypes"), m_energyBody);
    body->addWidget(m_energyTypes);

    body->addWidget(heading(tr("Primeiro ataque"), m_energyBody));
    m_firstAttacks = richLabel(QStringLiteral("firstAttacks"), m_energyBody);
    body->addWidget(m_firstAttacks);
    body->addWidget(hint(tr("Turno mais cedo, jogando primeiro: ninguém ataca nem evolui no 1º turno; "
                            "Estágio 2 no 3º (no 2º com Doce Raro); uma Energia ligada por turno."),
                         m_energyBody));
    return scrollPage(content, this);
}

void DeckAnalysisView::updateEnergyView()
{
    if (!m_energyBody)
        return; // Magic: a aba não existe
    const analysis::DeckAnalysis &a = m_analysis;
    const bool empty = a.attackers.isEmpty();
    m_energyEmpty->setVisible(empty);
    m_energyBody->setVisible(!empty);
    if (empty)
        return;

    const QLocale locale;
    m_energyAverage->setText(locale.toString(a.averageAttackCost, 'f', 2));
    m_energySummary->setText(tr("%n atacante(s) · %1 Energias · %2 aceleradores", nullptr, a.attackerCopies)
                                 .arg(a.energies)
                                 .arg(a.energyAccelerators));

    QList<BarChart::Bar> bars;
    for (int i = 0; i < int(a.attackCostCurve.size()); ++i) {
        const QString label = i == 4 ? QStringLiteral("4+") : QString::number(i);
        bars << BarChart::Bar{label, double(a.attackCostCurve[i]), QColor(0xF2, 0xB1, 0x1E),
                              tr("%n atacante(s) com ataque de %1 Energia(s)", nullptr, a.attackCostCurve[i])
                                  .arg(label)};
    }
    m_attackCostChart->setBars(bars);

    // Turno a turno: chance de ter as Energias e atacantes que já podem atacar
    QString turns = kTableStart
                    + QStringLiteral("<tr style='color:%1'><td>%2</td><td align='right'>%3</td>"
                                     "<td align='right'>%4</td></tr>")
                          .arg(kMuted, tr("Turno"), tr("Ter as Energias"), tr("Atacantes de custo até"));
    for (int t = 1; t <= int(a.energyByTurn.size()); ++t) {
        int ready = 0;
        for (const analysis::Attacker &attacker : a.attackers) {
            if (attacker.cost <= t)
                ready += attacker.copies;
        }
        turns += QStringLiteral("<tr><td>%1º</td><td align='right'><b>%2</b></td><td align='right'>%3</td></tr>")
                     .arg(t)
                     .arg(percent(a.energyByTurn[t - 1]),
                          tr("%1 Energia(s): %2 cópia(s)").arg(t).arg(ready));
    }
    m_energyTurns->setText(turns + QStringLiteral("</table>"));

    // Pedido (símbolos do ataque principal) × oferta (Energias do deck)
    QString types = kTableStart
                    + QStringLiteral("<tr style='color:%1'><td>%2</td><td align='right'>%3</td>"
                                     "<td align='right'>%4</td></tr>")
                          .arg(kMuted, tr("Tipo"), tr("Pedido"), tr("Energias"));
    const int colorlessIndex = int(domain::ElementType::Colorless);
    for (const domain::ElementType element : domain::gameElements(domain::Game::Pokemon)) {
        const int i = int(element);
        if (i == colorlessIndex || (a.energyDemand[i] == 0 && a.energySupply[i] == 0))
            continue;
        const bool missing = a.energyDemand[i] > 0 && a.energySupply[i] == 0;
        types += QStringLiteral("<tr><td><span style='color:%1'>●</span> %2</td><td align='right'>%3</td>"
                                "<td align='right' style='color:%4'><b>%5</b></td></tr>")
                     .arg(elementColor(element).name(), elementName(element).toHtmlEscaped())
                     .arg(a.energyDemand[i])
                     .arg(missing ? QStringLiteral("#C62828") : QStringLiteral("inherit"))
                     .arg(a.energySupply[i]);
    }
    types += QStringLiteral("</table>");
    if (a.energyDemand[colorlessIndex] > 0) {
        types += QStringLiteral("<div style='color:%1'>%2</div>")
                     .arg(kMuted, tr("Incolor: %n símbolo(s), pagos com qualquer Energia.", nullptr,
                                     a.energyDemand[colorlessIndex]));
    }
    types += QStringLiteral("<div style='color:%1'>%2</div>")
                 .arg(kMuted, tr("Pedido: símbolos do ataque principal somados pelas cópias."));
    m_energyTypes->setText(types);

    // Atacante a atacante
    QString first = kTableStart
                    + QStringLiteral("<tr style='color:%1'><td>%2</td><td align='right'>%3</td>"
                                     "<td align='right'>%4</td><td align='right'>%5</td></tr>")
                          .arg(kMuted, tr("Pokémon"), tr("Custo"), tr("Turno"), tr("Chance"));
    for (const analysis::Attacker &attacker : a.attackers) {
        first += QStringLiteral("<tr><td>%1 <span style='color:%2'>×%3 · %4</span></td>"
                                "<td align='right'>%5</td><td align='right'>%6º</td>"
                                "<td align='right'><b>%7</b></td></tr>")
                     .arg(attacker.name.toHtmlEscaped(), kMuted)
                     .arg(attacker.copies)
                     .arg(stageShortName(attacker.stage))
                     .arg(attacker.cost)
                     .arg(attacker.firstTurn)
                     .arg(percent(attacker.readyChance));
    }
    m_firstAttacks->setText(first + QStringLiteral("</table>"));
}

QWidget *DeckAnalysisView::createAttackersPage()
{
    QVBoxLayout *body = nullptr;
    QWidget *content = emptyAndBody(tr("Coloque Pokémon no deck para ver os atacantes e a defesa."),
                                    &m_attackersEmpty, &m_attackersBody, &body, this);

    body->addWidget(heading(tr("Dano por Energia"), m_attackersBody));
    m_damageTable = richLabel(QStringLiteral("damageTable"), m_attackersBody);
    body->addWidget(m_damageTable);
    body->addWidget(hint(tr("Golpes para nocautear um alvo de 220 HP (Pokémon ex comum) e de 330 HP (ex de "
                            "Estágio 2), sem fraqueza. \"+\": o dano pode ser maior."),
                         m_attackersBody));

    body->addWidget(heading(tr("Prêmios"), m_attackersBody));
    m_prizesLabel = richLabel(QStringLiteral("prizes"), m_attackersBody);
    body->addWidget(m_prizesLabel);

    body->addWidget(heading(tr("Fraquezas"), m_attackersBody));
    m_weaknessLayout = new QVBoxLayout;
    m_weaknessLayout->setSpacing(2);
    body->addLayout(m_weaknessLayout);

    body->addWidget(heading(tr("Recuo"), m_attackersBody));
    m_retreatLabel = richLabel(QStringLiteral("retreat"), m_attackersBody);
    body->addWidget(m_retreatLabel);

    body->addWidget(heading(tr("HP dos Básicos"), m_attackersBody));
    m_basicHpLabel = richLabel(QStringLiteral("basicHp"), m_attackersBody);
    body->addWidget(m_basicHpLabel);

    body->addWidget(heading(tr("Linhas de evolução"), m_attackersBody));
    m_linesLabel = richLabel(QStringLiteral("evolutionLines"), m_attackersBody);
    body->addWidget(m_linesLabel);
    return scrollPage(content, this);
}

void DeckAnalysisView::updateAttackersView()
{
    if (!m_attackersBody)
        return; // Magic: a aba não existe
    const analysis::DeckAnalysis &a = m_analysis;
    const bool empty = a.pokemon == 0;
    m_attackersEmpty->setVisible(empty);
    m_attackersBody->setVisible(!empty);
    if (empty)
        return;
    const QLocale locale;

    // Dano por Energia, do mais eficiente para o menos
    QList<analysis::Attacker> byEfficiency = a.attackers;
    std::stable_sort(byEfficiency.begin(), byEfficiency.end(), [](const auto &x, const auto &y) {
        return x.damagePerEnergy() > y.damagePerEnergy();
    });
    auto hits = [](const analysis::Attacker &attacker, int hp) {
        const int n = attacker.hitsToKnockOut(hp);
        return n == 0 ? QStringLiteral("—") : QString::number(n);
    };
    QString damage = kTableStart
                     + QStringLiteral("<tr style='color:%1'><td>%2</td><td align='right'>%3</td>"
                                      "<td align='right'>%4</td><td align='right'>220</td>"
                                      "<td align='right'>330</td></tr>")
                           .arg(kMuted, tr("Pokémon / ataque"), tr("Dano"), tr("Por Energia"));
    for (const analysis::Attacker &attacker : std::as_const(byEfficiency)) {
        const QString dmg = attacker.damage > 0
                                ? QString::number(attacker.damage) + (attacker.damagePlus ? QStringLiteral("+") : QString())
                                : QStringLiteral("—");
        damage += QStringLiteral("<tr><td>%1<br><span style='color:%2'>%3 · %4 Energia(s)</span></td>"
                                 "<td align='right'><b>%5</b></td><td align='right'>%6</td>"
                                 "<td align='right'>%7</td><td align='right'>%8</td></tr>")
                      .arg(attacker.name.toHtmlEscaped(), kMuted,
                           (attacker.attackName.isEmpty() ? tr("Ataque") : attacker.attackName).toHtmlEscaped())
                      .arg(attacker.cost)
                      .arg(dmg,
                           attacker.damage > 0 ? locale.toString(attacker.damagePerEnergy(), 'f', 0)
                                               : QStringLiteral("—"),
                           hits(attacker, 220), hits(attacker, 330));
    }
    m_damageTable->setText(byEfficiency.isEmpty() ? tr("Nenhum Pokémon com ataque.")
                                                  : damage + QStringLiteral("</table>"));

    // Prêmios
    const int singlePrize = a.pokemon - a.multiPrizeCopies;
    m_prizesLabel->setText(
        tr("<div>%1 de 1 prêmio · %2 de 2 prêmios · %3 de 3 prêmios</div>"
           "<div>O oponente precisa de no mínimo <b>%4</b> nocaute(s) para pegar os 6 prêmios.</div>")
            .arg(singlePrize)
            .arg(a.multiPrizeCopies - a.threePrizeCopies)
            .arg(a.threePrizeCopies)
            .arg(a.minKnockouts));

    // Fraquezas: barra com a parte dos Pokémon fracos a cada tipo
    clearLayout(m_weaknessLayout);
    bool anyWeakness = false;
    for (const domain::ElementType element : domain::gameElements(domain::Game::Pokemon)) {
        const int count = a.weaknessCount[int(element)];
        if (count == 0)
            continue;
        anyWeakness = true;
        const double share = double(count) / a.pokemon;
        m_weaknessLayout->addWidget(meterRow(elementName(element), int(std::lround(share * 100)),
                                             tr("%1 · %2").arg(count).arg(percent(share)),
                                             share >= 0.6 ? QColor(0xC6, 0x28, 0x28) : elementColor(element),
                                             tr("%n Pokémon fraco(s) a %1", nullptr, count).arg(elementName(element)),
                                             QStringLiteral("weakness:") + domain::elementKey(element),
                                             m_attackersBody));
    }
    if (!anyWeakness)
        m_weaknessLayout->addWidget(hint(tr("Nenhuma fraqueza informada pela fonte."), m_attackersBody));

    // Recuo
    m_retreatLabel->setText(tr("<div>Recuo médio <b>%1</b> · %2 Pokémon com recuo 3 ou mais</div>"
                               "<div style='color:%4'>Cartas de troca no deck: %3</div>")
                                .arg(locale.toString(a.averageRetreat, 'f', 1))
                                .arg(a.heavyRetreat)
                                .arg(a.switchCards)
                                .arg(kMuted));

    // HP dos Básicos
    m_basicHpLabel->setText(a.averageBasicHp > 0
                                ? tr("<div>Média <b>%1</b> · menor %2</div>"
                                     "<div style='color:%3'>Básicos de pouco HP abrem a partida vulneráveis "
                                     "a nocautes no 1º ataque do oponente.</div>")
                                      .arg(locale.toString(a.averageBasicHp, 'f', 0))
                                      .arg(a.minBasicHp)
                                      .arg(kMuted)
                                : tr("HP não informado pela fonte."));

    // Linhas de evolução: Básico-Estágio 1-Estágio 2
    QString lines;
    for (const analysis::EvolutionLine &line : a.evolutionLines) {
        lines += QStringLiteral("<div>%1: <b>%2-%3%4</b></div>")
                     .arg(line.basic.toHtmlEscaped())
                     .arg(line.basics)
                     .arg(line.stage1)
                     .arg(line.stage2 > 0 ? QStringLiteral("-%1").arg(line.stage2) : QString());
    }
    if (lines.isEmpty())
        lines = tr("<div>Nenhuma linha de evolução no deck.</div>");
    lines += QStringLiteral("<div style='color:%1'>%2</div>")
                 .arg(kMuted, a.rareCandy > 0 ? tr("Doce Raro: %1 cópia(s).").arg(a.rareCandy)
                                              : tr("Sem Doce Raro. Proporção comum: 4-3-2 ou 4-2-3 com Doce Raro."));
    m_linesLabel->setText(lines);
}

} // namespace vx::ui
