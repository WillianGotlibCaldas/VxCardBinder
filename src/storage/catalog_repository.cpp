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

// CTEs comuns da leitura por prioridade de idioma (regra R1).
//   prio          : (language, rank) vindo de m_languagePriority
//   display_set   : uma linha por id de coleção, do idioma preferido; série e
//                   data completadas por outro idioma se faltarem
//   ordered_set   : display_set + data da série (para agrupar por série)
// `%1` recebe a lista de VALUES com um par (?, n) por idioma.
const QString kPriorityCtes = QStringLiteral(
    "WITH prio(language, rank) AS (VALUES %1),"
    " set_ranked AS ("
    "   SELECT s.*, p.rank,"
    "          ROW_NUMBER() OVER (PARTITION BY s.id ORDER BY p.rank) AS rn"
    "   FROM card_sets s JOIN prio p ON p.language = s.language),"
    " display_set AS ("
    "   SELECT sr.language, sr.id, sr.name, sr.card_count_total, sr.card_count_official, sr.position,"
    "          sr.logo_url, sr.symbol_url,"
    "          COALESCE(sr.serie_id, (SELECT x.serie_id FROM set_ranked x"
    "                                 WHERE x.id = sr.id AND x.serie_id IS NOT NULL ORDER BY x.rank LIMIT 1)) AS serie_id,"
    "          COALESCE(sr.serie_name, (SELECT x.serie_name FROM set_ranked x"
    "                                   WHERE x.id = sr.id AND x.serie_name IS NOT NULL ORDER BY x.rank LIMIT 1)) AS serie_name,"
    "          COALESCE(sr.release_date, (SELECT MAX(x.release_date) FROM set_ranked x WHERE x.id = sr.id)) AS release_date"
    "   FROM set_ranked sr WHERE sr.rn = 1),"
    " ordered_set AS ("
    "   SELECT d.*,"
    "          MIN(COALESCE(d.release_date, '9999')) OVER (PARTITION BY COALESCE(d.serie_id, d.id)) AS serie_date"
    "   FROM display_set d) ");

const QString kSetOrder = QStringLiteral(
    "ds.serie_date, COALESCE(ds.serie_id, ds.id), COALESCE(ds.release_date, '9999'), ds.id");

} // namespace

bool CatalogRepository::prepareWithPriority(QSqlQuery &query, const QString &sqlAfterCtes) const
{
    if (m_languagePriority.isEmpty())
        return fail(QStringLiteral("Prioridade de idiomas não definida."));

    QStringList values;
    for (int rank = 0; rank < m_languagePriority.size(); ++rank)
        values << QStringLiteral("(?, %1)").arg(rank);

    if (!query.prepare(kPriorityCtes.arg(values.join(u',')) + sqlAfterCtes))
        return fail(query.lastError().text());
    for (const QString &language : m_languagePriority)
        query.addBindValue(language);
    return true;
}

CatalogRepository::CatalogRepository(QSqlDatabase db)
    : m_db(std::move(db))
{
}

bool CatalogRepository::fail(const QString &message) const
{
    m_lastError = message;
    return false;
}

bool CatalogRepository::inTransaction(const std::function<bool()> &work)
{
    if (!m_db.transaction())
        return fail(m_db.lastError().text());
    if (!work()) {
        m_db.rollback();
        return false;
    }
    return m_db.commit() || fail(m_db.lastError().text());
}

bool CatalogRepository::upsertSet(const domain::CardSet &set)
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "INSERT INTO card_sets (language, id, name, serie_id, serie_name, release_date, logo_url, symbol_url,"
        "                       card_count_total, card_count_official, position)"
        " VALUES (:language, :id, :name, :serie_id, :serie_name, :release_date, :logo_url, :symbol_url,"
        "         :total, :official, :position)"
        " ON CONFLICT(language, id) DO UPDATE SET"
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
    query.bindValue(QStringLiteral(":language"), set.language);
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
    return query.exec() || fail(query.lastError().text());
}

bool CatalogRepository::upsertSets(const QList<domain::CardSet> &sets)
{
    return inTransaction([&] {
        for (const domain::CardSet &set : sets) {
            if (!upsertSet(set))
                return false;
        }
        return true;
    });
}

QStringList CatalogRepository::setsNeedingCardSync(const QString &language) const
{
    QStringList ids;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "SELECT id FROM card_sets"
        " WHERE language = :language AND cards_synced_total <> card_count_total"
        " ORDER BY position, id"));
    query.bindValue(QStringLiteral(":language"), language);
    if (!query.exec()) {
        fail(query.lastError().text());
        return ids;
    }
    while (query.next())
        ids << query.value(0).toString();
    return ids;
}

bool CatalogRepository::saveSetCards(const domain::CardSet &set, const QList<domain::Card> &cards)
{
    return inTransaction([&] {
        if (!upsertSet(set))
            return false;

        QSqlQuery query(m_db);
        query.prepare(QStringLiteral(
            "INSERT INTO cards (language, id, set_id, local_id, name, image_url, position)"
            " VALUES (:language, :id, :set_id, :local_id, :name, :image_url, :position)"
            " ON CONFLICT(language, id) DO UPDATE SET"
            "   set_id = excluded.set_id,"
            "   local_id = excluded.local_id,"
            "   name = excluded.name,"
            "   image_url = excluded.image_url,"
            "   position = excluded.position,"
            "   updated_at = datetime('now')"));
        for (const domain::Card &card : cards) {
            query.bindValue(QStringLiteral(":language"), set.language);
            query.bindValue(QStringLiteral(":id"), card.id);
            query.bindValue(QStringLiteral(":set_id"), set.id);
            query.bindValue(QStringLiteral(":local_id"), card.localId);
            query.bindValue(QStringLiteral(":name"), card.name);
            query.bindValue(QStringLiteral(":image_url"), nullIfEmpty(card.imageUrl));
            query.bindValue(QStringLiteral(":position"), card.position);
            if (!query.exec())
                return fail(query.lastError().text());
        }

        QSqlQuery synced(m_db);
        synced.prepare(QStringLiteral(
            "UPDATE card_sets SET cards_synced_total = card_count_total"
            " WHERE language = :language AND id = :id"));
        synced.bindValue(QStringLiteral(":language"), set.language);
        synced.bindValue(QStringLiteral(":id"), set.id);
        return synced.exec() || fail(synced.lastError().text());
    });
}

bool CatalogRepository::updateRarity(const QString &language, const QString &rarity, const QStringList &cardIds)
{
    return inTransaction([&] {
        QSqlQuery query(m_db);
        query.prepare(QStringLiteral(
            "UPDATE cards SET rarity = :rarity, details_loaded = 1, updated_at = datetime('now')"
            " WHERE language = :language AND id = :id"));
        for (const QString &id : cardIds) {
            query.bindValue(QStringLiteral(":rarity"), nullIfEmpty(rarity));
            query.bindValue(QStringLiteral(":language"), language);
            query.bindValue(QStringLiteral(":id"), id);
            if (!query.exec())
                return fail(query.lastError().text());
        }
        return true;
    });
}

bool CatalogRepository::markRaritiesChecked(const QString &language)
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "UPDATE cards SET details_loaded = 1 WHERE language = :language AND details_loaded = 0"));
    query.bindValue(QStringLiteral(":language"), language);
    return query.exec() || fail(query.lastError().text());
}

int CatalogRepository::countCardsMissingRarity(const QString &language) const
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "SELECT COUNT(*) FROM cards WHERE language = :language AND details_loaded = 0"));
    query.bindValue(QStringLiteral(":language"), language);
    if (!query.exec() || !query.next()) {
        fail(query.lastError().text());
        return 0;
    }
    return query.value(0).toInt();
}

QList<domain::CardSet> CatalogRepository::loadSets() const
{
    QList<domain::CardSet> sets;
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral(
            "SELECT language, id, name, serie_id, serie_name, release_date, logo_url, symbol_url,"
            "       card_count_total, card_count_official, position"
            " FROM card_sets ORDER BY language, position, id"))) {
        fail(query.lastError().text());
        return sets;
    }
    while (query.next()) {
        domain::CardSet set;
        set.language = query.value(0).toString();
        set.id = query.value(1).toString();
        set.name = query.value(2).toString();
        set.serieId = query.value(3).toString();
        set.serieName = query.value(4).toString();
        set.releaseDate = query.value(5).toString();
        set.logoUrl = query.value(6).toString();
        set.symbolUrl = query.value(7).toString();
        set.totalCount = query.value(8).toInt();
        set.officialCount = query.value(9).toInt();
        set.position = query.value(10).toInt();
        sets << set;
    }
    return sets;
}

QList<domain::CardSet> CatalogRepository::loadDisplaySets() const
{
    QList<domain::CardSet> sets;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    const bool prepared = prepareWithPriority(query, QStringLiteral(
        "SELECT ds.language, ds.id, ds.name, ds.serie_id, ds.serie_name, ds.release_date, ds.logo_url,"
        "       ds.symbol_url, ds.card_count_total, ds.card_count_official, ds.position"
        " FROM ordered_set ds"
        " WHERE EXISTS (SELECT 1 FROM cards c JOIN prio p ON p.language = c.language WHERE c.set_id = ds.id)"
        " ORDER BY ") + kSetOrder);
    if (!prepared)
        return sets;
    if (!query.exec()) {
        fail(query.lastError().text());
        return sets;
    }
    while (query.next()) {
        domain::CardSet set;
        set.language = query.value(0).toString();
        set.id = query.value(1).toString();
        set.name = query.value(2).toString();
        set.serieId = query.value(3).toString();
        set.serieName = query.value(4).toString();
        set.releaseDate = query.value(5).toString();
        set.logoUrl = query.value(6).toString();
        set.symbolUrl = query.value(7).toString();
        set.totalCount = query.value(8).toInt();
        set.officialCount = query.value(9).toInt();
        set.position = query.value(10).toInt();
        sets << set;
    }
    return sets;
}

QList<domain::CatalogEntry> CatalogRepository::loadCatalog() const
{
    QList<domain::CatalogEntry> entries;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    // Uma linha por id de carta, do idioma de maior prioridade. A ordem dentro
    // da coleção segue o idioma mais completo (o último da lista).
    const bool prepared = prepareWithPriority(query, QStringLiteral(
        ", chosen AS ("
        "   SELECT c.*, p.rank,"
        "          ROW_NUMBER() OVER (PARTITION BY c.id ORDER BY p.rank) AS rn"
        "   FROM cards c JOIN prio p ON p.language = c.language)"
        " SELECT ch.language, ch.id, ch.set_id, ch.local_id, ch.name,"
        "        COALESCE(ch.image_url, (SELECT x.image_url FROM cards x JOIN prio p ON p.language = x.language"
        "                                WHERE x.id = ch.id AND x.image_url IS NOT NULL"
        "                                ORDER BY p.rank LIMIT 1)),"
        "        ch.rarity, ch.category, ch.illustrator, ch.position, ch.details_loaded,"
        "        ds.name, ds.card_count_official"
        " FROM chosen ch JOIN ordered_set ds ON ds.id = ch.set_id"
        " WHERE ch.rn = 1"
        " ORDER BY ") + kSetOrder + QStringLiteral(
        ", (SELECT x.position FROM cards x JOIN prio p ON p.language = x.language"
        "   WHERE x.id = ch.id ORDER BY p.rank DESC LIMIT 1), ch.id"));
    if (!prepared)
        return entries;
    if (!query.exec()) {
        fail(query.lastError().text());
        return entries;
    }
    while (query.next()) {
        domain::CatalogEntry entry;
        entry.card.language = query.value(0).toString();
        entry.card.id = query.value(1).toString();
        entry.card.setId = query.value(2).toString();
        entry.card.localId = query.value(3).toString();
        entry.card.name = query.value(4).toString();
        entry.card.imageUrl = query.value(5).toString();
        entry.card.rarity = query.value(6).toString();
        entry.card.category = query.value(7).toString();
        entry.card.illustrator = query.value(8).toString();
        entry.card.position = query.value(9).toInt();
        entry.card.detailsLoaded = query.value(10).toBool();
        entry.setName = query.value(11).toString();
        entry.setOfficialCount = query.value(12).toInt();
        entries << entry;
    }
    return entries;
}

} // namespace vx::storage
