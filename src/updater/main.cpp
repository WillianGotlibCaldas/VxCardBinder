#include "progress_window.h"
#include "updater_protocol.h"
#include "updater_service.h"

#include "foundation/crash_log.h"
#include "foundation/app_paths.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QLocalSocket>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

// VxCardBinderUpdater: programa à parte que atualiza catálogo, detalhes e
// imagens das bibliotecas. A janela do catálogo (VxCardBinder) o abre ao
// iniciar e conversa com ele pelo canal local; nada do download roda no
// processo dela.
int main(int argc, char *argv[])
{
    vx::foundation::installCrashLog(vx::foundation::crashLogDir());

#ifdef Q_OS_WIN
    // Baixar e gravar não disputa CPU com a janela do catálogo
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
#endif

    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("VxCardBinder"));
    QApplication::setOrganizationName(QStringLiteral("VxCardBinder"));
    QApplication::setApplicationDisplayName(QStringLiteral("VxCardBinder — Atualizador"));
    QApplication::setApplicationVersion(QStringLiteral(VXCARDBINDER_VERSION));
    // Escondida na bandeja a janela não conta como "última janela"
    QApplication::setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Atualizador de catálogo e imagens do VxCardBinder"));
    parser.addHelpOption();
    const QCommandLineOption libraryOption(QString::fromLatin1(updater::kLibraryOption),
                                           QStringLiteral("Biblioteca a atualizar."), QStringLiteral("id"));
    const QCommandLineOption showOption(QString::fromLatin1(updater::kShowOption),
                                        QStringLiteral("Abre com a janela de progresso visível."));
    parser.addOption(libraryOption);
    parser.addOption(showOption);
    parser.process(app);

    UpdaterService service;
    QString error;
    if (!service.listen(&error)) {
        // Já existe um atualizador: só pede para ele mostrar a janela
        if (parser.isSet(showOption)) {
            QLocalSocket socket;
            socket.connectToServer(updater::serverName());
            if (socket.waitForConnected(1000)) {
                socket.write(updater::encode({{QStringLiteral("cmd"), QStringLiteral("show")}}));
                socket.waitForBytesWritten(1000);
            }
        }
        return 0;
    }

    ProgressWindow window(&service);
    QObject::connect(&window, &ProgressWindow::quitRequested, &app, [&service, &app] {
        service.announceQuit();
        app.quit();
    });
    QObject::connect(&service, &UpdaterService::idle, &app, &QApplication::quit);

    if (parser.isSet(libraryOption))
        service.ensureLibrary(parser.value(libraryOption));
    if (parser.isSet(showOption))
        window.showAndRaise();
    else if (ProgressWindow::showOnStart())
        window.showMinimizedWithoutFocus();

    return app.exec();
}
