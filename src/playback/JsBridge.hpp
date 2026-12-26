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
    Q_INVOKABLE QJSValue appState(const QJSValue &handle) noexcept;
    Q_INVOKABLE QJSValue appPlatform(const QJSValue &handle) noexcept;
    // Waits for the app to close on its own, unlike close() it does not ask it to
    Q_INVOKABLE void waitForClose(const QJSValue &handle,
                                  const QJSValue &timeout = QJSValue()) noexcept;

    // ============================================================================
    // Test API
    // ============================================================================
    Q_INVOKABLE QJSValue waitFor(const QJSValue &target,
                                 const QJSValue &timeout = QJSValue()) noexcept;
    Q_INVOKABLE QJSValue waitForCreation(const QJSValue &target,
                                         const QJSValue &timeout = QJSValue()) noexcept;
    Q_INVOKABLE QJSValue findDelegate(const QJSValue &target, const QJSValue &query,
                                      const QJSValue &timeout = QJSValue()) noexcept;
    Q_INVOKABLE QJSValue findDelegates(const QJSValue &target, const QJSValue &query,
                                       const QJSValue &timeout = QJSValue()) noexcept;
    Q_INVOKABLE void buttonClick(const QJSValue &target,
                                 const QJSValue &modifiers = QJSValue()) noexcept;
    Q_INVOKABLE void buttonDblClick(const QJSValue &target,
                                    const QJSValue &modifiers = QJSValue()) noexcept;
    Q_INVOKABLE void buttonPress(const QJSValue &target,
                                 const QJSValue &modifiers = QJSValue()) noexcept;
    Q_INVOKABLE void checkButton(const QJSValue &target, const QJSValue &checked) noexcept;
    Q_INVOKABLE void mouseClick(const QJSValue &target, const QJSValue &button = QJSValue(),
                                const QJSValue &x = QJSValue(), const QJSValue &y = QJSValue(),
                                const QJSValue &modifiers = QJSValue()) noexcept;
    Q_INVOKABLE void mouseDblClick(const QJSValue &target, const QJSValue &button = QJSValue(),
                                   const QJSValue &x = QJSValue(), const QJSValue &y = QJSValue(),
                                   const QJSValue &modifiers = QJSValue()) noexcept;
    Q_INVOKABLE void mouseAreaClick(const QJSValue &target,
                                    const QJSValue &modifiers = QJSValue()) noexcept;
    Q_INVOKABLE void mouseAreaDblClick(const QJSValue &target,
                                       const QJSValue &modifiers = QJSValue()) noexcept;
    Q_INVOKABLE void mouseAreaPress(const QJSValue &target,
                                    const QJSValue &modifiers = QJSValue()) noexcept;
    Q_INVOKABLE void buttonHold(const QJSValue &target,
                                const QJSValue &holdMs = QJSValue()) noexcept;
    Q_INVOKABLE void mouseAreaHold(const QJSValue &target,
                                   const QJSValue &holdMs = QJSValue()) noexcept;
    Q_INVOKABLE void mouseHold(const QJSValue &target, const QJSValue &button = QJSValue(),
                               const QJSValue &x = QJSValue(), const QJSValue &y = QJSValue(),
                               const QJSValue &holdMs = QJSValue()) noexcept;
    Q_INVOKABLE void touchHold(const QJSValue &target, const QJSValue &x = QJSValue(),
                               const QJSValue &y = QJSValue(),
                               const QJSValue &holdMs = QJSValue()) noexcept;
    Q_INVOKABLE void touchClick(const QJSValue &target, const QJSValue &x = QJSValue(),
                                const QJSValue &y = QJSValue()) noexcept;
    Q_INVOKABLE void clickOutside(const QJSValue &target,
                                  const QJSValue &button = QJSValue()) noexcept;
    Q_INVOKABLE void touchDblClick(const QJSValue &target, const QJSValue &x = QJSValue(),
                                   const QJSValue &y = QJSValue()) noexcept;
    Q_INVOKABLE void setText(const QJSValue &target, const QJSValue &text,
                             const QJSValue &position = QJSValue(),
                             const QJSValue &column = QJSValue()) noexcept;
    Q_INVOKABLE void typeText(const QJSValue &target, const QJSValue &text,
                              const QJSValue &position = QJSValue(),
                              const QJSValue &column = QJSValue()) noexcept;
    Q_INVOKABLE void keyEvent(const QJSValue &target, const QJSValue &key,
                              const QJSValue &position = QJSValue(),
                              const QJSValue &column = QJSValue()) noexcept;
    Q_INVOKABLE void setValue(const QJSValue &target, const QJSValue &value,
                              const QJSValue &second = QJSValue()) noexcept;
    Q_INVOKABLE void changeValue(const QJSValue &target, const QJSValue &changeType) noexcept;
    Q_INVOKABLE QJSValue getProperty(const QJSValue &target, const QJSValue &property) noexcept;
    // (variable) for the current app or (app, variable)
    Q_INVOKABLE QJSValue getAppEnv(const QJSValue &arg1,
                                   const QJSValue &arg2 = QJSValue()) noexcept;
    Q_INVOKABLE QJSValue appLocale(const QJSValue &app = QJSValue()) noexcept;
    Q_INVOKABLE QJSValue appTranslate(const QJSValue &arg1, const QJSValue &arg2,
                                      const QJSValue &arg3 = QJSValue()) noexcept;
    Q_INVOKABLE void verify(const QJSValue &target, const QJSValue &property,
                            const QJSValue &expected,
                            const QJSValue &timeout = QJSValue()) noexcept;
    Q_INVOKABLE void closeDialog(const QJSValue &target) noexcept;
    Q_INVOKABLE void closeWindow(const QJSValue &target) noexcept;
    Q_INVOKABLE void wheelEvent(const QJSValue &target, const QJSValue &deltaX,
                                const QJSValue &deltaY, const QJSValue &angleDeltaX = QJSValue(),
                                const QJSValue &angleDeltaY = QJSValue(),
                                const QJSValue &modifiers = QJSValue()) noexcept;
    Q_INVOKABLE void selectItem(const QJSValue &target, const QJSValue &arg1,
                                const QJSValue &arg2 = QJSValue()) noexcept;
    Q_INVOKABLE void selectTabItem(const QJSValue &target, const QJSValue &arg1,
                                   const QJSValue &arg2 = QJSValue()) noexcept;
    Q_INVOKABLE void selectViewItem(const QJSValue &target, const QJSValue &index) noexcept;
    Q_INVOKABLE void delegateClick(const QJSValue &target, const QJSValue &arg1,
                                   const QJSValue &arg2 = QJSValue(),
                                   const QJSValue &arg3 = QJSValue()) noexcept;
    Q_INVOKABLE void delegateDblClick(const QJSValue &target, const QJSValue &arg1,
                                      const QJSValue &arg2 = QJSValue(),
                                      const QJSValue &arg3 = QJSValue()) noexcept;
    Q_INVOKABLE void expandDelegate(const QJSValue &target, const QJSValue &arg1,
                                    const QJSValue &arg2 = QJSValue(),
                                    const QJSValue &arg3 = QJSValue()) noexcept;
    Q_INVOKABLE void collapseDelegate(const QJSValue &target, const QJSValue &arg1,
                                      const QJSValue &arg2 = QJSValue(),
                                      const QJSValue &arg3 = QJSValue()) noexcept;
    Q_INVOKABLE void triggerAction(const QJSValue &target,
                                   const QJSValue &checked = QJSValue()) noexcept;
    Q_INVOKABLE void undoCommand(const QJSValue &target, const QJSValue &arg1,
                                 const QJSValue &arg2 = QJSValue()) noexcept;
    Q_INVOKABLE void setSelection(const QJSValue &target, const QJSValue &cells,
                                  const QJSValue &arg2 = QJSValue(),
                                  const QJSValue &arg3 = QJSValue()) noexcept;
    Q_INVOKABLE void clearSelection(const QJSValue &target) noexcept;

    // ============================================================================
    // Tools API
    // ============================================================================
    Q_INVOKABLE void sleep(double sec) noexcept;
    Q_INVOKABLE void setDefaultTimeout(double sec) noexcept;
    // The environment of qtiva itself, getAppEnv() is for that of the app
    Q_INVOKABLE QJSValue getEnv(const QJSValue &variable) noexcept;
    // For the apps launched after it, until the end of the script
    Q_INVOKABLE void setEnv(const QJSValue &variable, const QJSValue &value) noexcept;
    Q_INVOKABLE void unsetEnv(const QJSValue &variable) noexcept;
    Q_INVOKABLE void assertCondition(const QJSValue &condition,
                                     const QJSValue &message = QJSValue()) noexcept;

private:
    ScriptRunner &runner_;
};
} // namespace qtiva::playback
