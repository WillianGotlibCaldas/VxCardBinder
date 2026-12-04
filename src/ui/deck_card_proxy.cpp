#include "ui/deck_card_proxy.h"

#include "ui/card_list_model.h"
#include "ui/deck_contents.h"

#include <algorithm>

namespace vx::ui {

namespace {

// Ordem dos grupos no deck, como no jogo: Pokémon, Treinadores, Energias
int kindRank(domain::DeckCardKind kind)
{
    switch (kind) {
    case domain::DeckCardKind::Pokemon:
        return 0;
    case domain::DeckCardKind::Trainer:
        return 1;
    case domain::DeckCardKind::Energy:
        return 2;
    // Magic: criaturas e planeswalkers, mágicas, permanentes, terrenos
    case domain::DeckCardKind::Creature:
        return 10;
    case domain::DeckCardKind::Planeswalker:
        return 11;
    case domain::DeckCardKind::Battle:
        return 12;
    case domain::DeckCardKind::Instant:
        return 13;
    case domain::DeckCardKind::Sorcery:
        return 14;
    case domain::DeckCardKind::Artifact:
        return 15;
    case domain::DeckCardKind::Enchantment:
        return 16;
    case domain::DeckCardKind::Land:
        return 17;
    case domain::DeckCardKind::Unknown:
        break;
    }
    return 99;
}

QString cardIdOf(const QModelIndex &index)
{
    return index.data(CardListModel::CardIdRole).toString();
}

int variantOf(const QModelIndex &index)
{
    return index.data(CardListModel::VariantRole).toInt();
}

} // namespace

DeckCardProxy::DeckCardProxy(Mode mode, DeckContents *contents, QObject *parent)
    : QSortFilterProxyModel(parent)
    , m_mode(mode)
    , m_contents(contents)
{
    // Refiltra quando a coleção muda (posse decide o que aparece embaixo)
    setFilterRole(CardListModel::QuantityRole);
    setDynamicSortFilter(true);
    connect(m_contents, &DeckContents::changed, this, &DeckCardProxy::onContentsChanged);
    if (m_mode == Mode::Deck)
        sort(0);
}

void DeckCardProxy::onContentsChanged()
{
    if (m_mode == Mode::Deck) {
        // Cartas entram e saem do deck: refiltra e reordena
        invalidate();
        return;
    }
    // Coleção: formato do deck mudou com "só do formato" ligado: refiltra
    if (m_contents->format() != m_filteredFormat) {
        m_filteredFormat = m_contents->format();
        if (m_onlyFormat) {
            beginFilterChange();
            endFilterChange(Direction::Rows);
        }
    }
    // As linhas são as mesmas; só a quantidade disponível muda
    if (rowCount() > 0)
        emit dataChanged(index(0, 0), index(rowCount() - 1, 0), {CardListModel::QuantityRole});
}

void DeckCardProxy::setShowAllCards(bool showAll)
{
    if (showAll == m_showAll)
        return;
    beginFilterChange();
    m_showAll = showAll;
    endFilterChange(Direction::Rows);
}

void DeckCardProxy::setSearchText(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (trimmed == m_search)
        return;
    beginFilterChange();
    m_search = trimmed;
    m_searchKey = domain::searchKey(trimmed);
    endFilterChange(Direction::Rows);
}

void DeckCardProxy::setKindFilters(quint32 kinds)
{
    if (kinds == m_kinds)
        return;
    beginFilterChange();
    m_kinds = kinds;
    endFilterChange(Direction::Rows);
}

void DeckCardProxy::setElementFilters(quint16 elements)
{
    if (elements == m_elements)
        return;
    beginFilterChange();
    m_elements = elements;
    endFilterChange(Direction::Rows);
}

bool DeckCardProxy::matchesKind(const domain::DeckCardType &type, KindFilter kind)
{
    switch (kind) {
    case KindFilter::Pokemon:
        return type.kind == domain::DeckCardKind::Pokemon;
    case KindFilter::BasicPokemon:
        return type.isBasicPokemon();
    case KindFilter::Trainer:
        return type.kind == domain::DeckCardKind::Trainer;
    case KindFilter::Supporter:
        return type.trainer == domain::TrainerKind::Supporter;
    case KindFilter::Item:
        return type.kind == domain::DeckCardKind::Trainer && type.trainer == domain::TrainerKind::Item;
    case KindFilter::Tool:
        return type.trainer == domain::TrainerKind::Tool;
    case KindFilter::Stadium:
        return type.isStadium();
    case KindFilter::Energy:
        return type.kind == domain::DeckCardKind::Energy;
    case KindFilter::AceSpec:
        return type.aceSpec;
    case KindFilter::Creature:
        return type.kind == domain::DeckCardKind::Creature;
    case KindFilter::Planeswalker:
        return type.kind == domain::DeckCardKind::Planeswalker || type.kind == domain::DeckCardKind::Battle;
    case KindFilter::Instant:
        return type.kind == domain::DeckCardKind::Instant;
    case KindFilter::Sorcery:
        return type.kind == domain::DeckCardKind::Sorcery;
    case KindFilter::Artifact:
        return type.kind == domain::DeckCardKind::Artifact;
    case KindFilter::Enchantment:
        return type.kind == domain::DeckCardKind::Enchantment;
    case KindFilter::Land:
        return type.kind == domain::DeckCardKind::Land;
    }
    return true;
}

QList<DeckCardProxy::KindFilter> DeckCardProxy::kindFilters(domain::Game game)
{
    if (game == domain::Game::Magic)
        return {KindFilter::Creature, KindFilter::Planeswalker, KindFilter::Instant, KindFilter::Sorcery,
                KindFilter::Artifact, KindFilter::Enchantment,  KindFilter::Land};
    return {KindFilter::Pokemon, KindFilter::BasicPokemon, KindFilter::Trainer, KindFilter::Supporter,
            KindFilter::Item,    KindFilter::Tool,         KindFilter::Stadium, KindFilter::AceSpec,
            KindFilter::Energy};
}

void DeckCardProxy::setOnlyDeckFormat(bool only)
{
    if (only == m_onlyFormat)
        return;
    beginFilterChange();
    m_onlyFormat = only;
    endFilterChange(Direction::Rows);
}

void DeckCardProxy::setCollectionOrder(CollectionOrder order)
{
    if (m_mode != Mode::Collection || order == m_order)
        return;
    m_order = order;
    // Mais antigas = ordem do catálogo: sem ordenar (mais barato)
    if (order == CollectionOrder::OldestFirst)
        sort(-1);
    else
        sort(0);
}

int DeckCardProxy::available(const QModelIndex &index) const
{
    if (m_showAll)
        return -1;
    // Quantidade que o usuário tem, direto do catálogo (sem a troca desta grade)
    const QModelIndex source = index.model() == this ? mapToSource(index) : index;
    const int owned = source.data(CardListModel::QuantityRole).toInt();
    const int inDeck = m_contents->quantity(cardIdOf(source), variantOf(source));
    return std::max(owned - inDeck, 0);
}

QVariant DeckCardProxy::data(const QModelIndex &index, int role) const
{
    if (role == CardListModel::QuantityRole && index.isValid()) {
        const QModelIndex source = mapToSource(index);
        if (m_mode == Mode::Deck)
            return m_contents->quantity(cardIdOf(source), variantOf(source));
        const int owned = source.data(CardListModel::QuantityRole).toInt();
        return std::max(owned - m_contents->quantity(cardIdOf(source), variantOf(source)), 0);
    }
    return QSortFilterProxyModel::data(index, role);
}

bool DeckCardProxy::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (role != CardListModel::QuantityRole || !index.isValid())
        return false;
    const int delta = value.toInt() - data(index, role).toInt();
    if (delta != 0)
        emit stepRequested(index, delta > 0 ? 1 : -1);
    return false;
}

bool DeckCardProxy::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    const QModelIndex index = sourceModel()->index(sourceRow, 0, sourceParent);
    if (m_mode == Mode::Deck)
        return m_contents->quantity(cardIdOf(index), variantOf(index)) > 0;

    if (!m_showAll && index.data(CardListModel::QuantityRole).toInt() <= 0)
        return false;
    // Nome em qualquer idioma (português, inglês...), sem acentos
    if (!m_search.isEmpty()
        && !index.data(CardListModel::SearchKeyRole).toString().contains(m_searchKey))
        return false;
    const domain::DeckCardType type = m_contents->cardType(cardIdOf(index));
    if (m_onlyFormat && type.legality(m_contents->format()) == domain::Legality::NotLegal)
        return false;
    if (m_elements != 0 && (type.elements & m_elements) == 0)
        return false;
    if (m_kinds == 0)
        return true;
    for (int i = 0; i < kKindFilterCount; ++i) {
        const auto kind = static_cast<KindFilter>(i);
        if ((m_kinds & kindBit(kind)) && matchesKind(type, kind))
            return true;
    }
    return false;
}

bool DeckCardProxy::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    if (m_mode != Mode::Deck) {
        if (m_order == CollectionOrder::OldestFirst)
            return left.row() < right.row();
        // As cartas de uma coleção são contíguas no catálogo: entre coleções
        // diferentes, a linha maior é a coleção mais nova
        const bool sameSet = left.data(CardListModel::SetKeyRole) == right.data(CardListModel::SetKeyRole);
        return sameSet ? left.row() < right.row() : left.row() > right.row();
    }
    const int leftRank = kindRank(m_contents->cardType(cardIdOf(left)).kind);
    const int rightRank = kindRank(m_contents->cardType(cardIdOf(right)).kind);
    if (leftRank != rightRank)
        return leftRank < rightRank;
    const int leftPosition = m_contents->position(cardIdOf(left), variantOf(left));
    const int rightPosition = m_contents->position(cardIdOf(right), variantOf(right));
    if (leftPosition != rightPosition)
        return leftPosition < rightPosition;
    return left.row() < right.row();
}

} // namespace vx::ui
