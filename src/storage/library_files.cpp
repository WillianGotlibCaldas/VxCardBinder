#include "storage/library_files.h"

#include "domain/catalog.h"
#include "storage/database.h"
#include "storage/source_data.h"

#include <QAtomicInt>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QLoggingCategory>
#include <QSqlError>
#include <QSqlQuery>

Q_LOGGING_CATEGORY(lcLibraryFiles, "vx.library.files")

namespace vx::storage {

namespace {

void setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
}

QString uniqueName(const QString &prefix)
{
    static QAtomicInt counter;
    return prefix + QString::number(counter.fetchAndAddRelaxed(1));
}

// Arquivo SQLite com os auxiliares do modo WAL
void removeDatabaseFiles(const QString &path)
{
    for (const QString &suffix : {QString(), QStringLiteral("-wal"), QStringLiteral("-shm"), QStringLiteral("-journal")})
        QFile::remove(path + suffix);
}

bool replaceDatabaseFile(const QString &from, const QString &to, QString *error)
{
    removeDatabaseFiles(to);
    if (QFileInfo::exists(to) || !QFile::rename(from, to)) {
        setError(error, QStringLiteral("Não foi possível gravar %1.").arg(QDir::toNativeSeparators(to)));
        return false;
    }
    return true;
}

bool exec(QSqlQuery &query, const QString &sql, QString *error)
{
    if (query.exec(sql))
        return true;
    setError(error, query.lastError().text());
    return false;
}

// Catálogo trocado pela semente: cópia num arquivo temporário e troca de nome
bool installSeed(const QString &seedPath, const QString &catalogPath, QString *error)
{
    const QString temporary = catalogPath + QStringLiteral(".tmp");
    removeDatabaseFiles(temporary);
    if (!QFile::copy(seedPath, temporary)) {
        setError(error, QStringLiteral("Não foi possível copiar o catálogo do instalador."));
        return false;
    }
    // A cópia herda o "somente leitura" da pasta do programa
    QFile::setPermissions(temporary, QFile::permissions(temporary) | QFileDevice::WriteOwner);
    return replaceDatabaseFile(temporary, catalogPath, error);
}

// Coleção e decks do arquivo antigo para um user.db novo
bool copyUserData(const QString &legacyPath, const QString &userPath, QString *error)
{
    const QString temporary = userPath + QStringLiteral(".tmp");
    removeDatabaseFiles(temporary);
    {
        Database database(uniqueName(QStringLiteral("vx_split_user_")));
        if (!database.open(QStringLiteral(":memory:"), temporary, error))
            return false;
        QSqlDatabase db = database.connection();
        QSqlQuery query(db);
        query.prepare(QStringLiteral("ATTACH DATABASE ? AS legacy"));
        query.addBindValue(legacyPath);
        if (!query.exec()) {
            setError(error, query.lastError().text());
            return false;
        }
        db.transaction();
        const bool copied =
            exec(query, QStringLiteral(
                     "INSERT INTO userdata.owned_cards (card_id, variant, quantity, updated_at)"
                     " SELECT card_id, variant, quantity, updated_at FROM legacy.owned_cards"), error)
            && exec(query, QStringLiteral(
                     "INSERT INTO userdata.decks (id, name, cover_card_id, created_at, updated_at,"
                     "                            favorite, format, color1, color2)"
                     " SELECT id, name, cover_card_id, created_at, updated_at, favorite, format, color1, color2"
                     " FROM legacy.decks"), error)
            && exec(query, QStringLiteral(
                     "INSERT INTO userdata.deck_cards (deck_id, card_id, variant, quantity, position)"
                     " SELECT deck_id, card_id, variant, quantity, position FROM legacy.deck_cards"), error);
        if (!copied || !db.commit()) {
            if (copied)
                setError(error, db.lastError().text());
            db.rollback();
            return false;
        }
        query.finish();
        QSqlQuery(db).exec(QStringLiteral("DETACH DATABASE legacy"));
    }
    return replaceDatabaseFile(temporary, userPath, error);
}

// JSON de origem do arquivo antigo (texto) para source_data (enxuto e
// comprimido). Em cards, também os acabamentos ainda não calculados.
bool packLegacyJson(QSqlDatabase db, const QString &table, QString *error)
{
    const bool isCards = table == u"cards";
    QSqlQuery select(db);
    select.setForwardOnly(true);
    if (!select.exec(QStringLiteral("SELECT language, id, source_json%1 FROM legacy.%2 WHERE source_json IS NOT NULL")
                         .arg(isCards ? QStringLiteral(", variants") : QString(), table))) {
        setError(error, select.lastError().text());
        return false;
    }
    QSqlQuery update(db);
    update.prepare(isCards
                       ? QStringLiteral("UPDATE main.cards SET source_data = ?, variants = ?"
                                        " WHERE language = ? AND id = ?")
                       : QStringLiteral("UPDATE main.card_sets SET source_data = ? WHERE language = ? AND id = ?"));
    while (select.next()) {
        const QString json = select.value(2).toString();
        const QByteArray slim = slimSourceJson(json.toUtf8());
        update.addBindValue(qCompress(slim, 9));
        if (isCards) {
            const QVariant stored = select.value(3);
            update.addBindValue(stored.isNull() ? domain::variantsFromJson(slim) : stored.toInt());
        }
        update.addBindValue(select.value(0));
        update.addBindValue(select.value(1));
        if (!update.exec()) {
            setError(error, update.lastError().text());
            return false;
        }
    }
    return true;
}

bool fileExists(const QString &path)
{
    return !path.isEmpty() && QFileInfo::exists(path);
}

// user.db sem nenhuma carta da coleção nem deck (ou sem as tabelas)
bool userDataIsEmpty(const QString &userPath)
{
    const QString name = uniqueName(QStringLiteral("vx_user_check_"));
    bool empty = true;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        db.setDatabaseName(userPath);
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=5000"));
        if (db.open()) {
            QSqlQuery query(db);
            if (query.exec(QStringLiteral("SELECT EXISTS (SELECT 1 FROM owned_cards) OR EXISTS (SELECT 1 FROM decks)"))
                && query.next())
                empty = !query.value(0).toBool();
            query.finish();
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(name);
    return empty;
}

} // namespace

QString seedBuiltAt(const QString &catalogPath)
{
    if (!fileExists(catalogPath))
        return {};
    const QString name = uniqueName(QStringLiteral("vx_seed_info_"));
    QString value;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        db.setDatabaseName(catalogPath);
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=5000"));
        if (db.open()) {
            QSqlQuery query(db);
            // Catálogo sem a tabela (anterior à semente): vazio
            if (query.exec(QStringLiteral("SELECT value FROM catalog_info WHERE key = 'seed_built_at'")) && query.next())
                value = query.value(0).toString();
            query.finish();
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(name);
    return value;
}

bool convertLegacyCatalog(const QString &legacyPath, const QString &catalogPath, QString *error)
{
    const QString temporary = catalogPath + QStringLiteral(".tmp");
    removeDatabaseFiles(temporary);
    {
        Database database(uniqueName(QStringLiteral("vx_split_catalog_")));
        if (!database.open(temporary, QStringLiteral(":memory:"), error))
            return false;
        QSqlDatabase db = database.connection();
        QSqlQuery query(db);
        query.prepare(QStringLiteral("ATTACH DATABASE ? AS legacy"));
        query.addBindValue(legacyPath);
        if (!query.exec()) {
            setError(error, query.lastError().text());
            return false;
        }

        db.transaction();
        const bool copied =
            exec(query, QStringLiteral(
                     "INSERT INTO main.card_sets (language, id, name, serie_id, serie_name, release_date, logo_url,"
                     "       symbol_url, card_count_total, card_count_official, cards_synced_total, position,"
                     "       updated_at, fetched_at, detail_level)"
                     " SELECT language, id, name, serie_id, serie_name, release_date, logo_url,"
                     "       symbol_url, card_count_total, card_count_official, cards_synced_total, position,"
                     "       updated_at, fetched_at, detail_level"
                     " FROM legacy.card_sets"), error)
            && exec(query, QStringLiteral(
                     "INSERT INTO main.cards (language, id, set_id, local_id, name, image_url, rarity, category,"
                     "       illustrator, position, details_loaded, updated_at, fetched_at, detail_level, variants)"
                     " SELECT language, id, set_id, local_id, name, image_url, rarity, category,"
                     "       illustrator, position, details_loaded, updated_at, fetched_at, detail_level,"
                     "       COALESCE(variants, -1)"
                     " FROM legacy.cards"), error)
            && exec(query, QStringLiteral(
                     "INSERT INTO main.source_documents (source, language, endpoint, doc_key, json, fetched_at)"
                     " SELECT source, language, endpoint, doc_key, json, fetched_at FROM legacy.source_documents"),
                    error)
            && exec(query, QStringLiteral(
                     "INSERT INTO main.images (source_url, quality, owner_type, language, owner_id, file_path,"
                     "       bytes, status, fetched_at)"
                     " SELECT source_url, quality, owner_type, language, owner_id, file_path,"
                     "       bytes, status, fetched_at FROM legacy.images"), error)
            && exec(query, QStringLiteral(
                     "INSERT INTO main.extra_card_images (card_id, source, image_url, source_card_id, fetched_at)"
                     " SELECT card_id, source, image_url, source_card_id, fetched_at FROM legacy.extra_card_images"),
                    error)
            && exec(query, QStringLiteral(
                     "INSERT INTO main.extra_set_images (set_id, source, symbol_url, source_set_id, fetched_at)"
                     " SELECT set_id, source, symbol_url, source_set_id, fetched_at FROM legacy.extra_set_images"),
                    error)
            && packLegacyJson(db, QStringLiteral("card_sets"), error)
            && packLegacyJson(db, QStringLiteral("cards"), error);
        query.finish();
        if (!copied || !db.commit()) {
            if (copied)
                setError(error, db.lastError().text());
            db.rollback();
            return false;
        }
        QSqlQuery(db).exec(QStringLiteral("DETACH DATABASE legacy"));
    }
    return replaceDatabaseFile(temporary, catalogPath, error);
}

bool prepareLibraryFiles(const LibraryFiles &files, QString *error)
{
    QDir().mkpath(QFileInfo(files.catalog).absolutePath());
    QDir().mkpath(QFileInfo(files.user).absolutePath());

    // Dois processos (janela e atualizador) nunca preparam ao mesmo tempo
    QLockFile lock(files.user + QStringLiteral(".lock"));
    if (!lock.tryLock(120'000)) {
        setError(error, QStringLiteral("A biblioteca está sendo preparada por outro processo."));
        return false;
    }

    const bool hasSeed = fileExists(files.seedCatalog);

    // 1. Arquivo único das versões até a 1.1.0
    if (fileExists(files.legacy)) {
        qCInfo(lcLibraryFiles) << "Separando" << files.legacy;
        if (!Database::migrateLegacy(files.legacy, error))
            return false;
        // user.db vazio (criado por uma abertura anterior à separação) não
        // impede a cópia: a coleção e os decks estão no arquivo antigo
        if ((!QFileInfo::exists(files.user) || userDataIsEmpty(files.user))
            && !copyUserData(files.legacy, files.user, error))
            return false;
        if (!QFileInfo::exists(files.catalog)) {
            const bool ok = hasSeed ? installSeed(files.seedCatalog, files.catalog, error)
                                    : convertLegacyCatalog(files.legacy, files.catalog, error);
            if (!ok)
                return false;
        }
        // Coleção e decks já estão em user.db e o catálogo em catalog.db
        removeDatabaseFiles(files.legacy);
    }

    // 2. Catálogo a partir da semente do instalador
    if (!hasSeed)
        return true;
    if (!QFileInfo::exists(files.catalog))
        return installSeed(files.seedCatalog, files.catalog, error);

    const QString seedDate = seedBuiltAt(files.seedCatalog);
    if (!seedDate.isEmpty() && seedDate > seedBuiltAt(files.catalog)) {
        QString replaceError;
        if (installSeed(files.seedCatalog, files.catalog, &replaceError))
            qCInfo(lcLibraryFiles) << "Catálogo renovado pela semente de" << seedDate;
        else
            qCWarning(lcLibraryFiles) << "Semente nova não instalada:" << replaceError;
    }
    return true;
}

} // namespace vx::storage
