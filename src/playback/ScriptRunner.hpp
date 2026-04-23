#pragma once

#include <QHash>
#include <QString>
#include <QJSEngine>

#include "app/AppManager.hpp"
#include "cpp/Session.hpp"

using JsOptError = std::optional<QString>;

namespace qtiva::playback {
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
        JsOptError error;
    };

    ScriptRunner(core::Session &session) noexcept;
    bool runScript(const QString &path) noexcept;
    const ScriptReport &report() noexcept
    {
        Q_ASSERT(used_);
        return report_;
    }

private:
    friend class JsBridge;

    struct HandleState {
        QString instanceId;
        QString appId;
        QString profileKey;
        bool active = true;
    };

    core::Session &session_;
    app::AppManager appManager_;
    QJSEngine engine_;

    bool used_ = false;
    const bool showElapsed_;
    int defaultTimeoutMs_;

    QHash<QString, QHash<QString, QString>> mappings_;

    QHash<quint64, HandleState> handles_;
    quint64 currentHandle_ = 0;
    /// IMPORTANT: nextHandle_ can't be <= 0, as handle == 0 -> empty handle
    quint64 nextHandle_ = 1;

    ScriptReport report_;
    quint64 requestSeq_ = 1;

    void registerApi() noexcept;
    JsOptError finalizeActiveHandles() noexcept;

    std::pair<quint64, JsOptError> launchImpl(const QString &appId, const QString &profileKey,
                                              int timeoutMs) noexcept;
    JsOptError closeImpl(quint64 handleId) noexcept;
    JsOptError useImpl(quint64 handleId) noexcept;

    void handleStep(const StepReport &step) noexcept;
    void handleError(const QString &error) noexcept;
};
} // namespace qtiva::playback