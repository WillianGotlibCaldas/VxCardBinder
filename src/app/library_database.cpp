#include "library_database.h"

#include "foundation/app_paths.h"
#include "storage/database.h"

#include <QFileInfo>

vx::storage::LibraryFiles libraryFiles(const QString &libraryId)
{
    vx::storage::LibraryFiles files;
    files.catalog = vx::foundation::catalogDatabasePath(libraryId);
    files.user = vx::foundation::userDatabasePath(libraryId);
    files.legacy = vx::foundation::legacyDatabasePath(libraryId);
    files.seedCatalog = vx::foundation::seedCatalogPath(libraryId);
    return files;
}

bool prepareLibrary(const QString &libraryId, QString *error)
{
    return vx::storage::prepareLibraryFiles(libraryFiles(libraryId), error);
}

bool openLibraryDatabase(vx::storage::Database &database, const QString &libraryId, QString *error)
{
    const vx::storage::LibraryFiles files = libraryFiles(libraryId);
    return database.open(files.catalog, files.user, error);
}

QString userDataFile(const QString &libraryId)
{
    const vx::storage::LibraryFiles files = libraryFiles(libraryId);
    return QFileInfo::exists(files.user) ? files.user : files.legacy;
}
