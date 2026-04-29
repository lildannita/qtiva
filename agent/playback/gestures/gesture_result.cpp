#include "gesture_result.hpp"

#include <memory>

#include "playback/GuiBridge.hpp"

namespace {
using namespace qtiva::agent::playback;
gestures::GestureResult finalize(GuiBridge::Outcome outcome,
                                 const std::shared_ptr<gestures::Inner> &inner) noexcept
{
    gestures::GestureResult r;
    switch (outcome) {
    case GuiBridge::Outcome::Completed:
        r.errorCode = inner->errorCode;
        r.objectClass = inner->objectClass;
        r.missingProperty = inner->missingProperty;
        r.diagnostic = inner->diagnostic;
        return r;
    case GuiBridge::Outcome::EnteredNestedLoop:
        // The gesture was dispatched and something downstream took over
        // the GUI event loop (modal dialog, popup). Treat as success -
        // the next script step will drive what's on screen.
        return r;
    case GuiBridge::Outcome::TimedOut:
        r.errorCode = qtiva::ipc::playback::Error::ActionFailed;
        r.diagnostic = QStringLiteral("GUI thread did not complete gesture within the timeout");
        return r;
    }
    Q_UNREACHABLE();
}
} // namespace

namespace qtiva::agent::playback::gestures {
GestureResult dispatch(GuiBridge *bridge, int timeoutMs, std::function<void(Inner &)> work) noexcept
{
    if (bridge == nullptr) {
        GestureResult r;
        r.errorCode = qtiva::ipc::playback::Error::InternalError;
        r.diagnostic = QStringLiteral("GuiBridge is null");
        return r;
    }
    auto inner = std::make_shared<Inner>();
    const auto outcome = bridge->runInGuiThreadSyncWithTimeout(
        [inner, work = std::move(work)] { work(*inner); }, timeoutMs);
    return finalize(outcome, inner);
}
} // namespace qtiva::agent::playback::gestures