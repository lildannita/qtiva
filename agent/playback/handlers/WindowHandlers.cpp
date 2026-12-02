#include "WindowHandlers.hpp"

#include <QMetaMethod>
#include <QMetaObject>
#include <QObject>
#include <QStringLiteral>
#include <QVariant>
#include <QWidget>
#include <QTimer>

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

using namespace qtiva::agent::playback;
ActionOutcome invokeCloseOnGui(const handlers::ActionContext &ctx) noexcept
{
    const auto liveTarget = *ctx.target;
    ActionOutcome outcome;

    // ctx.guiBridge->runInGuiThreadSync([target, &outcome]() {
    //     const bool ok = QMetaObject::invokeMethod(target, "close", Qt::DirectConnection);
    //     if (!ok) {
    //         outcome.errorCode = qtiva::ipc::playback::Error::ActionFailed;
    //         outcome.diagnostic = QStringLiteral("invokeMethod 'close' returned false");
    //     }
    // });

    // TODO: find better solution:
    // Use `QueuedConnection + delay` so the reply IPC has a chance to leave the
    // socket buffer BEFORE close() takes the AUT (and the socket) down.
    // Direct call would race the AUT exit against our reply.
    ctx.guiBridge->runInGuiThreadSync([liveTarget, &outcome]() {
        auto *const target = liveTarget.get();
        if (target == nullptr) {
            outcome.setTargetGone();
            return;
        }
        // QTimer::singleShot(100, target, [target] {
        //     QMetaObject::invokeMethod(target, "close", Qt::QueuedConnection);
        // });
        QMetaObject::invokeMethod(target, "close", Qt::QueuedConnection);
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
    // The dispatcher calls isReady() right after it set the target, on the
    // same GUI step, so a missing object here is a bug, not a destroyed one
    auto *target = ctx.target.has_value() ? ctx.target->get() : nullptr;
    Q_ASSERT_X(target != nullptr, "CloseDialogHandler::isReady", "called without a live target");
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
    // The dispatcher calls isReady() right after it set the target, on the
    // same GUI step, so a missing object here is a bug, not a destroyed one
    auto *target = ctx.target.has_value() ? ctx.target->get() : nullptr;
    Q_ASSERT_X(target != nullptr, "CloseWindowHandler::isReady", "called without a live target");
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
