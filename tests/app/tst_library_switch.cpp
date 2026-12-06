#include "help_dialogs.h"
#include "home_window.h"
#include "library_session.h"
#include "main_window.h"

#include "foundation/app_paths.h"
#include "storage/library_stats.h"
#include "ui/game_emblem.h"
#include "ui/menu_art.h"

#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QTreeWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlQuery>

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QFileInfo>
#include <QMenuBar>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBrowser>
#include <QToolBar>

#include <algorithm>
#include <memory>

// Troca de biblioteca (Arquivo > Biblioteca) sem reiniciar: cada jogo com base
// própria, a anterior fechada só depois que a nova abre.
class TestLibrarySwitch : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        // Configurações isoladas das do programa
        QCoreApplication::setOrganizationName(QStringLiteral("VxCardBinderTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_library_switch"));
    }

    void init()
    {
        m_root = std::make_unique<QTemporaryDir>();
        QVERIFY(m_root->isValid());
        qputenv("APPDATA", QFile::encodeName(m_root->filePath(QStringLiteral("roaming"))));
        qputenv("LOCALAPPDATA", QFile::encodeName(m_root->filePath(QStringLiteral("local"))));
        QSettings().clear();
    }

    void cleanup()
    {
        QSettings().clear();
        m_root.reset();
    }

    void switchesLiveAndKeepsSeparateBases()
    {
        LibrarySwitcher switcher;
        QVERIFY(switcher.switchTo(QStringLiteral("magic")));
        QCOMPARE(switcher.current()->info().id, QStringLiteral("magic"));
        QVERIFY(switcher.current()->window()->windowTitle().contains(QStringLiteral("Magic")));
        QVERIFY(QFileInfo::exists(vx::foundation::userDatabasePath(QStringLiteral("magic"))));
        // Editor de deck com os formatos e as cores de Magic
        auto *formats = switcher.current()->window()->findChild<QComboBox *>(QStringLiteral("deckFormat"));
        QVERIFY(formats);
        QCOMPARE(formats->count(), 8);
        QVERIFY(switcher.current()->window()->findChild<QWidget *>(QStringLiteral("element11"))); // Branco
        QVERIFY(!switcher.current()->window()->findChild<QWidget *>(QStringLiteral("element0"))); // Planta

        QVERIFY(switcher.switchTo(QStringLiteral("pokemon")));
        formats = switcher.current()->window()->findChild<QComboBox *>(QStringLiteral("deckFormat"));
        QVERIFY(formats);
        QCOMPARE(formats->count(), 3);
        QCOMPARE(switcher.current()->info().id, QStringLiteral("pokemon"));
        QVERIFY(QFileInfo::exists(vx::foundation::userDatabasePath(QStringLiteral("pokemon"))));
        QCOMPARE(LibrarySwitcher::savedLibraryId(), QStringLiteral("pokemon"));

        // Reabrir uma biblioteca já usada (mesma conexão com o banco)
        QVERIFY(switcher.switchTo(QStringLiteral("magic")));
        QCOMPARE(switcher.current()->info().id, QStringLiteral("magic"));
        QCOMPARE(LibrarySwitcher::savedLibraryId(), QStringLiteral("magic"));
    }

    void fileMenuRequestsOtherLibrary()
    {
        LibrarySwitcher switcher;
        QVERIFY(switcher.switchTo(QStringLiteral("magic")));
        MainWindow *window = switcher.current()->window();

        const QList<QAction *> menus = window->menuBar()->actions();
        QVERIFY(!menus.isEmpty());
        QCOMPARE(menus.first()->text(), QStringLiteral("&Arquivo"));
        QAction *pokemon = nullptr;
        for (QAction *action : window->findChildren<QAction *>()) {
            if (action->data().toString() == QStringLiteral("pokemon"))
                pokemon = action;
        }
        QVERIFY(pokemon);
        QVERIFY(!pokemon->isChecked());

        // O pedido chega pelo menu; a troca roda depois do evento
        pokemon->trigger();
        QTRY_COMPARE(switcher.current()->info().id, QStringLiteral("pokemon"));
        QVERIFY(switcher.current()->window()->isVisible());
    }

    // Tela inicial: um card por cardgame da lista, com logo, nome e números
    void homeHasOneCardPerGame()
    {
        HomeWindow home;
        // Logo do programa no lugar do título e ícone embutido
        auto *appLogo = home.findChild<QLabel *>(QStringLiteral("appLogo"));
        QVERIFY(appLogo);
        QVERIFY(!appLogo->pixmap().isNull());
        QVERIFY(appLogo->text().isEmpty());
        QVERIFY(!QIcon(QStringLiteral(":/vx/branding/app_icon.png")).pixmap(32, 32).isNull());
        for (const vx::foundation::LibraryInfo &info : vx::foundation::libraries()) {
            QPushButton *card = home.card(info.id);
            QVERIFY2(card, qPrintable(info.id));
            auto *logo = card->findChild<QLabel *>(QStringLiteral("gameLogo_%1").arg(info.id));
            QVERIFY(logo);
            QVERIFY(!logo->pixmap().isNull());
        }
        QCOMPARE(home.findChildren<QPushButton *>(QRegularExpression(QStringLiteral("^gameCard_"))).size(),
                 vx::foundation::libraries().size());

        // Biblioteca nunca aberta: sem base, sem números
        home.refresh();
        auto *stats = home.findChild<QLabel *>(QStringLiteral("gameStats_magic"));
        QVERIFY(stats);
        QCOMPARE(stats->text(), QStringLiteral("Ainda não aberta"));
        QVERIFY(!QFileInfo::exists(vx::foundation::userDatabasePath(QStringLiteral("magic"))));
    }

    void homeShowsDecksAndCollection()
    {
        {
            // Cria a base e grava 1 deck e 3 cópias de 2 cartas
            LibrarySwitcher switcher;
            QVERIFY(switcher.switchTo(QStringLiteral("pokemon")));
        }
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("seed"));
            db.setDatabaseName(vx::foundation::userDatabasePath(QStringLiteral("pokemon")));
            QVERIFY(db.open());
            QSqlQuery query(db);
            QVERIFY(query.exec(QStringLiteral("INSERT INTO decks (name) VALUES ('Teste')")));
            QVERIFY(query.exec(QStringLiteral("INSERT INTO owned_cards (card_id, variant, quantity)"
                                              " VALUES ('a', 1, 2), ('b', 1, 1)")));
            db.close();
        }
        QSqlDatabase::removeDatabase(QStringLiteral("seed"));

        const vx::storage::LibraryStats stats =
            vx::storage::readLibraryStats(vx::foundation::userDatabasePath(QStringLiteral("pokemon")));
        QVERIFY(stats.exists);
        QCOMPARE(stats.decks, 1);
        QCOMPARE(stats.ownedCopies, 3);
        QCOMPARE(stats.ownedCards, 2);

        HomeWindow home;
        home.refresh();
        const QString text = home.findChild<QLabel *>(QStringLiteral("gameStats_pokemon"))->text();
        QVERIFY2(text.contains(QStringLiteral("1 deck")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("3 cartas na coleção")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("2 diferentes")), qPrintable(text));
    }

    // Menu do jogo: logo no topo (arquivo do Pokémon; emblema e nome no Magic)
    // e as áreas Decks e Coleção com fundo próprio
    void gameMenuShowsLogoAndArt()
    {
        QVERIFY(vx::ui::hasLogoFile(QStringLiteral("pokemon")));
        QVERIFY(vx::ui::hasLogoFile(QStringLiteral("magic")));
        QVERIFY(!vx::ui::hasLogoFile(QStringLiteral("jogo-sem-logo")));
        QVERIFY(!vx::ui::gameLogo(QStringLiteral("jogo-sem-logo"), QStringLiteral("Jogo"), Qt::blue, QSize(96, 96)).isNull());

        LibrarySwitcher switcher;
        QVERIFY(switcher.switchTo(QStringLiteral("pokemon")));
        MainWindow *window = switcher.current()->window();
        auto *logo = window->findChild<QLabel *>(QStringLiteral("menuLogo"));
        QVERIFY(logo);
        QCOMPARE(logo->pixmap().deviceIndependentSize().toSize(), QSize(440, 200));
        QVERIFY(window->findChild<QPushButton *>(QStringLiteral("menuEntryDecks")));
        QVERIFY(window->findChild<QPushButton *>(QStringLiteral("menuEntryCollection")));

        // Início é um ícone de casa, sem texto
        auto *home = window->findChild<QPushButton *>(QStringLiteral("homeButton"));
        QVERIFY(home);
        QVERIFY(home->text().isEmpty());
        QVERIFY(!home->icon().isNull());

        QVERIFY(switcher.switchTo(QStringLiteral("magic")));
        window = switcher.current()->window();
        logo = window->findChild<QLabel *>(QStringLiteral("menuLogo"));
        QVERIFY(logo);
        QCOMPARE(logo->pixmap().deviceIndependentSize().toSize(), QSize(440, 200));

        // Arte desenhada (sem arquivo) não fica vazia
        const QImage art = vx::ui::menuArt(vx::ui::MenuArt::Decks, QStringLiteral("magic"), Qt::red, QSize(200, 120)).toImage();
        QVERIFY(art.pixelColor(100, 60).alpha() > 0);
    }

    // Menus no lugar da barra de navegação
    void menusReplaceNavigationBar()
    {
        LibrarySwitcher switcher;
        QVERIFY(switcher.switchTo(QStringLiteral("pokemon")));
        MainWindow *window = switcher.current()->window();
        QStringList titles;
        for (QAction *menu : window->menuBar()->actions())
            titles << menu->text();
        QCOMPARE(titles, (QStringList{QStringLiteral("&Arquivo"), QStringLiteral("&Exibir"), QStringLiteral("&Catálogo"),
                                      QStringLiteral("A&juda")}));
        QVERIFY(window->findChildren<QToolBar *>().isEmpty());

        // Exibir > Decks leva à lista de decks
        QAction *decks = nullptr;
        for (QAction *action : window->findChildren<QAction *>()) {
            if (action->text() == QStringLiteral("&Decks"))
                decks = action;
        }
        QVERIFY(decks);
        QCOMPARE(decks->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_3));
    }

    // Busca no topo do menu de coleções, nos dois jogos
    void setSearchInBothGames()
    {
        LibrarySwitcher switcher;
        for (const QString &id : {QStringLiteral("pokemon"), QStringLiteral("magic")}) {
            QVERIFY(switcher.switchTo(id));
            MainWindow *window = switcher.current()->window();
            auto *search = window->findChild<QLineEdit *>(QStringLiteral("setSearch"));
            QVERIFY2(search, qPrintable(id));
            QVERIFY(search->isClearButtonEnabled());
            auto *tree = window->findChild<QTreeWidget *>();
            QVERIFY(tree);
            QCOMPARE(search->parentWidget(), tree->parentWidget()); // logo acima da lista
            // Texto sem coleção: só "Todas" fica à vista
            search->setText(QStringLiteral("zzz-nenhuma-colecao"));
            QTRY_VERIFY([&] {
                for (int i = 1; i < tree->topLevelItemCount(); ++i) {
                    if (!tree->topLevelItem(i)->isHidden())
                        return false;
                }
                return true;
            }());
            QVERIFY(tree->topLevelItemCount() == 0 || !tree->topLevelItem(0)->isHidden());
        }
    }

    // Novidades: CHANGELOG embutido, com a versão atual no topo
    void changelogMatchesVersion()
    {
        const QList<ChangelogEntry> entries = builtInChangelog();
        QVERIFY(!entries.isEmpty());
        // Subiu o VERSION? Escreva a seção da nova versão no CHANGELOG.md
        QCOMPARE(entries.first().version, QStringLiteral(VXCARDBINDER_VERSION));
        QVERIFY(!entries.first().body.isEmpty());

        const QList<ChangelogEntry> parsed = parseChangelog(
            QStringLiteral("# Título\r\n\r\ntexto solto\r\n## 2.0.0\r\n* novo\r\n\r\n## 1.0.0\r\n* antigo\r\n"));
        QCOMPARE(parsed.size(), 2);
        QCOMPARE(parsed.at(0).version, QStringLiteral("2.0.0"));
        QCOMPARE(parsed.at(0).body, QStringLiteral("* novo"));
        QCOMPARE(parsed.at(1).body, QStringLiteral("* antigo"));

        // Versão atual em destaque; as outras em "Versões anteriores"
        const QString markdown = WhatsNewDialog::renderMarkdown(parsed, QStringLiteral("1.0.0"));
        QVERIFY(markdown.startsWith(QStringLiteral("* antigo")));
        QVERIFY(markdown.contains(QStringLiteral("## Versões anteriores")));
        QVERIFY(markdown.contains(QStringLiteral("### 2.0.0")));
    }

    void whatsNewOncePerVersion()
    {
        QVERIFY(WhatsNewDialog::isNewVersion(QStringLiteral("1.0.0"))); // nunca vista
        WhatsNewDialog::markSeen(QStringLiteral("1.0.0"));
        QVERIFY(!WhatsNewDialog::isNewVersion(QStringLiteral("1.0.0")));
        QVERIFY(WhatsNewDialog::isNewVersion(QStringLiteral("1.0.1"))); // atualizou

        WhatsNewDialog dialog(builtInChangelog(), QStringLiteral(VXCARDBINDER_VERSION));
        auto *title = dialog.findChild<QLabel *>(QStringLiteral("whatsNewTitle"));
        QVERIFY(title);
        QVERIFY(title->text().contains(QStringLiteral(VXCARDBINDER_VERSION)));
        QVERIFY(!dialog.findChild<QTextBrowser *>(QStringLiteral("whatsNewText"))->toPlainText().isEmpty());
    }

    void statsTextWording()
    {
        QCOMPARE(HomeWindow::statsText(true, 0, 0, 0), QStringLiteral("0 decks\nNenhuma carta na coleção"));
        QCOMPARE(HomeWindow::statsText(true, 2, 1, 1), QStringLiteral("2 decks\n1 carta na coleção"));
        QCOMPARE(HomeWindow::statsText(true, 1, 5, 5), QStringLiteral("1 deck\n5 cartas na coleção"));
        QCOMPARE(vx::ui::gameInitials(QStringLiteral("Lorcana")), QStringLiteral("L"));
        QCOMPARE(vx::ui::gameInitials(QStringLiteral("One Piece")), QStringLiteral("OP"));
    }

    // Card escolhido abre a biblioteca; "Início" fecha e pede a tela inicial
    void cardOpensLibraryAndHomeReturns()
    {
        LibrarySwitcher switcher;
        HomeWindow home;
        connect(&home, &HomeWindow::libraryChosen, &switcher, [&switcher, &home](const QString &id) {
            if (switcher.switchTo(id, home.saveGeometry()))
                home.hide();
        });
        QSignalSpy homeSpy(&switcher, &LibrarySwitcher::homeRequested);
        connect(&switcher, &LibrarySwitcher::homeRequested, &home, [&home] { home.show(); });
        home.show();

        home.card(QStringLiteral("magic"))->click();
        QVERIFY(switcher.current());
        QCOMPARE(switcher.current()->info().id, QStringLiteral("magic"));
        QVERIFY(!home.isVisible());

        // Botão "‹ Início" do menu da biblioteca
        auto *back = switcher.current()->window()->findChild<QPushButton *>(QStringLiteral("homeButton"));
        QVERIFY(back);
        back->click();
        QTRY_COMPARE(homeSpy.count(), 1);
        QVERIFY(!switcher.current());
        QVERIFY(home.isVisible());
        // A biblioteca fecha em segundo plano, sem travar a tela inicial
        QTRY_COMPARE(switcher.closingCount(), 0);

        // Outra biblioteca a partir da tela inicial
        home.card(QStringLiteral("pokemon"))->click();
        QCOMPARE(switcher.current()->info().id, QStringLiteral("pokemon"));
    }

    void unknownLibraryOpensDefault()
    {
        LibrarySwitcher switcher;
        QCOMPARE(LibrarySwitcher::savedLibraryId(), QStringLiteral("pokemon"));
        QVERIFY(switcher.switchTo(QStringLiteral("nao-existe")));
        QCOMPARE(switcher.current()->info().id, QStringLiteral("pokemon"));
    }

private:
    std::unique_ptr<QTemporaryDir> m_root;
};

QTEST_MAIN(TestLibrarySwitch)
#include "tst_library_switch.moc"
