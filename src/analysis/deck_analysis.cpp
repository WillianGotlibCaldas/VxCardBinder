#include "analysis/deck_analysis.h"

#include <QHash>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace vx::analysis {

using domain::CardTag;
using domain::DeckCardKind;
using domain::ElementType;
using domain::PokemonStage;
using domain::TrainerKind;

namespace {

double logChoose(int n, int k)
{
    if (k < 0 || k > n)
        return -INFINITY;
    return std::lgamma(n + 1.0) - std::lgamma(k + 1.0) - std::lgamma(n - k + 1.0);
}

double hypergeometricExactly(int population, int successes, int draws, int k)
{
    const double value = logChoose(successes, k) + logChoose(population - successes, draws - k)
                         - logChoose(population, draws);
    return std::isfinite(value) ? std::exp(value) : 0.0;
}

constexpr ElementType kMagicColors[MagicColorCount] = {ElementType::White, ElementType::Blue, ElementType::Black,
                                                        ElementType::Red, ElementType::Green};

int clampScore(double value)
{
    return int(std::lround(std::clamp(value, 0.0, 100.0)));
}

QString percent(double value)
{
    return QStringLiteral("%1%").arg(int(std::lround(value * 100)));
}

// Etiquetas que formam um "tema" (não um papel genérico)
constexpr CardTag kThemeTags[] = {CardTag::Token,    CardTag::PlusCounters, CardTag::Graveyard, CardTag::Sacrifice,
                                  CardTag::Lifegain, CardTag::Spells,       CardTag::Artifacts};

void analyzeMagic(const QList<DeckEntry> &entries, const domain::DeckRules &rules, DeckAnalysis &a)
{
    const bool commander = rules.deckSize >= 100;
    const double scale = a.total > 0 ? double(std::max(a.total, rules.deckSize)) / 60.0 : 1.0;
    int manaSum = 0;
    int manaCount = 0;
    int ramp = 0;
    QList<int> manaValues; // um por cópia, para a mediana
    QHash<QString, int> tribes;
    for (const DeckEntry &e : entries) {
        const domain::DeckCardType &t = e.type;
        if (t.kind == DeckCardKind::Land) {
            a.lands += e.quantity;
        } else if (t.kind != DeckCardKind::Unknown) {
            a.spells += e.quantity;
            if (t.manaValue >= 0) {
                a.manaCurve[std::min(t.manaValue, 7)] += e.quantity;
                if (t.kind == DeckCardKind::Creature)
                    a.creatureCurve[std::min(t.manaValue, 7)] += e.quantity;
                manaSum += t.manaValue * e.quantity;
                manaCount += e.quantity;
                for (int i = 0; i < e.quantity; ++i)
                    manaValues << t.manaValue;
            }
            if (t.kind == DeckCardKind::Creature) {
                a.creatures += e.quantity;
                for (const QString &tribe : t.subtypes)
                    tribes[tribe] += e.quantity;
            }
            for (int c = 0; c < MagicColorCount; ++c) {
                if (t.elements & domain::elementBit(kMagicColors[c]))
                    a.colorDemand[c] += e.quantity;
            }
            if (domain::hasCardTag(t.tags, CardTag::Ramp))
                ramp += e.quantity;
        }
        // Fontes de mana: terrenos e aceleradores que geram a cor
        if (t.kind == DeckCardKind::Land || (t.producedMana && t.manaValue >= 0 && t.manaValue <= 3)) {
            for (int c = 0; c < MagicColorCount; ++c) {
                if (t.producedMana & domain::elementBit(kMagicColors[c]))
                    a.colorSources[c] += e.quantity;
            }
        }
    }
    a.averageManaValue = manaCount > 0 ? double(manaSum) / manaCount : 0.0;
    a.totalManaValue = manaSum;
    a.averageManaValueWithLands = manaCount + a.lands > 0 ? double(manaSum) / (manaCount + a.lands) : 0.0;
    if (!manaValues.isEmpty()) {
        std::sort(manaValues.begin(), manaValues.end());
        const qsizetype n = manaValues.size();
        a.medianManaValue = n % 2 ? manaValues[n / 2] : (manaValues[n / 2 - 1] + manaValues[n / 2]) / 2.0;
    }
    for (auto it = tribes.cbegin(); it != tribes.cend(); ++it) {
        if (it.value() > a.mainTribeCount) {
            a.mainTribe = it.key();
            a.mainTribeCount = it.value();
        }
    }

    // Terrenos recomendados: 60 cartas, ~18 + 2 por ponto de custo médio
    // (custo 2 -> 22, 3 -> 24, 4 -> 26); Commander, ~31 + 2 por ponto.
    const double avg = manaCount > 0 ? a.averageManaValue : 3.0;
    a.recommendedLands = commander ? int(std::lround(std::clamp(31 + 2 * avg, 33.0, 40.0)))
                                   : int(std::lround(std::clamp((18 + 2 * avg) * scale, 19 * scale, 27 * scale)));
    const int landsWithRamp = a.lands + ramp / 2; // dois aceleradores ~ um terreno

    // ---- Pontos da avaliação ----
    const int diff = landsWithRamp - a.recommendedLands;
    if (a.lands == 0) {
        a.findings << Finding{Severity::Problem, QStringLiteral("O deck não tem terrenos"),
                              QStringLiteral("Sem terrenos não há mana para jogar. Para o custo médio atual, "
                                             "o normal são cerca de %1 terrenos.").arg(a.recommendedLands)};
    } else if (std::abs(diff) <= 1) {
        a.findings << Finding{Severity::Good, QStringLiteral("Quantidade de terrenos adequada"),
                              QStringLiteral("%1 terrenos para custo médio %2 (recomendado: ~%3).")
                                  .arg(a.lands).arg(a.averageManaValue, 0, 'f', 2).arg(a.recommendedLands)};
    } else if (diff < 0) {
        a.findings << Finding{std::abs(diff) >= 4 ? Severity::Problem : Severity::Warning,
                              QStringLiteral("Poucos terrenos (%1)").arg(a.lands),
                              QStringLiteral("Para custo médio %1, o recomendado é ~%2 terrenos. Faltar terreno "
                                             "trava a mão (\"mana screw\"). Ponha mais %3 terreno(s) ou abaixe a curva.")
                                  .arg(a.averageManaValue, 0, 'f', 2).arg(a.recommendedLands).arg(-diff)};
    } else {
        a.findings << Finding{diff >= 4 ? Severity::Problem : Severity::Warning,
                              QStringLiteral("Terrenos demais (%1)").arg(a.lands),
                              QStringLiteral("Para custo médio %1, o recomendado é ~%2 terrenos. Excesso de "
                                             "terreno deixa o deck sem ameaças (\"flood\"). Troque %3 terreno(s) por mágicas.")
                                  .arg(a.averageManaValue, 0, 'f', 2).arg(a.recommendedLands).arg(diff)};
    }

    // Fontes de cada cor (Frank Karsten, simplificado): cor principal ~14 em
    // 60 cartas; cor de apoio ~9.
    int coloredSpells = 0;
    for (int c = 0; c < MagicColorCount; ++c)
        coloredSpells += a.colorDemand[c];
    double manaScore = 100 - std::min(60, std::abs(diff) * 12);
    for (int c = 0; c < MagicColorCount; ++c) {
        if (a.colorDemand[c] == 0)
            continue;
        const bool main = coloredSpells > 0 && a.colorDemand[c] * 100 / coloredSpells >= 40;
        const int needed = int(std::lround((main ? 14 : 9) * scale));
        const QString color = elementDisplayName(kMagicColors[c]);
        if (a.colorSources[c] == 0) {
            a.findings << Finding{Severity::Problem, QStringLiteral("Nenhuma fonte de mana %1").arg(color),
                                  QStringLiteral("%1 carta(s) pedem %2, mas nenhum terreno gera essa cor. "
                                                 "Ponha terrenos que gerem %2.").arg(a.colorDemand[c]).arg(color)};
            manaScore -= 35;
        } else if (a.colorSources[c] < needed) {
            a.findings << Finding{Severity::Warning, QStringLiteral("Poucas fontes de %1 (%2)").arg(color).arg(a.colorSources[c]),
                                  QStringLiteral("Para %1 como cor %2, o ideal são ~%3 fontes. Troque terrenos "
                                                 "de outras cores ou use terrenos duplos.")
                                      .arg(color, main ? QStringLiteral("principal") : QStringLiteral("de apoio"))
                                      .arg(needed)};
            manaScore -= 15;
        }
    }

    const int cheap = a.manaCurve[0] + a.manaCurve[1] + a.manaCurve[2];
    const int heavy = a.manaCurve[5] + a.manaCurve[6] + a.manaCurve[7];
    double curveScore = 100;
    if (a.spells > 0) {
        const int wantCheap = int(std::lround(10 * scale));
        if (cheap < wantCheap) {
            a.findings << Finding{Severity::Warning, QStringLiteral("Poucas jogadas baratas (%1)").arg(cheap),
                                  QStringLiteral("Mágicas de custo até 2 ajudam a usar a mana dos primeiros turnos. "
                                                 "O ideal são ~%1.").arg(wantCheap)};
            curveScore -= 25;
        }
        if (heavy > int(std::lround(8 * scale))) {
            a.findings << Finding{Severity::Warning, QStringLiteral("Curva pesada (%1 mágicas de custo 5+)").arg(heavy),
                                  QStringLiteral("Cartas caras demais ficam presas na mão. Troque algumas por "
                                                 "mágicas de custo 2 a 4.")};
            curveScore -= 25;
        }
        if (a.averageManaValue > 3.8) {
            curveScore -= 20;
        } else if (a.averageManaValue >= 1.8 && cheap >= wantCheap && heavy <= 6 * scale) {
            a.findings << Finding{Severity::Good, QStringLiteral("Curva de mana equilibrada"),
                                  QStringLiteral("Custo médio %1, com %2 jogadas baratas.")
                                      .arg(a.averageManaValue, 0, 'f', 2).arg(cheap)};
        }
    }

    const int removal = a.tagCount[int(CardTag::Removal)] + a.tagCount[int(CardTag::BoardWipe)]
                        + a.tagCount[int(CardTag::Counter)];
    const int wantRemoval = int(std::lround(6 * scale));
    if (removal < int(std::lround(3 * scale))) {
        a.findings << Finding{Severity::Warning, QStringLiteral("Pouca interação (%1)").arg(removal),
                              QStringLiteral("Remoções e mágicas que anulam respondem às ameaças do oponente. "
                                             "O ideal são ~%1.").arg(wantRemoval)};
    } else if (removal >= wantRemoval) {
        a.findings << Finding{Severity::Good, QStringLiteral("Boa interação (%1)").arg(removal),
                              QStringLiteral("Remoções e anulações suficientes para responder ao oponente.")};
    }
    const int advantage = a.tagCount[int(CardTag::Draw)] + a.tagCount[int(CardTag::Search)];
    const int wantAdvantage = int(std::lround(4 * scale));
    if (advantage < int(std::lround(2 * scale))) {
        a.findings << Finding{Severity::Info, QStringLiteral("Pouca compra de cartas (%1)").arg(advantage),
                              QStringLiteral("Cartas que compram ou buscam mantêm a mão cheia nas partidas longas.")};
    }
    if (a.creatures + a.tagCount[int(CardTag::Token)] < int(std::lround(8 * scale))
        && a.tagCount[int(CardTag::Spells)] == 0) {
        a.findings << Finding{Severity::Info, QStringLiteral("Poucas ameaças (%1 criaturas)").arg(a.creatures),
                              QStringLiteral("Confira se o deck tem como vencer: criaturas, planeswalkers ou "
                                             "um plano de mágicas.")};
    }

    // Sinergia: tema ou tribo que se repete
    int bestTheme = 0;
    CardTag theme = CardTag::Count;
    for (const CardTag tag : kThemeTags) {
        if (a.tagCount[int(tag)] > bestTheme) {
            bestTheme = a.tagCount[int(tag)];
            theme = tag;
        }
    }
    const double nonLand = std::max(1, a.spells);
    const double themeShare = bestTheme / nonLand;
    const double tribeShare = a.mainTribeCount / nonLand;
    if (a.mainTribeCount >= int(std::lround(8 * scale))) {
        a.findings << Finding{Severity::Good, QStringLiteral("Tribo: %1 (%2 cartas)").arg(a.mainTribe).arg(a.mainTribeCount),
                              QStringLiteral("Muitas criaturas do mesmo tipo: cartas que favorecem esse tipo rendem mais.")};
    }
    if (theme != CardTag::Count && bestTheme >= int(std::lround(8 * scale))) {
        a.findings << Finding{Severity::Good, QStringLiteral("Tema: %1 (%2 cartas)").arg(domain::cardTagName(theme)).arg(bestTheme),
                              QStringLiteral("As cartas conversam entre si.")};
    }

    // ---- Probabilidades ----
    // Deck incompleto: as cartas que faltam contam como "não boas" (tamanho do formato)
    const int n = std::max(a.total, rules.deckSize);
    a.probabilities << Probability{QStringLiteral("Mão inicial com 2 a 5 terrenos"),
                                   hypergeometricBetween(n, a.lands, 7, 2, 5),
                                   QStringLiteral("Mão de 7 cartas que dá para manter, só pelos terrenos")};
    a.probabilities << Probability{QStringLiteral("3 terrenos até o turno 3"), hypergeometricAtLeast(n, a.lands, 9, 3),
                                   QStringLiteral("Jogando primeiro: 7 cartas iniciais + 2 compras")};
    a.probabilities << Probability{QStringLiteral("4 terrenos até o turno 4"), hypergeometricAtLeast(n, a.lands, 10, 4),
                                   QStringLiteral("Jogando primeiro: 7 cartas iniciais + 3 compras")};
    a.probabilities << Probability{QStringLiteral("Jogada de custo até 2 no turno 2"),
                                   hypergeometricAtLeast(n, cheap, 8, 1),
                                   QStringLiteral("Pelo menos uma mágica de custo 0 a 2 nas 8 primeiras cartas")};
    if (removal > 0)
        a.probabilities << Probability{QStringLiteral("Interação até o turno 4"), hypergeometricAtLeast(n, removal, 10, 1),
                                       QStringLiteral("Pelo menos uma remoção ou anulação nas 10 primeiras cartas")};

    // ---- Notas ----
    const double keep = hypergeometricBetween(n, a.lands, 7, 2, 5);
    a.scores << Score{QStringLiteral("mana"), QStringLiteral("Base de mana"), clampScore(manaScore),
                      QStringLiteral("Quantidade de terrenos e fontes de cada cor")};
    a.scores << Score{QStringLiteral("curve"), QStringLiteral("Curva"), clampScore(curveScore),
                      QStringLiteral("Distribuição dos custos de mana")};
    a.scores << Score{QStringLiteral("consistency"), QStringLiteral("Consistência"), clampScore((keep - 0.6) / 0.3 * 100),
                      QStringLiteral("Chance de uma mão inicial boa")};
    a.scores << Score{QStringLiteral("interaction"), QStringLiteral("Interação"),
                      clampScore(100.0 * removal / std::max(1, wantRemoval)),
                      QStringLiteral("Remoções e mágicas que anulam")};
    a.scores << Score{QStringLiteral("advantage"), QStringLiteral("Vantagem de cartas"),
                      clampScore(100.0 * advantage / std::max(1, wantAdvantage)),
                      QStringLiteral("Cartas que compram ou buscam")};
    a.scores << Score{QStringLiteral("synergy"), QStringLiteral("Sinergia"),
                      clampScore(std::max(themeShare, tribeShare) * 250),
                      QStringLiteral("Quanto as cartas seguem um mesmo tema ou tribo")};
}

void analyzePokemon(const QList<DeckEntry> &entries, const domain::DeckRules &rules, DeckAnalysis &a)
{
    QSet<QString> names;
    int drawSupport = 0;
    int searchCards = 0;
    int switchCards = 0;
    int gustCards = 0;
    QHash<int, int> elementCount; // tipo -> Pokémon desse tipo
    for (const DeckEntry &e : entries) {
        const domain::DeckCardType &t = e.type;
        names.insert(e.name.trimmed().toLower());
        if (t.kind == DeckCardKind::Pokemon) {
            a.pokemon += e.quantity;
            if (t.stage == PokemonStage::Basic)
                a.basics += e.quantity;
            else if (t.stage == PokemonStage::Stage1)
                a.stage1 += e.quantity;
            else if (t.stage == PokemonStage::Stage2)
                a.stage2 += e.quantity;
            a.attackNeeds |= t.attackElements;
            for (int i = 0; i < domain::kElementTypeCount; ++i) {
                if (t.elements & (1 << i))
                    elementCount[i] += e.quantity;
            }
        } else if (t.kind == DeckCardKind::Trainer) {
            if (t.trainer == TrainerKind::Supporter) {
                a.supporters += e.quantity;
                if (domain::hasCardTag(t.tags, CardTag::Draw))
                    drawSupport += e.quantity;
            }
        } else if (t.kind == DeckCardKind::Energy) {
            a.energies += e.quantity;
            a.energyTypes |= t.elements;
        }
        if (t.kind != DeckCardKind::Pokemon && domain::hasCardTag(t.tags, CardTag::Search))
            searchCards += e.quantity;
        if (domain::hasCardTag(t.tags, CardTag::Switch))
            switchCards += e.quantity;
        if (domain::hasCardTag(t.tags, CardTag::Gust))
            gustCards += e.quantity;
    }

    // Linhas de evolução: o estágio anterior precisa estar no deck
    QSet<QString> reported;
    for (const DeckEntry &e : entries) {
        const QString &from = e.type.evolvesFrom;
        if (e.type.kind != DeckCardKind::Pokemon || from.isEmpty() || names.contains(from))
            continue;
        const QString line = QStringLiteral("%1 (falta %2)").arg(e.name, from.left(1).toUpper() + from.mid(1));
        if (!reported.contains(line)) {
            reported.insert(line);
            a.brokenLines << line;
        }
    }
    for (const QString &line : std::as_const(a.brokenLines)) {
        a.findings << Finding{Severity::Problem, QStringLiteral("Linha de evolução incompleta"),
                              QStringLiteral("%1. Sem o estágio anterior, essa carta nunca entra em jogo.").arg(line)};
    }

    // Energia: cada tipo pedido nos ataques precisa de Energia desse tipo
    const bool accel = a.tagCount[int(CardTag::Ramp)] > 0;
    for (int i = 0; i < domain::kElementTypeCount; ++i) {
        const quint16 bit = quint16(1 << i);
        if ((a.attackNeeds & bit) && !(a.energyTypes & bit)) {
            a.missingEnergy << ElementType(i);
            a.findings << Finding{accel ? Severity::Warning : Severity::Problem,
                                  QStringLiteral("Sem Energia de %1").arg(elementDisplayName(ElementType(i))),
                                  QStringLiteral("Há ataques que pedem Energia de %1, mas o deck não tem nenhuma.")
                                      .arg(elementDisplayName(ElementType(i)))};
        }
    }
    if (a.energies > 0 && a.energies < 6 && a.attackNeeds) {
        a.findings << Finding{Severity::Warning, QStringLiteral("Poucas Energias (%1)").arg(a.energies),
                              QStringLiteral("Com menos de 6 Energias, os atacantes demoram a ficar prontos.")};
    } else if (a.energies > 16) {
        a.findings << Finding{Severity::Warning, QStringLiteral("Energias demais (%1)").arg(a.energies),
                              QStringLiteral("Mais de 16 Energias tiram espaço de Treinadores que compram e buscam.")};
    }

    // Básicos: menos de 8 deixa a mão inicial sem Pokémon com frequência
    const int n = std::max(a.total, rules.deckSize); // cartas que faltam contam como "não boas"
    const double basicOdds = hypergeometricAtLeast(n, a.basics, 7, 1);
    if (a.basics > 0 && a.basics < 8) {
        a.findings << Finding{a.basics < 4 ? Severity::Problem : Severity::Warning,
                              QStringLiteral("Poucos Pokémon Básicos (%1)").arg(a.basics),
                              QStringLiteral("Chance de abrir sem Básico (mulligan): %1. O comum são 10 a 15 Básicos.")
                                  .arg(percent(1 - basicOdds))};
    } else if (a.basics >= 10) {
        a.findings << Finding{Severity::Good, QStringLiteral("Básicos suficientes (%1)").arg(a.basics),
                              QStringLiteral("Chance de abrir com Básico: %1.").arg(percent(basicOdds))};
    }

    if (a.supporters < 6) {
        a.findings << Finding{a.supporters < 3 ? Severity::Problem : Severity::Warning,
                              QStringLiteral("Poucos Apoiadores (%1)").arg(a.supporters),
                              QStringLiteral("Apoiadores que compram cartas mantêm a mão funcionando. O comum são 8 a 12.")};
    } else if (drawSupport >= 6) {
        a.findings << Finding{Severity::Good, QStringLiteral("Boa compra de cartas (%1 Apoiadores)").arg(drawSupport),
                              QStringLiteral("Apoiadores de compra suficientes.")};
    }
    if (a.stage2 > 0 && searchCards < 4) {
        a.findings << Finding{Severity::Info, QStringLiteral("Estágio 2 com pouca busca"),
                              QStringLiteral("Linhas de Estágio 2 precisam de cartas que buscam Pokémon no deck.")};
    }
    if (switchCards == 0 && a.pokemon > 0) {
        a.findings << Finding{Severity::Warning, QStringLiteral("Nenhuma carta de troca"),
                              QStringLiteral("Sem trocar o Pokémon Ativo, ele fica preso quando é paralisado ou "
                                             "quando o recuo é caro.")};
    }

    // ---- Probabilidades ----
    a.probabilities << Probability{QStringLiteral("Abrir com Pokémon Básico"), basicOdds,
                                   QStringLiteral("Pelo menos 1 Básico nas 7 cartas iniciais (sem mulligan)")};
    a.probabilities << Probability{QStringLiteral("2+ Básicos na mão inicial"), hypergeometricAtLeast(n, a.basics, 7, 2),
                                   QStringLiteral("Ativo e Banco já no primeiro turno")};
    a.probabilities << Probability{QStringLiteral("Apoiador no 1º turno"), hypergeometricAtLeast(n, a.supporters, 8, 1),
                                   QStringLiteral("Pelo menos 1 Apoiador nas 8 primeiras cartas")};
    if (searchCards > 0)
        a.probabilities << Probability{QStringLiteral("Carta de busca no 1º turno"),
                                       hypergeometricAtLeast(n, searchCards, 8, 1),
                                       QStringLiteral("Pelo menos 1 carta que procura no deck nas 8 primeiras")};
    a.probabilities << Probability{QStringLiteral("Energia no 1º turno"), hypergeometricAtLeast(n, a.energies, 8, 1),
                                   QStringLiteral("Pelo menos 1 Energia nas 8 primeiras cartas")};

    // ---- Notas ----
    int mainTypes = 0;
    QList<int> counts = elementCount.values();
    std::sort(counts.begin(), counts.end(), std::greater<int>());
    for (int i = 0; i < std::min<int>(2, int(counts.size())); ++i)
        mainTypes += counts.at(i);
    const double energyScore =
        a.attackNeeds == 0 ? (a.energies > 0 ? 100 : 60)
                           : 100 - 40.0 * a.missingEnergy.size() - (a.energies < 6 || a.energies > 16 ? 25 : 0);
    a.scores << Score{QStringLiteral("consistency"), QStringLiteral("Consistência"),
                      clampScore((basicOdds - 0.75) / 0.2 * 70 + std::min(30.0, searchCards * 5.0)),
                      QStringLiteral("Abrir com Básico e achar as peças certas")};
    a.scores << Score{QStringLiteral("evolution"), QStringLiteral("Linhas de evolução"),
                      clampScore(100 - 35.0 * a.brokenLines.size()),
                      QStringLiteral("Todo Estágio 1 e 2 tem o estágio anterior no deck")};
    a.scores << Score{QStringLiteral("energy"), QStringLiteral("Energia"), clampScore(energyScore),
                      QStringLiteral("Tipos e quantidade de Energia para os ataques")};
    a.scores << Score{QStringLiteral("resources"), QStringLiteral("Recursos"),
                      clampScore(a.supporters * 9.0 + searchCards * 3.0),
                      QStringLiteral("Apoiadores e cartas que buscam")};
    a.scores << Score{QStringLiteral("mobility"), QStringLiteral("Mobilidade"),
                      clampScore(switchCards * 30.0 + gustCards * 20.0),
                      QStringLiteral("Trocar o Ativo e puxar Pokémon do Banco do oponente")};
    a.scores << Score{QStringLiteral("synergy"), QStringLiteral("Sinergia"),
                      clampScore(a.pokemon > 0 ? 100.0 * mainTypes / a.pokemon : 0),
                      QStringLiteral("Pokémon concentrados em até dois tipos")};
}

} // namespace

double hypergeometricAtLeast(int population, int successes, int draws, int atLeast)
{
    if (population <= 0)
        return 0;
    successes = std::clamp(successes, 0, population);
    draws = std::clamp(draws, 0, population);
    if (atLeast <= 0)
        return 1;
    return hypergeometricBetween(population, successes, draws, atLeast, draws);
}

double hypergeometricBetween(int population, int successes, int draws, int low, int high)
{
    if (population <= 0)
        return 0;
    successes = std::clamp(successes, 0, population);
    draws = std::clamp(draws, 0, population);
    low = std::max(low, 0);
    high = std::min({high, draws, successes});
    double sum = 0;
    for (int k = low; k <= high; ++k)
        sum += hypergeometricExactly(population, successes, draws, k);
    return std::clamp(sum, 0.0, 1.0);
}

QString elementDisplayName(ElementType element)
{
    switch (element) {
    case ElementType::Grass:
        return QStringLiteral("Planta");
    case ElementType::Fire:
        return QStringLiteral("Fogo");
    case ElementType::Water:
        return QStringLiteral("Água");
    case ElementType::Lightning:
        return QStringLiteral("Elétrico");
    case ElementType::Psychic:
        return QStringLiteral("Psíquico");
    case ElementType::Fighting:
        return QStringLiteral("Luta");
    case ElementType::Darkness:
        return QStringLiteral("Escuridão");
    case ElementType::Metal:
        return QStringLiteral("Metal");
    case ElementType::Fairy:
        return QStringLiteral("Fada");
    case ElementType::Dragon:
        return QStringLiteral("Dragão");
    case ElementType::Colorless:
        return QStringLiteral("Incolor");
    case ElementType::White:
        return QStringLiteral("Branco");
    case ElementType::Blue:
        return QStringLiteral("Azul");
    case ElementType::Black:
        return QStringLiteral("Preto");
    case ElementType::Red:
        return QStringLiteral("Vermelho");
    case ElementType::Green:
        return QStringLiteral("Verde");
    }
    return QString();
}

DeckAnalysis analyzeDeck(const QList<DeckEntry> &entries, domain::Game game, const domain::DeckRules &rules)
{
    DeckAnalysis a;
    a.game = game;
    for (const DeckEntry &e : entries) {
        a.total += e.quantity;
        for (int i = 0; i < int(CardTag::Count); ++i) {
            if (e.type.tags & domain::cardTagBit(CardTag(i)))
                a.tagCount[i] += e.quantity;
        }
    }
    if (a.total == 0)
        return a;
    if (game == domain::Game::Magic)
        analyzeMagic(entries, rules, a);
    else
        analyzePokemon(entries, rules, a);

    // Problemas primeiro, depois avisos, informações e pontos fortes
    std::stable_sort(a.findings.begin(), a.findings.end(), [](const Finding &x, const Finding &y) {
        return int(x.severity) > int(y.severity);
    });
    int sum = 0;
    for (const Score &score : std::as_const(a.scores))
        sum += score.value;
    a.overall = a.scores.isEmpty() ? 0 : int(std::lround(double(sum) / a.scores.size()));
    return a;
}

} // namespace vx::analysis
