#pragma once

#include "domain/card_tags.h"
#include "domain/deck.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <array>

namespace vx::analysis {

// Uma carta do deck, com as cópias de todos os acabamentos somadas
struct DeckEntry
{
    QString cardId;
    QString name;
    int quantity = 0;
    domain::DeckCardType type;
};

// Probabilidade hipergeométrica: tirar pelo menos `atLeast` cartas "boas" ao
// comprar `draws` cartas de um deck de `population` cartas com `successes`
// cartas boas. Valores fora do intervalo são limitados.
double hypergeometricAtLeast(int population, int successes, int draws, int atLeast);
// Probabilidade de tirar entre `low` e `high` cartas boas (inclusive)
double hypergeometricBetween(int population, int successes, int draws, int low, int high);

// Gravidade de um ponto da avaliação
enum class Severity { Good, Info, Warning, Problem };

struct Finding
{
    Severity severity = Severity::Info;
    QString title;  // frase curta
    QString detail; // explicação e o que fazer
};

struct Probability
{
    QString label;    // "Abrir com Pokémon Básico"
    double value = 0; // 0 a 1
    QString tip;
};

struct Score
{
    QString key;   // "mana", "curve"... (nome de objeto na tela)
    QString name;  // "Base de mana"
    int value = 0; // 0 a 100
    QString tip;
};

// Índices de cor de Magic nos vetores por cor
enum MagicColor { White, Blue, Black, Red, Green, MagicColorCount };

// Pokémon com ataque: ataque principal (maior dano; empate, o mais barato)
struct Attacker
{
    QString name;
    int copies = 0;
    domain::PokemonStage stage = domain::PokemonStage::None;
    int hp = 0;
    int prizes = 1;
    QString attackName;
    int cost = 0;            // Energias do ataque principal
    int damage = 0;          // dano base
    bool damagePlus = false; // pode causar mais que o dano base
    int firstTurn = 0;       // turno mais cedo para atacar, jogando primeiro, sem aceleração
    double readyChance = 0;  // chance de ter as Energias até esse turno

    double damagePerEnergy() const { return cost > 0 ? double(damage) / cost : double(damage); }
    // Golpes para nocautear um alvo com `targetHp` (0 = não causa dano)
    int hitsToKnockOut(int targetHp) const { return damage > 0 ? (targetHp + damage - 1) / damage : 0; }
};

// Linha de evolução: Básico e quantas cartas de cada estágio
struct EvolutionLine
{
    QString basic;
    int basics = 0;
    int stage1 = 0;
    int stage2 = 0;
};

struct DeckAnalysis
{
    domain::Game game = domain::Game::Pokemon;
    int total = 0;
    std::array<int, int(domain::CardTag::Count)> tagCount{}; // cópias com cada etiqueta

    // Magic
    std::array<int, 8> manaCurve{}; // mágicas (não terrenos) por valor de mana; 7 = 7+
    double averageManaValue = 0;    // das mágicas
    std::array<int, 8> creatureCurve{}; // só criaturas, por valor de mana; 7 = 7+
    double averageManaValueWithLands = 0; // contando os terrenos como custo 0
    double medianManaValue = 0;           // das mágicas
    int totalManaValue = 0;               // soma dos custos das mágicas
    int lands = 0;
    int spells = 0;
    int creatures = 0;
    int recommendedLands = 0;
    std::array<int, MagicColorCount> colorSources{}; // terrenos/aceleradores que geram a cor
    std::array<int, MagicColorCount> colorDemand{};  // mágicas que pedem a cor
    QString mainTribe; // subtipo mais comum entre as criaturas
    int mainTribeCount = 0;

    // Pokémon
    int pokemon = 0;
    int basics = 0;
    int stage1 = 0;
    int stage2 = 0;
    int supporters = 0;
    int energies = 0;
    QStringList brokenLines; // "Charizard ex (falta Charmeleon)"
    quint16 attackNeeds = 0; // tipos de Energia pedidos pelos ataques
    quint16 energyTypes = 0; // tipos de Energia que o deck tem
    QList<domain::ElementType> missingEnergy;

    // Pokémon: Energia (aba Energia)
    QList<Attacker> attackers;                // ordenados por custo, depois por nome
    int attackerCopies = 0;                   // cópias de Pokémon com ataque
    std::array<int, 5> attackCostCurve{};     // cópias de atacantes por custo; 4 = 4+
    double averageAttackCost = 0;             // do ataque principal, pelas cópias
    std::array<int, domain::kElementTypeCount> energyDemand{}; // símbolos pedidos (ataque principal × cópias)
    std::array<int, domain::kElementTypeCount> energySupply{}; // Energias do deck que geram o tipo
    int energyAccelerators = 0;               // cartas que aceleram Energia
    std::array<double, 4> energyByTurn{};     // [t-1]: chance de ter t Energias até o turno t

    // Pokémon: atacantes e defesa (aba Atacantes)
    int multiPrizeCopies = 0;  // cópias que dão 2 ou 3 prêmios
    int threePrizeCopies = 0;  // cópias que dão 3 prêmios
    int minKnockouts = 0;      // nocautes que o oponente precisa, no pior caso, para os 6 prêmios
    std::array<int, domain::kElementTypeCount> weaknessCount{}; // cópias de Pokémon fracos a cada tipo
    double averageRetreat = 0;
    int heavyRetreat = 0;      // cópias com recuo 3 ou mais
    int switchCards = 0;
    double averageBasicHp = 0;
    int minBasicHp = 0;
    QList<EvolutionLine> evolutionLines; // só linhas com evolução no deck
    int rareCandy = 0;

    QList<Finding> findings;
    QList<Probability> probabilities;
    QList<Score> scores;
    int overall = 0; // média das notas
};

// Avaliação do deck: métricas, pontos fortes e fracos, probabilidades e notas
DeckAnalysis analyzeDeck(const QList<DeckEntry> &entries, domain::Game game, const domain::DeckRules &rules);

// Nome do tipo/cor para as mensagens ("Fogo", "Azul")
QString elementDisplayName(domain::ElementType element);

} // namespace vx::analysis
