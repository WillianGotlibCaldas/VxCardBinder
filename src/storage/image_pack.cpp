#include "storage/image_pack.h"

#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUrl>
#include <QVariant>

namespace vx::storage {

namespace {

// Linhas gravadas por transação na escrita
constexpr int kBatchSize = 500;

void setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
}

} // namespace

ImagePack::ImagePack(QString connectionName)
    : m_connectionName(std::move(connectionName))
{
}

ImagePack::~ImagePack()
{
    if (!QSqlDatabase::contains(m_connectionName))
        return;
    {
        QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
        db.close();
    }
    QSqlDatabase::removeDatabase(m_connectionName);
}

bool ImagePack::open(const QString &path)
{
    if (path.isEmpty() || !QFileInfo::exists(path))
        return false;
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    // immutable: arquivo da pasta do programa, nunca alterado com o programa
    // aberto; o SQLite não tenta travar nem criar arquivos ao lado
    QUrl uri = QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath());
    uri.setQuery(QStringLiteral("immutable=1"));
    db.setDatabaseName(uri.toString(QUrl::FullyEncoded));
    db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY;QSQLITE_OPEN_URI"));
    m_open = db.open();
    return m_open;
}

QByteArray ImagePack::read(const QString &baseUrl, const QString &quality) const
{
    if (!m_open || baseUrl.isEmpty())
        return {};
    QSqlQuery query(QSqlDatabase::database(m_connectionName, false));
    query.prepare(QStringLiteral("SELECT data FROM images WHERE source_url = ? AND quality = ?"));
    query.addBindValue(baseUrl);
    query.addBindValue(quality);
    if (!query.exec() || !query.next())
        return {};
    return query.value(0).toByteArray();
}

bool ImagePack::contains(const QString &baseUrl, const QString &quality) const
{
    if (!m_open || baseUrl.isEmpty())
        return false;
    QSqlQuery query(QSqlDatabase::database(m_connectionName, false));
    query.prepare(QStringLiteral("SELECT 1 FROM images WHERE source_url = ? AND quality = ?"));
    query.addBindValue(baseUrl);
    query.addBindValue(quality);
    return query.exec() && query.next();
}

ImagePackWriter::ImagePackWriter(QString connectionName)
    : m_connectionName(std::move(connectionName))
{
}

ImagePackWriter::~ImagePackWriter()
{
    if (!QSqlDatabase::contains(m_connectionName))
        return;
    {
        QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
        if (m_pending > 0)
            db.commit();
        db.close();
    }
    QSqlDatabase::removeDatabase(m_connectionName);
}

bool ImagePackWriter::open(const QString &path, QString *error)
{
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    db.setDatabaseName(path);
    if (!db.open()) {
        setError(error, db.lastError().text());
        return false;
    }
    QSqlQuery query(db);
    const bool created =
        query.exec(QStringLiteral("PRAGMA journal_mode = WAL"))
        && query.exec(QStringLiteral(
            "CREATE TABLE IF NOT EXISTS images ("
            "    source_url TEXT NOT NULL," // URL base, sem qualidade/extensão (regra R4)
            "    quality    TEXT NOT NULL," // "low", "logo", "symbol"
            "    data       BLOB NOT NULL," // WebP (cartas), PNG ou SVG
            "    PRIMARY KEY (source_url, quality))"))
        && query.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS pack_info (key TEXT NOT NULL PRIMARY KEY, value TEXT)"));
    if (!created) {
        setError(error, query.lastError().text());
        return false;
    }
    return true;
}

bool ImagePackWriter::contains(const QString &baseUrl, const QString &quality) const
{
    QSqlQuery query(QSqlDatabase::database(m_connectionName, false));
    query.prepare(QStringLiteral("SELECT 1 FROM images WHERE source_url = ? AND quality = ?"));
    query.addBindValue(baseUrl);
    query.addBindValue(quality);
    return query.exec() && query.next();
}

bool ImagePackWriter::add(const QString &baseUrl, const QString &quality, const QByteArray &data, QString *error)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (m_pending == 0)
        db.transaction();
    QSqlQuery query(db);
    // Upsert, não REPLACE: a linha mantém o rowid, e entries() não a lê de novo
    query.prepare(QStringLiteral("INSERT INTO images (source_url, quality, data) VALUES (?, ?, ?) "
                                 "ON CONFLICT (source_url, quality) DO UPDATE SET data = excluded.data"));
    query.addBindValue(baseUrl);
    query.addBindValue(quality);
    query.addBindValue(data);
    if (!query.exec()) {
        setError(error, query.lastError().text());
        return false;
    }
    if (++m_pending >= kBatchSize) {
        m_pending = 0;
        if (!db.commit()) {
            setError(error, db.lastError().text());
            return false;
        }
    }
    return true;
}

QString ImagePackWriter::info(const QString &key) const
{
    QSqlQuery query(QSqlDatabase::database(m_connectionName, false));
    query.prepare(QStringLiteral("SELECT value FROM pack_info WHERE key = ?"));
    query.addBindValue(key);
    return query.exec() && query.next() ? query.value(0).toString() : QString();
}

bool ImagePackWriter::setInfo(const QString &key, const QString &value, QString *error)
{
    QSqlQuery query(QSqlDatabase::database(m_connectionName, false));
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO pack_info (key, value) VALUES (?, ?)"));
    query.addBindValue(key);
    query.addBindValue(value);
    if (!query.exec()) {
        setError(error, query.lastError().text());
        return false;
    }
    return true;
}

QList<ImagePackWriter::Entry> ImagePackWriter::entries(const QString &quality, qint64 *afterRow, int limit) const
{
    QList<Entry> result;
    QSqlQuery query(QSqlDatabase::database(m_connectionName, false));
    query.prepare(QStringLiteral(
        "SELECT rowid, source_url, quality, data FROM images WHERE quality = ? AND rowid > ? ORDER BY rowid LIMIT ?"));
    query.addBindValue(quality);
    query.addBindValue(*afterRow);
    query.addBindValue(limit);
    if (!query.exec())
        return result;
    while (query.next()) {
        *afterRow = query.value(0).toLongLong();
        result.append({query.value(1).toString(), query.value(2).toString(), query.value(3).toByteArray()});
    }
    return result;
}

bool ImagePackWriter::finish(const QString &builtAt, QString *error)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (m_pending > 0) {
        m_pending = 0;
        db.commit();
    }
    QSqlQuery query(db);
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO pack_info (key, value) VALUES ('built_at', ?)"));
    query.addBindValue(builtAt);
    // Sem WAL: o arquivo é lido numa pasta somente leitura
    const bool ok = query.exec() && query.exec(QStringLiteral("PRAGMA journal_mode = DELETE"))
                    && query.exec(QStringLiteral("VACUUM"));
    if (!ok)
        setError(error, query.lastError().text());
    return ok;
}

int ImagePackWriter::count() const
{
    QSqlQuery query(QSqlDatabase::database(m_connectionName, false));
    return query.exec(QStringLiteral("SELECT COUNT(*) FROM images")) && query.next() ? query.value(0).toInt() : 0;
}

qint64 ImagePackWriter::totalBytes() const
{
    QSqlQuery query(QSqlDatabase::database(m_connectionName, false));
    return query.exec(QStringLiteral("SELECT COALESCE(SUM(LENGTH(data)), 0) FROM images")) && query.next()
               ? query.value(0).toLongLong()
               : 0;
}

} // namespace vx::storage
