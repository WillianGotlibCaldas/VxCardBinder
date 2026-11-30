#include "ui/card_filter_proxy.h"

#include "ui/card_list_model.h"

namespace vx::ui {

CardFilterProxy::CardFilterProxy(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    // Refiltra quando a quantidade muda (ex.: +1 em "Não tenho" tira a carta)
    setFilterRole(CardListModel::QuantityRole);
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
    const QModelIndex index = sourceModel()->index(sourceRow, 0, sourceParent);
    if (index.data(CardListModel::SetKeyRole).toString() != m_setId)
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
