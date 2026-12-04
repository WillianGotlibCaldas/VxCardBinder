#pragma once

#include "domain/deck.h"

#include <QSortFilterProxyModel>

namespace vx::ui {

class DeckContents;

// Uma das duas grades do editor de deck, sobre o CardListModel do catálogo:
//   Deck       : só as cartas do deck. QuantityRole é a quantidade no deck;
//                o contador [-] [+] pede para mudar (stepRequested).
//                Ordem: Pokémon, Treinadores, Energias; dentro do grupo, a
//                ordem em que entraram.
//   Collection : cartas da coleção do usuário (ou todas). QuantityRole é
//                quantas cópias ainda estão fora do deck.
class DeckCardProxy : public QSortFilterProxyModel
{
    Q_OBJECT

public:
    enum class Mode { Deck, Collection };

    // Filtro por grupo da grade da coleção (um bit por valor em setKindFilters)
    enum class KindFilter {
        Pokemon, BasicPokemon, Trainer, Supporter, Item, Tool, Stadium, AceSpec, Energy,
        // Magic
        Creature, Planeswalker, Instant, Sorcery, Artifact, Enchantment, Land
    };
    static constexpr int kKindFilterCount = 16;
    static constexpr quint32 kindBit(KindFilter kind) { return 1u << int(kind); }
    // Grupos de cada jogo, na ordem da barra de filtros
    static QList<KindFilter> kindFilters(domain::Game game);

    DeckCardProxy(Mode mode, DeckContents *contents, QObject *parent = nullptr);

    // Coleção: inclui cartas que o usuário não tem
    void setShowAllCards(bool showAll);
    bool showAllCards() const { return m_showAll; }
    // Coleção: parte do nome (sem diferenciar maiúsculas)
    void setSearchText(const QString &text);
    // Coleção: grupos marcados (bits de kindBit). Basta casar um; 0 = todos
    void setKindFilters(quint32 kinds);
    // Coleção: tipos elementais marcados (bits de domain::elementBit). Basta
    // casar um; 0 = todos. Treinadores não têm tipo: somem com algum marcado.
    void setElementFilters(quint16 elements);
    // Coleção: esconde as cartas que a fonte diz não valerem no formato do deck
    void setOnlyDeckFormat(bool only);

    // Ordem da grade da coleção pela data das coleções (o catálogo já vem da
    // mais antiga para a mais nova). Dentro da coleção, sempre pelo número.
    enum class CollectionOrder { OldestFirst, NewestFirst };
    void setCollectionOrder(CollectionOrder order);
    CollectionOrder collectionOrder() const { return m_order; }

    // Cópias da coleção ainda fora do deck (linha desta grade ou do catálogo);
    // < 0 = sem limite (mostrando todas as cartas)
    int available(const QModelIndex &index) const;

    QVariant data(const QModelIndex &index, int role) const override;
    // QuantityRole não muda nada aqui: vira stepRequested(+1/-1)
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;

signals:
    void stepRequested(const QModelIndex &index, int delta);

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;

private:
    void onContentsChanged();
    static bool matchesKind(const domain::DeckCardType &type, KindFilter kind);

    Mode m_mode;
    DeckContents *m_contents;
    bool m_showAll = false;
    QString m_search;
    QString m_searchKey; // domain::searchKey(m_search)
    quint32 m_kinds = 0;
    quint16 m_elements = 0;
    bool m_onlyFormat = false;
    CollectionOrder m_order = CollectionOrder::OldestFirst;
    domain::DeckFormat m_filteredFormat = domain::DeckFormat::Standard;
};

} // namespace vx::ui
