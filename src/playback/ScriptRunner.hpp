#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QJSEngine>
#include <QJsonObject>
#include <QJsonValue>

#include <optional>
#include <unordered_map>

#include "app/AppManager.hpp"
#include "common/ipc_playback_protocol.hpp"
#include "cpp/Platform.hpp"
#include "cpp/Session.hpp"

namespace qtiva::playback {
using JsOptError = std::optional<QString>;
class ActionRunner;

class ScriptRunner {
public:
    struct StepReport {
        bool success = false;
        qint64 elapsedMs = 0;

        QString apiName;
        std::optional<QString> appId;
        std::optional<QString> mappingId;
        JsOptError error;
    };

    struct ScriptReport {
        QString scriptPath;
        bool success = false;
        qint64 elapsedMs = 0;
        quint64 passedSteps = 0;
        quint64 totalSteps = 0;
        JsOptError error;
        int errorLine = 0;
        int callerLine = 0;
        std::optional<StepReport> failedStep;
    };

    ScriptRunner(core::Session &session) noexcept;
    ~ScriptRunner() noexcept;
    bool runScript(const QString &path) noexcept;
    const ScriptReport &report() noexcept
    {
        Q_ASSERT(used_);
        return report_;
    }

private:
    friend class JsBridge;
    friend class ActionRunner;

    struct HandleState {
        QString instanceId;
        QString appId;
        QString profileKey;
        core::Platform platform{};
        // False when the script knows that the app is gone
        bool active = true;
    };

    enum class AppState { Running, Closed, Failed };

    struct ResolvedTarget {
        quint64 handleId = 0;
        QString instanceId;
        QString appId;
        QString mappingId;
        QString targetPath;

        QJsonObject delegateQuery;
        QString delegateKey;
    };

    struct PlaybackReply {
        bool ok = false;
        // The app exited cleanly without a reply: `ok` is a guess
        bool appClosed = false;

        ipc::playback::Error errorCode = ipc::playback::Error::None;
        QString errorObjectClass;
        QString errorMissingProperty;
        QString errorDiagnostic;
        // Filled only for Error::VerificationFailed
        QJsonValue errorActual{ QJsonValue::Undefined };
        QString errorActualType;
        QJsonValue errorExpected{ QJsonValue::Undefined };

        qint64 elapsedMs = 0;
        QJsonValue result;
    };

    core::Session &session_;
    app::AppManager appManager_;
    QJSEngine engine_;

    bool used_ = false;
    const bool showElapsed_;
    int defaultTimeoutMs_;
    const int stepDelayMs_;

    QHash<QString, QHash<QString, QString>> mappings_;

    QHash<quint64, HandleState> handles_;
    quint64 currentHandle_ = 0;
    /// IMPORTANT: nextHandle_ can't be <= 0, as handle == 0 -> empty handle
    quint64 nextHandle_ = 1;

    ScriptReport report_;
    quint64 requestSeq_ = 1;

    /// Variables the script has changed, with their values before it.
    std::unordered_map<QString, std::optional<QByteArray>> savedEnv_;

    void registerApi() noexcept;
    JsOptError finalizeActiveHandles() noexcept;
    void pauseForObserver() noexcept;
    /// Changes the environment of qtiva until the end of the script.
    JsOptError changeEnv(const QString &name, const std::optional<QString> &value) noexcept;

    std::pair<quint64, JsOptError> launchImpl(const QString &appId, const QString &profileKey,
                                              int timeoutMs) noexcept;
    JsOptError closeImpl(quint64 handleId) noexcept;
    JsOptError useImpl(quint64 handleId) noexcept;
    JsOptError waitForCloseImpl(quint64 handleId, int timeoutMs) noexcept;
    AppState appStateOf(const QString &instanceId) const noexcept;

    using ResolveRes = std::pair<ResolvedTarget, JsOptError>;
    using ReplayRes = std::pair<PlaybackReply, JsOptError>;

    ResolveRes resolveCurrentTarget(const QString &mappingId) noexcept;
    ResolveRes resolveExplicitTarget(quint64 handleId, const QString &targetPath,
                                     std::optional<QString> mappingId, QJsonObject delegateQuery,
                                     QString delegateKey) noexcept;
    /// For targetless commands (e.g. getAppEnv): produce a ResolvedTarget that
    /// points at the current AUT (handleId + instanceId + appId)
    ResolveRes resolveCurrentApp() noexcept;
    /// The same for the app the script has named
    ResolveRes resolveApp(quint64 handleId) noexcept;

    ReplayRes sendPlaybackRequest(const ResolvedTarget &target, ipc::playback::Command command,
                                  QJsonObject params = QJsonObject(), int timeoutMs = -1) noexcept;

    void handleStep(const StepReport &step) noexcept;
    void handleError(const QString &error) noexcept;

    JsOptError checkAUTIsAlive(quint64 handleId) noexcept;
    JsOptError checkAUTIsSelected() noexcept;
};
} // namespace qtiva::playback
