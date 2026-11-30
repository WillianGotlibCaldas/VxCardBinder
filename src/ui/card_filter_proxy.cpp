#include "ui/card_filter_proxy.h"

#include "ui/card_list_model.h"

#include <climits>

namespace vx::ui {

CardFilterProxy::CardFilterProxy(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    // Refiltra quando a quantidade muda (ex.: +1 em "Não tenho" tira a carta)
    setFilterRole(CardListModel::QuantityRole);
    // Só reordena quando a coleção da carta muda (nunca, na prática)
    setSortRole(CardListModel::SetKeyRole);
    setDynamicSortFilter(true);
}

void CardFilterProxy::setSetId(const QString &setId)
{
    if (setId == m_setId)
        return;
    beginFilterChange();
    m_setId = setId;
    endFilterChange(Direction::Rows);
}

void CardFilterProxy::setSetOrder(const QStringList &setIds)
{
    m_setRank.clear();
    for (int i = 0; i < setIds.size(); ++i)
        m_setRank.insert(setIds.at(i), i);
    invalidate();
    sort(0); // ordem estável: coleção da lista, depois a linha do catálogo
}

bool CardFilterProxy::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    // Coleção fora da lista vai para o fim
    const int leftRank = m_setRank.value(left.data(CardListModel::SetKeyRole).toString(), INT_MAX);
    const int rightRank = m_setRank.value(right.data(CardListModel::SetKeyRole).toString(), INT_MAX);
    if (leftRank != rightRank)
        return leftRank < rightRank;
    return left.row() < right.row();
}

void CardFilterProxy::setOwnership(Ownership ownership)
{
    if (ownership == m_ownership)
        return;
    beginFilterChange();
    m_ownership = ownership;
    endFilterChange(Direction::Rows);
}

bool CardFilterProxy::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    if (m_setId.isEmpty())
        return false;
    const QModelIndex index = sourceModel()->index(sourceRow, 0, sourceParent);
    if (m_setId != kAllSets && index.data(CardListModel::SetKeyRole).toString() != m_setId)
        return false;

    const bool owned = index.data(CardListModel::QuantityRole).toInt() > 0;
    switch (m_ownership) {
    case Ownership::Owned:
        return owned;
    case Ownership::Missing:
        return !owned;
    case Ownership::All:
        break;
    }
    return true;
}

} // namespace vx::ui
