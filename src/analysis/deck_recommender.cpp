#include "analysis/deck_recommender.h"

#include <QSet>

#include <algorithm>
#include <bit>
#include <cmath>

namespace vx::analysis {

using domain::CardTag;
using domain::DeckCardKind;
using domain::ElementType;
using domain::TrainerKind;

namespace {

QString key(const QString &name)
{
    return name.trimmed().toLower();
}

constexpr quint16 kWubrg = quint16((1 << int(ElementType::White)) | (1 << int(ElementType::Blue))
                                   | (1 << int(ElementType::Black)) | (1 << int(ElementType::Red))
                                   | (1 << int(ElementType::Green)));
constexpr ElementType kMagicColors[MagicColorCount] = {ElementType::White, ElementType::Blue, ElementType::Black,
                                                        ElementType::Red, ElementType::Green};
constexpr CardTag kThemeTags[] = {CardTag::Token,    CardTag::PlusCounters, CardTag::Graveyard, CardTag::Sacrifice,
                                  CardTag::Lifegain, CardTag::Spells,       CardTag::Artifacts};

struct Scored
{
    int score = 0;
    QList<QPair<int, QString>> reasons; // peso, texto
    void add(int weight, const QString &reason)
    {
        score += weight;
        reasons.append({weight, reason});
    }
};

QString capitalized(const QString &name)
{
    return name.isEmpty() ? name : name.left(1).toUpper() + name.mid(1);
}

} // namespace

void CoOccurrence::addDeck(const QStringList &cardNames)
{
    QStringList names;
    for (const QString &name : cardNames) {
        const QString k = key(name);
        if (!k.isEmpty() && !names.contains(k))
            names << k;
    }
    if (names.isEmpty())
        return;
    ++m_decks;
    for (const QString &a : std::as_const(names)) {
        ++m_single[a];
        QHash<QString, int> &row = m_pairs[a];
        for (const QString &b : std::as_const(names)) {
            if (a != b)
                ++row[b];
        }
    }
}

int CoOccurrence::decksWith(const QString &name) const
{
    return m_single.value(key(name));
}

int CoOccurrence::together(const QString &a, const QString &b) const
{
    return m_pairs.value(key(a)).value(key(b));
}

QList<Suggestion> recommendCards(const QList<DeckEntry> &deck, const DeckAnalysis &analysis,
                                 const QList<Candidate> &pool, const CoOccurrence &coOccurrence,
                                 const RecommendOptions &options)
{
    QList<Suggestion> result;
    if (deck.isEmpty())
        return result;
    const bool magic = options.game == domain::Game::Magic;

    QSet<QString> deckNames;
    QSet<QString> missingPrevious; // estágios anteriores que faltam (Pokémon)
    QHash<QString, QString> evolvesInto; // nome que falta -> quem precisa dele
    QStringList deckNameList;
    quint16 deckColors = 0;     // Magic: cores das mágicas
    quint16 pokemonTypes = 0;   // Pokémon: tipos dos Pokémon do deck
    for (const DeckEntry &e : deck) {
        deckNames.insert(key(e.name));
        deckNameList << key(e.name);
        if (magic && e.type.kind != DeckCardKind::Land)
            deckColors |= e.type.elements & kWubrg;
        if (!magic && e.type.kind == DeckCardKind::Pokemon)
            pokemonTypes |= e.type.elements;
    }
    for (const DeckEntry &e : deck) {
        if (!e.type.evolvesFrom.isEmpty() && !deckNames.contains(e.type.evolvesFrom)) {
            missingPrevious.insert(e.type.evolvesFrom);
            evolvesInto.insert(e.type.evolvesFrom, e.name);
        }
    }

    // Lacunas que a análise apontou
    const double scale = std::max(analysis.total, 60) / 60.0;
    const int removal = analysis.tagCount[int(CardTag::Removal)] + analysis.tagCount[int(CardTag::BoardWipe)]
                        + analysis.tagCount[int(CardTag::Counter)];
    const int wantRemoval = int(std::lround(6 * scale));
    const int advantage = analysis.tagCount[int(CardTag::Draw)] + analysis.tagCount[int(CardTag::Search)];
    const int wantAdvantage = int(std::lround(4 * scale));
    const int cheap = analysis.manaCurve[0] + analysis.manaCurve[1] + analysis.manaCurve[2];
    const int wantCheap = int(std::lround(10 * scale));
    quint16 weakColors = 0;
    for (int c = 0; c < MagicColorCount; ++c) {
        if (analysis.colorDemand[c] > 0 && analysis.colorSources[c] < int(std::lround(9 * scale)))
            weakColors |= domain::elementBit(kMagicColors[c]);
    }
    quint16 missingEnergy = 0;
    for (const ElementType element : analysis.missingEnergy)
        missingEnergy |= domain::elementBit(element);
    const int drawSupporters = [&] {
        int count = 0;
        for (const DeckEntry &e : deck) {
            if (e.type.trainer == TrainerKind::Supporter && domain::hasCardTag(e.type.tags, CardTag::Draw))
                count += e.quantity;
        }
        return count;
    }();

    // Uma sugestão por nome: a impressão que o usuário tem, se houver
    QHash<QString, int> bestByName; // nome -> índice em `scored`
    QList<QPair<const Candidate *, Scored>> scored;
    for (const Candidate &candidate : pool) {
        if (!candidate.type || candidate.name.isEmpty())
            continue;
        if (options.onlyOwned && candidate.owned <= 0)
            continue;
        const domain::DeckCardType &t = *candidate.type;
        const QString name = key(candidate.name);
        if (deckNames.contains(name) || t.kind == DeckCardKind::Unknown)
            continue;
        if (t.legality(options.format) == domain::Legality::NotLegal)
            continue;
        auto existing = bestByName.constFind(name);
        if (existing != bestByName.constEnd()) {
            // Já pontuada: só troca a impressão se esta o usuário tem
            auto &[current, score] = scored[existing.value()];
            if (current->owned <= 0 && candidate.owned > 0)
                current = &candidate;
            continue;
        }

        Scored s;
        if (magic) {
            const quint16 colors = t.elements & kWubrg;
            if (deckColors && (colors & ~deckColors))
                continue; // cor fora do deck
            if (t.kind == DeckCardKind::Land) {
                const quint16 produced = t.producedMana & kWubrg;
                if (!produced || (deckColors && (produced & ~deckColors)))
                    continue;
                if (analysis.lands + 1 < analysis.recommendedLands)
                    s.add(40, QStringLiteral("Faltam terrenos (%1 de ~%2)").arg(analysis.lands).arg(analysis.recommendedLands));
                for (int c = 0; c < MagicColorCount; ++c) {
                    const quint16 bit = domain::elementBit(kMagicColors[c]);
                    if ((weakColors & bit) && (produced & bit))
                        s.add(t.basicEnergy ? 30 : 35, QStringLiteral("Mais fontes de %1").arg(elementDisplayName(kMagicColors[c])));
                }
                if (std::popcount(unsigned(produced)) >= 2 && std::popcount(unsigned(deckColors)) >= 2)
                    s.add(10, QStringLiteral("Gera mais de uma cor do deck"));
                if (s.score == 0)
                    continue; // terreno só quando falta
            } else {
                if (removal < wantRemoval
                    && (domain::hasCardTag(t.tags, CardTag::Removal) || domain::hasCardTag(t.tags, CardTag::Counter)
                        || domain::hasCardTag(t.tags, CardTag::BoardWipe)))
                    s.add(40, QStringLiteral("Falta interação (%1 de ~%2)").arg(removal).arg(wantRemoval));
                if (advantage < wantAdvantage
                    && (domain::hasCardTag(t.tags, CardTag::Draw) || domain::hasCardTag(t.tags, CardTag::Search)))
                    s.add(30, QStringLiteral("Pouca compra de cartas (%1 de ~%2)").arg(advantage).arg(wantAdvantage));
                if (cheap < wantCheap && t.manaValue >= 0 && t.manaValue <= 2)
                    s.add(25, QStringLiteral("Faltam jogadas baratas (%1 de ~%2)").arg(cheap).arg(wantCheap));
                if (analysis.averageManaValue > 3.5 && domain::hasCardTag(t.tags, CardTag::Ramp))
                    s.add(15, QStringLiteral("Acelera um deck de curva alta"));
                for (const CardTag tag : kThemeTags) {
                    const int count = analysis.tagCount[int(tag)];
                    if (count >= 3 && domain::hasCardTag(t.tags, tag))
                        s.add(std::min(30, count * 3),
                              QStringLiteral("Combina com %1 carta(s) de %2").arg(count).arg(domain::cardTagName(tag)));
                }
                if (analysis.mainTribeCount >= 4 && t.subtypes.contains(analysis.mainTribe))
                    s.add(std::min(30, analysis.mainTribeCount * 3),
                          QStringLiteral("Tribo %1 (%2 no deck)").arg(analysis.mainTribe).arg(analysis.mainTribeCount));
                if (t.manaValue >= 6)
                    s.add(-10, QString());
            }
        } else {
            const quint16 colorless = domain::elementBit(ElementType::Colorless);
            if (t.kind == DeckCardKind::Pokemon) {
                const bool related = deckNames.contains(t.evolvesFrom) || missingPrevious.contains(name);
                if (!related && pokemonTypes && !(t.elements & pokemonTypes) && !(t.elements & colorless))
                    continue; // tipo fora do deck
                if (missingPrevious.contains(name))
                    s.add(80, QStringLiteral("Completa a linha de %1").arg(evolvesInto.value(name)));
                if (!t.evolvesFrom.isEmpty() && deckNames.contains(t.evolvesFrom))
                    s.add(65, QStringLiteral("Evolui de %1, que está no deck").arg(capitalized(t.evolvesFrom)));
                if (analysis.basics < 8 && t.isBasicPokemon())
                    s.add(25, QStringLiteral("Poucos Básicos (%1)").arg(analysis.basics));
                if (t.attackElements && (t.attackElements & ~analysis.energyTypes) == 0 && analysis.energyTypes)
                    s.add(10, QStringLiteral("Ataca com as Energias do deck"));
                if (t.elements & pokemonTypes & ~colorless)
                    s.add(5, QString());
            } else if (t.kind == DeckCardKind::Energy) {
                if (t.basicEnergy && (t.elements & missingEnergy)) {
                    s.add(80, QStringLiteral("Ataques pedem Energia de %1").arg(
                                  elementDisplayName(ElementType(std::countr_zero(unsigned(t.elements & missingEnergy))))));
                } else if (t.basicEnergy && analysis.energies < 8 && (t.elements & analysis.attackNeeds)) {
                    s.add(30, QStringLiteral("Poucas Energias (%1)").arg(analysis.energies));
                } else {
                    continue;
                }
            } else if (t.kind == DeckCardKind::Trainer) {
                if (t.trainer == TrainerKind::Supporter && drawSupporters < 6 && domain::hasCardTag(t.tags, CardTag::Draw))
                    s.add(45, QStringLiteral("Poucos Apoiadores de compra (%1)").arg(drawSupporters));
                if (domain::hasCardTag(t.tags, CardTag::Search) && analysis.tagCount[int(CardTag::Search)] < 6)
                    s.add(analysis.stage2 > 0 ? 40 : 30,
                          analysis.stage2 > 0 ? QStringLiteral("Busca peças para as linhas de Estágio 2")
                                              : QStringLiteral("Pouca busca no deck"));
                if (domain::hasCardTag(t.tags, CardTag::Switch) && analysis.tagCount[int(CardTag::Switch)] == 0)
                    s.add(40, QStringLiteral("O deck não tem carta de troca"));
                if (domain::hasCardTag(t.tags, CardTag::Gust) && analysis.tagCount[int(CardTag::Gust)] == 0)
                    s.add(20, QStringLiteral("Puxa Pokémon do Banco do oponente"));
                if (domain::hasCardTag(t.tags, CardTag::Ramp) && analysis.energies > 0)
                    s.add(15, QStringLiteral("Acelera Energia"));
                if (domain::hasCardTag(t.tags, CardTag::Heal) && analysis.tagCount[int(CardTag::Heal)] == 0)
                    s.add(10, QStringLiteral("Cura dano"));
            }
        }

        // Aparece junto nos outros decks do usuário
        int bestTogether = 0;
        QString partner;
        for (const QString &deckName : std::as_const(deckNameList)) {
            const int together = coOccurrence.together(name, deckName);
            if (together > bestTogether) {
                bestTogether = together;
                partner = deckName;
            }
        }
        if (bestTogether > 0)
            s.add(std::min(40, 12 * bestTogether),
                  QStringLiteral("Aparece com %1 em %2 deck(s) seu(s)").arg(capitalized(partner)).arg(bestTogether));

        if (s.score <= 0 || s.reasons.isEmpty())
            continue;
        if (t.legality(options.format) == domain::Legality::Unknown && options.format != domain::DeckFormat::Unlimited)
            s.score -= 5; // sem informação de formato
        bestByName.insert(name, int(scored.size()));
        scored.append({&candidate, s});
    }

    std::stable_sort(scored.begin(), scored.end(), [](const auto &x, const auto &y) {
        if (x.second.score != y.second.score)
            return x.second.score > y.second.score;
        if ((x.first->owned > 0) != (y.first->owned > 0))
            return x.first->owned > 0;
        return x.first->name.localeAwareCompare(y.first->name) < 0;
    });
    quint16 basicEnergyShown = 0; // um nome de Energia/terreno básico por tipo
    for (const auto &[candidate, s] : std::as_const(scored)) {
        if (result.size() >= options.limit)
            break;
        if (candidate->type->basicEnergy) {
            const quint16 kind = magic ? candidate->type->producedMana : candidate->type->elements;
            if (kind & basicEnergyShown)
                continue;
            basicEnergyShown |= kind;
        }
        Suggestion suggestion;
        suggestion.cardId = candidate->cardId;
        suggestion.variant = candidate->variant;
        suggestion.name = candidate->name;
        suggestion.score = s.score;
        suggestion.owned = candidate->owned;
        QList<QPair<int, QString>> reasons = s.reasons;
        std::stable_sort(reasons.begin(), reasons.end(), [](const auto &x, const auto &y) { return x.first > y.first; });
        for (const auto &[weight, text] : std::as_const(reasons)) {
            if (!text.isEmpty() && weight > 0)
                suggestion.reasons << text;
        }
        if (suggestion.reasons.isEmpty())
            continue;
        result << suggestion;
    }
    return result;
}

} // namespace vx::analysis
