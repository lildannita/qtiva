#include <QCoreApplication>
#include <QLoggingCategory>

#include "unwrap_result.hpp"
#include "cpp/ConfigHandler.hpp"
#include "cpp/QtivaError.hpp"
#include "cpp/RustLogger.hpp"

Q_LOGGING_CATEGORY(lcMain, "qtiva.main")

static void printUsage(const char *app)
{
    qCInfo(lcMain) << "Usage:" << app << "<config.yml> [--record | --play]";
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("qtiva");

    // Initialize Rust logging (debug-only, controlled by RUST_LOG env)
    qtiva_bridge::RustLogger::init();

    if (argc < 2) {
        printUsage(argv[0]);
        return 1;
    }

    const auto configPath = QString::fromLocal8Bit(argv[1]);

    // Validate configuration
    qCInfo(lcMain) << "Validating config:" << configPath;
    auto configRaw = qtiva_bridge::ConfigHandler::config(configPath);
    if (qtiva_bridge::hasError(configRaw)) {
        auto err = qtiva_bridge::takeError(std::move(configRaw));
        qCCritical(lcMain) << "Config error:" << err.display();
        return 1;
    }
    else {
        auto config = qtiva_bridge::takeValue(std::move(configRaw));
        qCInfo(lcMain) << "Project:" << config.project_name();
        qCInfo(lcMain) << "Apps:" << config.app_count();
        for (size_t i = 0; i < config.app_count(); ++i) {
            qCInfo(lcMain) << "  App:" << config.app_id_at(i);
        }
    }

    qCInfo(lcMain) << "All validations passed. Ready to launch.";

    return 0;
}
