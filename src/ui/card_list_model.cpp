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
        case domain::VariantEtched:
            tip += tr("\nFoil gravado (etched)");
            break;
        case domain::VariantUnknown:
            break;
        }
        // O rodapé mostra só o ícone: o nome da raridade fica no tooltip
        if (!entry.card.rarity.isEmpty() && entry.card.rarity != u"None")
            tip += tr("\nRaridade: %1").arg(entry.card.rarity);
        if (!entry.card.illustrator.isEmpty())
            tip += tr("\nIlustração: %1").arg(entry.card.illustrator);
        tip += tr("\nNa coleção: %1").arg(quantity(row));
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
    case GameRole:
        return int(m_game);
    case SetSymbolRole:
        return m_setSymbols.value(entry.card.setId);
    case ImageUrlRole:
        return entry.card.imageUrl;
    case DetailsLoadedRole:
        return entry.card.detailsLoaded;
    case VariantRole:
        return static_cast<int>(row.variant);
    case VariantTagRole:
        return domain::variantTag(row.variant);
    case SearchKeyRole:
        return row.entry < m_searchKeys.size() ? m_searchKeys.at(row.entry) : domain::searchKey(entry.card.name);
    case QuantityRole:
        return quantity(row);
    default:
        return {};
    }
}

bool CardListModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (role != QuantityRole || !index.isValid() || index.row() >= m_rows.size())
        return false;

    const Row &row = m_rows.at(index.row());
    const int wanted = qBound(0, value.toInt(), kMaxQuantity);
    if (wanted == quantity(row))
        return false;

    const QString &cardId = m_entries.at(row.entry).card.id;
    const QString key = domain::ownedKey(cardId, row.variant);
    if (wanted > 0) {
        m_quantities.insert(key, wanted);
        m_ownedIds.insert(cardId);
    } else {
        m_quantities.remove(key);
    }
    emit dataChanged(index, index, {QuantityRole, Qt::ToolTipRole});
    emit quantityChanged(cardId, row.variant, wanted);
    return true;
}

int CardListModel::quantity(const Row &row) const
{
    // Quase todas as cartas do catálogo não estão na coleção: responde sem
    // montar a chave de texto (o filtro "Minha coleção" pergunta linha a linha)
    const QString &cardId = m_entries.at(row.entry).card.id;
    if (!m_ownedIds.contains(cardId))
        return 0;
    return m_quantities.value(domain::ownedKey(cardId, row.variant));
}

void CardListModel::rebuildOwnedIds()
{
    m_ownedIds.clear();
    for (auto it = m_quantities.cbegin(); it != m_quantities.cend(); ++it) {
        const qsizetype hash = it.key().lastIndexOf(u'#');
        if (hash > 0)
            m_ownedIds.insert(it.key().left(hash));
    }
}

QModelIndex CardListModel::indexOfCard(const QString &cardId, int variant) const
{
    const auto entry = m_entryById.constFind(cardId);
    if (entry == m_entryById.cend())
        return {};
    const int first = m_firstRow.at(*entry);
    const int last = m_firstRow.at(*entry + 1) - 1;
    for (int row = first; row <= last; ++row) {
        if (m_rows.at(row).variant == variant)
            return index(row);
    }
    return last >= first ? index(first) : QModelIndex();
}

void CardListModel::setEntries(QList<domain::CatalogEntry> entries)
{
    CatalogIndex index = buildIndex(entries);
    setEntries(std::move(entries), std::move(index));
}

void CardListModel::setEntries(QList<domain::CatalogEntry> entries, CatalogIndex index)
{
    beginResetModel();
    m_entries = std::move(entries);
    rebuildRows();
    m_entryByKey = std::move(index.byKey);
    m_entryById = std::move(index.byId);
    m_entriesByImage = std::move(index.byImage);
    m_searchKeys = std::move(index.searchKeys);
    adoptUnknownQuantities();
    endResetModel();
}

CatalogIndex CardListModel::buildIndex(const QList<domain::CatalogEntry> &entries)
{
    CatalogIndex index;
    index.byKey.reserve(entries.size());
    index.byId.reserve(entries.size());
    index.searchKeys.reserve(entries.size());
    for (int entry = 0; entry < entries.size(); ++entry) {
        const domain::Card &card = entries.at(entry).card;
        index.byKey.insert(domain::catalogKey(card.language, card.id), entry);
        index.byId.insert(card.id, entry);
        QString key = domain::searchKey(card.name);
        for (const QString &other : entries.at(entry).otherNames)
            key += u'\n' + domain::searchKey(other);
        index.searchKeys.append(key);
        if (!card.imageUrl.isEmpty())
            index.byImage.insert(card.imageUrl, entry);
    }
    return index;
}

void CardListModel::adoptUnknownQuantities()
{
    // Só as cartas da coleção do usuário guardadas sem acabamento: percorre a
    // coleção (centenas de chaves), não o catálogo (até centenas de milhares)
    const QString unknownSuffix = domain::ownedKey(QString(), domain::VariantUnknown);
    QList<int> pending;
    for (auto it = m_quantities.cbegin(); it != m_quantities.cend(); ++it) {
        if (!it.key().endsWith(unknownSuffix))
            continue;
        const auto entry = m_entryById.constFind(it.key().chopped(unknownSuffix.size()));
        if (entry != m_entryById.cend())
            pending.append(*entry);
    }
    // adoptUnknownQuantity altera m_quantities: fora do laço acima
    for (int entry : std::as_const(pending))
        adoptUnknownQuantity(entry);
}

void CardListModel::setQuantities(domain::OwnedQuantities quantities)
{
    m_quantities = std::move(quantities);
    rebuildOwnedIds();
    adoptUnknownQuantities();
    if (!m_rows.isEmpty())
        emit dataChanged(index(0), index(static_cast<int>(m_rows.size()) - 1), {QuantityRole, Qt::ToolTipRole});
}

void CardListModel::adoptUnknownQuantity(int entry)
{
    const QList<domain::CardVariant> variants = domain::variantList(m_entries.at(entry).card.variants);
    if (variants.first() == domain::VariantUnknown)
        return;
    const QString &cardId = m_entries.at(entry).card.id;
    const int pending = m_quantities.take(domain::ownedKey(cardId, domain::VariantUnknown));
    if (pending <= 0)
        return;

    const QString target = domain::ownedKey(cardId, variants.first());
    const int total = qMin(kMaxQuantity, m_quantities.value(target) + pending);
    m_quantities.insert(target, total);
    // Sempre salva (também na carga do banco): o registro antigo sai
    emit quantityChanged(cardId, domain::VariantUnknown, 0);
    emit quantityChanged(cardId, variants.first(), total);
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

QSet<QString> CardListModel::ownedSetIds() const
{
    QSet<QString> sets;
    for (auto it = m_quantities.cbegin(); it != m_quantities.cend(); ++it) {
        if (it.value() <= 0)
            continue;
        const qsizetype hash = it.key().lastIndexOf(u'#');
        if (hash < 0)
            continue;
        const auto entry = m_entryById.constFind(it.key().left(hash));
        if (entry == m_entryById.cend())
            continue;
        // Só conta se o acabamento é uma linha da carta (como em QuantityRole)
        const int variant = it.key().mid(hash + 1).toInt();
        for (int row = m_firstRow.at(*entry); row < m_firstRow.at(*entry + 1); ++row) {
            if (m_rows.at(row).variant == variant) {
                sets.insert(m_entries.at(*entry).card.setId);
                break;
            }
        }
    }
    return sets;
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
    adoptUnknownQuantity(entry);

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
                         {VariantRole, VariantTagRole, QuantityRole, Qt::ToolTipRole});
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
