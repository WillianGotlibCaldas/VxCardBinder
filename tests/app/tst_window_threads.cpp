#include "catalog_loader.h"
#include "game_services.h"
#include "sources_page.h"

#include "foundation/app_paths.h"
#include "storage/catalog_repository.h"
#include "storage/database.h"
#include "ui/image_cache.h"

#include <QDir>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

// O que tira trabalho da thread da janela: leitura do catálogo (e dos números
// de "Fontes de dados") em thread própria e imagens pedidas por sinal.

namespace {

using namespace vx;

const QString kLanguage = QStringLiteral("en");

// Fonte mínima: conta as cartas pelo repositório da thread de leitura
class CountingSources final : public SourcesDescription
{
public:
    explicit CountingSources(storage::CatalogRepository *catalog)
        : m_catalog(catalog)
    {
    }
    QString notice() const override { return QStringLiteral("aviso"); }
    QList<SourceRow> rows() const override
    {
        SourceRow row;
        row.name = QStringLiteral("teste");
        row.count = QString::number(m_catalog->sourceStatistics().cardsByLanguage.value(kLanguage));
        return {row};
    }
    QStringList pending() const override { return {QStringLiteral("• nada")}; }

private:
    storage::CatalogRepository *m_catalog;
};

class TestGame final : public GameServices
{
public:
    bool hasSources() const override { return true; }
    std::unique_ptr<SourcesDescription> createSources(storage::CatalogRepository *catalog,
                                                      storage::ImageRepository *) const override
    {
        return std::make_unique<CountingSources>(catalog);
    }
    void configureCatalog(storage::CatalogRepository *catalog) const override
    {
        catalog->setLanguagePriority({kLanguage});
    }
};

domain::CardSet makeSet(const QString &id, int total)
{
    domain::CardSet set;
    set.language = kLanguage;
    set.id = id;
    set.name = QStringLiteral("Coleção %1").arg(id);
    set.totalCount = total;
    set.officialCount = total;
    set.sourceJson = QStringLiteral("{\"id\":\"%1\"}").arg(id);
    set.detailLevel = domain::DetailFull;
    return set;
}

QList<domain::Card> makeCards(const domain::CardSet &set, int count)
{
    QList<domain::Card> cards;
    for (int i = 0; i < count; ++i) {
        domain::Card card;
        card.language = set.language;
        card.id = QStringLiteral("%1-00%2").arg(set.id).arg(i + 1);
        card.setId = set.id;
        card.localId = QStringLiteral("00%1").arg(i + 1);
        card.name = QStringLiteral("Carta %1").arg(i + 1);
        card.position = i;
        cards << card;
    }
    return cards;
}

} // namespace

class TestWindowThreads : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_root = std::make_unique<QTemporaryDir>();
        QVERIFY(m_root->isValid());
        qputenv("APPDATA", QFile::encodeName(m_root->filePath(QStringLiteral("roaming"))));
        qputenv("LOCALAPPDATA", QFile::encodeName(m_root->filePath(QStringLiteral("local"))));
        m_info = {QStringLiteral("teste"), QStringLiteral("Teste")};
        const QString path = vx::foundation::userDatabasePath(m_info.id);
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        // Conexão da "janela" (e dos downloads): cria a base e grava o catálogo
        m_db = std::make_unique<vx::storage::Database>(QStringLiteral("tst_window"));
        QString error;
        QVERIFY2(m_db->open(vx::foundation::catalogDatabasePath(m_info.id), path, &error), qPrintable(error));
        m_catalog = std::make_unique<vx::storage::CatalogRepository>(m_db->connection());
        m_game.configureCatalog(m_catalog.get());
        addSet(QStringLiteral("A1"), 2);
    }

    void cleanup()
    {
        m_catalog.reset();
        m_db.reset();
        m_root.reset();
    }

    void loadsCatalogInItsOwnThread()
    {
        CatalogLoader loader(&m_game, m_info);
        QSignalSpy loaded(&loader, &CatalogLoader::loaded);
        QVERIFY(loader.isFirstLoadPending());
        loader.start();
        QVERIFY(loaded.wait(10000));
        QVERIFY(!loader.isFirstLoadPending());
        QCOMPARE(loaded.at(0).at(0).value<QList<vx::domain::CatalogEntry>>().size(), 2);
        const auto sets = loaded.at(0).at(1).value<QList<vx::domain::CardSet>>();
        QCOMPARE(sets.size(), 1);
        QCOMPARE(sets.first().id, QStringLiteral("A1"));
    }

    void skipsUnchangedCatalogAndSendsNewCards()
    {
        CatalogLoader loader(&m_game, m_info);
        loader.setMinInterval(0);
        QSignalSpy loaded(&loader, &CatalogLoader::loaded);
        QSignalSpy read(&loader, &CatalogLoader::readFinished);
        loader.start();
        QVERIFY(loaded.wait(10000));

        // Nada mudou: a leitura acontece, mas a janela não recebe nada
        read.clear();
        loader.requestLoad();
        QVERIFY(read.wait(10000));
        QCOMPARE(loaded.size(), 1);

        // Cartas novas gravadas por outra conexão (downloads): chegam à janela
        addSet(QStringLiteral("B2"), 1);
        loader.requestLoad();
        QVERIFY(loaded.wait(10000));
        QCOMPARE(loaded.size(), 2);
        QCOMPARE(loaded.at(1).at(0).value<QList<vx::domain::CatalogEntry>>().size(), 3);
    }

    void waitsMinimumIntervalBetweenReads()
    {
        CatalogLoader loader(&m_game, m_info);
        loader.setMinInterval(400);
        QSignalSpy read(&loader, &CatalogLoader::readFinished);
        loader.start();
        QVERIFY(read.wait(10000));

        // Vários pedidos logo depois de uma leitura: uma leitura só, adiada
        loader.requestLoad();
        loader.requestLoad();
        loader.requestLoad();
        QTest::qWait(200);
        QCOMPARE(read.size(), 1);
        QVERIFY(read.wait(10000));
        QTest::qWait(500);
        QCOMPARE(read.size(), 2);
    }

    void countsSourcesOffTheWindowThread()
    {
        CatalogLoader loader(&m_game, m_info);
        QSignalSpy sources(&loader, &CatalogLoader::sourcesLoaded);
        // Pedido antes da primeira leitura: atendido quando ela terminar
        loader.requestSources();
        loader.start();
        QVERIFY(sources.wait(10000));
        const auto snapshot = sources.at(0).at(0).value<SourcesSnapshot>();
        QCOMPARE(snapshot.notice, QStringLiteral("aviso"));
        QCOMPARE(snapshot.rows.size(), 1);
        QCOMPARE(snapshot.rows.first().count, QStringLiteral("2"));
        QCOMPARE(snapshot.pending, QStringList{QStringLiteral("• nada")});
    }

    void imageCacheAsksOnceAndKeepsTheAnswer()
    {
        vx::ui::ImageCache cache;
        QSignalSpy requested(&cache, &vx::ui::ImageCache::imageRequested);
        QSignalSpy ready(&cache, &vx::ui::ImageCache::imageReady);
        const QString url = QStringLiteral("https://exemplo/carta");

        vx::ui::ImageCache::State state = vx::ui::ImageCache::State::Ready;
        QVERIFY(cache.pixmap(url, &state).isNull());
        QCOMPARE(state, vx::ui::ImageCache::State::Loading);
        cache.pixmap(url, &state); // repintura antes da resposta
        QCOMPARE(requested.size(), 1);
        QCOMPARE(requested.at(0).at(1).toString(), QStringLiteral("low"));

        QImage image(8, 12, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::red);
        cache.deliverImage(url, QStringLiteral("low"), image);
        QCOMPARE(ready.size(), 1);
        const QPixmap pixmap = cache.pixmap(url, &state);
        QCOMPARE(state, vx::ui::ImageCache::State::Ready);
        QCOMPARE(pixmap.size(), QSize(8, 12));
        QCOMPARE(requested.size(), 1);
    }

    void imageCacheRemembersMissingImagesUntilCatalogReload()
    {
        vx::ui::ImageCache cache;
        QSignalSpy requested(&cache, &vx::ui::ImageCache::imageRequested);
        const QString url = QStringLiteral("https://exemplo/sem-imagem");
        vx::ui::ImageCache::State state = vx::ui::ImageCache::State::Ready;
        cache.pixmap(url, &state);
        cache.deliverImage(url, QStringLiteral("low"), QImage());
        cache.pixmap(url, &state);
        QCOMPARE(state, vx::ui::ImageCache::State::Unavailable);
        QCOMPARE(requested.size(), 1);

        cache.clearUnavailable();
        cache.pixmap(url, &state);
        QCOMPARE(state, vx::ui::ImageCache::State::Loading);
        QCOMPARE(requested.size(), 2);
    }

    void imageCacheBatchesSymbols()
    {
        vx::ui::ImageCache cache;
        QSignalSpy single(&cache, &vx::ui::ImageCache::setSymbolReady);
        QSignalSpy batches(&cache, &vx::ui::ImageCache::setSymbolsReady);
        QImage image(4, 4, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::black);
        for (int i = 0; i < 50; ++i)
            cache.deliverImage(QStringLiteral("https://exemplo/simbolo%1.svg").arg(i), QStringLiteral("symbol"), image);
        QCOMPARE(single.size(), 50);
        QVERIFY(batches.wait(2000));
        QCOMPARE(batches.size(), 1);
        QCOMPARE(batches.at(0).at(0).toStringList().size(), 50);
    }

private:
    void addSet(const QString &id, int cards)
    {
        const vx::domain::CardSet set = makeSet(id, cards);
        QVERIFY2(m_catalog->upsertSets({set}), qPrintable(m_catalog->lastError()));
        QVERIFY2(m_catalog->saveSetCards(set, makeCards(set, cards)), qPrintable(m_catalog->lastError()));
    }

    std::unique_ptr<QTemporaryDir> m_root;
    vx::foundation::LibraryInfo m_info;
    std::unique_ptr<vx::storage::Database> m_db;
    std::unique_ptr<vx::storage::CatalogRepository> m_catalog;
    TestGame m_game;
};

QTEST_MAIN(TestWindowThreads)
#include "tst_window_threads.moc"
