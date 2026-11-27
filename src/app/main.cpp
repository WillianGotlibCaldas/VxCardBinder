#include "main_window.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("VxCardBinder"));
    QApplication::setOrganizationName(QStringLiteral("VxCardBinder"));
    QApplication::setApplicationVersion(QStringLiteral(VXCARDBINDER_VERSION));

    MainWindow window;
    window.show();

    return app.exec();
}
