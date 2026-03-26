#include <QCoreApplication>
#include <QLoggingCategory>

#include "utils/result.hpp"
#include "cpp/Session.hpp"
#include "cpp/CoreError.hpp"
#include "cpp/RustLogger.hpp"

Q_LOGGING_CATEGORY(lcMain, "qtiva.main")

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("qtiva");

    // Initialize Rust logging (debug-only, controlled by RUST_LOG env)
    qv_core::RustLogger::init();

    QVector<QString> args;
    args.reserve(argc - 1);
    for (int i = 1; i < argc; i++) {
        args.push_back(QString::fromLocal8Bit(argv[i]));
    }

    auto sessionRaw = qv_core::Session::init(std::move(args));
    if (qv_core::hasError(sessionRaw)) {
        auto err = qv_core::takeError(std::move(sessionRaw));
        qCCritical(lcMain) << "Session error:" << err.display();
        return 1;
    }

    auto session = qv_core::takeValue(std::move(sessionRaw));
    auto launchRaw = session.launch("qtquick_app", std::nullopt);
    if (qv_core::hasError(launchRaw)) {
        auto err = qv_core::takeError(std::move(launchRaw));
        qCCritical(lcMain) << "Launch error:" << err.display();
        return 1;
    }

    auto launchInfo = qv_core::takeValue(std::move(launchRaw));
    qCInfo(lcMain) << "App id from launch():" << launchInfo.app_id();

    return 0;
}
