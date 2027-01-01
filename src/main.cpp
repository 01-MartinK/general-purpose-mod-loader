#include "ConfigurationStore.h"
#include "WindowController.h"

#include <QApplication>
#include <QDir>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    const ConfigurationStore store(
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("configurations")));

    WindowController controller(store);
    controller.start();

    return app.exec();
}
