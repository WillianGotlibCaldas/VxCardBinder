#include "catalog_sources/mtgjson_client.h"
#include "catalog_sources/scryfall_client.h"
#include "domain/catalog.h"
#include "services/image_library.h"
#include "services/mtgjson_import_service.h"

#include "magic_fixtures.h"

#include <QJsonObject>
#include <QTest>

using vx::catalog_sources::MtgjsonClient;
using vx::catalog_sources::MtgjsonSetInfo;
using vx::catalog_sources::ScryfallClient;

// Fontes de Magic: conversão do JSON da Scryfall e do MTGJSON, imagens da
// Scryfall na biblioteca e escolha das coleções que precisam do MTGJSON.
class TestMagicSources : public QObject
{
    Q_OBJECT

private slots:
    void setsKeepOnlyCollectiblePaperSets()
    {
        const QByteArray json = magic_fixtures::scryfallSets();
        QString error;
        const QList<vx::domain::CardSet> sets = ScryfallClient::parseSets(json, &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(sets.size(), 2);
        QCOMPARE(sets.at(0).id, QStringLiteral("dmu"));
        QCOMPARE(sets.at(0).language, QStringLiteral("en"));
        QCOMPARE(sets.at(0).totalCount, 281);
        QCOMPARE(sets.at(0).releaseDate, QStringLiteral("2022-09-09"));
        QCOMPARE(sets.at(0).detailLevel, int(vx::domain::DetailFull));
        QCOMPARE(sets.at(0).symbolUrl, QStringLiteral("https://svgs.scryfall.io/sets/dmu.svg?1796014800"));
        QVERIFY(!sets.at(0).sourceJson.isEmpty());
        QCOMPARE(sets.at(1).id, QStringLiteral("pdmu"));
        QCOMPARE(sets.at(1).serieId, QStringLiteral("dmu"));
    }

    void portugueseCardUsesPrintedName()
    {
        const QByteArray json = magic_fixtures::scryfallPortuguesePage();
        QString next;
        QString error;
        const QList<vx::domain::Card> cards = ScryfallClient::parseCardPage(json, QStringLiteral("pt"), 10, &next, &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(next, QStringLiteral("https://api.scryfall.com/cards/search?page=2"));
        QCOMPARE(cards.size(), 1);
        const vx::domain::Card &card = cards.first();
        QCOMPARE(card.language, QStringLiteral("pt"));
        QCOMPARE(card.id, QStringLiteral("dmu-21"));
        QCOMPARE(card.setId, QStringLiteral("dmu"));
        QCOMPARE(card.localId, QStringLiteral("21"));
        QCOMPARE(card.name, QStringLiteral("Unir Forças"));
        QCOMPARE(card.category, QStringLiteral("Mágica Instantânea"));
        QCOMPARE(card.rarity, QStringLiteral("Incomum"));
        QCOMPARE(card.illustrator, QStringLiteral("Fulano"));
        QCOMPARE(card.position, 10);
        QCOMPARE(card.imageUrl, QStringLiteral("https://cards.scryfall.io/front/8/4/841a3d83"));
        QCOMPARE(card.variants, int(vx::domain::VariantNormal | vx::domain::VariantHolo));
    }

    void doubleFacedCardUsesFirstFaceImage()
    {
        const QByteArray json = magic_fixtures::scryfallDoubleFacedPage();
        QString next;
        QString error;
        const QList<vx::domain::Card> cards = ScryfallClient::parseCardPage(json, QStringLiteral("en"), 0, &next, &error);
        QCOMPARE(cards.size(), 1);
        QVERIFY(next.isEmpty());
        QCOMPARE(cards.first().name, QStringLiteral("Befriending the Moths // Imperial Moth"));
        QCOMPARE(cards.first().category, QStringLiteral("Enchantment — Saga"));
        QCOMPARE(cards.first().illustrator, QStringLiteral("Ilustradora"));
        QCOMPARE(cards.first().imageUrl, QStringLiteral("https://cards.scryfall.io/front/8/a/8ad4"));
        QCOMPARE(cards.first().variants, int(vx::domain::VariantEtched));
        QCOMPARE(vx::domain::variantTag(vx::domain::VariantEtched), QStringLiteral("E"));
    }

    void missingImageIsNotUsed()
    {
        QJsonObject card;
        card.insert(QStringLiteral("image_status"), QStringLiteral("missing"));
        QJsonObject uris;
        uris.insert(QStringLiteral("normal"), QStringLiteral("https://cards.scryfall.io/normal/front/a/b/ab.jpg"));
        card.insert(QStringLiteral("image_uris"), uris);
        QVERIFY(ScryfallClient::imageBaseUrl(card).isEmpty());
    }

    void scryfallImagesInLibrary()
    {
        using vx::services::ImageLibrary;
        const QString base = QStringLiteral("https://cards.scryfall.io/front/8/4/841a3d83");
        QCOMPARE(ImageLibrary::downloadUrlFor(base, QStringLiteral("low")),
                 QStringLiteral("https://cards.scryfall.io/normal/front/8/4/841a3d83.jpg"));
        QCOMPARE(ImageLibrary::downloadUrlFor(base, QStringLiteral("high")),
                 QStringLiteral("https://cards.scryfall.io/large/front/8/4/841a3d83.jpg"));
        QCOMPARE(ImageLibrary::relativePathFor(base, QStringLiteral("low")),
                 QStringLiteral("scryfall/front/8/4/841a3d83/low.jpg"));
        QVERIFY(ImageLibrary::fallbackUrl(base, QStringLiteral("en")).isEmpty());
    }

    void svgSymbolsInLibrary()
    {
        using vx::services::ImageLibrary;
        // Símbolo de coleção: baixado como está, guardado pelo caminho (sem a query)
        const QString set = QStringLiteral("https://svgs.scryfall.io/sets/dmu.svg?1796014800");
        QCOMPARE(ImageLibrary::downloadUrlFor(set, QStringLiteral("symbol")), set);
        QCOMPARE(ImageLibrary::relativePathFor(set, QStringLiteral("symbol")),
                 QStringLiteral("symbols/svgs.scryfall.io/sets/dmu.svg"));
        // Tipo de carta (projeto Mana)
        const QString creature =
            QStringLiteral("https://raw.githubusercontent.com/andrewgioia/mana/master/svg/creature.svg");
        QCOMPARE(ImageLibrary::relativePathFor(creature, QStringLiteral("symbol")),
                 QStringLiteral("symbols/raw.githubusercontent.com/andrewgioia/mana/master/svg/creature.svg"));
    }

    void mtgjsonSetList()
    {
        const QByteArray json = magic_fixtures::mtgjsonSetList();
        QString version;
        QString error;
        const QList<MtgjsonSetInfo> sets = MtgjsonClient::parseSetList(json, &version, &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(version, QStringLiteral("5.3.0+20261202"));
        QCOMPARE(sets.size(), 2);
        QVERIFY(sets.at(0).hasPortuguese);
        QCOMPARE(sets.at(0).portugueseName, QStringLiteral("Magic 2010 (pt)"));
        QVERIFY(!sets.at(1).hasPortuguese);
    }

    void mtgjsonPortugueseCardsOnePerNumber()
    {
        const QByteArray json = magic_fixtures::mtgjsonDoubleFacedSet();
        QString error;
        const QList<vx::domain::Card> cards =
            MtgjsonClient::parsePortugueseCards(json, QStringLiteral("pt-mtgjson"), &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(cards.size(), 1);
        const vx::domain::Card &card = cards.first();
        QCOMPARE(card.id, QStringLiteral("isd-8"));
        QCOMPARE(card.language, QStringLiteral("pt-mtgjson"));
        QCOMPARE(card.name, QStringLiteral("Jovem Enclausurada // Demônio Profano"));
        QCOMPARE(card.category, QStringLiteral("Criatura — Humano"));
        QCOMPARE(card.rarity, QStringLiteral("Incomum"));
        QVERIFY(card.imageUrl.isEmpty());
        QVERIFY(!card.sourceJson.contains(QStringLiteral("German")));
        QCOMPARE(card.variants, int(vx::domain::VariantNormal | vx::domain::VariantHolo));
    }

    void mtgjsonFileCodeAvoidsWindowsNames()
    {
        QCOMPARE(MtgjsonClient::fileCode(QStringLiteral("CON")), QStringLiteral("CON_"));
        QCOMPARE(MtgjsonClient::fileCode(QStringLiteral("M10")), QStringLiteral("M10"));
    }

    void mtgjsonOnlyWherePortugueseIsMissing()
    {
        QList<MtgjsonSetInfo> sets;
        sets << MtgjsonSetInfo{QStringLiteral("M10"), {}, {}, true}   // falta português
             << MtgjsonSetInfo{QStringLiteral("DMU"), {}, {}, true}   // Scryfall já completa
             << MtgjsonSetInfo{QStringLiteral("LEA"), {}, {}, false}  // nunca impressa em português
             << MtgjsonSetInfo{QStringLiteral("ISD"), {}, {}, true}   // já importada
             << MtgjsonSetInfo{QStringLiteral("XXX"), {}, {}, true};  // fora do catálogo
        const QHash<QString, int> pt = {{QStringLiteral("m10"), 10}, {QStringLiteral("dmu"), 281}};
        const QHash<QString, int> en = {{QStringLiteral("m10"), 249},
                                        {QStringLiteral("dmu"), 281},
                                        {QStringLiteral("lea"), 295},
                                        {QStringLiteral("isd"), 264}};
        const QStringList codes =
            vx::services::MtgjsonImportService::setsToImport(sets, pt, en, {QStringLiteral("ISD")});
        QCOMPARE(codes, QStringList{QStringLiteral("M10")});
    }
};

QTEST_GUILESS_MAIN(TestMagicSources)
#include "tst_magic_sources.moc"
