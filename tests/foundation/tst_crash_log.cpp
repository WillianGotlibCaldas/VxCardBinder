#include "foundation/crash_log.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

// Trava de propósito. Fora de linha, para aparecer pelo nome na pilha.
#ifdef _MSC_VER
__declspec(noinline)
#endif
void crashOnPurpose()
{
    volatile int *invalid = nullptr;
    *invalid = 42;
}

} // namespace

class TestCrashLog : public QObject
{
    Q_OBJECT

private slots:
    void writesStackAndMinidump()
    {
#ifndef Q_OS_WIN
        QSKIP("Registro de travamento só existe no Windows");
#else
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        // O próprio executável, em modo "--crash", instala o registro e trava
        QProcess child;
        child.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--crash"), dir.path()});
        QVERIFY(child.waitForFinished(30000));
        QCOMPARE(child.exitStatus(), QProcess::CrashExit);

        const QStringList logs = QDir(dir.path()).entryList({QStringLiteral("crash-*.txt")}, QDir::Files);
        QCOMPARE(logs.size(), 1);
        const QStringList dumps = QDir(dir.path()).entryList({QStringLiteral("crash-*.dmp")}, QDir::Files);
        QCOMPARE(dumps.size(), 1);
        QVERIFY(QFileInfo(dir.filePath(dumps.first())).size() > 0);

        QFile log(dir.filePath(logs.first()));
        QVERIFY(log.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(log.readAll());
        QVERIFY2(text.contains(QStringLiteral("0xC0000005")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("escrita")), qPrintable(text));
        // Com o PDB ao lado do teste, a função que travou aparece pelo nome
        QVERIFY2(text.contains(QStringLiteral("crashOnPurpose")), qPrintable(text));
#endif
    }
};

int main(int argc, char *argv[])
{
    if (argc == 3 && qstrcmp(argv[1], "--crash") == 0) {
#ifdef Q_OS_WIN
        // Sem a janela "parou de funcionar" do Windows
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#endif
        vx::foundation::installCrashLog(QString::fromLocal8Bit(argv[2]));
        crashOnPurpose();
        return 0;
    }

    QCoreApplication app(argc, argv);
    TestCrashLog test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_crash_log.moc"
