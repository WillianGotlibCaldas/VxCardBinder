#include "ui/card_list_model.h"

namespace vx::ui {

CardListModel::CardListModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int CardListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_entries.size());
}

QVariant CardListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_entries.size())
        return {};

    const domain::CatalogEntry &entry = m_entries.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
        return entry.card.name;
    case Qt::ToolTipRole: {
        QString tip = entry.card.name;
        if (!entry.card.illustrator.isEmpty())
            tip += tr("\nIlustração: %1").arg(entry.card.illustrator);
        return tip;
    }
    case CardIdRole:
        return entry.card.id;
    case SetNameRole:
        return entry.setName;
    case NumberRole:
        return formatNumber(entry.card.localId, entry.setOfficialCount);
    case RarityRole:
        return entry.card.rarity;
    case ImageUrlRole:
        return entry.card.imageUrl;
    case DetailsLoadedRole:
        return entry.card.detailsLoaded;
    default:
        return {};
    }
}

void CardListModel::setEntries(QList<domain::CatalogEntry> entries)
{
    beginResetModel();
    m_entries = std::move(entries);
    rebuildIndex();
    endResetModel();
}

void CardListModel::rebuildIndex()
{
    m_rowById.clear();
    m_rowsByImage.clear();
    for (int row = 0; row < m_entries.size(); ++row) {
        const domain::Card &card = m_entries.at(row).card;
        m_rowById.insert(card.id, row);
        if (!card.imageUrl.isEmpty())
            m_rowsByImage.insert(card.imageUrl, row);
    }
}

void CardListModel::applyDetails(const QList<domain::Card> &cards)
{
    for (const domain::Card &detail : cards) {
        const auto it = m_rowById.constFind(detail.id);
        if (it == m_rowById.cend())
            continue;
        domain::Card &card = m_entries[*it].card;
        card.rarity = detail.rarity;
        card.category = detail.category;
        card.illustrator = detail.illustrator;
        card.detailsLoaded = true;
        const QModelIndex changed = index(*it);
        emit dataChanged(changed, changed, {RarityRole, DetailsLoadedRole, Qt::ToolTipRole});
    }
}

void CardListModel::notifyImageReady(const QString &imageUrl)
{
    for (auto it = m_rowsByImage.constFind(imageUrl); it != m_rowsByImage.cend() && it.key() == imageUrl; ++it) {
        const QModelIndex changed = index(it.value());
        emit dataChanged(changed, changed, {ImageUrlRole});
    }
}

QString CardListModel::formatNumber(const QString &localId, int officialCount)
{
    if (officialCount <= 0)
        return localId;
    return localId + u'/' + QString::number(officialCount).rightJustified(localId.size(), u'0');
}

} // namespace vx::ui
