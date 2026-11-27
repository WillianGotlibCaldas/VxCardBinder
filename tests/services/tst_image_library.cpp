#include "services/image_library.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using vx::services::ImageLibrary;

// Regras de caminho e URL da biblioteca de imagens (regra R4)
class TestImageLibrary : public QObject
{
    Q_OBJECT

private slots:
    void cardPaths()
    {
        const QString url = QStringLiteral("https://assets.tcgdex.net/pt/xy/xy6/1");
        QCOMPARE(ImageLibrary::relativePathFor(url, QStringLiteral("low")), QStringLiteral("tcgdex/pt/xy/xy6/1/low.webp"));
        QCOMPARE(ImageLibrary::relativePathFor(url, QStringLiteral("high")), QStringLiteral("tcgdex/pt/xy/xy6/1/high.webp"));
        QCOMPARE(ImageLibrary::downloadUrlFor(url, QStringLiteral("low")), url + QStringLiteral("/low.webp"));
    }

    void setPaths()
    {
        const QString logo = QStringLiteral("https://assets.tcgdex.net/pt/sv/sv01/logo");
        QCOMPARE(ImageLibrary::relativePathFor(logo, QStringLiteral("logo")),
                 QStringLiteral("sets/tcgdex/pt/sv/sv01/logo.webp"));
        QCOMPARE(ImageLibrary::downloadUrlFor(logo, QStringLiteral("logo")), logo + QStringLiteral(".webp"));
        // Alguns logos e símbolos só existem em PNG
        QCOMPARE(ImageLibrary::downloadUrlFor(logo, QStringLiteral("symbol"), QStringLiteral("png")),
                 logo + QStringLiteral(".png"));
        QCOMPARE(ImageLibrary::relativePathFor(logo, QStringLiteral("symbol"), QStringLiteral("png")),
                 QStringLiteral("sets/tcgdex/pt/sv/sv01/logo.png"));
    }

    void pathCannotEscapeLibrary()
    {
        const QString evil = QStringLiteral("https://assets.tcgdex.net/pt/../../windows/x");
        QVERIFY(!ImageLibrary::relativePathFor(evil, QStringLiteral("low")).contains(QStringLiteral("..")));
    }

    void fallbackUrl()
    {
        QCOMPARE(ImageLibrary::fallbackUrl(QStringLiteral("https://assets.tcgdex.net/pt/xy/xy6/1"), QStringLiteral("en")),
                 QStringLiteral("https://assets.tcgdex.net/en/xy/xy6/1"));
        QCOMPARE(ImageLibrary::fallbackUrl(QStringLiteral("https://assets.tcgdex.net/pt-br/tcgp/A1/001"), QStringLiteral("en")),
                 QStringLiteral("https://assets.tcgdex.net/en/tcgp/A1/001"));
        QVERIFY(ImageLibrary::fallbackUrl(QStringLiteral("https://assets.tcgdex.net/en/xy/xy6/1"), QStringLiteral("en")).isEmpty());
        QVERIFY(ImageLibrary::fallbackUrl(QStringLiteral("https://assets.tcgdex.net/univ/sv/sv01/symbol"), QStringLiteral("en")).isEmpty());
        QVERIFY(ImageLibrary::fallbackUrl(QStringLiteral("https://example.test/pt/a/b"), QStringLiteral("en")).isEmpty());
        QVERIFY(ImageLibrary::fallbackUrl(QStringLiteral("https://assets.tcgdex.net/pt/xy/xy6/1"), QString()).isEmpty());
    }

    void adoptLegacyCache()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString legacy = dir.filePath(QStringLiteral("images"));
        const QString library = dir.filePath(QStringLiteral("library/images"));
        QVERIFY(QDir().mkpath(legacy + QStringLiteral("/pt/xy/xy6/1")));
        QFile file(legacy + QStringLiteral("/pt/xy/xy6/1/low.webp"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("x");
        file.close();

        QVERIFY(ImageLibrary::adoptLegacyCache(legacy, library));
        QVERIFY(QFile::exists(library + QStringLiteral("/tcgdex/pt/xy/xy6/1/low.webp")));
        QVERIFY(!QFile::exists(legacy));
        // Segunda vez não faz nada
        QVERIFY(!ImageLibrary::adoptLegacyCache(legacy, library));
    }
};

QTEST_GUILESS_MAIN(TestImageLibrary)
#include "tst_image_library.moc"
