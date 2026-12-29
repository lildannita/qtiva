#include "TriggerActionHandler.hpp"

#include <QLatin1String>
#include <QMetaObject>
#include <QObject>
#include <QVariant>

#include <optional>

#include "class_check.hpp"
#include "common/ipc_playback_protocol.hpp"

namespace {
using namespace qtiva::agent::playback;
using namespace qtiva::agent::playback::handlers;

constexpr ClassList kActionClasses = {
    "QAction",
    "QQuickAction",
};

// The state to leave a checkable action in, when the script gives one
std::optional<bool> readChecked(const QJsonObject &params) noexcept
{
    const auto checked = params.value(QLatin1String(qtiva::ipc::playback::key::kChecked));
    if (!checked.isBool()) {
        return std::nullopt;
    }
    return checked.toBool();
}

QString checkedName(bool checked) noexcept
{
    return checked ? QStringLiteral("checked") : QStringLiteral("unchecked");
}
} // namespace

namespace qtiva::agent::playback::handlers {
bool TriggerActionHandler::isReady(const ActionContext &ctx, ActionOutcome *outcome) const noexcept
{
    // Called on the dispatcher's GUI step right after it set the target.
    // The dispatcher has waited for the action to be enabled.
    auto *target = ctx.target.has_value() ? ctx.target->get() : nullptr;
    if (!requireClass(target, kActionClasses, *outcome)) {
        return false;
    }
    if (readChecked(ctx.params).has_value() && !target->property("checkable").toBool()) {
        outcome->errorCode = qtiva::ipc::playback::Error::ActionFailed;
        outcome->diagnostic = QStringLiteral("the action is not checkable");
        return false;
    }
    // trigger() works on a hidden action too, a person cannot reach one.
    // A QML Action has no visibility of its own.
    if (target->inherits("QAction") && !target->property("visible").toBool()) {
        outcome->diagnostic = QStringLiteral("the action is hidden");
        return false;
    }
    return true;
}

ActionOutcome TriggerActionHandler::perform(const ActionContext &ctx) noexcept
{
    const auto checked = readChecked(ctx.params);
    const auto liveTarget = *ctx.target;
    return ActionOutcome::dispatch(
        ctx.guiBridge, ctx.remainingMs(), [liveTarget, checked](ActionOutcome &inner) {
            // isReady() has checked the class: a QAction or a QML Action, both are read
            // through their properties and both have a trigger() slot
            auto *action = liveTarget.get();
            if (action == nullptr) {
                inner.setTargetGone();
                return;
            }
            // A click on a checkable item flips it: one already in the
            // requested state is left as it is
            if (checked.has_value() && action->property("checked").toBool() == *checked) {
                return;
            }
            // TODO: open the menus and click the item, as a person does.
            // The menus that hold the action get its triggered() either way.
            // An action of a menu that is already open (QApplication::activePopupWidget(),
            // a context menu after a right click) must be clicked at
            // QMenu::actionGeometry() too: trigger() leaves that menu open, and the next
            // click of the script only closes it. Not done yet: on playback a right click
            // opens no context menu (see the TODO in gestures/mouse_gesture.cpp).
            const auto invoked = QMetaObject::invokeMethod(action, "trigger");
            Q_ASSERT_X(invoked, "TriggerActionHandler", "an action has no trigger() slot");
            Q_UNUSED(invoked);
            // The application may check it back in a slot
            const auto isChecked = action->property("checked").toBool();
            if (checked.has_value() && isChecked != *checked) {
                inner.errorCode = qtiva::ipc::playback::Error::ActionFailed;
                inner.diagnostic = QStringLiteral("the action is %1 after the trigger, expected %2")
                                       .arg(checkedName(isChecked), checkedName(*checked));
            }
        });
}
} // namespace qtiva::agent::playback::handlers
