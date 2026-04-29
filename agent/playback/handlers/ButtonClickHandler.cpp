#include "ButtonClickHandler.hpp"

#include <QObject>
#include "playback/gestures/mouse_gesture.hpp"

namespace qtiva::agent::playback::handlers {
namespace pb = qtiva::ipc::playback;

bool ButtonClickHandler::isReady(QObject *target, ActionOutcome *outcome) const noexcept
{
    if (target == nullptr) {
        if (outcome != nullptr) {
            outcome->errorCode = pb::Error::InternalError;
            outcome->diagnostic = QStringLiteral("null target passed to ButtonClickHandler");
        }
        return false;
    }

    if (!target->inherits("QAbstractButton") && !target->inherits("QQuickAbstractButton")) {
        if (outcome != nullptr) {
            outcome->errorCode = pb::Error::UnsupportedObject;
            outcome->objectClass = QString::fromUtf8(target->metaObject()->className());
        }
        return false;
    }
    return true;
}

ActionOutcome ButtonClickHandler::perform(const ActionContext &ctx) noexcept
{
    const auto gr = gestures::mouseClick(ctx.guiBridge, ctx.target, Qt::LeftButton, std::nullopt,
                                         ctx.guiTimeoutMs);
    ActionOutcome outcome;
    outcome.errorCode = gr.errorCode;
    outcome.objectClass = gr.objectClass;
    outcome.missingProperty = gr.missingProperty;
    outcome.diagnostic = gr.diagnostic;
    return outcome;
}
} // namespace qtiva::agent::playback::handlers
