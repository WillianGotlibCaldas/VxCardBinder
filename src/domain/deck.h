#pragma once

#include <QHash>
#include <QString>
#include <QtGlobal>

namespace vx::domain {

// Regras do formato padrão do Pokémon TCG
constexpr int kDeckSize = 60;    // cartas no deck
constexpr int kMaxCopies = 4;    // cópias com o mesmo nome (exceto Energia básica)
constexpr int kMaxAceSpec = 1;   // cartas ACE SPEC no deck

// Grupo da carta no deck
enum class DeckCardKind { Unknown, Pokemon, Trainer, Energy };

// Tipo da carta para o deck: grupo + marcas que as regras e as estatísticas usam
struct DeckCardType
{
    DeckCardKind kind = DeckCardKind::Unknown;
    bool stadium = false;     // Treinador do tipo Estádio ("Ginásio")
    bool aceSpec = false;     // raridade ACE SPEC
    bool basicEnergy = false; // Energia básica: sem limite de cópias

    bool operator==(const DeckCardType &) const = default;
};

// Classifica a carta pelos campos da fonte (TCGdex em português ou inglês):
//   category    : "Pokémon"/"Pokemon", "Treinador"/"Trainer", "Energia"/"Energy"
//   trainerType : "Estádio"/"Stadium" (só Treinador)
//   energyType  : "Normal" é a Energia básica (só Energia)
//   rarity      : começa com "ACE SPEC" ("ACE SPEC Raro", "ACE SPEC Rare")
inline DeckCardType classifyDeckCard(const QString &category, const QString &trainerType,
                                     const QString &energyType, const QString &rarity)
{
    DeckCardType type;
    if (category == QLatin1String("Pokemon") || category == QStringLiteral("Pokémon"))
        type.kind = DeckCardKind::Pokemon;
    else if (category == QLatin1String("Trainer") || category == QLatin1String("Treinador"))
        type.kind = DeckCardKind::Trainer;
    else if (category == QLatin1String("Energy") || category == QLatin1String("Energia"))
        type.kind = DeckCardKind::Energy;

    type.stadium = type.kind == DeckCardKind::Trainer
                   && (trainerType == QLatin1String("Stadium") || trainerType == QStringLiteral("Estádio"));
    type.basicEnergy = type.kind == DeckCardKind::Energy && energyType == QLatin1String("Normal");
    type.aceSpec = rarity.startsWith(QLatin1String("ACE SPEC"), Qt::CaseInsensitive);
    return type;
}

// Tipo da carta por id (igual em todos os idiomas)
using DeckCardTypes = QHash<QString, DeckCardType>;

// Quantas cópias de cada carta estão no deck, por ownedKey (id + acabamento)
using DeckQuantities = QHash<QString, int>;

// Contagem do deck. Estádios e ACE SPEC são detalhes: também entram em
// Treinadores (ou Energias, no caso de uma Energia ACE SPEC).
struct DeckStats
{
    int total = 0;
    int pokemon = 0;
    int trainers = 0;
    int stadiums = 0;
    int aceSpecs = 0;
    int energies = 0;
    int unknown = 0; // sem categoria conhecida (ex.: cartas só da base do Pocket)

    void add(const DeckCardType &type, int quantity)
    {
        total += quantity;
        switch (type.kind) {
        case DeckCardKind::Pokemon:
            pokemon += quantity;
            break;
        case DeckCardKind::Trainer:
            trainers += quantity;
            break;
        case DeckCardKind::Energy:
            energies += quantity;
            break;
        case DeckCardKind::Unknown:
            unknown += quantity;
            break;
        }
        if (type.stadium)
            stadiums += quantity;
        if (type.aceSpec)
            aceSpecs += quantity;
    }
};

// Por que uma cópia a mais não pode entrar no deck
enum class DeckAddCheck {
    Ok,
    DeckFull,       // já tem kDeckSize cartas
    CopyLimit,      // já tem kMaxCopies com o mesmo nome
    AceSpecLimit,   // já tem kMaxAceSpec ACE SPEC
    NoCopiesLeft,   // todas as cópias da coleção já estão no deck
};

// `copiesOfName`: cópias no deck com o mesmo nome (qualquer coleção/acabamento)
// `available`   : cópias da coleção ainda fora do deck; < 0 = sem limite
inline DeckAddCheck checkDeckAdd(const DeckStats &stats, const DeckCardType &type, int copiesOfName,
                                 int available)
{
    if (stats.total >= kDeckSize)
        return DeckAddCheck::DeckFull;
    if (available == 0)
        return DeckAddCheck::NoCopiesLeft;
    if (type.aceSpec && stats.aceSpecs >= kMaxAceSpec)
        return DeckAddCheck::AceSpecLimit;
    if (!type.basicEnergy && copiesOfName >= kMaxCopies)
        return DeckAddCheck::CopyLimit;
    return DeckAddCheck::Ok;
}

// Deck salvo, como aparece na lista de decks
struct DeckSummary
{
    qint64 id = 0;
    QString name;
    QString coverCardId; // carta da capa; vazio = ainda sem cartas
    int cardCount = 0;
    QString updatedAt;   // "aaaa-mm-dd hh:mm:ss" (UTC, do SQLite)
    bool favorite = false; // favoritos vêm primeiro na lista
};

} // namespace vx::domain
