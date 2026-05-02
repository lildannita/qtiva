#include "WindowHandlers.hpp"

#include <QMetaMethod>
#include <QMetaObject>
#include <QObject>
#include <QStringLiteral>
#include <QVariant>
#include <QWidget>

#include "common/ipc_playback_protocol.hpp"
#include "playback/GuiBridge.hpp"

namespace {
bool hasInvokableClose(const QObject *target) noexcept
{
    const auto *mo = target->metaObject();
    Q_ASSERT(mo != nullptr);
    const auto idx = mo->indexOfMethod("close()");
    if (idx < 0) {
        return false;
    }
    const auto method = mo->method(idx);
    return method.methodType() == QMetaMethod::Slot || method.methodType() == QMetaMethod::Method;
}

using namespace qtiva::agent::playback::handlers;
ActionOutcome invokeCloseOnGui(const ActionContext &ctx) noexcept
{
    auto *target = ctx.target;
    ActionOutcome outcome;
    ctx.guiBridge->runInGuiThreadSync([target, &outcome]() {
        const bool ok = QMetaObject::invokeMethod(target, "close", Qt::DirectConnection);
        if (!ok) {
            outcome.errorCode = qtiva::ipc::playback::Error::ActionFailed;
            outcome.diagnostic = QStringLiteral("invokeMethod 'close' returned false");
        }
    });
    return outcome;
}
} // namespace

namespace qtiva::agent::playback::handlers {

// ---------------------------------------------------------------------------
// CloseDialogHandler
// ---------------------------------------------------------------------------

bool CloseDialogHandler::isReady(const ActionContext &ctx, ActionOutcome *outcome) const noexcept
{
    auto *target = ctx.target;
    if (target == nullptr) {
        if (outcome != nullptr) {
            outcome->errorCode = qtiva::ipc::playback::Error::InternalError;
            outcome->diagnostic = QStringLiteral("null target in CloseDialogHandler");
        }
        return false;
    }
    if (!hasInvokableClose(target)) {
        if (outcome != nullptr) {
            outcome->errorCode = qtiva::ipc::playback::Error::UnsupportedObject;
            outcome->objectClass = QString::fromUtf8(target->metaObject()->className());
        }
        return false;
    }
    return true;
}

ActionOutcome CloseDialogHandler::perform(const ActionContext &ctx) noexcept
{
    return invokeCloseOnGui(ctx);
}

// ---------------------------------------------------------------------------
// CloseWindowHandler
// ---------------------------------------------------------------------------

bool CloseWindowHandler::isReady(const ActionContext &ctx, ActionOutcome *outcome) const noexcept
{
    auto *target = ctx.target;
    if (target == nullptr) {
        if (outcome != nullptr) {
            outcome->errorCode = qtiva::ipc::playback::Error::InternalError;
            outcome->diagnostic = QStringLiteral("null target in CloseWindowHandler");
        }
        return false;
    }

    // A QQuickWindow is always a window. A QWidget needs the runtime check
    // - non-top-level widgets don't carry a window handle and close() on
    // them is a no-op that confuses the test.
    if (target->inherits("QQuickWindow")) {
        return true;
    }
    if (auto *widget = qobject_cast<QWidget *>(target)) {
        if (widget->isWindow()) {
            return true;
        }
        if (outcome != nullptr) {
            outcome->errorCode = qtiva::ipc::playback::Error::ObjectNotInteractable;
            outcome->diagnostic = QStringLiteral("QWidget is not a top-level window");
        }
        return false;
    }

    if (outcome != nullptr) {
        outcome->errorCode = qtiva::ipc::playback::Error::UnsupportedObject;
        outcome->objectClass = QString::fromUtf8(target->metaObject()->className());
    }
    return false;
}

ActionOutcome CloseWindowHandler::perform(const ActionContext &ctx) noexcept
{
    return invokeCloseOnGui(ctx);
}
} // namespace qtiva::agent::playback::handlers
