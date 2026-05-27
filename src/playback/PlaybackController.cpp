#include "PlaybackController.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QLatin1String>
#include <QStringLiteral>

#include "ScriptRunner.hpp"
#include "utils/user_log.hpp"

namespace {
struct Summary {
    quint64 total = 0;
    quint64 passed = 0;
    quint64 failed = 0;
    qint64 elapsedMs = 0;
    std::vector<qtiva::playback::ScriptRunner::ScriptReport> reports;
};

// Build the one-line "head" of a failed step for the session report.
// Each combination of present/absent (mapping, app) becomes its own
// translation string so translators control word order independently
// per shape rather than concatenating fragments blindly.
std::optional<QString>
buildFailedStepHead(const qtiva::playback::ScriptRunner::ScriptReport &r) noexcept
{
    if (!r.failedStep.has_value()) {
        return std::nullopt;
    }
    const auto &step = *r.failedStep;
    if (step.apiName.isEmpty()) {
        return std::nullopt;
    }
    const bool hasMapping = step.mappingId.has_value() && !step.mappingId->isEmpty();
    const bool hasApp = step.appId.has_value() && !step.appId->isEmpty();

    if (hasMapping && hasApp) {
        return QCoreApplication::translate("PlaybackController", "%1 @ %2 (%3)")
            .arg(step.apiName, *step.mappingId, *step.appId);
    }
    if (hasMapping) {
        return QCoreApplication::translate("PlaybackController", "%1 @ %2")
            .arg(step.apiName, *step.mappingId);
    }
    if (hasApp) {
        return QCoreApplication::translate("PlaybackController", "%1 (%2)")
            .arg(step.apiName, *step.appId);
    }
    return step.apiName;
}

std::optional<QString>
buildFailedDetail(const qtiva::playback::ScriptRunner::ScriptReport &r) noexcept
{
    if (r.failedStep.has_value() && r.failedStep->error.has_value()) {
        return *(r.failedStep->error);
    }
    if (!r.error.has_value()) {
        return std::nullopt;
    }

    auto detail = *r.error;
    const QString unwanted = QStringLiteral("file://") + r.scriptPath + QLatin1Char(':');
    if (detail.startsWith(unwanted)) {
        detail = detail.mid(unwanted.length());
    }
    return detail;
}
} // namespace

namespace qtiva::playback {
int PlaybackController::run() noexcept
{
    QElapsedTimer totalTimer;
    totalTimer.start();

    Summary summary;
    summary.total = session_.scriptsLen();

    for (size_t i = 0; i < summary.total; i++) {
        const auto scriptPath = session_.scriptAt(i);
        ScriptRunner runner(session_);
        utils::log::info(
            QCoreApplication::translate("PlaybackController", "Running script %1").arg(scriptPath));
        const auto passed = runner.runScript(scriptPath);
        summary.reports.push_back(runner.report());
        const auto &last = summary.reports.back();
        if (passed) {
            summary.passed++;
            utils::log::info(QCoreApplication::translate("PlaybackController", "Script %1 passed")
                                 .arg(scriptPath));
        }
        else {
            summary.failed++;
            const auto detail = buildFailedDetail(last);
            if (detail.has_value()) {
                utils::log::error(
                    QCoreApplication::translate("PlaybackController", "Script %1 failed: %2")
                        .arg(scriptPath, *detail));
            }
            else {
                utils::log::error(
                    QCoreApplication::translate("PlaybackController", "Script %1 failed")
                        .arg(scriptPath));
            }
        }
    }

    summary.elapsedMs = totalTimer.elapsed();

    std::vector<utils::log::ScriptLine> reportLines;
    reportLines.reserve(summary.reports.size());
    for (size_t i = 0; i < summary.reports.size(); ++i) {
        const auto &r = summary.reports.at(i);
        utils::log::ScriptLine line;
        line.index = static_cast<int>(i + 1);
        line.path = r.scriptPath;
        line.ok = r.success;
        line.totalSteps = r.totalSteps;
        line.elapsedMs = r.elapsedMs;
        if (!r.success) {
            line.failedStepHead = buildFailedStepHead(r);
            line.failedStepDetail = buildFailedDetail(r);
        }
        reportLines.push_back(std::move(line));
    }
    utils::log::sessionReport(summary.total, summary.passed, summary.failed, summary.elapsedMs,
                              reportLines);

    return summary.failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
} // namespace qtiva::playback
