#include "library_session.h"

#include "foundation/app_paths.h"
#include "foundation/crash_log.h"
#include "foundation/libraries.h"
#include "services/image_library.h"

#include <QApplication>
#include <QMessageBox>

int main(int argc, char *argv[])
{
    // Se o programa travar, grava a pilha e um minidump em
    // %LOCALAPPDATA%\VxCardBinder\crashes
    vx::foundation::installCrashLog(vx::foundation::crashLogDir());

    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("VxCardBinder"));
    QApplication::setOrganizationName(QStringLiteral("VxCardBinder"));
    QApplication::setApplicationVersion(QStringLiteral(VXCARDBINDER_VERSION));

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

    // Uma biblioteca aberta por vez; troca pelo menu Arquivo
    LibrarySwitcher switcher;
    if (!switcher.switchTo(LibrarySwitcher::savedLibraryId()))
        return 1;

    return app.exec();
}
