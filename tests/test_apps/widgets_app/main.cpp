#include "MainWindow.hpp"
#include "drivers/Drivers.hpp"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

int main(int argc, char *argv[])
{
    // Native dialogs (a QMessageBox on macOS) are drawn by the system: qtiva sees no input in
    // them and cannot click them yet
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);

    QCommandLineParser parser;
    const QCommandLineOption driveOption(
        QStringLiteral("drive"),
        QStringLiteral("Run the named driver once qtiva recording has started, then quit."),
        QStringLiteral("name"));
    parser.addOption(driveOption);
    // parse(), not process(): unknown options from IDEs or Android must not stop the app
    parser.parse(QCoreApplication::arguments());

    MainWindow window;
    window.show();

    if (parser.isSet(driveOption)) {
        const auto name = parser.value(driveOption);
        const auto driver = drivers::find(name);
        if (!driver) {
            qCritical("widgets_app: unknown driver '%s'", qPrintable(name));
            return 2;
        }
        QTimer::singleShot(0, &window, [&window, driver] { drivers::run(window, driver); });
    }

    return app.exec();
}
