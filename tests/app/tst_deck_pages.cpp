// Telas de Decks de ponta a ponta, sem janela visível: lista com "Criar Deck",
// editor com a coleção embaixo, o deck em cima e as estatísticas.
// Com VX_DECK_SHOTS=<pasta>, salva imagens das telas nessa pasta.

#include "deck_editor_page.h"
#include "deck_list_page.h"

#include "domain/catalog.h"
#include "services/image_library.h"
#include "storage/catalog_repository.h"
#include "storage/database.h"
#include "storage/deck_repository.h"
#include "storage/image_repository.h"
#include "ui/bar_chart.h"
#include "ui/card_delegate.h"
#include "ui/card_list_model.h"
#include "ui/deck_analysis_view.h"
#include "ui/deck_card_proxy.h"
#include "ui/deck_tile_delegate.h"
#include "ui/image_cache.h"

#include <QAction>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QListView>
#include <QListWidget>
#include <QNetworkAccessManager>
#include <QSettings>
#include <QSignalSpy>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

#include <memory>

using namespace vx;

namespace {

struct FakeCard
{
    const char *id;
    const char *name;
    const char *category;
    const char *rarity;
    const char *json;
    int owned;
};

// Coleção pequena: 5 Pikachu, 1 Estádio, 2 ACE SPEC diferentes, 12 Energias
const FakeCard kCards[] = {
    {"sv1-1", "Pikachu", "Pokémon", "Comum", "{\"stage\":\"Básico\",\"types\":[\"Elétrico\"]}", 5},
    {"sv1-2", "Raichu", "Pokémon", "Rara", "{\"stage\":\"Estágio 1\",\"evolveFrom\":\"Pikachu\"}", 0},
    {"sv1-3", "Arena de Batalha", "Treinador", "Incomum", "{\"trainerType\":\"Estádio\"}", 1},
    {"sv1-4", "Bola Mestra", "Treinador", "ACE SPEC Raro",
     "{\"trainerType\":\"Item\",\"legal\":{\"standard\":false,\"expanded\":true}}", 1},
    {"sv1-5", "Capa de Herói", "Treinador", "ACE SPEC Raro", "{\"trainerType\":\"Ferramenta\"}", 1},
    {"sv1-6", "Energia de Raio", "Energia", "Comum", "{\"energyType\":\"Normal\"}", 12},
};

} // namespace

class TestDeckPages : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        // Preferências do teste (tamanho das cartas) longe das do aplicativo
        QCoreApplication::setOrganizationName(QStringLiteral("VxCardBinderTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_deck_pages"));
        QString error;
        QVERIFY2(m_db.openInMemory(&error), qPrintable(error));
        QVERIFY(m_library.isValid());

        m_catalog = std::make_unique<storage::CatalogRepository>(m_db.connection());
        domain::CardSet set;
        set.language = QStringLiteral("pt");
        set.id = QStringLiteral("sv1");
        set.name = QStringLiteral("Escarlate e Violeta");
        set.officialCount = 198;
        QVERIFY(m_catalog->upsertSets({set}));

        QList<domain::CatalogEntry> entries;
        domain::OwnedQuantities owned;
        for (const FakeCard &fake : kCards) {
            QSqlQuery query(m_db.connection());
            query.prepare(QStringLiteral(
                "INSERT INTO cards (language, id, set_id, local_id, name, category, rarity, source_data)"
                " VALUES ('pt', ?, 'sv1', ?, ?, ?, ?, ?)"));
            const QString id = QString::fromUtf8(fake.id);
            query.addBindValue(id);
            query.addBindValue(id.section(u'-', 1));
            query.addBindValue(QString::fromUtf8(fake.name));
            query.addBindValue(QString::fromUtf8(fake.category));
            query.addBindValue(QString::fromUtf8(fake.rarity));
            query.addBindValue(QString::fromUtf8(fake.json));
            QVERIFY(query.exec());

            domain::CatalogEntry entry;
            entry.card.language = QStringLiteral("pt");
            entry.card.id = id;
            entry.card.setId = set.id;
            entry.card.localId = id.section(u'-', 1);
            entry.card.name = QString::fromUtf8(fake.name);
            entry.card.rarity = QString::fromUtf8(fake.rarity);
            entry.card.detailsLoaded = true;
            entry.card.variants = domain::VariantNormal;
            entry.setName = set.name;
            entry.setOfficialCount = set.officialCount;
            entries << entry;
            if (fake.owned > 0)
                owned.insert(domain::ownedKey(id, domain::VariantNormal), fake.owned);
        }
        m_model.setEntries(entries);
        m_model.setQuantities(owned);

        m_imageRecords = std::make_unique<storage::ImageRepository>(m_db.connection());
        m_imageLibrary = std::make_unique<services::ImageLibrary>(&m_network, m_imageRecords.get(), m_catalog.get(),
                                                                  m_library.path(), QStringLiteral("en"));
        m_images = std::make_unique<ui::ImageCache>(m_imageLibrary.get());
        m_decks = std::make_unique<storage::DeckRepository>(m_db.connection());
    }

    void cleanupTestCase()
    {
        m_images.reset();
        m_imageLibrary.reset();
        m_db.close();
    }

    void createDeckFromList()
    {
        DeckListPage page(m_decks.get(), &m_model, m_images.get());
        page.resize(1280, 800);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        page.reload();

        auto *list = page.findChild<QListWidget *>();
        QVERIFY(list);
        QCOMPARE(list->count(), 1); // só "Criar Deck"
        shot(&page, QStringLiteral("1-lista-vazia"));

        QSignalSpy opened(&page, &DeckListPage::deckOpened);
        const QRect tile = list->visualItemRect(list->item(0));
        QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, tile.center());
        QCOMPARE(opened.count(), 1);
        m_deckId = opened.first().at(0).toLongLong();
        QVERIFY(opened.first().at(1).toBool());
        QCOMPARE(m_decks->listDecks().first().name, QStringLiteral("Novo deck"));
    }

    void filterCollectionByIcons()
    {
        QVERIFY(m_deckId > 0);
        QSettings().remove(QStringLiteral("decks/collectionNewestFirst")); // ordem padrão
        DeckEditorPage page(m_decks.get(), &m_model, m_images.get());
        page.resize(1280, 860);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        page.openDeck(m_deckId, true);

        auto *collection = page.findChild<QListView *>(QStringLiteral("collectionView"));
        QVERIFY(collection);
        auto button = [&](const QString &name) {
            auto *b = page.findChild<QToolButton *>(name);
            if (b)
                QTest::mouseClick(b, Qt::LeftButton);
            return b != nullptr;
        };
        const QString lightning = QStringLiteral("element%1").arg(int(domain::ElementType::Lightning));
        const QString fire = QStringLiteral("element%1").arg(int(domain::ElementType::Fire));
        const QString energy = QStringLiteral("kind%1").arg(int(ui::DeckCardProxy::KindFilter::Energy));
        const QString stadium = QStringLiteral("kind%1").arg(int(ui::DeckCardProxy::KindFilter::Stadium));
        const QString aceSpec = QStringLiteral("kind%1").arg(int(ui::DeckCardProxy::KindFilter::AceSpec));
        auto *clear = page.findChild<QToolButton *>(QStringLiteral("clearIconFilters"));
        QVERIFY(clear);
        QVERIFY(clear->isHidden());

        QCOMPARE(collection->model()->rowCount(), 5);
        // Elétrico: Pikachu e a Energia de Raio
        QVERIFY(button(lightning));
        QCOMPARE(collection->model()->rowCount(), 2);
        QVERIFY(!clear->isHidden());
        // Elétrico + Energias: só a Energia
        QVERIFY(button(energy));
        QCOMPARE(collection->model()->rowCount(), 1);
        QVERIFY(find(collection->model(), QStringLiteral("Energia de Raio")).isValid());
        // Fogo junto (basta um tipo casar): continua só a de Raio
        QVERIFY(button(fire));
        QCOMPARE(collection->model()->rowCount(), 1);

        // Limpar volta tudo
        QTest::mouseClick(clear, Qt::LeftButton);
        QCOMPARE(collection->model()->rowCount(), 5);
        QVERIFY(clear->isHidden());

        // Ginásio ou ACE SPEC: Arena de Batalha, Bola Mestra, Capa de Herói
        QVERIFY(button(stadium));
        QVERIFY(button(aceSpec));
        QCOMPARE(collection->model()->rowCount(), 3);
        QVERIFY(button(stadium)); // desmarca
        QCOMPARE(collection->model()->rowCount(), 2);
        QVERIFY(button(aceSpec));

        // Botão de ordem alterna o texto e vale para a próxima abertura
        auto *order = page.findChild<QToolButton *>(QStringLiteral("collectionOrder"));
        QVERIFY(order);
        QCOMPARE(order->text(), QStringLiteral("Mais antigas primeiro"));
        QTest::mouseClick(order, Qt::LeftButton);
        QCOMPARE(order->text(), QStringLiteral("Mais novas primeiro"));
        QCOMPARE(collection->model()->rowCount(), 5);
        {
            DeckEditorPage reopened(m_decks.get(), &m_model, m_images.get());
            QCOMPARE(reopened.findChild<QToolButton *>(QStringLiteral("collectionOrder"))->text(),
                     QStringLiteral("Mais novas primeiro"));
        }
        QTest::mouseClick(order, Qt::LeftButton);
        QCOMPARE(order->text(), QStringLiteral("Mais antigas primeiro"));
    }

    void buildDeckAndCountStats()
    {
        QVERIFY(m_deckId > 0);
        DeckEditorPage page(m_decks.get(), &m_model, m_images.get());
        page.resize(1280, 860);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        page.openDeck(m_deckId, true);

        auto *collection = page.findChild<QListView *>(QStringLiteral("collectionView"));
        QVERIFY(collection);
        // Só as cartas que o usuário tem (Raichu fica de fora)
        QCOMPARE(collection->model()->rowCount(), 5);

        auto click = [&](const QString &name, int times) {
            for (int i = 0; i < times; ++i) {
                const QModelIndex index = find(collection->model(), name);
                QVERIFY2(index.isValid(), qPrintable(name));
                collection->scrollTo(index);
                QTest::mouseClick(collection->viewport(), Qt::LeftButton, {},
                                  collection->visualRect(index).center());
            }
        };
        auto notice = [&] { return page.findChild<QLabel *>(QStringLiteral("notice"))->text(); };

        click(QStringLiteral("Pikachu"), 5); // 5ª cópia passa do limite de 4
        QVERIFY2(notice().contains(QStringLiteral("Máximo de 4")), qPrintable(notice()));
        click(QStringLiteral("Arena de Batalha"), 2); // só 1 na coleção
        QVERIFY2(notice().contains(QStringLiteral("Todas as cópias")), qPrintable(notice()));
        click(QStringLiteral("Bola Mestra"), 1);
        click(QStringLiteral("Capa de Herói"), 1); // segunda ACE SPEC
        QVERIFY2(notice().contains(QStringLiteral("ACE SPEC")), qPrintable(notice()));
        click(QStringLiteral("Energia de Raio"), 12);

        QCOMPARE(stat(page, QStringLiteral("total")), QStringLiteral("18/60"));
        QCOMPARE(stat(page, QStringLiteral("pokemon")), QStringLiteral("4"));
        QCOMPARE(stat(page, QStringLiteral("basic")), QStringLiteral("4"));
        QCOMPARE(stat(page, QStringLiteral("trainers")), QStringLiteral("2"));
        QCOMPARE(stat(page, QStringLiteral("items")), QStringLiteral("1"));
        QCOMPARE(stat(page, QStringLiteral("stadiums")), QStringLiteral("1"));
        QCOMPARE(stat(page, QStringLiteral("aceSpec")), QStringLiteral("1/1"));
        QCOMPARE(stat(page, QStringLiteral("radiant")), QStringLiteral("0/1"));
        QCOMPARE(stat(page, QStringLiteral("energies")), QStringLiteral("12"));
        QCOMPARE(stat(page, QStringLiteral("basicEnergies")), QStringLiteral("12"));

        // 18 cartas: incompleto, com a pendência no painel
        auto *status = page.findChild<QLabel *>(QStringLiteral("deckStatus"));
        auto *problems = page.findChild<QLabel *>(QStringLiteral("deckProblems"));
        QCOMPARE(status->text(), QStringLiteral("Deck incompleto"));
        QVERIFY2(problems->text().contains(QStringLiteral("Faltam 42 carta(s)")), qPrintable(problems->text()));
        // A Bola Mestra (fora do Padrão nos dados de teste) aparece como pendência
        QVERIFY2(problems->text().contains(QStringLiteral("não vale(m) no formato Padrão")),
                 qPrintable(problems->text()));
        // No Expandido ela vale; mudar o formato deixa o deck com alteração pendente
        auto *format = page.findChild<QComboBox *>(QStringLiteral("deckFormat"));
        QVERIFY(format);
        format->setCurrentIndex(format->findData(int(domain::DeckFormat::Expanded)));
        emit format->activated(format->currentIndex());
        QVERIFY(!problems->text().contains(QStringLiteral("não vale")));
        format->setCurrentIndex(format->findData(int(domain::DeckFormat::Standard)));
        emit format->activated(format->currentIndex());

        // Em cima: Pokémon, Treinadores, Energias
        auto *deck = page.findChild<QListView *>(QStringLiteral("deckView"));
        QVERIFY(deck);
        QAbstractItemModel *deckModel = deck->model();
        QCOMPARE(deckModel->rowCount(), 4);
        QCOMPARE(deckModel->index(0, 0).data().toString(), QStringLiteral("Pikachu"));
        QCOMPARE(deckModel->index(3, 0).data().toString(), QStringLiteral("Energia de Raio"));
        QCOMPARE(deckModel->index(0, 0).data(ui::CardListModel::QuantityRole).toInt(), 4);

        // Coleção embaixo mostra o que sobrou fora do deck
        QCOMPARE(find(collection->model(), QStringLiteral("Pikachu")).data(ui::CardListModel::QuantityRole).toInt(),
                 1);

        // [-] no deck tira uma cópia
        deckModel->setData(deckModel->index(0, 0), 3, ui::CardListModel::QuantityRole);
        QCOMPARE(stat(page, QStringLiteral("pokemon")), QStringLiteral("3"));
        shot(&page, QStringLiteral("2-editor"));

        // Nada foi salvo sozinho
        QVERIFY(page.hasUnsavedChanges());
        QVERIFY(m_decks->loadCards(m_deckId).isEmpty());

        // Sair e cancelar: continua com as alterações
        page.setLeavePrompt([] { return DeckEditorPage::LeaveChoice::Cancel; });
        QVERIFY(!page.confirmLeave());
        QVERIFY(page.hasUnsavedChanges());

        // Sair e salvar: grava nome e cartas
        auto *nameEdit = page.findChild<QLineEdit *>(QStringLiteral("deckName"));
        QVERIFY(nameEdit);
        nameEdit->setText(QStringLiteral("Pikachu Raio"));
        page.setLeavePrompt([] { return DeckEditorPage::LeaveChoice::Save; });
        QVERIFY(page.confirmLeave());
        QVERIFY(!page.hasUnsavedChanges());
        QCOMPARE(m_decks->listDecks().first().name, QStringLiteral("Pikachu Raio"));
        QStringList order;
        const domain::DeckQuantities saved = m_decks->loadCards(m_deckId, &order);
        int total = 0;
        for (int quantity : saved)
            total += quantity;
        QCOMPARE(total, 17);
        QCOMPARE(order.first(), domain::ownedKey(QStringLiteral("sv1-1"), domain::VariantNormal));

        // Sair sem salvar: descarta; ao abrir de novo, vem o que estava salvo
        click(QStringLiteral("Pikachu"), 1); // 3 no deck, 5 na coleção
        QVERIFY(page.hasUnsavedChanges());
        page.setLeavePrompt([] { return DeckEditorPage::LeaveChoice::Discard; });
        QVERIFY(page.confirmLeave());
        page.openDeck(m_deckId, false);
        QCOMPARE(stat(page, QStringLiteral("total")), QStringLiteral("17/60"));
        QVERIFY(!page.hasUnsavedChanges());
        QVERIFY(page.confirmLeave()); // sem alterações, nem pergunta
    }

    void cardScaleResizesBothGrids()
    {
        DeckEditorPage page(m_decks.get(), &m_model, m_images.get());
        page.resize(1280, 860);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        page.openDeck(m_deckId, false);

        auto *deck = page.findChild<QListView *>(QStringLiteral("deckView"));
        auto *collection = page.findChild<QListView *>(QStringLiteral("collectionView"));
        page.setCardScale(100);
        QCoreApplication::processEvents();
        const QSize full = collection->visualRect(collection->model()->index(0, 0)).size();
        QCOMPARE(full, ui::CardDelegate::cellSize());

        page.setCardScale(50);
        QCoreApplication::processEvents();
        const QSize half = collection->visualRect(collection->model()->index(0, 0)).size();
        QVERIFY2(qAbs(half.width() - full.width() / 2) <= 1, qPrintable(QString::number(half.width())));
        QCOMPARE(deck->visualRect(deck->model()->index(0, 0)).size(), half);
        shot(&page, QStringLiteral("4-editor-50"));

        // Fora dos limites: fica no limite
        page.setCardScale(500);
        QCOMPARE(page.cardScale(), DeckEditorPage::kMaxCardScale);

        // [+] continua funcionando com a carta menor (clique é convertido)
        page.setCardScale(50);
        QCoreApplication::processEvents();
        const QModelIndex first = deck->model()->index(0, 0);
        const int before = first.data(ui::CardListModel::QuantityRole).toInt();
        const QRect cell = deck->visualRect(first);
        const QSize base = ui::CardDelegate::cellSize();
        // [+] fica no canto inferior direito da carta, a 8 px da borda (escala 1)
        const QPoint plus(cell.left() + qRound((base.width() - 8 - 15) * 0.5),
                          cell.top() + qRound((base.height() - 8 - 15) * 0.5));
        QTest::mouseClick(deck->viewport(), Qt::LeftButton, {}, plus);
        QCOMPARE(deck->model()->index(0, 0).data(ui::CardListModel::QuantityRole).toInt(), before + 1);
        page.setLeavePrompt([] { return DeckEditorPage::LeaveChoice::Discard; });
    }

    // Painel à direita: avaliação, simulação e sugestões acompanham o deck
    void magicCurveTab()
    {
        ui::DeckAnalysisView view(domain::Game::Magic, new QWidget);
        QCOMPARE(view.count(), 5);
        QCOMPARE(view.tabIndex(ui::DeckAnalysisView::EnergyTab), -1);
        QCOMPARE(view.tabText(view.tabIndex(ui::DeckAnalysisView::CurveTab)), QStringLiteral("Curva"));
        QCOMPARE(view.tabIndex(ui::DeckAnalysisView::CurveTab), 2); // logo depois da Avaliação

        domain::DeckCardType spell;
        spell.kind = domain::DeckCardKind::Creature;
        spell.manaValue = 2;
        domain::DeckCardType mountain;
        mountain.kind = domain::DeckCardKind::Land;
        const QList<analysis::DeckEntry> entries{{QStringLiteral("a"), QStringLiteral("Bear"), 4, spell},
                                                 {QStringLiteral("m"), QStringLiteral("Mountain"), 4, mountain}};
        view.setDeck(entries, domain::deckRules(domain::Game::Magic, domain::DeckFormat::Standard),
                     domain::DeckFormat::Standard);
        auto *average = view.findChild<QLabel *>(QStringLiteral("curveAverage"));
        QVERIFY(average);
        QCOMPARE(average->text(), QLocale().toString(2.0, 'f', 2));
        auto *chart = view.findChild<ui::BarChart *>(QStringLiteral("curveChart"));
        QVERIFY(chart);
        QCOMPARE(chart->bars().at(2).value, 4.0);
    }

    // Leitura completa dos tipos ainda não chegou (catálogo grande): as cartas
    // do deck são classificadas na hora, ao abrir e ao colocar
    void deckWorksBeforeCardTypesLoad()
    {
        const qint64 deckId = m_decks->createDeck(QStringLiteral("Tipos pendentes"));
        QVERIFY(deckId > 0);
        DeckEditorPage page(m_decks.get(), &m_model, m_images.get());
        page.setCardTypes({}); // como a janela faz até a thread de leitura terminar
        page.resize(1280, 860);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        page.openDeck(deckId, false);

        auto *view = page.findChild<ui::DeckAnalysisView *>(QStringLiteral("deckAnalysis"));
        auto *collection = page.findChild<QListView *>(QStringLiteral("collectionView"));
        for (int i = 0; i < 4; ++i) {
            const QModelIndex index = find(collection->model(), QStringLiteral("Pikachu"));
            QVERIFY(index.isValid());
            collection->scrollTo(index);
            QTest::mouseClick(collection->viewport(), Qt::LeftButton, {}, collection->visualRect(index).center());
        }
        QCOMPARE(view->analysis().total, 4);
        QCOMPARE(view->analysis().basics, 4);
        QCOMPARE(page.findChild<QLabel *>(QStringLiteral("stat:unknown"))->text(), QStringLiteral("0"));

        // Reaberto, ainda sem a leitura completa: continua classificado
        QVERIFY(page.save());
        DeckEditorPage reopened(m_decks.get(), &m_model, m_images.get());
        reopened.setCardTypes({});
        reopened.openDeck(deckId, false);
        auto *reopenedView = reopened.findChild<ui::DeckAnalysisView *>(QStringLiteral("deckAnalysis"));
        QCOMPARE(reopenedView->analysis().basics, 4);
        QVERIFY(m_decks->deleteDeck(deckId)); // os próximos testes contam os decks
    }

    void analysisPanelFollowsDeck()
    {
        const qint64 deckId = m_decks->createDeck(QStringLiteral("Análise"));
        QVERIFY(deckId > 0);
        DeckEditorPage page(m_decks.get(), &m_model, m_images.get());
        page.resize(1280, 860);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        page.openDeck(deckId, false);

        auto *view = page.findChild<ui::DeckAnalysisView *>(QStringLiteral("deckAnalysis"));
        QVERIFY(view);
        QCOMPARE(view->tabText(view->tabIndex(ui::DeckAnalysisView::SummaryTab)), QStringLiteral("Resumo"));
        QCOMPARE(view->count(), 6); // Pokémon: Energia e Atacantes; Curva só em Magic
        QCOMPARE(view->tabIndex(ui::DeckAnalysisView::CurveTab), -1);
        QCOMPARE(view->tabText(view->tabIndex(ui::DeckAnalysisView::EnergyTab)), QStringLiteral("Energia"));
        QCOMPARE(view->tabIndex(ui::DeckAnalysisView::EnergyTab), 2); // logo depois da Avaliação
        QCOMPARE(view->tabIndex(ui::DeckAnalysisView::AttackersTab), 3);
        QVERIFY(page.findChild<QLabel *>(QStringLiteral("stat:averageAttackCost")));
        QVERIFY(!page.findChild<QLabel *>(QStringLiteral("stat:averageMana")));
        QCOMPARE(view->analysis().total, 0);

        auto *collection = page.findChild<QListView *>(QStringLiteral("collectionView"));
        auto click = [&](const QString &name, int times) {
            for (int i = 0; i < times; ++i) {
                const QModelIndex index = find(collection->model(), name);
                QVERIFY2(index.isValid(), qPrintable(name));
                collection->scrollTo(index);
                QTest::mouseClick(collection->viewport(), Qt::LeftButton, {}, collection->visualRect(index).center());
            }
        };
        click(QStringLiteral("Pikachu"), 4);
        click(QStringLiteral("Energia de Raio"), 8);

        // Avaliação: total e notas na hora
        QCOMPARE(view->analysis().total, 12);
        QCOMPARE(view->analysis().basics, 4);
        QVERIFY(!view->analysis().scores.isEmpty());
        view->setCurrentIndex(view->tabIndex(ui::DeckAnalysisView::EvaluationTab));
        auto *overall = page.findChild<QLabel *>(QStringLiteral("overallScore"));
        QVERIFY(overall);
        QCOMPARE(overall->text(), QString::number(view->analysis().overall));

        // Simulação: botão joga as partidas
        view->setCurrentIndex(view->tabIndex(ui::DeckAnalysisView::SimulationTab));
        auto *simulate = page.findChild<QPushButton *>(QStringLiteral("simulate"));
        QVERIFY(simulate && simulate->isEnabled());
        simulate->click();
        QVERIFY(view->simulation().games > 0);
        QVERIFY(!page.findChild<QLabel *>(QStringLiteral("simulationResult"))->text().isEmpty());

        // Sugestões: Raichu evolui de Pikachu, que está no deck
        view->setCurrentIndex(view->tabIndex(ui::DeckAnalysisView::SuggestionsTab));
        QStringList names;
        for (const analysis::Suggestion &s : view->suggestions())
            names << s.name;
        QVERIFY2(names.contains(QStringLiteral("Raichu")), qPrintable(names.join(u',')));
        auto *list = page.findChild<QListWidget *>(QStringLiteral("suggestions"));
        QVERIFY(list);
        QCOMPARE(list->count(), int(view->suggestions().size()));

        // Mudou o deck: a simulação fica marcada como desatualizada
        click(QStringLiteral("Energia de Raio"), 1);
        QVERIFY(page.findChild<QLabel *>(QStringLiteral("simulationStatus"))->text().contains(QStringLiteral("mudou")));
        page.setLeavePrompt([] { return DeckEditorPage::LeaveChoice::Discard; });
        QVERIFY(page.confirmLeave());
        QVERIFY(m_decks->deleteDeck(deckId));
    }

    void listShowsSavedDeck()
    {
        DeckListPage page(m_decks.get(), &m_model, m_images.get());
        page.resize(1280, 800);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        page.reload();
        auto *list = page.findChild<QListWidget *>();
        QCOMPARE(list->count(), 2);
        QCOMPARE(list->item(1)->text(), QStringLiteral("Pikachu Raio"));
        QCOMPARE(list->item(1)->data(ui::DeckTileDelegate::CardCountRole).toInt(), 17);
        shot(&page, QStringLiteral("3-lista"));
    }

    void optionsButtonFavoriteDuplicateRemove()
    {
        DeckListPage page(m_decks.get(), &m_model, m_images.get());
        page.resize(1280, 800);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        page.reload();
        auto *list = page.findChild<QListWidget *>();
        QSignalSpy opened(&page, &DeckListPage::deckOpened);

        // Clica no ⋮ do deck e escolhe a ação pelo texto
        QString chosen;
        QStringList offered;
        page.setMenuRunner([&](QMenu *menu, const QPoint &) {
            offered.clear();
            for (QAction *action : menu->actions()) {
                if (!action->isSeparator())
                    offered << action->text();
            }
            for (QAction *action : menu->actions()) {
                if (action->text().contains(chosen)) {
                    action->trigger();
                    return;
                }
            }
        });
        auto clickOptions = [&](int row, const QString &action) {
            chosen = action;
            const QRect button = ui::DeckTileDelegate::menuButtonRect(list->visualItemRect(list->item(row)));
            QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, button.center());
        };

        clickOptions(1, QStringLiteral("Duplicar"));
        QCOMPARE(offered, (QStringList{QStringLiteral("★ Favoritar"), QStringLiteral("Cor do deck"),
                                       QStringLiteral("Carta da capa…"),
                                       QStringLiteral("Duplicar"), QStringLiteral("Remover…")}));
        QCOMPARE(opened.count(), 0); // o ⋮ não abre o deck
        QCOMPARE(list->count(), 3);
        // Cópia é a mais recente: vem logo depois de "Criar Deck"
        QCOMPARE(list->item(1)->text(), QStringLiteral("Pikachu Raio (cópia)"));
        QCOMPARE(list->item(1)->data(ui::DeckTileDelegate::CardCountRole).toInt(), 17);

        // Favoritar o original: passa para a frente
        clickOptions(2, QStringLiteral("Favoritar"));
        QCOMPARE(list->item(1)->text(), QStringLiteral("Pikachu Raio"));
        QVERIFY(list->item(1)->data(ui::DeckTileDelegate::FavoriteRole).toBool());
        shot(&page, QStringLiteral("5-lista-favorito"));
        clickOptions(1, QStringLiteral("Duplicar")); // abre o menu para ver o texto
        QVERIFY(offered.contains(QStringLiteral("☆ Remover dos favoritos")));
        QCOMPARE(list->count(), 4);

        // Remover: cancelar mantém; confirmar apaga
        bool confirm = false;
        page.setDeleteConfirmation([&](const QString &) { return confirm; });
        clickOptions(list->count() - 1, QStringLiteral("Remover"));
        QCOMPARE(list->count(), 4);
        confirm = true;
        clickOptions(list->count() - 1, QStringLiteral("Remover"));
        QCOMPARE(list->count(), 3);
        QCOMPARE(m_decks->listDecks().size(), 2);
    }

    void deckColorFromOptionsMenu()
    {
        DeckListPage page(m_decks.get(), &m_model, m_images.get());
        page.resize(1280, 800);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        page.reload();
        auto *list = page.findChild<QListWidget *>();
        QVERIFY(list->count() >= 2);
        const qint64 deckId = list->item(1)->data(ui::DeckTileDelegate::DeckIdRole).toLongLong();

        // Escolhe uma ação do submenu "Cor do deck" pelo objectName
        QString chosen;
        QStringList checked;
        page.setMenuRunner([&](QMenu *menu, const QPoint &) {
            auto *colors = menu->findChild<QMenu *>(QStringLiteral("deckColorMenu"));
            QVERIFY(colors);
            checked.clear();
            for (QAction *action : colors->actions()) {
                if (action->isChecked())
                    checked << action->text();
            }
            for (QAction *action : colors->actions()) {
                if (action->objectName() == chosen || action->text() == chosen) {
                    action->trigger();
                    return;
                }
            }
        });
        auto pick = [&](const QString &action) {
            chosen = action;
            for (int row = 0; row < list->count(); ++row) {
                if (list->item(row)->data(ui::DeckTileDelegate::DeckIdRole).toLongLong() == deckId) {
                    const QRect button = ui::DeckTileDelegate::menuButtonRect(list->visualItemRect(list->item(row)));
                    QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, button.center());
                    return;
                }
            }
            QFAIL("deck sumiu da lista");
        };
        auto colorsOf = [&] {
            for (const domain::DeckSummary &deck : m_decks->listDecks()) {
                if (deck.id == deckId)
                    return deck.colors;
            }
            return QList<domain::ElementType>{};
        };
        using domain::ElementType;

        pick(QStringLiteral("color:lightning"));
        QCOMPARE(checked, QStringList{QStringLiteral("Sem cor")}); // começa sem cor
        pick(QStringLiteral("color:psychic"));
        QCOMPARE(colorsOf(), (QList<ElementType>{ElementType::Lightning, ElementType::Psychic}));
        shot(&page, QStringLiteral("6-lista-cores"));
        // Terceira cor troca a segunda; marcar de novo desmarca
        pick(QStringLiteral("color:fire"));
        QCOMPARE(colorsOf(), (QList<ElementType>{ElementType::Lightning, ElementType::Fire}));
        QCOMPARE(checked, (QStringList{QStringLiteral("Elétrico"), QStringLiteral("Psíquico")}));
        pick(QStringLiteral("color:lightning"));
        QCOMPARE(colorsOf(), QList<ElementType>{ElementType::Fire});
        pick(QStringLiteral("Sem cor"));
        QVERIFY(colorsOf().isEmpty());
    }

    void deckFormatAndCoverFromOptionsMenu()
    {
        DeckListPage page(m_decks.get(), &m_model, m_images.get());
        page.resize(1280, 800);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        page.reload();
        auto *list = page.findChild<QListWidget *>();
        QVERIFY(list->count() >= 2);
        const qint64 deckId = list->item(1)->data(ui::DeckTileDelegate::DeckIdRole).toLongLong();
        QCOMPARE(list->item(1)->data(ui::DeckTileDelegate::FormatRole).toString(), QStringLiteral("Padrão"));

        // Diálogo trocado: devolve `answer`
        QStringList offeredCards;
        QString currentCover;
        std::optional<QString> answer;
        page.setCoverChooser([&](const QStringList &cardIds, const QString &current) {
            offeredCards = cardIds;
            currentCover = current;
            return answer;
        });
        page.setMenuRunner([&](QMenu *menu, const QPoint &) {
            auto *action = menu->findChild<QAction *>(QStringLiteral("deckCoverAction"));
            QVERIFY(action && action->isEnabled());
            action->trigger();
        });
        auto summaryOf = [&] {
            for (const domain::DeckSummary &deck : m_decks->listDecks()) {
                if (deck.id == deckId)
                    return deck;
            }
            return domain::DeckSummary{};
        };
        auto openCoverMenu = [&] {
            for (int row = 0; row < list->count(); ++row) {
                if (list->item(row)->data(ui::DeckTileDelegate::DeckIdRole).toLongLong() == deckId) {
                    const QRect button = ui::DeckTileDelegate::menuButtonRect(list->visualItemRect(list->item(row)));
                    QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, button.center());
                    return;
                }
            }
            QFAIL("deck sumiu da lista");
        };

        const QString automatic = summaryOf().coverCardId;
        openCoverMenu(); // cancelar não muda
        QVERIFY(offeredCards.size() >= 2);
        QCOMPARE(currentCover, automatic);
        QCOMPARE(offeredCards.first(), automatic);
        QCOMPARE(summaryOf().coverCardId, automatic);

        answer = offeredCards.last();
        openCoverMenu();
        QCOMPARE(summaryOf().coverCardId, offeredCards.last());
        QVERIFY(summaryOf().coverManual);
        shot(&page, QStringLiteral("7-lista-capa"));

        answer = QString(); // automática
        openCoverMenu();
        QCOMPARE(summaryOf().coverCardId, automatic);
        QVERIFY(!summaryOf().coverManual);
    }

private:
    static QModelIndex find(QAbstractItemModel *model, const QString &name)
    {
        for (int row = 0; row < model->rowCount(); ++row) {
            if (model->index(row, 0).data().toString() == name)
                return model->index(row, 0);
        }
        return {};
    }

    static QString stat(const QWidget &page, const QString &name)
    {
        auto *label = page.findChild<QLabel *>(QStringLiteral("stat:") + name);
        return label ? label->text() : QStringLiteral("<sem rótulo %1>").arg(name);
    }

    static void shot(QWidget *page, const QString &name)
    {
        const QString dir = qEnvironmentVariable("VX_DECK_SHOTS");
        if (!dir.isEmpty())
            page->grab().save(dir + u'/' + name + QStringLiteral(".png"));
    }

    storage::Database m_db{QStringLiteral("tst_deck_pages")};
    QTemporaryDir m_library;
    QNetworkAccessManager m_network;
    std::unique_ptr<storage::CatalogRepository> m_catalog;
    std::unique_ptr<storage::ImageRepository> m_imageRecords;
    std::unique_ptr<services::ImageLibrary> m_imageLibrary;
    std::unique_ptr<ui::ImageCache> m_images;
    std::unique_ptr<storage::DeckRepository> m_decks;
    ui::CardListModel m_model;
    qint64 m_deckId = 0;
};

QTEST_MAIN(TestDeckPages)
#include "tst_deck_pages.moc"
