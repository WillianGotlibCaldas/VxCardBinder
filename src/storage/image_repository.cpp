#include "storage/image_repository.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QTimeZone>
#include <QVariant>

namespace vx::storage {

ImageRepository::ImageRepository(QSqlDatabase db)
    : m_db(std::move(db))
{
}

bool ImageRepository::upsert(const ImageRecord &record)
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "INSERT INTO images (source_url, quality, owner_type, language, owner_id, file_path, bytes, status)"
        " VALUES (:source_url, :quality, :owner_type, :language, :owner_id, :file_path, :bytes, :status)"
        " ON CONFLICT(source_url, quality) DO UPDATE SET"
        "   owner_type = excluded.owner_type, language = excluded.language, owner_id = excluded.owner_id,"
        "   file_path = excluded.file_path, bytes = excluded.bytes, status = excluded.status,"
        "   fetched_at = datetime('now')"));
    query.bindValue(QStringLiteral(":source_url"), record.sourceUrl);
    query.bindValue(QStringLiteral(":quality"), record.quality);
    query.bindValue(QStringLiteral(":owner_type"), record.ownerType);
    query.bindValue(QStringLiteral(":language"), record.language);
    query.bindValue(QStringLiteral(":owner_id"), record.ownerId);
    query.bindValue(QStringLiteral(":file_path"), record.filePath);
    query.bindValue(QStringLiteral(":bytes"), record.bytes);
    query.bindValue(QStringLiteral(":status"), record.status);
    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    return true;
}

QHash<QString, int> ImageRepository::countCardImagesBySource() const
{
    QHash<QString, int> counts;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    if (!query.exec(QStringLiteral(
            "SELECT substr(file_path, 1, instr(file_path, '/') - 1), language, COUNT(*) FROM images"
            " WHERE status = 'ok' AND owner_type = 'card' AND quality = 'low'"
            " GROUP BY 1, 2"))) {
        m_lastError = query.lastError().text();
        return counts;
    }
    while (query.next()) {
        const QString key = query.value(0).toString() + u'/' + query.value(1).toString();
        counts[key] += query.value(2).toInt();
    }
    return counts;
}

QList<ImageRecord> ImageRepository::loadAll() const
{
    QList<ImageRecord> records;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    if (!query.exec(QStringLiteral(
            "SELECT source_url, quality, owner_type, language, owner_id, file_path, bytes, status, fetched_at"
            " FROM images"))) {
        m_lastError = query.lastError().text();
        return records;
    }
    while (query.next()) {
        ImageRecord record;
        record.sourceUrl = query.value(0).toString();
        record.quality = query.value(1).toString();
        record.ownerType = query.value(2).toString();
        record.language = query.value(3).toString();
        record.ownerId = query.value(4).toString();
        record.filePath = query.value(5).toString();
        record.bytes = query.value(6).toLongLong();
        record.status = query.value(7).toString();
        record.fetchedAt = QDateTime::fromString(query.value(8).toString(), QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        record.fetchedAt.setTimeZone(QTimeZone::UTC);
        records << record;
    }
    return records;
}

} // namespace vx::storage
