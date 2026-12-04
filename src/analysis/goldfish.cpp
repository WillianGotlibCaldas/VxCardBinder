#include "analysis/goldfish.h"

#include <algorithm>
#include <random>
#include <vector>

namespace vx::analysis {

using domain::CardTag;
using domain::DeckCardKind;
using domain::PokemonStage;
using domain::TrainerKind;

namespace {

// Carta do deck já resolvida para a simulação
struct SimCard
{
    const domain::DeckCardType *type = nullptr;
    QString name; // minúsculas (linhas de evolução)
};

using Pile = std::vector<int>; // índices em `cards`

// ---------------------------------------------------------------- Magic

constexpr quint16 kWubrg = quint16((1 << int(domain::ElementType::White)) | (1 << int(domain::ElementType::Blue))
                                   | (1 << int(domain::ElementType::Black)) | (1 << int(domain::ElementType::Red))
                                   | (1 << int(domain::ElementType::Green)));

bool isLand(const SimCard &card)
{
    return card.type->kind == DeckCardKind::Land;
}

// Cores que o terreno gera; sem informação, vale qualquer cor
quint16 landColors(const SimCard &card)
{
    const quint16 produced = card.type->producedMana & kWubrg;
    return produced ? produced : kWubrg;
}

void runMagicGame(const std::vector<SimCard> &cards, std::mt19937 &rng, bool onPlay, int turns,
                  SimulationResult &out, std::vector<double> &lands, std::vector<double> &used, int &mulligans,
                  int &screw, int &flood, int &curveOut, double &firstSpellSum, int &firstSpellGames)
{
    Pile library(cards.size());
    for (size_t i = 0; i < cards.size(); ++i)
        library[i] = int(i);
    Pile hand;
    // London mulligan: mantém mãos com 2 a 5 terrenos; no máximo 2 mulligans
    for (int attempt = 0;; ++attempt) {
        std::shuffle(library.begin(), library.end(), rng);
        hand.assign(library.end() - std::min<size_t>(7, library.size()), library.end());
        library.resize(library.size() - hand.size());
        const int landCount = int(std::count_if(hand.begin(), hand.end(), [&](int c) { return isLand(cards[c]); }));
        if ((landCount >= 2 && landCount <= 5) || attempt == 2) {
            for (int bottom = 0; bottom < attempt && !hand.empty(); ++bottom) {
                // Devolve um terreno se sobra, senão a mágica mais cara
                auto pick = hand.end();
                if (landCount > 3) {
                    pick = std::find_if(hand.begin(), hand.end(), [&](int c) { return isLand(cards[c]); });
                } else {
                    pick = std::max_element(hand.begin(), hand.end(), [&](int x, int y) {
                        const int vx = isLand(cards[x]) ? -1 : cards[x].type->manaValue;
                        const int vy = isLand(cards[y]) ? -1 : cards[y].type->manaValue;
                        return vx < vy;
                    });
                }
                library.insert(library.begin(), *pick);
                hand.erase(pick);
            }
            mulligans += attempt;
            break;
        }
        library.insert(library.end(), hand.begin(), hand.end());
        hand.clear();
    }

    int landsInPlay = 0;
    quint16 colors = 0;
    int extraMana = 0; // aceleradores em jogo
    bool castT2 = false, castT3 = false, castT4 = false;
    int firstSpell = 0;
    auto draw = [&](int count) {
        for (int i = 0; i < count && !library.empty(); ++i) {
            hand.push_back(library.back());
            library.pop_back();
        }
    };

    for (int turn = 1; turn <= turns; ++turn) {
        if (turn > 1 || !onPlay)
            draw(1);
        // Terreno: prefere um que traga cor que a mão pede e ainda não há
        quint16 wanted = 0;
        for (int c : hand) {
            if (!isLand(cards[c]))
                wanted |= cards[c].type->elements & kWubrg;
        }
        auto best = hand.end();
        for (auto it = hand.begin(); it != hand.end(); ++it) {
            if (!isLand(cards[*it]))
                continue;
            if (best == hand.end() || ((landColors(cards[*it]) & wanted & ~colors) != 0))
                best = it;
        }
        if (best != hand.end()) {
            ++landsInPlay;
            colors |= landColors(cards[*best]);
            hand.erase(best);
        }

        int mana = landsInPlay + extraMana;
        const int available = mana;
        int spent = 0;
        bool cast = true;
        while (cast) {
            cast = false;
            // Maior custo que cabe na mana e nas cores disponíveis
            auto pick = hand.end();
            for (auto it = hand.begin(); it != hand.end(); ++it) {
                const domain::DeckCardType &t = *cards[*it].type;
                if (isLand(cards[*it]) || t.manaValue < 0 || t.manaValue > mana)
                    continue;
                if ((t.elements & kWubrg & ~colors) != 0)
                    continue;
                if (pick == hand.end() || t.manaValue > cards[*pick].type->manaValue)
                    pick = it;
            }
            if (pick == hand.end())
                break;
            const domain::DeckCardType &t = *cards[*pick].type;
            hand.erase(pick);
            mana -= t.manaValue;
            spent += t.manaValue;
            cast = true;
            if (firstSpell == 0)
                firstSpell = turn;
            if (turn == 2)
                castT2 = true;
            else if (turn == 3)
                castT3 = true;
            else if (turn == 4)
                castT4 = true;
            if (domain::hasCardTag(t.tags, CardTag::Ramp)) {
                if (t.producedMana) {
                    ++extraMana;
                    colors |= t.producedMana & kWubrg;
                } else {
                    // Busca um terreno no grimório e o põe em jogo
                    auto land = std::find_if(library.begin(), library.end(),
                                             [&](int c) { return isLand(cards[c]); });
                    if (land != library.end()) {
                        ++landsInPlay;
                        colors |= landColors(cards[*land]);
                        library.erase(land);
                    }
                }
            }
            if (domain::hasCardTag(t.tags, CardTag::Draw))
                draw(1);
        }
        lands[turn - 1] += landsInPlay;
        used[turn - 1] += available > 0 ? double(spent) / available : 0.0;
        if (turn == 4 && landsInPlay <= 2)
            ++screw;
        if (turn == 6 && landsInPlay >= 6) {
            const bool noSpells = std::none_of(hand.begin(), hand.end(), [&](int c) { return !isLand(cards[c]); });
            if (noSpells)
                ++flood;
        }
    }
    if (castT2 && castT3 && castT4)
        ++curveOut;
    if (firstSpell > 0) {
        firstSpellSum += firstSpell;
        ++firstSpellGames;
    }
    Q_UNUSED(out);
}

// --------------------------------------------------------------- Pokémon

struct InPlay
{
    int card = -1;
    int energy = 0;
    quint16 energyTypes = 0;
    int playedTurn = 0; // turno em que entrou ou evoluiu
};

bool canAttack(const SimCard &card, const InPlay &slot)
{
    const domain::DeckCardType &t = *card.type;
    if (t.attackCost < 0)
        return false;
    if (slot.energy < t.attackCost)
        return false;
    // Pelo menos uma Energia de cada tipo pedido (aproximação)
    return (t.attackElements & ~slot.energyTypes) == 0 || t.attackCost == 0;
}

quint16 energyElements(const SimCard &card)
{
    return card.type->elements & ~domain::elementBit(domain::ElementType::Colorless);
}

void runPokemonGame(const std::vector<SimCard> &cards, std::mt19937 &rng, bool first, int turns,
                    std::vector<double> &attackReady, double &firstAttackSum, int &attackedGames, int &mulligans,
                    double &benchTurn2, int &stage2Games)
{
    Pile library(cards.size());
    for (size_t i = 0; i < cards.size(); ++i)
        library[i] = int(i);
    Pile hand;
    auto isBasic = [&](int c) { return cards[c].type->isBasicPokemon(); };
    // Mulligan enquanto não houver Básico (até 10 vezes)
    for (int attempt = 0;; ++attempt) {
        std::shuffle(library.begin(), library.end(), rng);
        hand.assign(library.end() - std::min<size_t>(7, library.size()), library.end());
        library.resize(library.size() - hand.size());
        if (std::any_of(hand.begin(), hand.end(), isBasic) || attempt == 10) {
            mulligans += attempt;
            break;
        }
        library.insert(library.end(), hand.begin(), hand.end());
        hand.clear();
    }
    if (!std::any_of(hand.begin(), hand.end(), isBasic))
        return; // deck sem Básico: nunca joga

    // Ativo: o Básico com ataque mais barato; o resto vai para o Banco
    InPlay active;
    std::vector<InPlay> bench;
    {
        auto best = hand.end();
        for (auto it = hand.begin(); it != hand.end(); ++it) {
            if (!isBasic(*it))
                continue;
            const int cost = cards[*it].type->attackCost < 0 ? 99 : cards[*it].type->attackCost;
            const int bestCost = best == hand.end() ? 100
                                 : (cards[*best].type->attackCost < 0 ? 99 : cards[*best].type->attackCost);
            if (cost < bestCost)
                best = it;
        }
        active.card = *best;
        hand.erase(best);
    }
    // Prêmios: 6 cartas saem do topo
    for (int i = 0; i < 6 && !library.empty(); ++i)
        library.pop_back();

    auto draw = [&](int count) {
        for (int i = 0; i < count && !library.empty(); ++i) {
            hand.push_back(library.back());
            library.pop_back();
        }
    };
    auto takeFromLibrary = [&](auto predicate) {
        auto it = std::find_if(library.begin(), library.end(), predicate);
        if (it == library.end())
            return false;
        hand.push_back(*it);
        library.erase(it);
        return true;
    };
    auto allInPlay = [&]() {
        std::vector<InPlay *> all{&active};
        for (InPlay &slot : bench)
            all.push_back(&slot);
        return all;
    };
    // Peça que falta: evolução de algo em jogo, depois Básico, depois Energia
    auto searchUseful = [&]() {
        for (InPlay *slot : allInPlay()) {
            const QString &name = cards[slot->card].name;
            if (takeFromLibrary([&](int c) { return cards[c].type->evolvesFrom == name; }))
                return;
        }
        if (bench.size() < 2 && takeFromLibrary(isBasic))
            return;
        takeFromLibrary([&](int c) { return cards[c].type->kind == DeckCardKind::Energy; });
    };

    int firstAttack = 0;
    bool stage2 = false;
    for (int turn = 1; turn <= turns; ++turn) {
        const bool firstTurn = turn == 1 && first;
        if (!firstTurn)
            draw(1);

        // Treinadores: Itens de busca/compra à vontade, um Apoiador por turno
        bool supporterPlayed = firstTurn; // quem começa não joga Apoiador no 1º turno
        bool progress = true;
        while (progress) {
            progress = false;
            for (auto it = hand.begin(); it != hand.end(); ++it) {
                const domain::DeckCardType &t = *cards[*it].type;
                if (t.kind != DeckCardKind::Trainer)
                    continue;
                const bool supporter = t.trainer == TrainerKind::Supporter;
                if (supporter && supporterPlayed)
                    continue;
                const bool draws = domain::hasCardTag(t.tags, CardTag::Draw);
                const bool searches = domain::hasCardTag(t.tags, CardTag::Search);
                if (!draws && !searches)
                    continue;
                hand.erase(it);
                if (supporter)
                    supporterPlayed = true;
                if (searches)
                    searchUseful();
                if (draws)
                    draw(supporter ? 3 : 2);
                progress = true;
                break;
            }
        }

        // Básicos para o Banco (até 5)
        for (auto it = hand.begin(); it != hand.end() && bench.size() < 5;) {
            if (isBasic(*it)) {
                bench.push_back(InPlay{*it, 0, 0, turn});
                it = hand.erase(it);
            } else {
                ++it;
            }
        }

        // Evoluções: não no primeiro turno do jogador nem no turno em que entrou
        if (turn > 1) {
            for (InPlay *slot : allInPlay()) {
                if (slot->playedTurn >= turn)
                    continue;
                const QString &name = cards[slot->card].name;
                auto evo = std::find_if(hand.begin(), hand.end(),
                                        [&](int c) { return cards[c].type->evolvesFrom == name; });
                if (evo != hand.end()) {
                    slot->card = *evo;
                    slot->playedTurn = turn;
                    hand.erase(evo);
                    if (cards[slot->card].type->stage == PokemonStage::Stage2 && turn <= 4)
                        stage2 = true;
                }
            }
        }

        // Energia: uma por turno, no Ativo se ele ainda precisa, senão no Banco
        auto attachTo = [&]() -> InPlay * {
            if (!canAttack(cards[active.card], active))
                return &active;
            for (InPlay &slot : bench) {
                if (!canAttack(cards[slot.card], slot))
                    return &slot;
            }
            return &active;
        };
        auto attachOne = [&](bool fromHand) {
            InPlay *target = attachTo();
            const quint16 need = cards[target->card].type->attackElements;
            Pile &source = fromHand ? hand : library;
            auto best = source.end();
            for (auto it = source.begin(); it != source.end(); ++it) {
                if (cards[*it].type->kind != DeckCardKind::Energy)
                    continue;
                if (best == source.end() || (energyElements(cards[*it]) & need & ~target->energyTypes))
                    best = it;
            }
            if (best == source.end())
                return;
            ++target->energy;
            target->energyTypes |= energyElements(cards[*best]);
            source.erase(best);
        };
        attachOne(true);
        // Aceleração: Pokémon/Treinador que liga Energia extra
        for (auto it = hand.begin(); it != hand.end(); ++it) {
            const domain::DeckCardType &t = *cards[*it].type;
            if (t.kind == DeckCardKind::Trainer && domain::hasCardTag(t.tags, CardTag::Ramp)
                && !(t.trainer == TrainerKind::Supporter && supporterPlayed)) {
                if (t.trainer == TrainerKind::Supporter)
                    supporterPlayed = true;
                hand.erase(it);
                attachOne(false);
                break;
            }
        }
        for (InPlay *slot : allInPlay()) {
            if (domain::hasCardTag(cards[slot->card].type->tags, CardTag::Ramp)) {
                attachOne(false);
                break;
            }
        }

        // Troca: Ativo sem ataque e alguém pronto no Banco
        if (!canAttack(cards[active.card], active)) {
            auto ready = std::find_if(bench.begin(), bench.end(),
                                      [&](const InPlay &slot) { return canAttack(cards[slot.card], slot); });
            auto switcher = std::find_if(hand.begin(), hand.end(), [&](int c) {
                return domain::hasCardTag(cards[c].type->tags, CardTag::Switch)
                       && cards[c].type->kind == DeckCardKind::Trainer;
            });
            if (ready != bench.end() && switcher != hand.end()) {
                hand.erase(switcher);
                std::swap(active, *ready);
            }
        }

        if (turn == 2)
            benchTurn2 += double(bench.size());
        const bool attack = !firstTurn && canAttack(cards[active.card], active);
        if (attack && firstAttack == 0)
            firstAttack = turn;
        if (firstAttack > 0)
            attackReady[turn - 1] += 1;
    }
    if (firstAttack > 0) {
        firstAttackSum += firstAttack;
        ++attackedGames;
    }
    if (stage2)
        ++stage2Games;
}

} // namespace

SimulationResult simulateGoldfish(const QList<DeckEntry> &entries, domain::Game game, int games, quint32 seed,
                                  int turns)
{
    SimulationResult result;
    result.game = game;
    result.turns = turns;
    std::vector<SimCard> cards;
    for (const DeckEntry &entry : entries) {
        for (int i = 0; i < entry.quantity; ++i)
            cards.push_back(SimCard{&entry.type, entry.name.trimmed().toLower()});
    }
    if (cards.size() < 8 || games <= 0)
        return result;
    result.games = games;
    std::mt19937 rng(seed);
    int mulligans = 0;

    if (game == domain::Game::Magic) {
        std::vector<double> lands(turns, 0.0), used(turns, 0.0);
        int screw = 0, flood = 0, curveOut = 0, firstSpellGames = 0;
        double firstSpellSum = 0;
        for (int g = 0; g < games; ++g)
            runMagicGame(cards, rng, g % 2 == 0, turns, result, lands, used, mulligans, screw, flood, curveOut,
                         firstSpellSum, firstSpellGames);
        for (int t = 0; t < turns; ++t) {
            result.landsInPlay << lands[t] / games;
            result.manaUsed << used[t] / games;
        }
        result.screwRate = double(screw) / games;
        result.floodRate = double(flood) / games;
        result.curveOutRate = double(curveOut) / games;
        result.firstSpellTurn = firstSpellGames > 0 ? firstSpellSum / firstSpellGames : 0;
    } else {
        std::vector<double> ready(turns, 0.0);
        double firstAttackSum = 0, benchTurn2 = 0;
        int attacked = 0, stage2Games = 0;
        const bool hasStage2 = std::any_of(entries.begin(), entries.end(), [](const DeckEntry &e) {
            return e.type.stage == PokemonStage::Stage2;
        });
        for (int g = 0; g < games; ++g)
            runPokemonGame(cards, rng, g % 2 == 0, turns, ready, firstAttackSum, attacked, mulligans, benchTurn2,
                           stage2Games);
        for (int t = 0; t < turns; ++t)
            result.attackReady << ready[t] / games;
        result.firstAttackTurn = attacked > 0 ? firstAttackSum / attacked : 0;
        result.neverAttackedRate = 1.0 - double(attacked) / games;
        result.benchTurn2 = benchTurn2 / games;
        result.stage2ByTurn4 = hasStage2 ? double(stage2Games) / games : -1;
    }
    result.mulligansPerGame = double(mulligans) / games;
    return result;
}

} // namespace vx::analysis
