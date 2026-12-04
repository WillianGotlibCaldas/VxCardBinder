#include "help_dialogs.h"
#include "home_window.h"
#include "library_session.h"

#include "foundation/app_paths.h"
#include "foundation/crash_log.h"
#include "foundation/libraries.h"
#include "services/image_library.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QIcon>
#include <QMessageBox>
#include <QTimer>

namespace {

// Diagnóstico de travadas da janela: um timer curto na thread da janela; se
// ele atrasa, algo segurou a thread. Desligado sem a variável de ambiente.
class StallWatch
{
public:
    explicit StallWatch(const QString &logPath)
    {
        if (logPath.isEmpty())
            return;
        m_log.setFileName(logPath);
        if (!m_log.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
            return;
        m_clock.start();
        m_last = 0;
        m_timer.setTimerType(Qt::PreciseTimer);
        m_timer.setInterval(kTickMs);
        QObject::connect(&m_timer, &QTimer::timeout, [this] {
            const qint64 now = m_clock.elapsed();
            const qint64 gap = now - m_last - kTickMs;
            if (gap >= kStallMs) {
                m_log.write(QStringLiteral("%1 stall %2ms\n").arg(now).arg(gap).toUtf8());
                m_log.flush();
            }
            m_last = now;
        });
        m_timer.start();
    }

private:
    static constexpr int kTickMs = 10;
    static constexpr int kStallMs = 50;
    QFile m_log;
    QElapsedTimer m_clock;
    QTimer m_timer;
    qint64 m_last = 0;
};

} // namespace

int main(int argc, char *argv[])
{
    // Se o programa travar, grava a pilha e um minidump em
    // %LOCALAPPDATA%\VxCardBinder\crashes
    vx::foundation::installCrashLog(vx::foundation::crashLogDir());

    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("VxCardBinder"));
    QApplication::setOrganizationName(QStringLiteral("VxCardBinder"));
    QApplication::setApplicationVersion(QStringLiteral(VXCARDBINDER_VERSION));
    // Ícone de todas as janelas (o do executável vem de VxCardBinder.rc)
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/vx/branding/app_icon.png")));

    // Antes das bibliotecas por jogo tudo era Pokémon e ficava na raiz:
    // leva base, imagens e downloads para a pasta da biblioteca Pokémon.
    const QString legacyId = vx::foundation::legacyLibraryId();
    QString error;
    if (!vx::foundation::migrateLegacyLayout(legacyId, &error)) {
        QMessageBox::critical(nullptr, QStringLiteral("VxCardBinder"), error);
        return 1;
    }
    // Regra R4: aproveita o cache de imagens ainda mais antigo, se existir
    vx::services::ImageLibrary::adoptLegacyCache(vx::foundation::imageCacheDir(),
                                                 vx::foundation::imageLibraryDir(legacyId));

    // Diagnóstico: VX_STALL_LOG=<arquivo> grava cada travada da janela acima de
    // 50 ms (a thread da janela deixou de atender eventos por esse tempo)
    StallWatch stallWatch(qEnvironmentVariable("VX_STALL_LOG"));

    // Abre na tela inicial: um card por cardgame. Escolhido um, a biblioteca
    // dele abre no lugar da tela inicial (uma por vez; troca pelo menu
    // Arquivo); "Início" fecha a biblioteca e mostra a tela inicial de novo.
    LibrarySwitcher switcher;
    HomeWindow home;
    QObject::connect(&home, &HomeWindow::libraryChosen, &switcher, [&switcher, &home](const QString &id) {
        if (switcher.switchTo(id, home.saveGeometry()))
            home.hide();
    });
    QObject::connect(&switcher, &LibrarySwitcher::homeRequested, &home, [&home](const QByteArray &geometry) {
        home.restoreGeometry(geometry);
        home.focusLibrary(LibrarySwitcher::savedLibraryId());
        home.show();
        home.activateWindow();
    });
    home.focusLibrary(LibrarySwitcher::savedLibraryId());
    home.show();
    // Primeira abertura depois de uma atualização: janela de Novidades
    // sobre a tela inicial, depois que ela aparecer
    QTimer::singleShot(0, &home, [&home] { WhatsNewDialog::showIfUpdated(&home); });

    return app.exec();
}
