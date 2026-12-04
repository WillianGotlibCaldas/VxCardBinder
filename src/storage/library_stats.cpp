#include "storage/library_stats.h"

#include <QAtomicInt>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariant>

namespace vx::storage {

namespace {

// Primeira coluna da primeira linha; consulta que falha (tabela ausente) vale 0
int scalar(const QSqlDatabase &db, const QString &sql)
{
    QSqlQuery query(db);
    if (!query.exec(sql) || !query.next())
        return 0;
    return query.value(0).toInt();
}

} // namespace

LibraryStats readLibraryStats(const QString &filePath)
{
    LibraryStats stats;
    if (!QFileInfo::exists(filePath))
        return stats;

    // Nome único: pode haver outra leitura (ou a sessão da biblioteca) aberta
    static QAtomicInt counter;
    const QString name = QStringLiteral("vx_stats_%1").arg(counter.fetchAndAddRelaxed(1));
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        db.setDatabaseName(filePath);
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=2000"));
        if (db.open()) {
            stats.exists = true;
            stats.decks = scalar(db, QStringLiteral("SELECT COUNT(*) FROM decks"));
            stats.ownedCopies = scalar(db, QStringLiteral("SELECT COALESCE(SUM(quantity), 0) FROM owned_cards"));
            stats.ownedCards = scalar(db, QStringLiteral("SELECT COUNT(DISTINCT card_id) FROM owned_cards"));
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(name);
    return stats;
}

} // namespace vx::storage
