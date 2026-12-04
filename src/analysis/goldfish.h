#pragma once

#include "analysis/deck_analysis.h"

#include <QList>

namespace vx::analysis {

// Resultado de N partidas "goldfish": o deck jogado sozinho, sem oponente,
// com regras simplificadas. Mede se o deck consegue fazer o que precisa nos
// primeiros turnos. Porcentagens de 0 a 1.
struct SimulationResult
{
    domain::Game game = domain::Game::Pokemon;
    int games = 0;
    int turns = 0;
    double mulligansPerGame = 0; // média de mulligans por partida

    // Magic
    QList<double> landsInPlay;  // média de terrenos em jogo ao fim de cada turno
    QList<double> manaUsed;     // fração da mana disponível usada em cada turno
    double screwRate = 0;       // até 2 terrenos em jogo no turno 4
    double floodRate = 0;       // 6+ terrenos em jogo e mão vazia de mágicas no turno 6
    double curveOutRate = 0;    // jogou mágica nos turnos 2, 3 e 4
    double firstSpellTurn = 0;  // turno médio da primeira mágica

    // Pokémon
    QList<double> attackReady;  // fração acumulada de partidas com ataque possível até cada turno
    double firstAttackTurn = 0; // turno médio do primeiro ataque (partidas que atacaram)
    double neverAttackedRate = 0;
    double benchTurn2 = 0;      // média de Pokémon no Banco no fim do turno 2
    double stage2ByTurn4 = -1;  // partidas com Estágio 2 em jogo até o turno 4; -1 = deck sem Estágio 2
};

// Joga `games` partidas com a semente dada (mesma semente = mesmo resultado).
// Partidas alternam entre jogar primeiro e segundo.
SimulationResult simulateGoldfish(const QList<DeckEntry> &entries, domain::Game game, int games = 4000,
                                  quint32 seed = 12345, int turns = 7);

} // namespace vx::analysis
