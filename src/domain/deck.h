#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QtGlobal>

#include <initializer_list>
#include <utility>

namespace vx::domain {

// Regras de montagem do Pokémon TCG (valem nos formatos Padrão e Expandido)
constexpr int kDeckSize = 60;       // exatamente 60 cartas
constexpr int kMaxCopies = 4;       // cópias com o mesmo nome (exceto Energia básica)
constexpr int kMaxAceSpec = 1;      // cartas ACE SPEC no deck
constexpr int kMaxRadiant = 1;      // Pokémon Radiantes no deck
constexpr int kMinBasicPokemon = 1; // pelo menos 1 Pokémon Básico

// Formato do deck: decide quais cartas são permitidas
enum class DeckFormat { Standard, Expanded, Unlimited };

inline QString deckFormatKey(DeckFormat format)
{
    switch (format) {
    case DeckFormat::Standard:
        return QStringLiteral("standard");
    case DeckFormat::Expanded:
        return QStringLiteral("expanded");
    case DeckFormat::Unlimited:
        break;
    }
    return QStringLiteral("unlimited");
}

// Valor guardado no banco -> formato; desconhecido vira Padrão
inline DeckFormat deckFormatFromKey(const QString &key)
{
    if (key == QLatin1String("expanded"))
        return DeckFormat::Expanded;
    if (key == QLatin1String("unlimited"))
        return DeckFormat::Unlimited;
    return DeckFormat::Standard;
}

// Grupo da carta no deck
enum class DeckCardKind { Unknown, Pokemon, Trainer, Energy };

// Estágio do Pokémon. Básico inclui Bebê; "Outro" são formas com regra
// própria de evolução (VMAX, V-ASTRO, BREAK, Restaurado...).
enum class PokemonStage { None, Basic, Stage1, Stage2, Other };

// Tipo do Treinador. Item inclui Máquina Técnica e Máquina Secreta da Equipe Rocket.
enum class TrainerKind { None, Supporter, Item, Tool, Stadium };

// Legalidade num formato: a fonte nem sempre informa
enum class Legality { Unknown, Legal, NotLegal };

// Tipo elemental (Pokémon e Energia). Usado como bit em DeckCardType::elements.
enum class ElementType { Grass, Fire, Water, Lightning, Psychic, Fighting, Darkness, Metal, Fairy, Dragon, Colorless };
constexpr int kElementTypeCount = 11;

constexpr quint16 elementBit(ElementType element)
{
    return quint16(1u << int(element));
}

// Nome do tipo na fonte (TCGdex em inglês ou português) -> bit; desconhecido = 0
inline quint16 elementBitFromName(const QString &name)
{
    static const QHash<QString, ElementType> table = [] {
        QHash<QString, ElementType> t;
        auto add = [&t](std::initializer_list<const char *> names, ElementType element) {
            for (const char *n : names)
                t.insert(QString::fromUtf8(n), element);
        };
        add({"grass", "planta", "grama"}, ElementType::Grass);
        add({"fire", "fogo"}, ElementType::Fire);
        add({"water", "água", "agua"}, ElementType::Water);
        add({"lightning", "elétrico", "eletrico", "raios", "raio"}, ElementType::Lightning);
        add({"psychic", "psíquico", "psiquico", "psíquica", "psiquica"}, ElementType::Psychic);
        add({"fighting", "lutador", "luta"}, ElementType::Fighting);
        add({"darkness", "sombrio", "noturna", "escuridão"}, ElementType::Darkness);
        add({"metal"}, ElementType::Metal);
        add({"fairy", "fada"}, ElementType::Fairy);
        add({"dragon", "dragão", "dragao"}, ElementType::Dragon);
        add({"colorless", "incolor"}, ElementType::Colorless);
        return t;
    }();
    const auto it = table.constFind(name.trimmed().toLower());
    return it == table.constEnd() ? quint16(0) : elementBit(*it);
}

// Energia básica sem "types" na fonte: tipo pelo nome ("Fire Energy",
// "Basic Fire Energy", "Energia de Fogo", "Energia Psíquica")
inline quint16 elementBitFromEnergyName(const QString &name)
{
    const QStringList words = name.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString &word : words) {
        if (const quint16 bit = elementBitFromName(word))
            return bit;
    }
    return 0;
}

// Tipo da carta para o deck: grupo + marcas que as regras e as estatísticas usam
struct DeckCardType
{
    DeckCardKind kind = DeckCardKind::Unknown;
    PokemonStage stage = PokemonStage::None;
    TrainerKind trainer = TrainerKind::None;
    bool basicEnergy = false; // Energia básica: sem limite de cópias
    bool aceSpec = false;     // raridade ACE SPEC (máximo 1 no deck)
    bool radiant = false;     // Pokémon Radiante (máximo 1 no deck)
    quint16 elements = 0;     // bits de ElementType (Pokémon e Energia)
    Legality standard = Legality::Unknown;
    Legality expanded = Legality::Unknown;

    bool isStadium() const { return trainer == TrainerKind::Stadium; }
    bool isBasicPokemon() const { return kind == DeckCardKind::Pokemon && stage == PokemonStage::Basic; }
    Legality legality(DeckFormat format) const
    {
        switch (format) {
        case DeckFormat::Standard:
            return standard;
        case DeckFormat::Expanded:
            return expanded;
        case DeckFormat::Unlimited:
            break;
        }
        return Legality::Legal;
    }

    bool operator==(const DeckCardType &) const = default;
};

// Campos da fonte (TCGdex em português ou inglês) usados na classificação
struct DeckCardFields
{
    QString category;    // "Pokémon"/"Pokemon", "Treinador"/"Trainer", "Energia"/"Energy"
    QString stage;       // "Básico"/"Basic", "Estágio 1"/"Stage1", "Estágio 2"/"Stage2", ...
    QString trainerType; // "Apoiador"/"Supporter", "Item", "Ferramenta"/"Tool", "Estádio"/"Stadium"
    QString energyType;  // "Normal" = Energia básica
    QString rarity;      // "ACE SPEC ...", "Radiant Rare", "Rara Radiante"
    int legalStandard = -1; // legal.standard: 1, 0 ou -1 (não informado)
    int legalExpanded = -1; // legal.expanded
    QStringList types;      // "Fire"/"Fogo", ... (Pokémon e Energia especial)
    QString name;           // nome da carta: tipo da Energia básica
};

inline Legality legalityFrom(int value)
{
    return value < 0 ? Legality::Unknown : (value > 0 ? Legality::Legal : Legality::NotLegal);
}

inline DeckCardType classifyDeckCard(const DeckCardFields &fields)
{
    DeckCardType type;
    const QString &category = fields.category;
    if (category == QLatin1String("Pokemon") || category == QStringLiteral("Pokémon"))
        type.kind = DeckCardKind::Pokemon;
    else if (category == QLatin1String("Trainer") || category == QLatin1String("Treinador"))
        type.kind = DeckCardKind::Trainer;
    else if (category == QLatin1String("Energy") || category == QLatin1String("Energia"))
        type.kind = DeckCardKind::Energy;

    if (type.kind == DeckCardKind::Pokemon) {
        const QString &stage = fields.stage;
        if (stage.isEmpty())
            type.stage = PokemonStage::None;
        else if (stage == QLatin1String("Basic") || stage == QStringLiteral("Básico")
                 || stage == QLatin1String("Baby") || stage == QStringLiteral("Bebê"))
            type.stage = PokemonStage::Basic;
        else if (stage == QLatin1String("Stage1") || stage == QStringLiteral("Estágio 1"))
            type.stage = PokemonStage::Stage1;
        else if (stage == QLatin1String("Stage2") || stage == QStringLiteral("Estágio 2"))
            type.stage = PokemonStage::Stage2;
        else
            type.stage = PokemonStage::Other;
    }

    if (type.kind == DeckCardKind::Trainer) {
        const QString &trainer = fields.trainerType;
        if (trainer == QLatin1String("Supporter") || trainer == QLatin1String("Apoiador"))
            type.trainer = TrainerKind::Supporter;
        else if (trainer == QLatin1String("Tool") || trainer == QLatin1String("Ferramenta"))
            type.trainer = TrainerKind::Tool;
        else if (trainer == QLatin1String("Stadium") || trainer == QStringLiteral("Estádio"))
            type.trainer = TrainerKind::Stadium;
        else if (!trainer.isEmpty())
            type.trainer = TrainerKind::Item; // Item, Máquina Técnica, Máquina Secreta...
    }

    type.basicEnergy = type.kind == DeckCardKind::Energy && fields.energyType == QLatin1String("Normal");
    type.aceSpec = fields.rarity.startsWith(QLatin1String("ACE SPEC"), Qt::CaseInsensitive);
    type.radiant = fields.rarity.contains(QLatin1String("Radiant"), Qt::CaseInsensitive)
                   || fields.rarity.contains(QLatin1String("Radiante"), Qt::CaseInsensitive);
    type.standard = legalityFrom(fields.legalStandard);
    type.expanded = legalityFrom(fields.legalExpanded);
    if (type.kind == DeckCardKind::Pokemon || type.kind == DeckCardKind::Energy) {
        for (const QString &element : fields.types)
            type.elements |= elementBitFromName(element);
        if (type.elements == 0 && type.basicEnergy)
            type.elements = elementBitFromEnergyName(fields.name);
    }
    return type;
}

// Junta o tipo da mesma carta vindo de outro idioma: completa o que faltava
inline void mergeDeckCardType(DeckCardType &into, const DeckCardType &other)
{
    if (into.kind == DeckCardKind::Unknown)
        into.kind = other.kind;
    if (into.stage == PokemonStage::None)
        into.stage = other.stage;
    if (into.trainer == TrainerKind::None)
        into.trainer = other.trainer;
    into.basicEnergy = into.basicEnergy || other.basicEnergy;
    into.aceSpec = into.aceSpec || other.aceSpec;
    into.radiant = into.radiant || other.radiant;
    if (into.elements == 0)
        into.elements = other.elements;
    // Legal em algum idioma = legal (a regra vale para a carta, não para a impressão)
    for (auto [mine, theirs] : {std::pair{&into.standard, other.standard}, std::pair{&into.expanded, other.expanded}}) {
        if (theirs == Legality::Legal || (*mine == Legality::Unknown && theirs != Legality::Unknown))
            *mine = theirs;
    }
}

// Tipo da carta por id (igual em todos os idiomas)
using DeckCardTypes = QHash<QString, DeckCardType>;

// Quantas cópias de cada carta estão no deck, por ownedKey (id + acabamento)
using DeckQuantities = QHash<QString, int>;

// Contagem do deck. Os detalhes (estágios, tipos de Treinador, Energias
// básicas/especiais) somam dentro do grupo; ACE SPEC e Radiante são marcas.
struct DeckStats
{
    int total = 0;
    int pokemon = 0;
    int basicPokemon = 0;
    int stage1 = 0;
    int stage2 = 0;
    int otherStages = 0; // VMAX, V-ASTRO, BREAK, ... ou estágio não informado
    int trainers = 0;
    int supporters = 0;
    int items = 0;
    int tools = 0;
    int stadiums = 0;
    int energies = 0;
    int basicEnergies = 0;
    int specialEnergies = 0;
    int aceSpecs = 0;
    int radiants = 0;
    int unknown = 0;         // sem categoria conhecida (ex.: cartas só da base do Pocket)
    int notLegal = 0;        // fora do formato do deck
    int legalityUnknown = 0; // a fonte não diz se vale no formato

    void add(const DeckCardType &type, int quantity, DeckFormat format = DeckFormat::Unlimited)
    {
        total += quantity;
        switch (type.kind) {
        case DeckCardKind::Pokemon:
            pokemon += quantity;
            switch (type.stage) {
            case PokemonStage::Basic:
                basicPokemon += quantity;
                break;
            case PokemonStage::Stage1:
                stage1 += quantity;
                break;
            case PokemonStage::Stage2:
                stage2 += quantity;
                break;
            case PokemonStage::None:
            case PokemonStage::Other:
                otherStages += quantity;
                break;
            }
            break;
        case DeckCardKind::Trainer:
            trainers += quantity;
            switch (type.trainer) {
            case TrainerKind::Supporter:
                supporters += quantity;
                break;
            case TrainerKind::Tool:
                tools += quantity;
                break;
            case TrainerKind::Stadium:
                stadiums += quantity;
                break;
            case TrainerKind::Item:
            case TrainerKind::None:
                items += quantity;
                break;
            }
            break;
        case DeckCardKind::Energy:
            energies += quantity;
            if (type.basicEnergy)
                basicEnergies += quantity;
            else
                specialEnergies += quantity;
            break;
        case DeckCardKind::Unknown:
            unknown += quantity;
            break;
        }
        if (type.aceSpec)
            aceSpecs += quantity;
        if (type.radiant)
            radiants += quantity;
        switch (type.legality(format)) {
        case Legality::NotLegal:
            notLegal += quantity;
            break;
        case Legality::Unknown:
            legalityUnknown += quantity;
            break;
        case Legality::Legal:
            break;
        }
    }

    // Pronto para jogar: 60 cartas, um Pokémon Básico, limites respeitados e
    // nenhuma carta fora do formato
    bool isValid() const
    {
        return total == kDeckSize && basicPokemon >= kMinBasicPokemon && aceSpecs <= kMaxAceSpec
               && radiants <= kMaxRadiant && notLegal == 0;
    }
};

// Por que uma cópia a mais não pode entrar no deck
enum class DeckAddCheck {
    Ok,
    DeckFull,     // já tem kDeckSize cartas
    CopyLimit,    // já tem kMaxCopies com o mesmo nome
    AceSpecLimit, // já tem kMaxAceSpec ACE SPEC
    RadiantLimit, // já tem kMaxRadiant Pokémon Radiante
    NoCopiesLeft, // todas as cópias da coleção já estão no deck
};

// `copiesOfName`: cópias no deck com o mesmo nome (qualquer coleção/acabamento)
// `available`   : cópias da coleção ainda fora do deck; < 0 = sem limite
// Carta fora do formato pode entrar: o painel avisa (como no jogo).
inline DeckAddCheck checkDeckAdd(const DeckStats &stats, const DeckCardType &type, int copiesOfName,
                                 int available)
{
    if (stats.total >= kDeckSize)
        return DeckAddCheck::DeckFull;
    if (available == 0)
        return DeckAddCheck::NoCopiesLeft;
    if (type.aceSpec && stats.aceSpecs >= kMaxAceSpec)
        return DeckAddCheck::AceSpecLimit;
    if (type.radiant && stats.radiants >= kMaxRadiant)
        return DeckAddCheck::RadiantLimit;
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
    QString updatedAt;     // "aaaa-mm-dd hh:mm:ss" (UTC, do SQLite)
    bool favorite = false; // favoritos vêm primeiro na lista
    DeckFormat format = DeckFormat::Standard;
    // Cores do bloco na lista (até kMaxDeckColors, pelo tipo elemental); vazio = sem cor
    QList<ElementType> colors;
};

constexpr int kMaxDeckColors = 2;

// Tipo elemental <-> valor guardado no banco ("fire", "psychic"...)
inline QString elementKey(ElementType element)
{
    static const char *const keys[kElementTypeCount] = {"grass",    "fire",     "water", "lightning",
                                                        "psychic",  "fighting", "darkness", "metal",
                                                        "fairy",    "dragon",   "colorless"};
    return QString::fromLatin1(keys[int(element)]);
}

// Valor desconhecido ou vazio = false
inline bool elementFromKey(const QString &key, ElementType *element)
{
    for (int i = 0; i < kElementTypeCount; ++i) {
        if (elementKey(static_cast<ElementType>(i)) == key) {
            *element = static_cast<ElementType>(i);
            return true;
        }
    }
    return false;
}

} // namespace vx::domain
