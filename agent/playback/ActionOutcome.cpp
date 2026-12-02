#include "ActionOutcome.hpp"

#include <memory>
#include "GuiBridge.hpp"

namespace qtiva::agent::playback {
ActionOutcome ActionOutcome::dispatch(GuiBridge *bridge, int timeoutMs,
                                      std::function<void(ActionOutcome &)> work) noexcept
{
    if (bridge == nullptr) {
        ActionOutcome outcome;
        outcome.errorCode = qtiva::ipc::playback::Error::InternalError;
        outcome.diagnostic = QStringLiteral("GuiBridge is null");
        return outcome;
    }
    // The action's time is spent: a step started now could only be reported
    // as timed out while it still runs in the AUT
    if (timeoutMs <= 0) {
        ActionOutcome outcome;
        outcome.errorCode = qtiva::ipc::playback::Error::ActionFailed;
        outcome.diagnostic = QStringLiteral("no time left for the next step of the action");
        return outcome;
    }

    auto inner = std::make_shared<ActionOutcome>();
    const auto outcomeType = bridge->runInGuiThreadSyncWithTimeout(
        [inner, work = std::move(work)] { work(*inner); }, timeoutMs);

    switch (outcomeType) {
    case GuiBridge::Outcome::Completed:
        return *inner;
    case GuiBridge::Outcome::EnteredNestedLoop:
        // The gesture was dispatched and something downstream took over
        // the GUI event loop (modal dialog, popup). Treat as success -
        // the next script step will drive what's on screen.
        return {};
    case GuiBridge::Outcome::TimedOut:
        ActionOutcome outcome;
        outcome.errorCode = qtiva::ipc::playback::Error::ActionFailed;
        outcome.diagnostic
            = QStringLiteral("GUI thread did not complete gesture within the timeout");
        return outcome;
    }
    Q_UNREACHABLE();
}
} // namespace qtiva::agent::playback