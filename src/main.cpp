#include <QApplication>
#include <QCoreApplication>
#include <QLoggingCategory>

#include "record/RecordController.hpp"
#include "playback/PlaybackController.hpp"
#include "utils/result.hpp"
#include "cpp/Session.hpp"
#include "cpp/CoreError.hpp"
#include "cpp/RustLogger.hpp"

Q_LOGGING_CATEGORY(lcMain, "qtiva.main")

int main(int argc, char *argv[])
{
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

    auto sessionRaw = qtiva::core::Session::init(std::move(args));
    if (qtiva::core::hasError(sessionRaw)) {
        auto err = qtiva::core::takeError(std::move(sessionRaw));
        // TODO: сделать красивый вывод
        qCCritical(lcMain) << "Session error:" << err.display();
        return 1;
    }

    auto session = qtiva::core::takeValue(std::move(sessionRaw));
    const auto mode = session.mode();
    switch (mode) {
    case qtiva::core::CoreLaunchMode::Record: {
        QApplication app(argc, argv);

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
