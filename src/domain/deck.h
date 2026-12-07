#pragma once

#include "domain/card_tags.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QtGlobal>

#include <algorithm>
#include <bit>
#include <initializer_list>
#include <utility>

namespace vx::domain {

// Regras de montagem do Pokémon TCG (valem nos formatos Padrão e Expandido)
constexpr int kDeckSize = 60;       // exatamente 60 cartas
constexpr int kMaxCopies = 4;       // cópias com o mesmo nome (exceto Energia básica)
constexpr int kMaxAceSpec = 1;      // cartas ACE SPEC no deck
constexpr int kMaxRadiant = 1;      // Pokémon Radiantes no deck
constexpr int kMinBasicPokemon = 1; // pelo menos 1 Pokémon Básico

// Cardgame da biblioteca: decide regras de deck, formatos, cores e grupos
enum class Game { Pokemon, Magic };

// Formato do deck: decide quais cartas são permitidas.
// Pokémon: Padrão, Expandido, Livre. Magic: Padrão, Pioneer, Modern, Legacy,
// Vintage, Pauper, Commander, Livre.
enum class DeckFormat { Standard, Expanded, Unlimited, Pioneer, Modern, Legacy, Vintage, Pauper, Commander };

inline QString deckFormatKey(DeckFormat format)
{
    switch (format) {
    case DeckFormat::Standard:
        return QStringLiteral("standard");
    case DeckFormat::Expanded:
        return QStringLiteral("expanded");
    case DeckFormat::Pioneer:
        return QStringLiteral("pioneer");
    case DeckFormat::Modern:
        return QStringLiteral("modern");
    case DeckFormat::Legacy:
        return QStringLiteral("legacy");
    case DeckFormat::Vintage:
        return QStringLiteral("vintage");
    case DeckFormat::Pauper:
        return QStringLiteral("pauper");
    case DeckFormat::Commander:
        return QStringLiteral("commander");
    case DeckFormat::Unlimited:
        break;
    }
    return QStringLiteral("unlimited");
}

// Valor guardado no banco -> formato; desconhecido vira Padrão
inline DeckFormat deckFormatFromKey(const QString &key)
{
    for (DeckFormat format : {DeckFormat::Expanded, DeckFormat::Unlimited, DeckFormat::Pioneer, DeckFormat::Modern,
                              DeckFormat::Legacy, DeckFormat::Vintage, DeckFormat::Pauper, DeckFormat::Commander}) {
        if (deckFormatKey(format) == key)
            return format;
    }
    return DeckFormat::Standard;
}

// Nome do formato na tela (seletor do editor, lista de decks, mensagens)
inline QString deckFormatName(DeckFormat format)
{
    switch (format) {
    case DeckFormat::Standard:
        return QStringLiteral("Padrão");
    case DeckFormat::Expanded:
        return QStringLiteral("Expandido");
    case DeckFormat::Pioneer:
        return QStringLiteral("Pioneer");
    case DeckFormat::Modern:
        return QStringLiteral("Modern");
    case DeckFormat::Legacy:
        return QStringLiteral("Legacy");
    case DeckFormat::Vintage:
        return QStringLiteral("Vintage");
    case DeckFormat::Pauper:
        return QStringLiteral("Pauper");
    case DeckFormat::Commander:
        return QStringLiteral("Commander");
    case DeckFormat::Unlimited:
        break;
    }
    return QStringLiteral("Livre");
}

// Formatos de cada jogo, na ordem do seletor
inline QList<DeckFormat> gameFormats(Game game)
{
    if (game == Game::Magic)
        return {DeckFormat::Standard, DeckFormat::Pioneer, DeckFormat::Modern,    DeckFormat::Legacy,
                DeckFormat::Vintage,  DeckFormat::Pauper,  DeckFormat::Commander, DeckFormat::Unlimited};
    return {DeckFormat::Standard, DeckFormat::Expanded, DeckFormat::Unlimited};
}

// Regras de montagem de um jogo num formato
struct DeckRules
{
    int deckSize = 60;       // tamanho do deck
    bool exactSize = true;   // exatamente deckSize (senão, no mínimo)
    int maxCopies = 4;       // cópias com o mesmo nome (exceto básicas)
    bool pokemonLimits = true; // ACE SPEC, Radiante e Pokémon Básico
};

inline DeckRules deckRules(Game game, DeckFormat format)
{
    if (game == Game::Pokemon)
        return {};
    // Magic: construído com 60 cartas ou mais; Commander com 100, uma de cada
    if (format == DeckFormat::Commander)
        return {100, true, 1, false};
    return {60, false, 4, false};
}

// Grupo da carta no deck. Magic usa o tipo principal da carta.
enum class DeckCardKind {
    Unknown, Pokemon, Trainer, Energy,
    Creature, Planeswalker, Battle, Instant, Sorcery, Artifact, Enchantment, Land
};

// Estágio do Pokémon. Básico inclui Bebê; "Outro" são formas com regra
// própria de evolução (VMAX, V-ASTRO, BREAK, Restaurado...).
enum class PokemonStage { None, Basic, Stage1, Stage2, Other };

// Tipo do Treinador. Item inclui Máquina Técnica e Máquina Secreta da Equipe Rocket.
enum class TrainerKind { None, Supporter, Item, Tool, Stadium };

// Legalidade num formato: a fonte nem sempre informa
enum class Legality { Unknown, Legal, NotLegal };

// Tipo elemental (Pokémon e Energia) ou cor (Magic). Usado como bit em
// DeckCardType::elements. Incolor vale para os dois jogos.
enum class ElementType {
    Grass, Fire, Water, Lightning, Psychic, Fighting, Darkness, Metal, Fairy, Dragon, Colorless,
    White, Blue, Black, Red, Green // cores de Magic (W U B R G)
};
constexpr int kElementTypeCount = 16;

constexpr quint16 elementBit(ElementType element)
{
    return quint16(1u << int(element));
}

// Tipos/cores de cada jogo, na ordem dos filtros e do menu de cor do deck
inline QList<ElementType> gameElements(Game game)
{
    if (game == Game::Magic)
        return {ElementType::White, ElementType::Blue,  ElementType::Black,
                ElementType::Red,   ElementType::Green, ElementType::Colorless};
    return {ElementType::Grass,    ElementType::Fire,     ElementType::Water, ElementType::Lightning,
            ElementType::Psychic,  ElementType::Fighting, ElementType::Darkness, ElementType::Metal,
            ElementType::Fairy,    ElementType::Dragon,   ElementType::Colorless};
}

// Cor de Magic na Scryfall ("W", "U", "B", "R", "G") -> bit; desconhecida = 0
inline quint16 elementBitFromMagicColor(const QString &color)
{
    if (color == QLatin1String("W"))
        return elementBit(ElementType::White);
    if (color == QLatin1String("U"))
        return elementBit(ElementType::Blue);
    if (color == QLatin1String("B"))
        return elementBit(ElementType::Black);
    if (color == QLatin1String("R"))
        return elementBit(ElementType::Red);
    if (color == QLatin1String("G"))
        return elementBit(ElementType::Green);
    return 0;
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

// Ataque de um Pokémon, para a análise do deck
struct DeckAttack
{
    QString name;
    QByteArray cost;         // um byte por símbolo de Energia: int(ElementType)
    int damage = 0;          // dano base; 0 = sem dano
    bool damagePlus = false; // "120+", "30×": o dano pode ser maior

    int energyCount() const { return int(cost.size()); }
    bool operator==(const DeckAttack &) const = default;
};

// Dano escrito na carta ("120", "120+", "30×", 50) -> dano base e se pode ser maior
inline void parseAttackDamage(const QString &text, int *damage, bool *plus)
{
    int digits = 0;
    while (digits < text.size() && text.at(digits).isDigit())
        ++digits;
    *damage = text.left(digits).toInt();
    const QString rest = text.mid(digits);
    *plus = rest.contains(u'+') || rest.contains(u'×') || rest.contains(u'x', Qt::CaseInsensitive);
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
    // Demais formatos (Magic): int(DeckFormat) -> legalidade; ausente = desconhecida
    QHash<int, Legality> otherFormats;

    // Para a análise do deck e as sugestões (não entram nas regras)
    int manaValue = -1;         // Magic: valor de mana (cmc); -1 = não se aplica / desconhecido
    quint16 producedMana = 0;   // Magic: cores de mana que a carta gera (bits de ElementType)
    quint32 tags = 0;           // bits de CardTag, lidos do texto de regras
    int attackCost = -1;        // Pokémon: Energias do ataque mais barato; -1 = sem ataque
    quint16 attackElements = 0; // Pokémon: tipos de Energia pedidos nos ataques (sem Incolor)
    QString evolvesFrom;        // Pokémon: nome do estágio anterior, em minúsculas
    QStringList subtypes;       // Magic: subtipos de criatura (tribo), em inglês
    // Pokémon: ataques, defesa e prêmios
    QList<DeckAttack> attacks;
    int hp = 0;              // 0 = não informado
    int retreat = -1;        // custo de recuo; -1 = não informado
    quint16 weakness = 0;    // bits de ElementType
    quint16 resistance = 0;  // bits de ElementType
    int prizes = 0;          // cartas de prêmio ao ser nocauteado (1, 2 ou 3); 0 = não é Pokémon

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
            return Legality::Legal;
        case DeckFormat::Pioneer:
        case DeckFormat::Modern:
        case DeckFormat::Legacy:
        case DeckFormat::Vintage:
        case DeckFormat::Pauper:
        case DeckFormat::Commander:
            break;
        }
        return otherFormats.value(int(format), Legality::Unknown);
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
    // Para a análise (opcionais)
    QString evolveFrom;              // nome do estágio anterior
    QList<QStringList> attackCosts;  // custo de cada ataque: ["Fire", "Colorless"]
    QString text;                    // efeitos, habilidades e textos dos ataques juntos
    QStringList attackNames;         // mesma ordem de attackCosts
    QStringList attackDamages;       // "120", "30+", "" (sem dano)
    int hp = 0;
    int retreat = -1;
    QStringList weaknesses;  // tipos: "Fire"/"Fogo"
    QStringList resistances;
    QString suffix;          // "ex", "EX", "GX", "V", "VMAX", "VSTAR"... (quando a fonte informa)
};

// Cartas de prêmio que o Pokémon dá ao ser nocauteado: pelo sufixo, estágio
// ou nome (ex, EX, GX, V, VSTAR = 2; VMAX, V-UNION, TAG TEAM = 3)
inline int pokemonPrizes(const QString &name, const QString &stage, const QString &suffix)
{
    const QString all = (suffix + u' ' + stage + u' ' + name).toUpper();
    if (all.contains(QLatin1String("VMAX")) || all.contains(QLatin1String("V-UNION"))
        || all.contains(QLatin1String("TAG TEAM")) || (name.contains(u'&') && all.contains(QLatin1String("GX"))))
        return 3;
    const QString n = name.trimmed();
    const QString s = suffix.trimmed().toUpper();
    if (s == QLatin1String("EX") || s == QLatin1String("GX") || s == QLatin1String("V") || s == QLatin1String("VSTAR")
        || stage.compare(QLatin1String("VSTAR"), Qt::CaseInsensitive) == 0
        || n.endsWith(QLatin1String(" ex"), Qt::CaseInsensitive) || n.endsWith(QLatin1String("-EX"))
        || n.endsWith(QLatin1String("-GX")) || n.endsWith(QLatin1String(" GX")) || n.endsWith(QLatin1String(" V"))
        || n.endsWith(QLatin1String(" VSTAR")))
        return 2;
    return 1;
}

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
    type.tags = detectCardTags(fields.text);
    if (type.kind == DeckCardKind::Pokemon) {
        type.evolvesFrom = fields.evolveFrom.trimmed().toLower();
        const quint16 colorless = elementBit(ElementType::Colorless);
        for (qsizetype i = 0; i < fields.attackCosts.size(); ++i) {
            const QStringList &cost = fields.attackCosts.at(i);
            if (type.attackCost < 0 || cost.size() < type.attackCost)
                type.attackCost = int(cost.size());
            DeckAttack attack;
            attack.name = fields.attackNames.value(i);
            for (const QString &element : cost) {
                const quint16 bit = elementBitFromName(element);
                type.attackElements |= bit & ~colorless;
                // Símbolo desconhecido conta como Incolor (qualquer Energia)
                const int index = bit ? int(std::countr_zero(bit)) : int(ElementType::Colorless);
                attack.cost.append(char(index));
            }
            parseAttackDamage(fields.attackDamages.value(i), &attack.damage, &attack.damagePlus);
            type.attacks << attack;
        }
        type.hp = fields.hp;
        type.retreat = fields.retreat;
        for (const QString &element : fields.weaknesses)
            type.weakness |= elementBitFromName(element);
        for (const QString &element : fields.resistances)
            type.resistance |= elementBitFromName(element);
        type.prizes = pokemonPrizes(fields.name, fields.stage, fields.suffix);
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
    auto merge = [](Legality *mine, Legality theirs) {
        if (theirs == Legality::Legal || (*mine == Legality::Unknown && theirs != Legality::Unknown))
            *mine = theirs;
    };
    if (into.manaValue < 0)
        into.manaValue = other.manaValue;
    into.producedMana |= other.producedMana;
    into.tags |= other.tags;
    if (into.attackCost < 0)
        into.attackCost = other.attackCost;
    into.attackElements |= other.attackElements;
    if (into.evolvesFrom.isEmpty())
        into.evolvesFrom = other.evolvesFrom;
    if (into.subtypes.isEmpty())
        into.subtypes = other.subtypes;
    if (into.attacks.isEmpty())
        into.attacks = other.attacks;
    if (into.hp <= 0)
        into.hp = other.hp;
    if (into.retreat < 0)
        into.retreat = other.retreat;
    if (into.weakness == 0)
        into.weakness = other.weakness;
    if (into.resistance == 0)
        into.resistance = other.resistance;
    into.prizes = std::max(into.prizes, other.prizes); // nome traduzido pode esconder o "ex"
    merge(&into.standard, other.standard);
    merge(&into.expanded, other.expanded);
    for (auto it = other.otherFormats.cbegin(); it != other.otherFormats.cend(); ++it) {
        Legality mine = into.otherFormats.value(it.key(), Legality::Unknown);
        merge(&mine, it.value());
        into.otherFormats.insert(it.key(), mine);
    }
}

// Campos da Scryfall (Magic) usados na classificação
struct MagicCardFields
{
    QString typeLine;                  // "Legendary Creature — Elf" (inglês, sempre presente)
    QStringList colors;                // "W", "U"...; vazio = incolor
    QHash<QString, QString> legalities; // "standard" -> "legal" / "not_legal" / "banned" / "restricted"
    QString oracleText;                // texto de regras (para "any number of cards named")
    // Para a análise (opcionais)
    double manaValue = -1;      // "cmc"; < 0 = não informado
    QStringList producedMana;   // "produced_mana": "W", "U", "B", "R", "G", "C"
};

// Tipo da carta de Magic para o deck: grupo pelo tipo principal da frente,
// cores e legalidade nos formatos
inline DeckCardType classifyMagicCard(const MagicCardFields &fields)
{
    DeckCardType type;
    // Carta de duas faces: vale a frente ("Saga // Criatura")
    const QString front = fields.typeLine.section(QStringLiteral(" // "), 0, 0);
    const QString main = front.section(QStringLiteral(" — "), 0, 0); // sem subtipos
    auto has = [&main](const char *word) { return main.contains(QLatin1String(word)); };
    if (has("Creature"))
        type.kind = DeckCardKind::Creature;
    else if (has("Planeswalker"))
        type.kind = DeckCardKind::Planeswalker;
    else if (has("Battle"))
        type.kind = DeckCardKind::Battle;
    else if (has("Land"))
        type.kind = DeckCardKind::Land;
    else if (has("Instant"))
        type.kind = DeckCardKind::Instant;
    else if (has("Sorcery"))
        type.kind = DeckCardKind::Sorcery;
    else if (has("Artifact"))
        type.kind = DeckCardKind::Artifact;
    else if (has("Enchantment"))
        type.kind = DeckCardKind::Enchantment;

    // Sem limite de cópias: terrenos básicos e cartas que dizem isso no texto
    type.basicEnergy = (has("Basic") && has("Land"))
                       || fields.oracleText.contains(QLatin1String("A deck can have any number of cards named"));

    for (const QString &color : fields.colors)
        type.elements |= elementBitFromMagicColor(color);
    if (type.elements == 0)
        type.elements = elementBit(ElementType::Colorless);

    auto legality = [&fields](const char *format) {
        const QString value = fields.legalities.value(QString::fromLatin1(format));
        if (value == QLatin1String("legal") || value == QLatin1String("restricted"))
            return Legality::Legal;
        if (value == QLatin1String("not_legal") || value == QLatin1String("banned"))
            return Legality::NotLegal;
        return Legality::Unknown;
    };
    type.standard = legality("standard");
    const std::pair<DeckFormat, const char *> others[] = {
        {DeckFormat::Pioneer, "pioneer"}, {DeckFormat::Modern, "modern"},   {DeckFormat::Legacy, "legacy"},
        {DeckFormat::Vintage, "vintage"}, {DeckFormat::Pauper, "pauper"},   {DeckFormat::Commander, "commander"}};
    for (const auto &[format, key] : others) {
        const Legality value = legality(key);
        if (value != Legality::Unknown)
            type.otherFormats.insert(int(format), value);
    }

    // Análise: valor de mana, mana gerada, tribo e etiquetas do texto
    if (fields.manaValue >= 0)
        type.manaValue = int(fields.manaValue + 0.5);
    for (const QString &color : fields.producedMana) {
        if (color == QLatin1String("C"))
            type.producedMana |= elementBit(ElementType::Colorless);
        else
            type.producedMana |= elementBitFromMagicColor(color);
    }
    if (type.kind == DeckCardKind::Creature) {
        const QString sub = front.section(QStringLiteral(" — "), 1);
        for (const QString &word : sub.split(u' ', Qt::SkipEmptyParts))
            type.subtypes << word;
    }
    type.tags = detectCardTags(fields.oracleText);
    return type;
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
    // Magic
    int creatures = 0;
    int planeswalkers = 0;
    int battles = 0;
    int instants = 0;
    int sorceries = 0;
    int artifacts = 0;
    int enchantments = 0;
    int lands = 0;
    int basicLands = 0;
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
        case DeckCardKind::Creature:
            creatures += quantity;
            break;
        case DeckCardKind::Planeswalker:
            planeswalkers += quantity;
            break;
        case DeckCardKind::Battle:
            battles += quantity;
            break;
        case DeckCardKind::Instant:
            instants += quantity;
            break;
        case DeckCardKind::Sorcery:
            sorceries += quantity;
            break;
        case DeckCardKind::Artifact:
            artifacts += quantity;
            break;
        case DeckCardKind::Enchantment:
            enchantments += quantity;
            break;
        case DeckCardKind::Land:
            lands += quantity;
            if (type.basicEnergy)
                basicLands += quantity;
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
    bool isValid() const { return isValid(DeckRules{}); }

    // Pronto para jogar com as regras do jogo/formato
    bool isValid(const DeckRules &rules) const
    {
        const bool size = rules.exactSize ? total == rules.deckSize : total >= rules.deckSize;
        if (!size || notLegal > 0)
            return false;
        if (!rules.pokemonLimits)
            return true;
        return basicPokemon >= kMinBasicPokemon && aceSpecs <= kMaxAceSpec && radiants <= kMaxRadiant;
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
// `rules`: regras do jogo/formato (padrão: Pokémon). Deck de tamanho mínimo
// (Magic construído) não fica "cheio".
inline DeckAddCheck checkDeckAdd(const DeckStats &stats, const DeckCardType &type, int copiesOfName,
                                 int available, const DeckRules &rules = DeckRules{})
{
    if (rules.exactSize && stats.total >= rules.deckSize)
        return DeckAddCheck::DeckFull;
    if (available == 0)
        return DeckAddCheck::NoCopiesLeft;
    if (rules.pokemonLimits && type.aceSpec && stats.aceSpecs >= kMaxAceSpec)
        return DeckAddCheck::AceSpecLimit;
    if (rules.pokemonLimits && type.radiant && stats.radiants >= kMaxRadiant)
        return DeckAddCheck::RadiantLimit;
    if (!type.basicEnergy && copiesOfName >= rules.maxCopies)
        return DeckAddCheck::CopyLimit;
    return DeckAddCheck::Ok;
}

// Deck salvo, como aparece na lista de decks
struct DeckSummary
{
    qint64 id = 0;
    QString name;
    QString coverCardId; // carta da capa; vazio = ainda sem cartas
    // Capa escolhida pelo usuário (fica enquanto a carta estiver no deck);
    // falso = automática, a primeira carta que entrou
    bool coverManual = false;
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
                                                        "fairy",    "dragon",   "colorless",
                                                        "white",    "blue",     "black", "red", "green"};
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
