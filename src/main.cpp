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
        qCCritical(lcMain) << "Config error:" << err.display();
        return 1;
    }

    auto session = qv_core::takeValue(std::move(sessionRaw));
    qCInfo(lcMain) << "All validations passed. Ready to launch project" << session.project_name();

    return 0;
}
