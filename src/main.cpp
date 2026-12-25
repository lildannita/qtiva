#include <QApplication>
#include <QCoreApplication>
#include <QIcon>
#include <QLocale>
#include <QLoggingCategory>

#include "record/RecordController.hpp"
#include "playback/PlaybackController.hpp"
#include "utils/result.hpp"
#include "utils/user_log.hpp"
#include "utils/cli_info.hpp"
#include "cpp/Session.hpp"
#include "cpp/CoreError.hpp"
#include "cpp/EditorSetup.hpp"
#include "cpp/RustLogger.hpp"

#ifdef _WIN32
#include <windows.h>
#endif

int main(int argc, char *argv[])
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    // Recipes:
    //   QTIVA_DEBUG=1                              -> enable everything
    //   QT_LOGGING_RULES="qtiva.app.*=true"        -> selective on
    //   QTIVA_DEBUG=1 QT_LOGGING_RULES="qtiva.app.ipc.*=false"
    //                                              -> all on, then refine
    const bool qtivaDebug = qEnvironmentVariableIntValue("QTIVA_DEBUG") == 1;
    QLoggingCategory::setFilterRules(qtivaDebug ? QStringLiteral("qtiva.*=true")
                                                : QStringLiteral("qtiva.*=false"));

    // Initialize Rust logging (debug-only, controlled by RUST_LOG env)
    qtiva::core::RustLogger::init();

    QVector<QString> args;
    args.reserve(argc - 1);
    for (int i = 1; i < argc; i++) {
        auto arg = QString::fromLocal8Bit(argv[i]);
        // Added by Qt Creator / QML debugger in debug mode
        if (arg.startsWith(QStringLiteral("-qmljsdebugger="))) {
            continue;
        }
        args.push_back(std::move(arg));
    }

    if (args.size() == 1
        && (args.front() == QStringLiteral("--version") || args.front() == QStringLiteral("-V"))) {
        qtiva::utils::cli::printVersion();
        return EXIT_SUCCESS;
    }
    if (args.isEmpty()) {
        qtiva::utils::cli::printHelp();
        return EXIT_FAILURE;
    }
    if (args.contains(QStringLiteral("--help")) || args.contains(QStringLiteral("-h"))) {
        qtiva::utils::cli::printHelp();
        return EXIT_SUCCESS;
    }

    if (qtiva::core::EditorSetup::isRequested(args)) {
        auto setupRaw
            = qtiva::core::EditorSetup::run(args, QLocale::system().uiLanguages().value(0));
        if (qtiva::core::hasError(setupRaw)) {
            qtiva::utils::log::error(qtiva::core::takeError(std::move(setupRaw)).display());
            return EXIT_FAILURE;
        }
        const auto &setup = qtiva::core::value(setupRaw);
        const QString report = setup.report();
        for (const auto &line : report.split(QLatin1Char('\n'))) {
            qtiva::utils::log::info(line);
        }
        return setup.passed() ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    auto sessionRaw = qtiva::core::Session::init(std::move(args));
    if (qtiva::core::hasError(sessionRaw)) {
        auto err = qtiva::core::takeError(std::move(sessionRaw));
        qtiva::utils::log::criticalBox(
            QCoreApplication::translate("main", "Failed to start the session"), err.display());
        return 1;
    }

    auto session = qtiva::core::takeValue(std::move(sessionRaw));
    const auto mode = session.mode();
    switch (mode) {
    case qtiva::core::CoreLaunchMode::Record: {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        // On by default since Qt 6
        QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
        QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
        QApplication app(argc, argv);
        // On Windows Qt takes the icon of the program (IDI_ICON1)
#if defined(Q_OS_MACOS)
        QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/logo/logo_macos.svg")));
#elif defined(Q_OS_LINUX)
        QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/logo/logo_linux.svg")));
#endif

        qtiva::record::RecordController controller(std::move(session));
        QObject::connect(&controller, &QDialog::finished, &app, &QCoreApplication::quit);

        controller.show();
        app.exec();

        switch (controller.result()) {
        case QDialog::Accepted:
            return EXIT_SUCCESS;
        case QDialog::Rejected:
            return EXIT_FAILURE;
        }
        Q_UNREACHABLE();
    }
    case qtiva::core::CoreLaunchMode::Playback: {
        QCoreApplication app(argc, argv);
        qtiva::playback::PlaybackController controller(std::move(session));
        return controller.run();
    }
    }
    Q_UNREACHABLE();
}
