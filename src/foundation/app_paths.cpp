#include "foundation/app_paths.h"

#include <QDir>
#include <QStandardPaths>

namespace vx::foundation {

namespace {

const QString kAppFolder = QStringLiteral("VxCardBinder");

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

} // namespace

QString userDataDir()
{
    return ensureDir(baseDir("APPDATA", QStandardPaths::GenericConfigLocation) + u'/' + kAppFolder);
}

QString cacheDir()
{
    return ensureDir(baseDir("LOCALAPPDATA", QStandardPaths::GenericCacheLocation) + u'/' + kAppFolder);
}

QString databaseFilePath()
{
    return userDataDir() + QStringLiteral("/collection.db");
}

QString imageCacheDir()
{
    // Não cria a pasta: ela só existe em instalações antigas, para migração
    return QDir::cleanPath(cacheDir() + QStringLiteral("/images"));
}

QString imageLibraryDir()
{
    return ensureDir(cacheDir() + QStringLiteral("/library/images"));
}

QString crashLogDir()
{
    return ensureDir(cacheDir() + QStringLiteral("/crashes"));
}

} // namespace vx::foundation
