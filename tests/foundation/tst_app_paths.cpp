#include "foundation/app_paths.h"
#include "foundation/libraries.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace vx::foundation;

namespace {

bool writeFile(const QString &path, const QByteArray &content)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

} // namespace

// Bibliotecas por jogo: pastas próprias e migração do layout antigo (só Pokémon)
class TestAppPaths : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_root = std::make_unique<QTemporaryDir>();
        QVERIFY(m_root->isValid());
        qputenv("APPDATA", QFile::encodeName(m_root->filePath(QStringLiteral("roaming"))));
        qputenv("LOCALAPPDATA", QFile::encodeName(m_root->filePath(QStringLiteral("local"))));
    }

    void cleanup() { m_root.reset(); }

    void libraryPathsAreSeparatedByGame()
    {
        const QString pokemonDb = legacyDatabasePath(QStringLiteral("pokemon"));
        const QString magicDb = legacyDatabasePath(QStringLiteral("magic"));
        QVERIFY(pokemonDb != magicDb);
        QVERIFY(pokemonDb.endsWith(QStringLiteral("/VxCardBinder/pokemon/collection.db")));
        QVERIFY(magicDb.endsWith(QStringLiteral("/VxCardBinder/magic/collection.db")));
        QVERIFY(imageLibraryDir(QStringLiteral("magic")).endsWith(QStringLiteral("/VxCardBinder/magic/library/images")));
        QVERIFY(QFileInfo(imageLibraryDir(QStringLiteral("magic"))).isDir());
    }

    void migratesLegacyLayoutIntoLibrary()
    {
        QVERIFY(writeFile(userDataDir() + QStringLiteral("/collection.db"), "db"));
        QVERIFY(writeFile(userDataDir() + QStringLiteral("/collection.db-wal"), "wal"));
        QVERIFY(writeFile(cacheDir() + QStringLiteral("/library/images/tcgdex/a.webp"), "img"));
        QVERIFY(writeFile(cacheDir() + QStringLiteral("/downloads/pocketdb/dist.zip"), "zip"));

        QString error;
        QVERIFY2(migrateLegacyLayout(QStringLiteral("pokemon"), &error), qPrintable(error));

        QCOMPARE(readFile(legacyDatabasePath(QStringLiteral("pokemon"))), QByteArray("db"));
        QCOMPARE(readFile(legacyDatabasePath(QStringLiteral("pokemon")) + QStringLiteral("-wal")), QByteArray("wal"));
        QCOMPARE(readFile(imageLibraryDir(QStringLiteral("pokemon")) + QStringLiteral("/tcgdex/a.webp")),
                 QByteArray("img"));
        QCOMPARE(readFile(libraryCacheDir(QStringLiteral("pokemon")) + QStringLiteral("/downloads/pocketdb/dist.zip")),
                 QByteArray("zip"));
        QVERIFY(!QFileInfo::exists(userDataDir() + QStringLiteral("/collection.db")));
        QVERIFY(!QFileInfo::exists(cacheDir() + QStringLiteral("/library")));
        QVERIFY(!QFileInfo::exists(cacheDir() + QStringLiteral("/downloads")));
    }

    void migrationNeverOverwritesLibraryData()
    {
        QVERIFY(writeFile(userDataDir() + QStringLiteral("/collection.db"), "old"));
        QVERIFY(writeFile(userDataDir() + QStringLiteral("/pokemon/collection.db"), "new"));

        QVERIFY(migrateLegacyLayout(QStringLiteral("pokemon")));
        QCOMPARE(readFile(legacyDatabasePath(QStringLiteral("pokemon"))), QByteArray("new"));
        QCOMPARE(readFile(userDataDir() + QStringLiteral("/collection.db")), QByteArray("old"));
    }

    void migrationWithoutLegacyDataIsNoOp()
    {
        QVERIFY(migrateLegacyLayout(QStringLiteral("pokemon")));
        QVERIFY(!QFileInfo::exists(userDataDir() + QStringLiteral("/pokemon/collection.db")));
    }

    void unknownLibraryFallsBackToFirst()
    {
        QCOMPARE(libraryOrDefault(QStringLiteral("magic")).id, QStringLiteral("magic"));
        QCOMPARE(libraryOrDefault(QStringLiteral("yugioh")).id, libraries().first().id);
        QCOMPARE(libraryOrDefault(QString()).id, QStringLiteral("pokemon"));
    }

private:
    std::unique_ptr<QTemporaryDir> m_root;
};

QTEST_GUILESS_MAIN(TestAppPaths)
#include "tst_app_paths.moc"
