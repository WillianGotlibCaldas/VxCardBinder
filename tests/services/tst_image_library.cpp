#include "catalog_sources/pocket_database_client.h"
#include "services/image_library.h"
#include "services/pocket_image_pack_service.h"
#include "storage/catalog_repository.h"
#include "storage/database.h"
#include "storage/image_pack.h"
#include "storage/image_repository.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QTemporaryDir>
#include <QTest>

using vx::catalog_sources::PocketDatabaseClient;
using vx::services::ImageLibrary;
using vx::services::PocketImagePackService;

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

    void packImagePath()
    {
        // Imagem do pacote do Pocket: mesmo caminho em que o pacote é instalado
        const QString url = PocketDatabaseClient::packImageUrl(QStringLiteral("PROMO-A"), 5);
        QCOMPARE(ImageLibrary::relativePathFor(url, QStringLiteral("low")),
                 PocketImagePackService::libraryPathFor(QStringLiteral("PROMO-A"), QStringLiteral("5")));
        QCOMPARE(ImageLibrary::relativePathFor(url, QStringLiteral("low")),
                 QStringLiteral("pocketdb/en/tcgp/PROMO-A/5/low.webp"));
    }

    void pokemonTcgPaths()
    {
        // pokemontcg.io: sempre PNG; grande em _hires.png
        const QString url = QStringLiteral("https://images.pokemontcg.io/sm75/1");
        QCOMPARE(ImageLibrary::downloadUrlFor(url, QStringLiteral("low")), url + QStringLiteral(".png"));
        QCOMPARE(ImageLibrary::downloadUrlFor(url, QStringLiteral("high")), url + QStringLiteral("_hires.png"));
        QCOMPARE(ImageLibrary::relativePathFor(url, QStringLiteral("low")), QStringLiteral("pokemontcg/sm75/1/low.png"));
        QVERIFY(ImageLibrary::fallbackUrl(url, QStringLiteral("en")).isEmpty());

        // Coleções novas: servidor scrydex, PNG em /small e /large
        const QString scrydex = QStringLiteral("https://images.scrydex.com/pokemon/me55c-4");
        QCOMPARE(ImageLibrary::downloadUrlFor(scrydex, QStringLiteral("low")), scrydex + QStringLiteral("/small"));
        QCOMPARE(ImageLibrary::downloadUrlFor(scrydex, QStringLiteral("high")), scrydex + QStringLiteral("/large"));
        QCOMPARE(ImageLibrary::relativePathFor(scrydex, QStringLiteral("low")),
                 QStringLiteral("scrydex/pokemon/me55c-4/low.png"));
    }

    void installPackImages()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString extracted = dir.filePath(QStringLiteral("cards-by-set"));
        const QString library = dir.filePath(QStringLiteral("library"));
        auto write = [](const QString &path) {
            QDir().mkpath(QFileInfo(path).absolutePath());
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("RIFF....WEBP");
        };
        write(extracted + QStringLiteral("/B3/1.webp"));
        write(extracted + QStringLiteral("/B3/12.webp"));
        write(extracted + QStringLiteral("/B3/capa.webp"));    // não é número: ignora
        write(extracted + QStringLiteral("/B3/2.png"));        // não é webp: ignora
        write(extracted + QStringLiteral("/a b/1.webp"));      // nome de pasta estranho: ignora

        QCOMPARE(PocketImagePackService::installImages(extracted, library), 2);
        QVERIFY(QFile::exists(library + QStringLiteral("/pocketdb/en/tcgp/B3/1/low.webp")));
        QVERIFY(QFile::exists(library + QStringLiteral("/pocketdb/en/tcgp/B3/12/low.webp")));

        // Versão nova do pacote substitui a imagem
        write(extracted + QStringLiteral("/B3/1.webp"));
        QCOMPARE(PocketImagePackService::installImages(extracted, library), 1);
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

    void installerPackIsNeverDownloaded()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString packPath = dir.filePath(QStringLiteral("images.pack"));
        const QString cardUrl = QStringLiteral("https://assets.tcgdex.net/pt/sv/sv01/1");
        {
            vx::storage::ImagePackWriter writer(QStringLiteral("tst_lib_pack_writer"));
            QVERIFY(writer.open(packPath));
            QVERIFY(writer.add(cardUrl, QStringLiteral("low"), QByteArray("RIFF0000WEBPVP8 ")));
            QVERIFY(writer.finish(QStringLiteral("2026-12-04T00:00:00Z")));
        }

        vx::storage::Database database(QStringLiteral("tst_lib_pack_db"));
        QVERIFY(database.openInMemory());
        vx::storage::CatalogRepository catalog(database.connection());
        vx::storage::ImageRepository records(database.connection());
        catalog.setLanguagePriority({QStringLiteral("pt")});
        vx::domain::CardSet set;
        set.language = QStringLiteral("pt");
        set.id = QStringLiteral("sv01");
        set.name = QStringLiteral("Escarlate e Violeta");
        vx::domain::Card card;
        card.language = set.language;
        card.id = QStringLiteral("sv01-001");
        card.setId = set.id;
        card.localId = QStringLiteral("001");
        card.name = QStringLiteral("Sprigatito");
        card.imageUrl = cardUrl;
        QVERIFY(catalog.saveSetCards(set, {card}));

        vx::storage::ImagePack pack(QStringLiteral("tst_lib_pack_reader"));
        QVERIFY(pack.open(packPath));
        QNetworkAccessManager network;
        ImageLibrary library(&network, &records, &catalog, dir.filePath(QStringLiteral("library")), {});
        library.setImagePack(&pack);

        QCOMPARE(library.packedImage(cardUrl, QStringLiteral("low")), QByteArray("RIFF0000WEBPVP8 "));
        ImageLibrary::State state = ImageLibrary::State::Loading;
        QVERIFY(library.fileFor(cardUrl, QStringLiteral("low"), &state).isEmpty());
        QVERIFY(state != ImageLibrary::State::Loading); // nada foi para a fila de download

        // Segundo plano: a única imagem do catálogo já está no pacote
        library.startBackground();
        QVERIFY(library.backgroundDone());
    }
};

QTEST_GUILESS_MAIN(TestImageLibrary)
#include "tst_image_library.moc"
