#pragma once

#include <QString>

#include <optional>
#include <vector>

namespace qtiva::utils::log {
// Single-line messages with `[qtiva]` prefix
void info(const QString &msg) noexcept;
void error(const QString &msg) noexcept;

/// Forwards a line of an AUT's stdout/stderr to the user channel,
/// tagged with the AUT id: `[qtiva | <appId>] <line>`.
void appLine(const QString &appId, const QString &line) noexcept;

/// Per-step elapsed reporting (opt-in via session config).
void stepElapsed(bool ok, const QString &apiName, const QString &mappingId, const QString &appId,
                 qint64 elapsedMs) noexcept;

/// Boxed critical-error block. Use for failures that prevent playback
/// from starting at all (config parse, session init, missing scripts).
void criticalBox(const QString &title, const QString &detail) noexcept;

/// One row in the session report's Scripts section.
struct ScriptLine {
    int index = 0;
    QString path;
    bool ok = false;
    quint64 totalSteps = 0;
    qint64 elapsedMs = 0;
    /// "<api> @ <mapping> (<app>), line <n>" - only set when ok == false and the
    /// failure was a playback step (not a script-load or JS-engine error).
    std::optional<QString> failedStepHead;
    /// Diagnostic line for the failed step.
    std::optional<QString> failedStepDetail;
};

/// Final playback session report box.
void sessionReport(quint64 totalScripts, quint64 passedScripts, quint64 failedScripts,
                   qint64 totalElapsedMs, const std::vector<ScriptLine> &scripts) noexcept;
} // namespace qtiva::utils::log
