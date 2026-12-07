#pragma once

#include "domain/deck.h"

#include <QList>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>

namespace vx::storage {

// Decks do usuário (tabelas decks e deck_cards) e o tipo de cada carta do
// catálogo para montar as estatísticas do deck.
class DeckRepository
{
public:
    explicit DeckRepository(QSqlDatabase db);

    // Favoritos primeiro; depois, os mais recentes
    QList<domain::DeckSummary> listDecks() const;
    // Não muda a data do deck (a ordem dentro do grupo continua a mesma)
    bool setFavorite(qint64 deckId, bool favorite);
    // Cores do bloco na lista (até domain::kMaxDeckColors; o resto é
    // ignorado; vazio = sem cor). Não muda a data do deck.
    bool setColors(qint64 deckId, const QList<domain::ElementType> &colors);
    // Formato do deck (Padrão, Expandido ou Livre)
    bool setFormat(qint64 deckId, domain::DeckFormat format);
    // Carta da capa escolhida pelo usuário (id sem acabamento); fica enquanto
    // a carta estiver no deck. Vazio = automática (a primeira que entrou).
    // Não muda a data do deck.
    bool setCover(qint64 deckId, const QString &cardId);
    // Deck novo com o nome dado, as mesmas cartas, formato e cores (não
    // favorito); 0 em caso de erro
    qint64 duplicateDeck(qint64 deckId, const QString &name);
    // Id do deck novo; 0 em caso de erro
    qint64 createDeck(const QString &name);
    bool renameDeck(qint64 deckId, const QString &name);
    bool deleteDeck(qint64 deckId);

    // Cartas do deck e a ordem em que entraram (ownedKey)
    domain::DeckQuantities loadCards(qint64 deckId, QStringList *order = nullptr) const;
    // Substitui as cartas do deck. `order` diz a ordem em que as cartas
    // entraram (ownedKey); a primeira vira a capa do deck.
    bool saveCards(qint64 deckId, const domain::DeckQuantities &cards, const QStringList &order);

    // Ids das cartas (sem acabamento, sem repetição) de cada deck salvo, menos
    // `exceptDeckId`. Base das sugestões "aparece junto nos seus decks".
    QList<QStringList> loadDeckCardIds(qint64 exceptDeckId = 0) const;

    // Tipo de cada carta do catálogo (grupo, estágio, tipo de Treinador e de
    // Energia, ACE SPEC, Radiante e legalidade), juntando todos os idiomas.
    // Em Magic: tipo principal, cores e legalidade, do JSON da Scryfall.
    domain::DeckCardTypes loadCardTypes() const;
    // Só as cartas pedidas (ids sem acabamento). Rápido: serve para o deck
    // aberto enquanto a leitura completa ainda não terminou.
    domain::DeckCardTypes loadCardTypes(const QStringList &ids) const;

    // Jogo da biblioteca: decide como as cartas são classificadas
    void setGame(domain::Game game) { m_game = game; }
    domain::Game game() const { return m_game; }

    QString lastError() const { return m_lastError; }

private:
    // `ids` nulo: todas as cartas
    domain::DeckCardTypes loadCardTypesFor(const QStringList *ids) const;
    domain::DeckCardTypes loadMagicCardTypes(const QStringList *ids) const;

    QSqlDatabase m_db;
    domain::Game m_game = domain::Game::Pokemon;
    mutable QString m_lastError;
};

} // namespace vx::storage
