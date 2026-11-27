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
    case SetKeyRole:
        return entry.card.setId;
    case LanguageRole:
        return entry.card.language;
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
    m_rowByKey.clear();
    m_rowsByImage.clear();
    m_rowByKey.reserve(m_entries.size());
    for (int row = 0; row < m_entries.size(); ++row) {
        const domain::Card &card = m_entries.at(row).card;
        m_rowByKey.insert(domain::catalogKey(card.language, card.id), row);
        if (!card.imageUrl.isEmpty())
            m_rowsByImage.insert(card.imageUrl, row);
    }
}

void CardListModel::applyRarity(const QString &language, const QString &rarity, const QStringList &cardIds)
{
    int first = -1;
    int last = -1;
    for (const QString &id : cardIds) {
        const auto it = m_rowByKey.constFind(domain::catalogKey(language, id));
        if (it == m_rowByKey.cend())
            continue;
        domain::Card &card = m_entries[*it].card;
        card.rarity = rarity;
        card.detailsLoaded = true;
        first = first < 0 ? *it : qMin(first, *it);
        last = qMax(last, *it);
    }
    if (first >= 0)
        emit dataChanged(index(first), index(last), {RarityRole, DetailsLoadedRole});
}

void CardListModel::markRaritiesChecked(const QString &language)
{
    int first = -1;
    int last = -1;
    for (int row = 0; row < m_entries.size(); ++row) {
        domain::Card &card = m_entries[row].card;
        if (card.language != language || card.detailsLoaded)
            continue;
        card.detailsLoaded = true;
        first = first < 0 ? row : first;
        last = row;
    }
    if (first >= 0)
        emit dataChanged(index(first), index(last), {RarityRole, DetailsLoadedRole});
}

void CardListModel::applyCardDetails(const QList<domain::Card> &cards)
{
    int first = -1;
    int last = -1;
    for (const domain::Card &detail : cards) {
        const auto it = m_rowByKey.constFind(domain::catalogKey(detail.language, detail.id));
        if (it == m_rowByKey.cend())
            continue; // carta exibida em outro idioma: nada muda na tela
        domain::Card &card = m_entries[*it].card;
        card.rarity = detail.rarity == u"None" ? QString() : detail.rarity;
        card.category = detail.category;
        card.illustrator = detail.illustrator;
        card.detailsLoaded = true;
        first = first < 0 ? *it : qMin(first, *it);
        last = qMax(last, *it);
    }
    if (first >= 0)
        emit dataChanged(index(first), index(last), {RarityRole, DetailsLoadedRole, Qt::ToolTipRole});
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
