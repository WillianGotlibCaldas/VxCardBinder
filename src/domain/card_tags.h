#pragma once

#include <QString>
#include <QtGlobal>

#include <initializer_list>

namespace vx::domain {

// O que uma carta faz (papel no deck) ou de que ela gosta (tema). Lido do
// texto de regras da carta, em inglês ou português, por palavras-chave. Serve
// para a análise do deck e para as sugestões; não entra nas regras do jogo.
enum class CardTag : int {
    Draw,         // compra cartas
    Search,       // procura carta no deck/grimório
    Removal,      // destrói, exila ou causa dano a alvo (Magic)
    BoardWipe,    // destrói ou exila todas as criaturas (Magic)
    Counter,      // anula mágica (Magic)
    Ramp,         // gera mana ou põe terreno em jogo (Magic); acelera Energia (Pokémon)
    Token,        // cria fichas (Magic)
    PlusCounters, // marcadores +1/+1 (Magic)
    Graveyard,    // usa o cemitério / pilha de descarte
    Sacrifice,    // sacrifica permanentes (Magic)
    Lifegain,     // ganha vida (Magic)
    Discard,      // faz o oponente descartar ou embaralhar a mão
    Switch,       // troca o Pokémon Ativo (Pokémon)
    Gust,         // puxa um Pokémon do Banco do oponente (Pokémon)
    Heal,         // cura dano (Pokémon)
    Spells,       // gosta de mágicas instantâneas e feitiços (Magic)
    Artifacts,    // gosta de artefatos (Magic)
    Count
};

constexpr quint32 cardTagBit(CardTag tag)
{
    return quint32(1) << int(tag);
}

inline bool hasCardTag(quint32 tags, CardTag tag)
{
    return (tags & cardTagBit(tag)) != 0;
}

// Etiquetas pelo texto de regras. `rawText`: texto de regras, habilidades e
// ataques juntos, em qualquer caixa. Inglês (oracle da Scryfall, TCGdex em
// inglês) e português (TCGdex em pt-br).
inline quint32 detectCardTags(const QString &rawText)
{
    const QString text = rawText.toLower();
    if (text.isEmpty())
        return 0;
    auto has = [&text](const char *needle) { return text.contains(QString::fromUtf8(needle)); };
    auto any = [&](std::initializer_list<const char *> needles) {
        for (const char *needle : needles) {
            if (has(needle))
                return true;
        }
        return false;
    };

    quint32 tags = 0;
    auto mark = [&tags](CardTag tag) { tags |= cardTagBit(tag); };

    if (any({"draw a card", "draw two cards", "draw three cards", "draw four cards", "draw cards", "draws a card",
             "draw that many", "draw 2 cards", "draw 3 cards", "draw 4 cards", "draw 5 cards", "draw 6 cards",
             "draw 7 cards", "draw x cards", "draw until", "draw a number of cards", "compre uma carta",
             "compre 1 carta", "compre 2 cartas", "compre 3 cartas", "compre 4 cartas", "compre 5 cartas",
             "compre 6 cartas", "compre 7 cartas", "compre cartas", "compre duas cartas", "compre três cartas",
             "compre até", "compra uma carta", "compre um número de cartas", "compre x cartas"}))
        mark(CardTag::Draw);
    if (any({"search your library", "search your deck", "procure em seu grimório", "procure no seu grimório",
             "procure em seu baralho", "procure no seu baralho", "procure em seu deck", "procure no seu deck",
             "busque em seu baralho", "busque no seu baralho"}))
        mark(CardTag::Search);
    if (any({"destroy all creatures", "destroy all nonland", "exile all creatures", "destroy all permanents",
             "all creatures get -", "destrua todas as criaturas", "exile todas as criaturas"}))
        mark(CardTag::BoardWipe);
    if (any({"destroy target", "exile target", "damage to target creature", "damage to any target",
             "damage to target planeswalker", "target creature gets -", "fight target", "fights target",
             "destrua a criatura alvo", "destrua o artefato alvo", "destrua a permanente alvo",
             "destrua o encantamento alvo", "exile a criatura alvo", "exile a permanente alvo",
             "dano a qualquer alvo", "dano à criatura alvo", "a criatura alvo recebe -"}))
        mark(CardTag::Removal);
    if (any({"counter target", "anule a mágica alvo", "anule o feitiço alvo", "anule a habilidade alvo"}))
        mark(CardTag::Counter);
    const bool energyFromZone = (has("attach") && has("energy")
                                 && any({"from your deck", "from your discard pile", "from your hand"}))
                                || (any({"ligue", "anexe"}) && has("energia")
                                    && any({"do seu baralho", "da sua pilha de descarte", "da sua mão",
                                            "do seu deck"}));
    if (energyFromZone
        || any({"add {", "adicione {", "basic land card", "land card and put it onto the battlefield",
                "put a land card", "carta de terreno básico"}))
        mark(CardTag::Ramp);
    if ((has("create") && has("token")) || (has("crie") && has("ficha")))
        mark(CardTag::Token);
    if (any({"+1/+1 counter", "marcador +1/+1", "marcadores +1/+1"}))
        mark(CardTag::PlusCounters);
    if (any({"from your graveyard", "in your graveyard", "from a graveyard", "your discard pile",
             "do seu cemitério", "em seu cemitério", "no seu cemitério", "de um cemitério",
             "sua pilha de descarte"}))
        mark(CardTag::Graveyard);
    if (any({"sacrifice a", "sacrifice another", "sacrifice x", "sacrifique um", "sacrifique uma",
             "sacrifique outro", "sacrifique outra"}))
        mark(CardTag::Sacrifice);
    if (any({"gain 1 life", "gain 2 life", "gain 3 life", "gain 4 life", "gain 5 life", "gain x life",
             "gain life", "gains life", "you gain", "ganha 1 ponto de vida", "ganha 2 pontos de vida",
             "ganha 3 pontos de vida", "ganhe 1 ponto de vida", "ganhe 2 pontos de vida",
             "ganhe 3 pontos de vida", "pontos de vida iguais"}))
        mark(CardTag::Lifegain);
    if (any({"discards a card", "discards two cards", "discards that card", "discard a card at random",
             "target opponent discards", "each opponent discards", "opponent shuffles their hand",
             "opponent shuffles his or her hand", "o oponente descarta", "oponente alvo descarta",
             "cada oponente descarta", "seu oponente embaralha a mão"}))
        mark(CardTag::Discard);
    if (any({"switch your active", "switch it with your active", "troque o seu pokémon ativo",
             "troque seu pokémon ativo", "troque o pokémon ativo"}))
        mark(CardTag::Switch);
    if (any({"switch 1 of your opponent's benched", "switch in 1 of your opponent's benched",
             "opponent's benched pokémon and switch", "pokémon no banco do seu oponente"}))
        mark(CardTag::Gust);
    if (any({"heal ", "cure "}) && any({"damage", "dano"}))
        mark(CardTag::Heal);
    if (any({"instant or sorcery", "instant and sorcery", "mágica instantânea ou feitiço", "noncreature spell",
             "mágica que não seja de criatura"}))
        mark(CardTag::Spells);
    if (any({"artifact you control", "artifacts you control", "artifact spell", "artifact enters",
             "artefato que você controla", "artefatos que você controla"}))
        mark(CardTag::Artifacts);
    return tags;
}

// Nome curto da etiqueta, para os motivos das sugestões
inline QString cardTagName(CardTag tag)
{
    switch (tag) {
    case CardTag::Draw:
        return QStringLiteral("compra de cartas");
    case CardTag::Search:
        return QStringLiteral("busca no deck");
    case CardTag::Removal:
        return QStringLiteral("remoção");
    case CardTag::BoardWipe:
        return QStringLiteral("limpeza de mesa");
    case CardTag::Counter:
        return QStringLiteral("anular mágicas");
    case CardTag::Ramp:
        return QStringLiteral("aceleração");
    case CardTag::Token:
        return QStringLiteral("fichas");
    case CardTag::PlusCounters:
        return QStringLiteral("marcadores +1/+1");
    case CardTag::Graveyard:
        return QStringLiteral("cemitério/descarte");
    case CardTag::Sacrifice:
        return QStringLiteral("sacrifício");
    case CardTag::Lifegain:
        return QStringLiteral("ganho de vida");
    case CardTag::Discard:
        return QStringLiteral("descarte do oponente");
    case CardTag::Switch:
        return QStringLiteral("troca do Ativo");
    case CardTag::Gust:
        return QStringLiteral("puxar do Banco");
    case CardTag::Heal:
        return QStringLiteral("cura");
    case CardTag::Spells:
        return QStringLiteral("mágicas instantâneas e feitiços");
    case CardTag::Artifacts:
        return QStringLiteral("artefatos");
    case CardTag::Count:
        break;
    }
    return QString();
}

} // namespace vx::domain
