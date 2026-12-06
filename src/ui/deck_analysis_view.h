#pragma once

#include "analysis/deck_analysis.h"
#include "analysis/deck_recommender.h"
#include "analysis/goldfish.h"

#include <QTabWidget>

#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QTimer;
class QVBoxLayout;

namespace vx::ui {

class BarChart;

// Painel lateral do editor de deck, em abas:
//   Resumo    : contagem por tipo e regras do formato (widget do editor)
//   Avaliação : notas, gráficos, probabilidades e pontos fortes/fracos
//   Simulação : N partidas jogadas sozinho (goldfish), com regras simples
//   Sugestões : cartas que combinam com o deck; [+] põe no deck
//   Curva     : (Magic) custo médio, curva por custo e chance de jogar no turno
// Tudo calculado no computador, sem IA e sem internet.
class DeckAnalysisView : public QTabWidget
{
    Q_OBJECT

public:
    using CandidateProvider = std::function<const QList<analysis::Candidate> &()>;
    using CoOccurrenceProvider = std::function<analysis::CoOccurrence()>;

    // `summary`: aba Resumo (o painel de estatísticas do editor)
    DeckAnalysisView(domain::Game game, QWidget *summary, QWidget *parent = nullptr);

    // Deck mudou: refaz a avaliação; simulação e sugestões ficam pendentes
    // até a aba aparecer
    void setDeck(const QList<analysis::DeckEntry> &entries, const domain::DeckRules &rules,
                 domain::DeckFormat format);
    // Cartas que podem ser sugeridas (catálogo) e decks salvos (coocorrência)
    void setCandidateProvider(CandidateProvider provider) { m_candidates = std::move(provider); }
    void setCoOccurrenceProvider(CoOccurrenceProvider provider) { m_coOccurrence = std::move(provider); }
    // Catálogo ou decks salvos mudaram: as sugestões são refeitas
    void invalidateSuggestions();

    void refreshSuggestions();
    void runSimulation();

    const analysis::DeckAnalysis &analysis() const { return m_analysis; }
    const QList<analysis::Suggestion> &suggestions() const { return m_suggestions; }
    const analysis::SimulationResult &simulation() const { return m_simulation; }

    // Abas. CurveTab só existe em Magic, logo depois da Avaliação: a posição
    // de cada aba vem de tabIndex() (-1 = aba ausente neste jogo).
    // EnergyTab e AttackersTab só existem em Pokémon.
    enum Tab { SummaryTab, EvaluationTab, CurveTab, EnergyTab, AttackersTab, SimulationTab, SuggestionsTab, TabCount };
    int tabIndex(Tab tab) const;

signals:
    void addCardRequested(const QString &cardId, int variant);

private:
    QWidget *createEvaluationPage();
    QWidget *createSimulationPage();
    QWidget *createSuggestionsPage();
    QWidget *createCurvePage();
    QWidget *createEnergyPage();
    QWidget *createAttackersPage();
    void updateEvaluation();
    void updateCurveView();
    void updateEnergyView();
    void updateAttackersView();
    void updateSimulationView();
    void updateSuggestionsView();
    void onTabChanged(int index);

    domain::Game m_game;
    QList<analysis::DeckEntry> m_entries;
    domain::DeckRules m_rules;
    domain::DeckFormat m_format = domain::DeckFormat::Standard;
    analysis::DeckAnalysis m_analysis;
    analysis::SimulationResult m_simulation;
    QList<analysis::Suggestion> m_suggestions;
    CandidateProvider m_candidates;
    CoOccurrenceProvider m_coOccurrence;
    bool m_simulationStale = true;
    bool m_suggestionsStale = true;
    std::array<QWidget *, TabCount> m_tabPages{};

    // Avaliação
    QLabel *m_overallLabel = nullptr;
    QLabel *m_overallCaption = nullptr;
    QVBoxLayout *m_scoresLayout = nullptr;
    BarChart *m_mainChart = nullptr;
    QLabel *m_mainChartTitle = nullptr;
    QLabel *m_colorsLabel = nullptr;
    QVBoxLayout *m_probabilityLayout = nullptr;
    QLabel *m_findingsLabel = nullptr;
    QLabel *m_evaluationEmpty = nullptr;
    QWidget *m_evaluationBody = nullptr;

    // Simulação
    QComboBox *m_gamesBox = nullptr;
    QPushButton *m_simulateButton = nullptr;
    QLabel *m_simulationStatus = nullptr;
    QLabel *m_simulationLabel = nullptr;
    BarChart *m_simulationChart = nullptr;
    QLabel *m_simulationChartTitle = nullptr;

    // Curva de mana (Magic)
    QLabel *m_curveEmpty = nullptr;
    QWidget *m_curveBody = nullptr;
    QLabel *m_curveAverage = nullptr;
    QLabel *m_curveSummary = nullptr;
    QLabel *m_curveProfile = nullptr;
    BarChart *m_curveChart = nullptr;
    BarChart *m_creatureCurveChart = nullptr;
    QLabel *m_curveTable = nullptr;
    QLabel *m_curveByType = nullptr;

    // Energia (Pokémon)
    QLabel *m_energyEmpty = nullptr;
    QWidget *m_energyBody = nullptr;
    QLabel *m_energyAverage = nullptr;
    QLabel *m_energySummary = nullptr;
    BarChart *m_attackCostChart = nullptr;
    QLabel *m_energyTurns = nullptr;
    QLabel *m_energyTypes = nullptr;
    QLabel *m_firstAttacks = nullptr;

    // Atacantes (Pokémon)
    QLabel *m_attackersEmpty = nullptr;
    QWidget *m_attackersBody = nullptr;
    QLabel *m_damageTable = nullptr;
    QLabel *m_prizesLabel = nullptr;
    QVBoxLayout *m_weaknessLayout = nullptr;
    QLabel *m_retreatLabel = nullptr;
    QLabel *m_basicHpLabel = nullptr;
    QLabel *m_linesLabel = nullptr;

    // Sugestões
    QCheckBox *m_onlyOwned = nullptr;
    QLabel *m_suggestionsStatus = nullptr;
    QListWidget *m_suggestionList = nullptr;
    QTimer *m_suggestionTimer = nullptr;
};

} // namespace vx::ui
