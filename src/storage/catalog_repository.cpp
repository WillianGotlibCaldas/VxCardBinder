#include "storage/catalog_repository.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QTimeZone>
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

// Menu lateral: lista única, da coleção mais recente para a mais antiga
const QString kSetNewestFirst = QStringLiteral("COALESCE(ds.release_date, '0000') DESC, ds.id");

// Símbolo que pode ser baixado: tem URL e a biblioteca não o marcou como
// indisponível
const QString kUsableSymbol = QStringLiteral(
    "%1.symbol_url IS NOT NULL AND NOT EXISTS (SELECT 1 FROM images i"
    " WHERE i.source_url = %1.symbol_url AND i.quality = 'symbol' AND i.status = 'unavailable')");
const QString kUsableSymbolSetIds =
    QStringLiteral("SELECT u.id FROM card_sets u WHERE ") + kUsableSymbol.arg(QStringLiteral("u"));

// Símbolo exibido (regra R1): o do idioma exibido, o de outro idioma do
// catálogo, o de outra fonte (extra_set_images) e, por último, o que houver
const QString kDisplaySymbol = QStringLiteral(
    "COALESCE((SELECT x.symbol_url FROM set_ranked x WHERE x.id = ds.id AND ") + kUsableSymbol.arg(QStringLiteral("x"))
    + QStringLiteral(" ORDER BY x.rank LIMIT 1),"
                     " (SELECT e.symbol_url FROM extra_set_images e WHERE e.set_id = ds.id),"
                     " ds.symbol_url)");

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
        "                       card_count_total, card_count_official, position,"
        "                       source_json, detail_level, fetched_at)"
        " VALUES (:language, :id, :name, :serie_id, :serie_name, :release_date, :logo_url, :symbol_url,"
        "         :total, :official, :position, :source_json, :detail_level,"
        "         CASE WHEN :has_json THEN datetime('now') END)"
        " ON CONFLICT(language, id) DO UPDATE SET"
        // Regra R2: JSON com menos detalhe não substitui um com mais detalhe
        "   source_json = CASE WHEN excluded.detail_level >= card_sets.detail_level"
        "                      AND excluded.source_json IS NOT NULL"
        "                      THEN excluded.source_json ELSE card_sets.source_json END,"
        "   fetched_at = CASE WHEN excluded.detail_level >= card_sets.detail_level"
        "                     AND excluded.source_json IS NOT NULL"
        "                     THEN datetime('now') ELSE card_sets.fetched_at END,"
        "   detail_level = MAX(card_sets.detail_level, excluded.detail_level),"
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
    query.bindValue(QStringLiteral(":source_json"), nullIfEmpty(set.sourceJson));
    query.bindValue(QStringLiteral(":detail_level"), set.sourceJson.isEmpty() ? 0 : set.detailLevel);
    query.bindValue(QStringLiteral(":has_json"), !set.sourceJson.isEmpty());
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
        " WHERE language = :language"
        // Regra R2: coleção sem o JSON de detalhe também precisa ser buscada
        "   AND (cards_synced_total <> card_count_total OR detail_level < 3)"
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
            "INSERT INTO cards (language, id, set_id, local_id, name, image_url, position,"
            "                   source_json, detail_level, fetched_at)"
            " VALUES (:language, :id, :set_id, :local_id, :name, :image_url, :position,"
            "         :source_json, :detail_level, CASE WHEN :has_json THEN datetime('now') END)"
            " ON CONFLICT(language, id) DO UPDATE SET"
            "   set_id = excluded.set_id,"
            "   local_id = excluded.local_id,"
            // Nome e imagem do detalhe completo têm precedência sobre os da lista
            "   name = CASE WHEN cards.detail_level > excluded.detail_level THEN cards.name ELSE excluded.name END,"
            "   image_url = CASE WHEN cards.detail_level > excluded.detail_level"
            "                    THEN COALESCE(cards.image_url, excluded.image_url) ELSE excluded.image_url END,"
            "   position = excluded.position,"
            // Regra R2: JSON com menos detalhe não substitui um com mais detalhe
            "   source_json = CASE WHEN excluded.detail_level >= cards.detail_level"
            "                      AND excluded.source_json IS NOT NULL"
            "                      THEN excluded.source_json ELSE cards.source_json END,"
            "   fetched_at = CASE WHEN excluded.detail_level >= cards.detail_level"
            "                     AND excluded.source_json IS NOT NULL"
            "                     THEN datetime('now') ELSE cards.fetched_at END,"
            "   detail_level = MAX(cards.detail_level, excluded.detail_level),"
            "   updated_at = datetime('now')"));
        for (const domain::Card &card : cards) {
            query.bindValue(QStringLiteral(":language"), set.language);
            query.bindValue(QStringLiteral(":id"), card.id);
            query.bindValue(QStringLiteral(":set_id"), set.id);
            query.bindValue(QStringLiteral(":local_id"), card.localId);
            query.bindValue(QStringLiteral(":name"), card.name);
            query.bindValue(QStringLiteral(":image_url"), nullIfEmpty(card.imageUrl));
            query.bindValue(QStringLiteral(":position"), card.position);
            query.bindValue(QStringLiteral(":source_json"), nullIfEmpty(card.sourceJson));
            query.bindValue(QStringLiteral(":detail_level"), card.sourceJson.isEmpty() ? 0 : card.detailLevel);
            query.bindValue(QStringLiteral(":has_json"), !card.sourceJson.isEmpty());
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

QHash<QString, int> CatalogRepository::cardCountsBySet(const QString &language) const
{
    QHash<QString, int> counts;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    query.prepare(QStringLiteral("SELECT set_id, COUNT(*) FROM cards WHERE language = :language GROUP BY set_id"));
    query.bindValue(QStringLiteral(":language"), language);
    if (!query.exec()) {
        fail(query.lastError().text());
        return counts;
    }
    while (query.next())
        counts.insert(query.value(0).toString(), query.value(1).toInt());
    return counts;
}

bool CatalogRepository::saveCardDetails(const QList<domain::Card> &cards)
{
    return inTransaction([&] {
        QSqlQuery query(m_db);
        query.prepare(QStringLiteral(
            "UPDATE cards SET"
            "   name = COALESCE(:name, name),"
            "   image_url = COALESCE(:image_url, image_url),"
            "   rarity = :rarity,"
            "   category = :category,"
            "   illustrator = :illustrator,"
            "   details_loaded = 1,"
            "   source_json = :source_json,"
            "   detail_level = :detail_level,"
            "   fetched_at = datetime('now'),"
            "   updated_at = datetime('now')"
            " WHERE language = :language AND id = :id"));
        for (const domain::Card &card : cards) {
            // "None" é como o TCGdex marca carta sem raridade
            const QString rarity = card.rarity == u"None" ? QString() : card.rarity;
            query.bindValue(QStringLiteral(":name"), nullIfEmpty(card.name));
            query.bindValue(QStringLiteral(":image_url"), nullIfEmpty(card.imageUrl));
            query.bindValue(QStringLiteral(":rarity"), nullIfEmpty(rarity));
            query.bindValue(QStringLiteral(":category"), nullIfEmpty(card.category));
            query.bindValue(QStringLiteral(":illustrator"), nullIfEmpty(card.illustrator));
            query.bindValue(QStringLiteral(":source_json"), nullIfEmpty(card.sourceJson));
            query.bindValue(QStringLiteral(":detail_level"), static_cast<int>(domain::DetailFull));
            query.bindValue(QStringLiteral(":language"), card.language);
            query.bindValue(QStringLiteral(":id"), card.id);
            if (!query.exec())
                return fail(query.lastError().text());
        }
        return true;
    });
}

bool CatalogRepository::saveSourceDocument(const QString &source, const QString &language, const QString &endpoint,
                                           const QString &key, const QByteArray &json)
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "INSERT INTO source_documents (source, language, endpoint, doc_key, json)"
        " VALUES (:source, :language, :endpoint, :doc_key, :json)"
        " ON CONFLICT(source, language, endpoint, doc_key) DO UPDATE SET"
        "   json = excluded.json, fetched_at = datetime('now')"));
    query.bindValue(QStringLiteral(":source"), source);
    query.bindValue(QStringLiteral(":language"), language);
    query.bindValue(QStringLiteral(":endpoint"), endpoint);
    // QString nula vira NULL no SQLite; a chave vazia precisa ser '' (NOT NULL)
    query.bindValue(QStringLiteral(":doc_key"), key.isNull() ? QStringLiteral("") : key);
    query.bindValue(QStringLiteral(":json"), QString::fromUtf8(json));
    return query.exec() || fail(query.lastError().text());
}

QByteArray CatalogRepository::sourceDocument(const QString &source, const QString &language,
                                             const QString &endpoint, const QString &key) const
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "SELECT json FROM source_documents"
        " WHERE source = :source AND language = :language AND endpoint = :endpoint AND doc_key = :doc_key"));
    query.bindValue(QStringLiteral(":source"), source);
    query.bindValue(QStringLiteral(":language"), language);
    query.bindValue(QStringLiteral(":endpoint"), endpoint);
    query.bindValue(QStringLiteral(":doc_key"), key.isNull() ? QStringLiteral("") : key);
    if (!query.exec() || !query.next())
        return {};
    return query.value(0).toString().toUtf8();
}

QDateTime CatalogRepository::sourceDocumentFetchedAt(const QString &source, const QString &language,
                                                     const QString &endpoint, const QString &key) const
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "SELECT fetched_at FROM source_documents"
        " WHERE source = :source AND language = :language AND endpoint = :endpoint AND doc_key = :doc_key"));
    query.bindValue(QStringLiteral(":source"), source);
    query.bindValue(QStringLiteral(":language"), language);
    query.bindValue(QStringLiteral(":endpoint"), endpoint);
    query.bindValue(QStringLiteral(":doc_key"), key.isNull() ? QStringLiteral("") : key);
    if (!query.exec() || !query.next())
        return {};
    // datetime('now') do SQLite: "aaaa-mm-dd hh:mm:ss" em UTC
    QDateTime when = QDateTime::fromString(query.value(0).toString(), QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    when.setTimeZone(QTimeZone::UTC);
    return when;
}

bool CatalogRepository::saveExtraCardImages(const QString &source, const QList<ExtraCardImage> &images)
{
    return inTransaction([&] {
        QSqlQuery query(m_db);
        query.prepare(QStringLiteral(
            "INSERT INTO extra_card_images (card_id, source, image_url, source_card_id)"
            " VALUES (:card_id, :source, :image_url, :source_card_id)"
            " ON CONFLICT(card_id) DO UPDATE SET"
            "   source = excluded.source, image_url = excluded.image_url,"
            "   source_card_id = excluded.source_card_id, fetched_at = datetime('now')"));
        for (const ExtraCardImage &image : images) {
            query.bindValue(QStringLiteral(":card_id"), image.cardId);
            query.bindValue(QStringLiteral(":source"), source);
            query.bindValue(QStringLiteral(":image_url"), image.imageUrl);
            query.bindValue(QStringLiteral(":source_card_id"), nullIfEmpty(image.sourceCardId));
            if (!query.exec())
                return fail(query.lastError().text());
        }
        return true;
    });
}

bool CatalogRepository::saveExtraSetImages(const QString &source, const QList<ExtraSetImage> &images)
{
    return inTransaction([&] {
        QSqlQuery query(m_db);
        query.prepare(QStringLiteral(
            "INSERT INTO extra_set_images (set_id, source, symbol_url, source_set_id)"
            " VALUES (:set_id, :source, :symbol_url, :source_set_id)"
            " ON CONFLICT(set_id) DO UPDATE SET"
            "   source = excluded.source, symbol_url = excluded.symbol_url,"
            "   source_set_id = excluded.source_set_id, fetched_at = datetime('now')"));
        for (const ExtraSetImage &image : images) {
            query.bindValue(QStringLiteral(":set_id"), image.setId);
            query.bindValue(QStringLiteral(":source"), source);
            query.bindValue(QStringLiteral(":symbol_url"), image.symbolUrl);
            query.bindValue(QStringLiteral(":source_set_id"), nullIfEmpty(image.sourceSetId));
            if (!query.exec())
                return fail(query.lastError().text());
        }
        return true;
    });
}

QList<domain::CardSet> CatalogRepository::setsWithoutSymbol(const QString &nameLanguage) const
{
    QList<domain::CardSet> sets;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    query.prepare(QStringLiteral(
        "SELECT s.id,"
        "       COALESCE(MAX(CASE WHEN s.language = :language THEN s.name END), MAX(s.name)),"
        "       MAX(s.serie_id),"
        "       COALESCE(MAX(CASE WHEN s.language = :language THEN s.release_date END), MAX(s.release_date))"
        " FROM card_sets s"
        " WHERE EXISTS (SELECT 1 FROM cards c WHERE c.set_id = s.id)"
        "   AND NOT EXISTS (SELECT 1 FROM extra_set_images e WHERE e.set_id = s.id)"
        "   AND s.id NOT IN (") + kUsableSymbolSetIds + QStringLiteral(")"
        " GROUP BY s.id"
        " ORDER BY s.id"));
    query.bindValue(QStringLiteral(":language"), nameLanguage);
    if (!query.exec()) {
        fail(query.lastError().text());
        return sets;
    }
    while (query.next()) {
        domain::CardSet set;
        set.id = query.value(0).toString();
        set.name = query.value(1).toString();
        set.serieId = query.value(2).toString();
        set.releaseDate = query.value(3).toString();
        sets << set;
    }
    return sets;
}

CatalogRepository::SourceStatistics CatalogRepository::sourceStatistics() const
{
    SourceStatistics stats;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    auto run = [&](const QString &sql, const std::function<void()> &row) {
        if (!query.exec(sql)) {
            fail(query.lastError().text());
            return;
        }
        while (query.next())
            row();
    };
    run(QStringLiteral("SELECT language, COUNT(*), MAX(fetched_at) FROM cards GROUP BY language"), [&] {
        const QString language = query.value(0).toString();
        stats.cardsByLanguage.insert(language, query.value(1).toInt());
        stats.lastFetchByLanguage.insert(language, query.value(2).toString());
    });
    run(QStringLiteral("SELECT language, COUNT(*), MAX(fetched_at) FROM card_sets GROUP BY language"), [&] {
        const QString language = query.value(0).toString();
        stats.setsByLanguage.insert(language, query.value(1).toInt());
        const QString last = query.value(2).toString();
        if (last > stats.lastFetchByLanguage.value(language))
            stats.lastFetchByLanguage.insert(language, last);
    });
    run(QStringLiteral("SELECT source, COUNT(*) FROM extra_card_images GROUP BY source"),
        [&] { stats.extraImagesBySource.insert(query.value(0).toString(), query.value(1).toInt()); });
    run(QStringLiteral("SELECT source, MAX(fetched_at) FROM source_documents GROUP BY source"),
        [&] { stats.lastDocumentBySource.insert(query.value(0).toString(), query.value(1).toString()); });
    return stats;
}

int CatalogRepository::countCardsWithoutAnyImage() const
{
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral(
            "SELECT COUNT(*) FROM (SELECT c.id FROM cards c"
            "  WHERE NOT EXISTS (SELECT 1 FROM extra_card_images e WHERE e.card_id = c.id)"
            "  GROUP BY c.id HAVING MAX(c.image_url IS NOT NULL) = 0)"))
        || !query.next()) {
        fail(query.lastError().text());
        return 0;
    }
    return query.value(0).toInt();
}

QList<domain::Card> CatalogRepository::cardsWithoutImage(const QString &setId, const QString &nameLanguage) const
{
    QList<domain::Card> cards;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    query.prepare(QStringLiteral(
        "SELECT c.id,"
        "       COALESCE(MAX(CASE WHEN c.language = :language THEN c.local_id END), MAX(c.local_id)),"
        "       COALESCE(MAX(CASE WHEN c.language = :language THEN c.name END), MAX(c.name))"
        " FROM cards c"
        " WHERE c.set_id = :set_id"
        "   AND NOT EXISTS (SELECT 1 FROM extra_card_images e WHERE e.card_id = c.id)"
        " GROUP BY c.id"
        " HAVING MAX(c.image_url IS NOT NULL) = 0"
        " ORDER BY MIN(c.position), c.id"));
    query.bindValue(QStringLiteral(":language"), nameLanguage);
    query.bindValue(QStringLiteral(":set_id"), setId);
    if (!query.exec()) {
        fail(query.lastError().text());
        return cards;
    }
    while (query.next()) {
        domain::Card card;
        card.id = query.value(0).toString();
        card.setId = setId;
        card.localId = query.value(1).toString();
        card.name = query.value(2).toString();
        cards << card;
    }
    return cards;
}

namespace {

QString placeholders(qsizetype count)
{
    QStringList marks;
    marks.reserve(count);
    for (qsizetype i = 0; i < count; ++i)
        marks << QStringLiteral("?");
    return marks.join(u',');
}

QString languageOrder(qsizetype count)
{
    QString sql = QStringLiteral("CASE c.language");
    for (qsizetype i = 0; i < count; ++i)
        sql += QStringLiteral(" WHEN ? THEN %1").arg(i);
    return sql + QStringLiteral(" ELSE %1 END").arg(count);
}

QString staleModifier(int staleDays)
{
    return QStringLiteral("-%1 days").arg(staleDays);
}

} // namespace

QList<domain::Card> CatalogRepository::cardsNeedingDetailFor(const QStringList &languages, const QStringList &ids,
                                                             int staleDays) const
{
    QList<domain::Card> cards;
    if (languages.isEmpty())
        return cards;

    QString sql = QStringLiteral(
        "SELECT c.language, c.id FROM cards c"
        " JOIN card_sets s ON s.language = c.language AND s.id = c.set_id"
        " WHERE c.language IN (%1)"
        "   AND (c.detail_level < %2 OR c.fetched_at IS NULL OR c.fetched_at < datetime('now', ?))")
        .arg(placeholders(languages.size()))
        .arg(static_cast<int>(domain::DetailFull));
    if (!ids.isEmpty())
        sql += QStringLiteral(" AND c.id IN (%1)").arg(placeholders(ids.size()));
    sql += QStringLiteral(" ORDER BY %1, s.position, c.position").arg(languageOrder(languages.size()));

    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    if (!query.prepare(sql)) {
        fail(query.lastError().text());
        return cards;
    }
    for (const QString &language : languages)
        query.addBindValue(language);
    query.addBindValue(staleModifier(staleDays));
    for (const QString &id : ids)
        query.addBindValue(id);
    for (const QString &language : languages)
        query.addBindValue(language);

    if (!query.exec()) {
        fail(query.lastError().text());
        return cards;
    }
    while (query.next()) {
        domain::Card card;
        card.language = query.value(0).toString();
        card.id = query.value(1).toString();
        cards << card;
    }
    return cards;
}

QList<domain::Card> CatalogRepository::cardsNeedingDetail(const QStringList &languages, int limit,
                                                          int staleDays) const
{
    QList<domain::Card> cards = cardsNeedingDetailFor(languages, {}, staleDays);
    if (limit > 0 && cards.size() > limit)
        cards.resize(limit);
    return cards;
}

int CatalogRepository::countCardsNeedingDetail(const QStringList &languages, int staleDays) const
{
    if (languages.isEmpty())
        return 0;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "SELECT COUNT(*) FROM cards c"
        " WHERE c.language IN (%1)"
        "   AND (c.detail_level < %2 OR c.fetched_at IS NULL OR c.fetched_at < datetime('now', ?))")
        .arg(placeholders(languages.size()))
        .arg(static_cast<int>(domain::DetailFull)));
    for (const QString &language : languages)
        query.addBindValue(language);
    query.addBindValue(staleModifier(staleDays));
    if (!query.exec() || !query.next()) {
        fail(query.lastError().text());
        return 0;
    }
    return query.value(0).toInt();
}

QString CatalogRepository::cardSourceJson(const QString &language, const QString &id) const
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("SELECT source_json FROM cards WHERE language = :language AND id = :id"));
    query.bindValue(QStringLiteral(":language"), language);
    query.bindValue(QStringLiteral(":id"), id);
    if (!query.exec() || !query.next())
        return {};
    return query.value(0).toString();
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
        "SELECT ds.language, ds.id, ds.name, ds.serie_id, ds.serie_name, ds.release_date, ds.logo_url, ")
        + kDisplaySymbol + QStringLiteral(", ds.card_count_total, ds.card_count_official, ds.position"
        " FROM ordered_set ds"
        " WHERE EXISTS (SELECT 1 FROM cards c JOIN prio p ON p.language = c.language WHERE c.set_id = ds.id)"
        " ORDER BY ") + kSetNewestFirst);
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

int CatalogRepository::fillMissingVariants(int limit)
{
    QList<std::pair<qint64, int>> computed;
    {
        QSqlQuery select(m_db);
        select.setForwardOnly(true);
        // Sem JSON: -1 (desconhecido), para a leitura nunca precisar dele
        select.prepare(QStringLiteral("SELECT rowid, source_json FROM cards WHERE variants IS NULL LIMIT ?"));
        select.addBindValue(limit);
        if (!select.exec()) {
            fail(select.lastError().text());
            return 0;
        }
        while (select.next())
            computed.append({select.value(0).toLongLong(),
                             domain::variantsFromJson(select.value(1).toString().toUtf8())});
    }
    if (computed.isEmpty())
        return 0;

    const bool saved = inTransaction([&] {
        QSqlQuery update(m_db);
        update.prepare(QStringLiteral("UPDATE cards SET variants = ? WHERE rowid = ?"));
        for (const auto &[rowid, variants] : std::as_const(computed)) {
            update.addBindValue(variants);
            update.addBindValue(rowid);
            if (!update.exec())
                return fail(update.lastError().text());
        }
        return true;
    });
    return saved ? int(computed.size()) : 0;
}

QList<domain::CatalogEntry> CatalogRepository::loadCatalog() const
{
    QList<domain::CatalogEntry> entries;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);

    // Um "?" por idioma só-básica; lista vazia vira NULL (IN (NULL) é falso)
    QStringList placeholders;
    for (qsizetype i = 0; i < m_normalOnlyLanguages.size(); ++i)
        placeholders << QStringLiteral("?");
    const QString normalOnly = placeholders.isEmpty() ? QStringLiteral("NULL") : placeholders.join(u',');

    // Uma linha por id de carta, do idioma de maior prioridade. A ordem dentro
    // da coleção segue o idioma mais completo (o último da lista).
    const bool prepared = prepareWithPriority(query, QStringLiteral(
        ", chosen AS ("
        // Só as colunas exibidas: o JSON de origem (centenas de MB) não entra
        // na ordenação da janela
        "   SELECT c.language, c.id, c.set_id, c.local_id, c.name, c.rarity, c.category, c.illustrator,"
        "          c.position, c.details_loaded, p.rank,"
        "          ROW_NUMBER() OVER by_rank AS rn,"
        // Posição para ordenar: a do idioma mais completo (o último da lista),
        // na mesma janela (uma ordenação só)
        "          LAST_VALUE(c.position) OVER (by_rank ROWS BETWEEN UNBOUNDED PRECEDING"
        "                                       AND UNBOUNDED FOLLOWING) AS order_position"
        "   FROM cards c JOIN prio p ON p.language = c.language"
        "   WINDOW by_rank AS (PARTITION BY c.id ORDER BY p.rank))"
        " SELECT ch.language, ch.id, ch.set_id, ch.local_id, ch.name,"
        // Imagem: idioma de maior prioridade que a tenha; depois a de outra
        // fonte (pokemontcg.io); por último a do pacote do Pocket (vxpack:)
        "        COALESCE((SELECT x.image_url FROM cards x JOIN prio p ON p.language = x.language"
        "                   WHERE x.id = ch.id AND x.image_url IS NOT NULL AND x.image_url NOT LIKE 'vxpack:%'"
        "                   ORDER BY p.rank LIMIT 1),"
        "                 (SELECT e.image_url FROM extra_card_images e WHERE e.card_id = ch.id),"
        "                 (SELECT x.image_url FROM cards x JOIN prio p ON p.language = x.language"
        "                   WHERE x.id = ch.id AND x.image_url LIKE 'vxpack:%'"
        "                   ORDER BY p.rank LIMIT 1)),"
        "        ch.rarity, ch.category, ch.illustrator, ch.position, ch.details_loaded,"
        "        ds.name, ds.card_count_official,"
        // Variantes: objeto "variants" do idioma preferido que o tenha. Se o
        // TCGdex gerou as variantes sozinho, um JSON enxuto com o necessário
        // para domain::variantsFromJson usar os preços do TCGplayer.
        // Só para cartas com acabamento ainda não calculado (coluna variants,
        // preenchida pelo atualizador); as demais usam o valor pronto (col. 15)
        "        CASE WHEN EXISTS (SELECT 1 FROM cards x JOIN prio p ON p.language = x.language"
        "                           WHERE x.id = ch.id AND x.variants IS NULL)"
        "        THEN COALESCE("
        "        (SELECT CASE WHEN json_extract(x.source_json, '$.variants_detailed[0].variantId') = 'generated'"
        "                THEN json_object("
        "                  'variants', json(json_extract(x.source_json, '$.variants')),"
        "                  'variants_detailed', (SELECT json_group_array(json_object('variantId',"
        "                                                json_extract(d.value, '$.variantId')))"
        "                                        FROM json_each(x.source_json, '$.variants_detailed') d),"
        "                  'pricing', json_object('tcgplayer',"
        "                                         json(json_extract(x.source_json, '$.pricing.tcgplayer'))))"
        "                ELSE json_extract(x.source_json, '$.variants') END"
        "           FROM cards x JOIN prio p ON p.language = x.language"
        "          WHERE x.id = ch.id AND x.source_json LIKE '%\"variants\"%'"
        "            AND CASE WHEN json_valid(x.source_json)"
        "                     THEN json_type(x.source_json, '$.variants') = 'object' ELSE 0 END"
        "          ORDER BY p.rank LIMIT 1),"
        // Scryfall (Magic): acabamentos em "finishes" (nonfoil, foil, etched)
        "        (SELECT json_object('finishes', json(json_extract(x.source_json, '$.finishes')))"
        "           FROM cards x JOIN prio p ON p.language = x.language"
        "          WHERE x.id = ch.id AND x.source_json LIKE '%\"finishes\"%'"
        "            AND CASE WHEN json_valid(x.source_json)"
        "                     THEN json_type(x.source_json, '$.finishes') = 'array' ELSE 0 END"
        "          ORDER BY p.rank LIMIT 1)) END,"
        "        EXISTS (SELECT 1 FROM cards x WHERE x.id = ch.id AND x.language IN (") + normalOnly + QStringLiteral(")),"
        "        (SELECT x.variants FROM cards x JOIN prio p ON p.language = x.language"
        "          WHERE x.id = ch.id AND x.variants > 0 ORDER BY p.rank LIMIT 1)"
        // Nomes nos outros idiomas (busca em português e inglês), um por linha
        "        ,(SELECT group_concat(n.name, char(10)) FROM"
        "           (SELECT DISTINCT x.name FROM cards x WHERE x.id = ch.id AND x.name <> ch.name) n)"
        " FROM chosen ch JOIN ordered_set ds ON ds.id = ch.set_id"
        " WHERE ch.rn = 1"
        " ORDER BY ") + kSetOrder + QStringLiteral(", ch.order_position, ch.id"));
    if (!prepared)
        return entries;
    for (const QString &language : m_normalOnlyLanguages)
        query.addBindValue(language);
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
        if (!query.value(13).isNull())
            entry.card.variants = domain::variantsFromJson(query.value(13).toString().toUtf8());
        else if (!query.value(15).isNull())
            entry.card.variants = query.value(15).toInt();
        if (entry.card.variants == domain::kVariantsUnknown && query.value(14).toBool())
            entry.card.variants = domain::VariantNormal;
        if (!query.value(16).isNull())
            entry.otherNames = query.value(16).toString().split(u'\n', Qt::SkipEmptyParts);
        entries << entry;
    }
    return entries;
}

} // namespace vx::storage
