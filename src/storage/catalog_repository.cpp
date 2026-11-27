#include "storage/catalog_repository.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace vx::storage {

namespace {

QVariant nullIfEmpty(const QString &value)
{
    return value.isEmpty() ? QVariant() : QVariant(value);
}

} // namespace

CatalogRepository::CatalogRepository(QSqlDatabase db)
    : m_db(std::move(db))
{
}

bool CatalogRepository::fail(const QString &message) const
{
    m_lastError = message;
    return false;
}

bool CatalogRepository::upsertSets(const QList<domain::CardSet> &sets)
{
    if (!m_db.transaction())
        return fail(m_db.lastError().text());

    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "INSERT INTO card_sets (id, name, serie_id, serie_name, release_date, logo_url, symbol_url,"
        "                       card_count_total, card_count_official, position)"
        " VALUES (:id, :name, :serie_id, :serie_name, :release_date, :logo_url, :symbol_url,"
        "         :total, :official, :position)"
        " ON CONFLICT(id) DO UPDATE SET"
        "   name = excluded.name,"
        "   serie_id = COALESCE(excluded.serie_id, card_sets.serie_id),"
        "   serie_name = COALESCE(excluded.serie_name, card_sets.serie_name),"
        "   release_date = COALESCE(excluded.release_date, card_sets.release_date),"
        "   logo_url = COALESCE(excluded.logo_url, card_sets.logo_url),"
        "   symbol_url = COALESCE(excluded.symbol_url, card_sets.symbol_url),"
        "   card_count_total = excluded.card_count_total,"
        "   card_count_official = excluded.card_count_official,"
        "   position = excluded.position,"
        "   updated_at = datetime('now')"));

    for (const domain::CardSet &set : sets) {
        query.bindValue(QStringLiteral(":id"), set.id);
        query.bindValue(QStringLiteral(":name"), set.name);
        query.bindValue(QStringLiteral(":serie_id"), nullIfEmpty(set.serieId));
        query.bindValue(QStringLiteral(":serie_name"), nullIfEmpty(set.serieName));
        query.bindValue(QStringLiteral(":release_date"), nullIfEmpty(set.releaseDate));
        query.bindValue(QStringLiteral(":logo_url"), nullIfEmpty(set.logoUrl));
        query.bindValue(QStringLiteral(":symbol_url"), nullIfEmpty(set.symbolUrl));
        query.bindValue(QStringLiteral(":total"), set.totalCount);
        query.bindValue(QStringLiteral(":official"), set.officialCount);
        query.bindValue(QStringLiteral(":position"), set.position);
        if (!query.exec()) {
            const QString message = query.lastError().text();
            m_db.rollback();
            return fail(message);
        }
    }
    return m_db.commit() || fail(m_db.lastError().text());
}

bool CatalogRepository::upsertCardStubs(const QList<domain::Card> &cards)
{
    if (!m_db.transaction())
        return fail(m_db.lastError().text());

    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "INSERT INTO cards (id, set_id, local_id, name, image_url, position)"
        " VALUES (:id, :set_id, :local_id, :name, :image_url, :position)"
        " ON CONFLICT(id) DO UPDATE SET"
        "   set_id = excluded.set_id,"
        "   local_id = excluded.local_id,"
        "   name = excluded.name,"
        "   image_url = excluded.image_url,"
        "   position = excluded.position,"
        "   updated_at = datetime('now')"));

    for (const domain::Card &card : cards) {
        query.bindValue(QStringLiteral(":id"), card.id);
        query.bindValue(QStringLiteral(":set_id"), card.setId);
        query.bindValue(QStringLiteral(":local_id"), card.localId);
        query.bindValue(QStringLiteral(":name"), card.name);
        query.bindValue(QStringLiteral(":image_url"), nullIfEmpty(card.imageUrl));
        query.bindValue(QStringLiteral(":position"), card.position);
        if (!query.exec()) {
            const QString message = query.lastError().text();
            m_db.rollback();
            return fail(message);
        }
    }
    return m_db.commit() || fail(m_db.lastError().text());
}

bool CatalogRepository::updateCardDetails(const QList<domain::Card> &cards)
{
    if (!m_db.transaction())
        return fail(m_db.lastError().text());

    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "UPDATE cards SET rarity = :rarity, category = :category, illustrator = :illustrator,"
        "                 details_loaded = 1, updated_at = datetime('now')"
        " WHERE id = :id"));

    for (const domain::Card &card : cards) {
        query.bindValue(QStringLiteral(":rarity"), nullIfEmpty(card.rarity));
        query.bindValue(QStringLiteral(":category"), nullIfEmpty(card.category));
        query.bindValue(QStringLiteral(":illustrator"), nullIfEmpty(card.illustrator));
        query.bindValue(QStringLiteral(":id"), card.id);
        if (!query.exec()) {
            const QString message = query.lastError().text();
            m_db.rollback();
            return fail(message);
        }
    }
    return m_db.commit() || fail(m_db.lastError().text());
}

QList<domain::CardSet> CatalogRepository::loadSets() const
{
    QList<domain::CardSet> sets;
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral(
            "SELECT id, name, serie_id, serie_name, release_date, logo_url, symbol_url,"
            "       card_count_total, card_count_official, position"
            " FROM card_sets ORDER BY position, id"))) {
        fail(query.lastError().text());
        return sets;
    }
    while (query.next()) {
        domain::CardSet set;
        set.id = query.value(0).toString();
        set.name = query.value(1).toString();
        set.serieId = query.value(2).toString();
        set.serieName = query.value(3).toString();
        set.releaseDate = query.value(4).toString();
        set.logoUrl = query.value(5).toString();
        set.symbolUrl = query.value(6).toString();
        set.totalCount = query.value(7).toInt();
        set.officialCount = query.value(8).toInt();
        set.position = query.value(9).toInt();
        sets << set;
    }
    return sets;
}

QList<domain::CatalogEntry> CatalogRepository::loadCatalog() const
{
    QList<domain::CatalogEntry> entries;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    if (!query.exec(QStringLiteral(
            "SELECT c.id, c.set_id, c.local_id, c.name, c.image_url, c.rarity, c.category,"
            "       c.illustrator, c.position, c.details_loaded, s.name, s.card_count_official"
            " FROM cards c JOIN card_sets s ON s.id = c.set_id"
            " ORDER BY s.position, s.id, c.position, c.id"))) {
        fail(query.lastError().text());
        return entries;
    }
    while (query.next()) {
        domain::CatalogEntry entry;
        entry.card.id = query.value(0).toString();
        entry.card.setId = query.value(1).toString();
        entry.card.localId = query.value(2).toString();
        entry.card.name = query.value(3).toString();
        entry.card.imageUrl = query.value(4).toString();
        entry.card.rarity = query.value(5).toString();
        entry.card.category = query.value(6).toString();
        entry.card.illustrator = query.value(7).toString();
        entry.card.position = query.value(8).toInt();
        entry.card.detailsLoaded = query.value(9).toBool();
        entry.setName = query.value(10).toString();
        entry.setOfficialCount = query.value(11).toInt();
        entries << entry;
    }
    return entries;
}

QStringList CatalogRepository::cardIdsMissingDetails() const
{
    QStringList ids;
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral(
            "SELECT c.id FROM cards c JOIN card_sets s ON s.id = c.set_id"
            " WHERE c.details_loaded = 0 ORDER BY s.position, c.position"))) {
        fail(query.lastError().text());
        return ids;
    }
    while (query.next())
        ids << query.value(0).toString();
    return ids;
}

} // namespace vx::storage
