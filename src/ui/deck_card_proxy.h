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

    // Filtro por tipo da grade da coleção
    enum class KindFilter { All, Pokemon, BasicPokemon, Trainer, Supporter, Item, Tool, Stadium, Energy, AceSpec };

    DeckCardProxy(Mode mode, DeckContents *contents, QObject *parent = nullptr);

    // Coleção: inclui cartas que o usuário não tem
    void setShowAllCards(bool showAll);
    bool showAllCards() const { return m_showAll; }
    // Coleção: parte do nome (sem diferenciar maiúsculas)
    void setSearchText(const QString &text);
    void setKindFilter(KindFilter filter);
    // Coleção: esconde as cartas que a fonte diz não valerem no formato do deck
    void setOnlyDeckFormat(bool only);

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
    bool matchesKind(const domain::DeckCardType &type) const;

    Mode m_mode;
    DeckContents *m_contents;
    bool m_showAll = false;
    QString m_search;
    KindFilter m_kind = KindFilter::All;
    bool m_onlyFormat = false;
    domain::DeckFormat m_filteredFormat = domain::DeckFormat::Standard;
};

} // namespace vx::ui
