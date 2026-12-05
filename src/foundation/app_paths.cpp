#include "foundation/app_paths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QStringList>

namespace vx::foundation {

namespace {

const QString kAppFolder = QStringLiteral("VxCardBinder");
const QString kDatabaseName = QStringLiteral("collection.db");

QString ensureDir(const QString &path)
{
    QDir().mkpath(path);
    return QDir::cleanPath(path);
}

// Lê a variável de ambiente; se faltar, usa o local padrão do Qt.
QString baseDir(const char *envVar, QStandardPaths::StandardLocation fallback)
{
    const QString fromEnv = qEnvironmentVariable(envVar);
    if (!fromEnv.isEmpty())
        return fromEnv;
    return QStandardPaths::writableLocation(fallback);
}

// Move from -> to quando from existe e to ainda não. Item ausente ou já
// migrado não é erro; só a troca de nome que falha entra em failures.
void moveIfPresent(const QString &from, const QString &to, QStringList *failures)
{
    if (!QFileInfo::exists(from) || QFileInfo::exists(to))
        return;
    QDir().mkpath(QFileInfo(to).absolutePath());
    if (!QDir().rename(from, to))
        failures->append(QDir::toNativeSeparators(from));
}

} // namespace

QString userDataDir()
{
    return ensureDir(baseDir("APPDATA", QStandardPaths::GenericConfigLocation) + u'/' + kAppFolder);
}

QString cacheDir()
{
    return ensureDir(baseDir("LOCALAPPDATA", QStandardPaths::GenericCacheLocation) + u'/' + kAppFolder);
}

QString imageCacheDir()
{
    // Não cria a pasta: ela só existe em instalações antigas, para migração
    return QDir::cleanPath(cacheDir() + QStringLiteral("/images"));
}

QString crashLogDir()
{
    return ensureDir(cacheDir() + QStringLiteral("/crashes"));
}

QString libraryDataDir(const QString &libraryId)
{
    return ensureDir(userDataDir() + u'/' + libraryId);
}

QString libraryCacheDir(const QString &libraryId)
{
    return ensureDir(cacheDir() + u'/' + libraryId);
}

QString userDatabasePath(const QString &libraryId)
{
    return libraryDataDir(libraryId) + QStringLiteral("/user.db");
}

QString catalogDatabasePath(const QString &libraryId)
{
    return libraryCacheDir(libraryId) + QStringLiteral("/catalog.db");
}

QString legacyDatabasePath(const QString &libraryId)
{
    return libraryDataDir(libraryId) + u'/' + kDatabaseName;
}

QString seedDir(const QString &libraryId)
{
    QString base = qEnvironmentVariable("VXCARDBINDER_SEED_DIR");
    if (base.isEmpty())
        base = QCoreApplication::applicationDirPath() + QStringLiteral("/seed");
    return QDir::cleanPath(base + u'/' + libraryId);
}

QString seedCatalogPath(const QString &libraryId)
{
    return seedDir(libraryId) + QStringLiteral("/catalog.db");
}

QString seedImagePackPath(const QString &libraryId)
{
    return seedDir(libraryId) + QStringLiteral("/images.pack");
}

QString imageLibraryDir(const QString &libraryId)
{
    return ensureDir(libraryCacheDir(libraryId) + QStringLiteral("/library/images"));
}

bool migrateLegacyLayout(const QString &libraryId, QString *error)
{
    const QString oldData = userDataDir();
    const QString oldCache = cacheDir();
    // Sem ensureDir aqui: imageLibraryDir() criaria library\images antes da troca de nome
    const QString newData = oldData + u'/' + libraryId;
    const QString newCache = oldCache + u'/' + libraryId;

    QStringList failures;
    // O banco só é movido junto com seus arquivos auxiliares do SQLite
    const QString oldDb = oldData + u'/' + kDatabaseName;
    const QString newDb = newData + u'/' + kDatabaseName;
    if (QFileInfo::exists(oldDb) && !QFileInfo::exists(newDb)) {
        for (const QString &suffix : {QStringLiteral("-wal"), QStringLiteral("-shm"), QStringLiteral("-journal")})
            moveIfPresent(oldDb + suffix, newDb + suffix, &failures);
        moveIfPresent(oldDb, newDb, &failures);
    }
    moveIfPresent(oldCache + QStringLiteral("/library"), newCache + QStringLiteral("/library"), &failures);
    moveIfPresent(oldCache + QStringLiteral("/downloads"), newCache + QStringLiteral("/downloads"), &failures);

    if (!failures.isEmpty() && error)
        *error = QStringLiteral("Não foi possível mover para a pasta da biblioteca: %1")
                     .arg(failures.join(QStringLiteral(", ")));
    return failures.isEmpty();
}

} // namespace vx::foundation
