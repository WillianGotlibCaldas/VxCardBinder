#pragma once

#include "analysis/deck_analysis.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace vx::analysis {

// Quantas vezes duas cartas aparecem juntas nos decks salvos (pelo nome, em
// minúsculas: impressões diferentes da mesma carta contam juntas)
class CoOccurrence
{
public:
    void addDeck(const QStringList &cardNames);
    int decksWith(const QString &name) const;
    int together(const QString &a, const QString &b) const;
    int deckCount() const { return m_decks; }

private:
    QHash<QString, int> m_single;
    QHash<QString, QHash<QString, int>> m_pairs;
    int m_decks = 0;
};

// Carta que pode ser sugerida (uma por impressão/acabamento do catálogo)
struct Candidate
{
    QString cardId;
    int variant = 0;
    QString name;
    int owned = 0; // cópias na coleção
    const domain::DeckCardType *type = nullptr;
};

struct Suggestion
{
    QString cardId;
    int variant = 0;
    QString name;
    int score = 0;
    int owned = 0;
    QStringList reasons; // do motivo mais forte para o mais fraco
};

struct RecommendOptions
{
    domain::Game game = domain::Game::Pokemon;
    domain::DeckFormat format = domain::DeckFormat::Standard;
    bool onlyOwned = false; // só cartas que o usuário tem
    int limit = 25;
};

// Cartas que combinam com o deck: completam o que falta (análise), seguem o
// tema/tribo/linha de evolução e aparecem junto nos outros decks do usuário.
QList<Suggestion> recommendCards(const QList<DeckEntry> &deck, const DeckAnalysis &analysis,
                                 const QList<Candidate> &pool, const CoOccurrence &coOccurrence,
                                 const RecommendOptions &options);

} // namespace vx::analysis
