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
    invalidateRanks();
    invalidate();
    sort(0); // ordem estável: coleção da lista, depois a linha do catálogo
}

void CardFilterProxy::setSourceModel(QAbstractItemModel *model)
{
    for (const QMetaObject::Connection &connection : std::as_const(m_rankConnections))
        disconnect(connection);
    m_rankConnections.clear();
    invalidateRanks();
    // Antes do tratamento do próprio proxy: as posições ficam velhas quando
    // as linhas do modelo mudam
    if (model) {
        auto invalidate = [this] { invalidateRanks(); };
        m_rankConnections = {
            connect(model, &QAbstractItemModel::modelAboutToBeReset, this, invalidate),
            connect(model, &QAbstractItemModel::rowsAboutToBeInserted, this, invalidate),
            connect(model, &QAbstractItemModel::rowsAboutToBeRemoved, this, invalidate),
            connect(model, &QAbstractItemModel::rowsAboutToBeMoved, this, invalidate),
            connect(model, &QAbstractItemModel::layoutAboutToBeChanged, this, invalidate),
        };
    }
    QSortFilterProxyModel::setSourceModel(model);
}

int CardFilterProxy::rowRank(int sourceRow) const
{
    const QAbstractItemModel *model = sourceModel();
    if (m_rowRank.size() != model->rowCount()) {
        // Coleção fora da lista vai para o fim
        const int rows = model->rowCount();
        m_rowRank.resize(rows);
        for (int row = 0; row < rows; ++row)
            m_rowRank[row] = m_setRank.value(model->index(row, 0).data(CardListModel::SetKeyRole).toString(),
                                             INT_MAX);
    }
    return m_rowRank.at(sourceRow);
}

bool CardFilterProxy::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    const int leftRank = rowRank(left.row());
    const int rightRank = rowRank(right.row());
    if (leftRank != rightRank)
        return leftRank < rightRank;
    return left.row() < right.row();
}

void CardFilterProxy::setOwnership(Ownership ownership)
{
    if (ownership == m_ownership)
        return;
    // Uma passada só, como em setSearchText: em "Todas" as cartas da coleção
    // ficam espalhadas e a remoção incremental viraria milhares de sinais
    m_ownership = ownership;
    invalidate();
}

void CardFilterProxy::setSearchText(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (trimmed == m_search)
        return;
    // Refaz o filtro numa passada só, com um único layoutChanged. O filtro
    // incremental (endFilterChange) emite um rowsRemoved/rowsInserted por trecho
    // contínuo de linhas: em "Todas" (150 mil linhas) as cartas que casam ficam
    // espalhadas, e os milhares de sinais travavam a janela.
    m_search = trimmed;
    m_searchKey = domain::searchKey(trimmed);
    invalidate();
}

bool CardFilterProxy::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    if (m_setId.isEmpty())
        return false;
    const QModelIndex index = sourceModel()->index(sourceRow, 0, sourceParent);
    if (m_setId != kAllSets && index.data(CardListModel::SetKeyRole).toString() != m_setId)
        return false;
    // Nome em qualquer idioma (português, inglês...), sem acentos
    if (!m_searchKey.isEmpty() && !index.data(CardListModel::SearchKeyRole).toString().contains(m_searchKey))
        return false;

    // Biblioteca inteira: nem consulta a quantidade (uma busca por linha)
    if (m_ownership == Ownership::All)
        return true;
    const bool owned = index.data(CardListModel::QuantityRole).toInt() > 0;
    return m_ownership == Ownership::Owned ? owned : !owned;
}

} // namespace vx::ui
