#pragma once

#include "domain/deck.h"

#include <QHash>
#include <QObject>
#include <QStringList>

namespace vx::ui {

// Cartas do deck aberto no editor: quantidades por acabamento, a ordem em
// que entraram, o nome de cada uma (limite de cópias) e as estatísticas.
// As duas grades do editor (deck e coleção) leem daqui.
class DeckContents : public QObject
{
    Q_OBJECT

public:
    explicit DeckContents(QObject *parent = nullptr);

    void setCardTypes(domain::DeckCardTypes types);
    domain::DeckCardType cardType(const QString &cardId) const;

    // Troca o deck inteiro. `names`: nome de cada ownedKey de `cards`.
    void reset(const domain::DeckQuantities &cards, const QStringList &order,
               const QHash<QString, QString> &names);

    int quantity(const QString &cardId, int variant) const;
    int copiesOfName(const QString &name) const;
    // Posição em que a carta entrou no deck (ordem da grade); -1 fora dele
    int position(const QString &cardId, int variant) const;
    // Contagem do deck; "fora do formato" segue format()
    domain::DeckStats stats() const;

    // Formato do deck (Padrão por padrão)
    void setFormat(domain::DeckFormat format);
    domain::DeckFormat format() const { return m_format; }

    // Jogo do deck (Pokémon por padrão): com o formato, decide as regras
    void setGame(domain::Game game);
    domain::Game game() const { return m_game; }
    domain::DeckRules rules() const { return domain::deckRules(m_game, m_format); }

    // `available`: cópias da coleção ainda fora do deck; < 0 = sem limite
    domain::DeckAddCheck checkAdd(const QString &cardId, const QString &name, int available) const;
    // +1 cópia, se as regras deixarem
    domain::DeckAddCheck add(const QString &cardId, int variant, const QString &name, int available);
    // -1 cópia; false se a carta não estava no deck
    bool remove(const QString &cardId, int variant);

    const domain::DeckQuantities &cards() const { return m_cards; }
    const QStringList &order() const { return m_order; }
    // Tipos de todas as cartas do catálogo (sugestões) e nome de cada ownedKey
    const domain::DeckCardTypes &cardTypes() const { return m_types; }
    QString nameOf(const QString &ownedKey) const { return m_names.value(ownedKey); }

signals:
    void changed();

private:
    domain::DeckCardTypes m_types;
    domain::DeckFormat m_format = domain::DeckFormat::Standard;
    domain::Game m_game = domain::Game::Pokemon;
    domain::DeckQuantities m_cards;
    QStringList m_order;
    QHash<QString, QString> m_names; // ownedKey -> nome
};

// Texto curto para o motivo de uma carta não poder entrar no deck
QString deckAddCheckMessage(domain::DeckAddCheck check, const QString &cardName,
                            const domain::DeckRules &rules = domain::DeckRules{});

} // namespace vx::ui
