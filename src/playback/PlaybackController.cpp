#include "PlaybackController.hpp"

#include <QLoggingCategory>
#include <QElapsedTimer>

#include "ScriptRunner.hpp"

namespace {
struct Summary {
    quint64 total = 0;
    quint64 passed = 0;
    quint64 failed = 0;
    qint64 elapsedMs = 0;
    std::vector<qtiva::playback::ScriptRunner::ScriptReport> reports;
};
} // namespace

namespace qtiva::playback {
Q_LOGGING_CATEGORY(lcPlayback, "[qtiva-playback]");

int PlaybackController::run() noexcept
{
    QElapsedTimer totalTimer;
    totalTimer.start();

    Summary summary;
    summary.total = session_.scriptsLen();

    for (size_t i = 0; i < summary.total; i++) {
        const auto scriptPath = session_.scriptAt(i);
        ScriptRunner runner(session_);
        // !! TODO: beautify output
        qInfo() << "Running script" << scriptPath;
        const auto passed = runner.runScript(scriptPath);
        summary.reports.push_back(runner.report());
        if (passed) {
            summary.passed++;
            // !! TODO: beautify output
            qInfo() << "Script" << scriptPath << "passed";
        }
        else {
            summary.failed++;
            // !! TODO: beautify output
            qInfo() << "Script" << scriptPath << "failed:" << summary.reports.at(0).error;
        }
    }

    summary.elapsedMs = totalTimer.elapsed();

    // !! TODO: log summary

    return summary.failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
} // namespace qtiva::playback
