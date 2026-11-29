#include "ui/card_list_model.h"

namespace vx::ui {

CardListModel::CardListModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int CardListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

QVariant CardListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};

    const Row &row = m_rows.at(index.row());
    const domain::CatalogEntry &entry = m_entries.at(row.entry);
    switch (role) {
    case Qt::DisplayRole:
        return entry.card.name;
    case Qt::ToolTipRole: {
        QString tip = entry.card.name;
        switch (row.variant) {
        case domain::VariantNormal:
            tip += tr("\nBásica");
            break;
        case domain::VariantHolo:
            tip += tr("\nFoil");
            break;
        case domain::VariantReverse:
            tip += tr("\nReverse foil");
            break;
        case domain::VariantUnknown:
            break;
        }
        // O rodapé mostra só o ícone: o nome da raridade fica no tooltip
        if (!entry.card.rarity.isEmpty() && entry.card.rarity != u"None")
            tip += tr("\nRaridade: %1").arg(entry.card.rarity);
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
    case VariantRole:
        return static_cast<int>(row.variant);
    case VariantTagRole:
        return domain::variantTag(row.variant);
    default:
        return {};
    }
}

void CardListModel::setEntries(QList<domain::CatalogEntry> entries)
{
    beginResetModel();
    m_entries = std::move(entries);
    rebuildRows();
    rebuildIndex();
    endResetModel();
}

void CardListModel::rebuildRows()
{
    m_rows.clear();
    m_rows.reserve(m_entries.size());
    for (int entry = 0; entry < m_entries.size(); ++entry) {
        for (domain::CardVariant variant : domain::variantList(m_entries.at(entry).card.variants))
            m_rows.append({entry, variant});
    }
    rebuildFirstRows();
}

void CardListModel::rebuildFirstRows()
{
    // Uma posição a mais no fim: as linhas da carta i vão de m_firstRow[i]
    // até m_firstRow[i + 1] - 1
    m_firstRow.resize(m_entries.size() + 1);
    int entry = 0;
    for (int row = 0; row < m_rows.size(); ++row) {
        while (entry <= m_rows.at(row).entry)
            m_firstRow[entry++] = row;
    }
    while (entry <= m_entries.size())
        m_firstRow[entry++] = static_cast<int>(m_rows.size());
}

void CardListModel::rebuildIndex()
{
    m_entryByKey.clear();
    m_entryById.clear();
    m_entriesByImage.clear();
    m_entryByKey.reserve(m_entries.size());
    m_entryById.reserve(m_entries.size());
    for (int entry = 0; entry < m_entries.size(); ++entry) {
        const domain::Card &card = m_entries.at(entry).card;
        m_entryByKey.insert(domain::catalogKey(card.language, card.id), entry);
        m_entryById.insert(card.id, entry);
        if (!card.imageUrl.isEmpty())
            m_entriesByImage.insert(card.imageUrl, entry);
    }
}

void CardListModel::emitEntryChanged(int entry, const QList<int> &roles)
{
    const int first = m_firstRow.at(entry);
    const int last = m_firstRow.at(entry + 1) - 1;
    if (last >= first)
        emit dataChanged(index(first), index(last), roles);
}

void CardListModel::replaceVariants(int entry, int newVariants)
{
    m_entries[entry].card.variants = newVariants;

    const QList<domain::CardVariant> wanted = domain::variantList(newVariants);
    const int first = m_firstRow.at(entry);
    const int oldCount = m_firstRow.at(entry + 1) - first;
    const int newCount = static_cast<int>(wanted.size());

    bool same = oldCount == newCount;
    for (int i = 0; same && i < newCount; ++i)
        same = m_rows.at(first + i).variant == wanted.at(i);
    if (same)
        return;

    // Linhas em comum só trocam de TAG; o resto entra ou sai
    const int common = qMin(oldCount, newCount);
    for (int i = 0; i < common; ++i)
        m_rows[first + i].variant = wanted.at(i);

    if (newCount > oldCount) {
        beginInsertRows({}, first + oldCount, first + newCount - 1);
        for (int i = oldCount; i < newCount; ++i)
            m_rows.insert(first + i, {entry, wanted.at(i)});
        endInsertRows();
    } else if (newCount < oldCount) {
        beginRemoveRows({}, first + newCount, first + oldCount - 1);
        m_rows.remove(first + newCount, oldCount - newCount);
        endRemoveRows();
    }
    rebuildFirstRows();

    if (common > 0)
        emit dataChanged(index(first), index(first + common - 1),
                         {VariantRole, VariantTagRole, Qt::ToolTipRole});
}

void CardListModel::applyRarity(const QString &language, const QString &rarity, const QStringList &cardIds)
{
    for (const QString &id : cardIds) {
        const auto it = m_entryByKey.constFind(domain::catalogKey(language, id));
        if (it == m_entryByKey.cend())
            continue;
        domain::Card &card = m_entries[*it].card;
        card.rarity = rarity;
        card.detailsLoaded = true;
        emitEntryChanged(*it, {RarityRole, DetailsLoadedRole});
    }
}

void CardListModel::markRaritiesChecked(const QString &language)
{
    int first = -1;
    int last = -1;
    for (int entry = 0; entry < m_entries.size(); ++entry) {
        domain::Card &card = m_entries[entry].card;
        if (card.language != language || card.detailsLoaded)
            continue;
        card.detailsLoaded = true;
        first = first < 0 ? m_firstRow.at(entry) : first;
        last = m_firstRow.at(entry + 1) - 1;
    }
    if (first >= 0 && last >= first)
        emit dataChanged(index(first), index(last), {RarityRole, DetailsLoadedRole});
}

void CardListModel::applyCardDetails(const QList<domain::Card> &cards)
{
    for (const domain::Card &detail : cards) {
        const int variants = detail.variants != domain::kVariantsUnknown
                                 ? detail.variants
                                 : domain::variantsFromJson(detail.sourceJson.toUtf8());

        const auto it = m_entryByKey.constFind(domain::catalogKey(detail.language, detail.id));
        if (it != m_entryByKey.cend()) {
            const int entry = *it;
            domain::Card &card = m_entries[entry].card;
            card.rarity = detail.rarity == u"None" ? QString() : detail.rarity;
            card.category = detail.category;
            card.illustrator = detail.illustrator;
            card.detailsLoaded = true;
            if (variants != domain::kVariantsUnknown)
                replaceVariants(entry, variants);
            emitEntryChanged(entry, {RarityRole, DetailsLoadedRole, Qt::ToolTipRole});
            continue;
        }

        // Carta exibida em outro idioma: só aproveita as variantes, se faltarem
        const auto byId = m_entryById.constFind(detail.id);
        if (byId != m_entryById.cend() && variants != domain::kVariantsUnknown
            && m_entries.at(*byId).card.variants == domain::kVariantsUnknown)
            replaceVariants(*byId, variants);
    }
}

void CardListModel::notifyImageReady(const QString &imageUrl)
{
    for (auto it = m_entriesByImage.constFind(imageUrl); it != m_entriesByImage.cend() && it.key() == imageUrl; ++it)
        emitEntryChanged(it.value(), {ImageUrlRole});
}

QString CardListModel::formatNumber(const QString &localId, int officialCount)
{
    if (officialCount <= 0)
        return localId;
    return localId + u'/' + QString::number(officialCount).rightJustified(localId.size(), u'0');
}

} // namespace vx::ui
