#pragma once

#include <QObject>
#include <QJSValue>

#include "ScriptRunner.hpp"

namespace qtiva::playback {
class JsBridge : public QObject {
    Q_OBJECT
public:
    explicit JsBridge(ScriptRunner &runner)
        : runner_(runner)
    {
    }

    // ============================================================================
    // Applications API
    // ============================================================================
    Q_INVOKABLE QJSValue launch(const QString &appId, const QJSValue &arg2 = QJSValue(),
                                const QJSValue &arg3 = QJSValue()) noexcept;
    Q_INVOKABLE void close(const QJSValue &handle) noexcept;
    Q_INVOKABLE void use(const QJSValue &handle) noexcept;

    // ============================================================================
    // Tools API
    // ============================================================================
    Q_INVOKABLE void sleep(double sec) noexcept;
    Q_INVOKABLE void setDefaultTimeout(double sec) noexcept;

private:
    ScriptRunner &runner_;
};
} // namespace qtiva::playback
