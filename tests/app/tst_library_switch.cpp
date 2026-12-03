#include "library_session.h"
#include "main_window.h"

#include "foundation/app_paths.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QFileInfo>
#include <QMenuBar>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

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
        QVERIFY(QFileInfo::exists(vx::foundation::databaseFilePath(QStringLiteral("magic"))));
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
        QVERIFY(QFileInfo::exists(vx::foundation::databaseFilePath(QStringLiteral("pokemon"))));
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
