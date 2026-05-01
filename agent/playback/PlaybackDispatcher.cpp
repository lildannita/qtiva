#include "PlaybackDispatcher.hpp"

#include <QDateTime>
#include <QJsonValue>
#include <QLatin1String>
#include <QReadLocker>
#include <QTimer>
#include <QWriteLocker>

#include "accessibility.hpp"
#include "GuiBridge.hpp"
#include "common/ipc_protocol.hpp"
#include "common/ipc_playback_protocol.hpp"
#include "handlers/ButtonHandlers.hpp"
#include "handlers/MouseAreaHandlers.hpp"
#include "handlers/MouseHandlers.hpp"
#include "handlers/TouchHandlers.hpp"
#include "handlers/KeyHandlers.hpp"
#include "handlers/TextHandlers.hpp"
#include "handlers/ValueHandlers.hpp"
#include "handlers/WaitForHandlers.hpp"
#include "utils/object_path.hpp"

namespace {
// Poll cadence for outstanding pending requests. The AUT also pushes
// registerObject notifications synchronously via DirectConnection, so
// most wait_for/wait_for_creation requests finish on the next event
// loop iteration rather than on a polling tick. The timer is the
// fallback for the case where the condition changes because of a
// property mutation (visible/enabled), which doesn't emit any signal
// we observe.
constexpr int kPollIntervalMs = 25;

// Budget for a single GUI round-trip during perform(). The remaining
// wait budget is handled at the dispatcher level.
constexpr int kGuiRoundTripMs = 1000;

qint64 nowMs() noexcept
{
    return QDateTime::currentMSecsSinceEpoch();
}

void putIfSet(QJsonObject &result, const char *key, const QString &value) noexcept
{
    if (!value.isEmpty()) {
        result.insert(QLatin1String(key), value);
    }
}
} // namespace

namespace qtiva::agent::playback {
PlaybackDispatcher::PlaybackDispatcher(GuiBridge *guiBridge, QObject *parent) noexcept
    : QObject(parent)
    , guiBridge_(guiBridge)
    , pollTimer_(new QTimer(this))
{
    pollTimer_->setInterval(kPollIntervalMs);
    pollTimer_->setTimerType(Qt::PreciseTimer);
    connect(pollTimer_, &QTimer::timeout, this, &PlaybackDispatcher::pollTick);

    using namespace qtiva::ipc::playback;
    handlers_.insert(Command::WaitForCreation, new handlers::WaitForCreationHandler);
    handlers_.insert(Command::WaitFor, new handlers::WaitForHandler);
    handlers_.insert(Command::ButtonClick, new handlers::ButtonClickHandler);
    handlers_.insert(Command::CheckButton, new handlers::CheckButtonHandler);
    handlers_.insert(Command::MouseClick, new handlers::MouseClickHandler);
    handlers_.insert(Command::MouseDblClick, new handlers::MouseDblClickHandler);
    handlers_.insert(Command::TouchClick, new handlers::TouchClickHandler);
    handlers_.insert(Command::TouchDblClick, new handlers::TouchDblClickHandler);
    handlers_.insert(Command::ButtonPress, new handlers::ButtonPressHandler);
    handlers_.insert(Command::ButtonDblClick, new handlers::ButtonDblClickHandler);
    handlers_.insert(Command::MouseAreaPress, new handlers::MouseAreaPressHandler);
    handlers_.insert(Command::MouseAreaClick, new handlers::MouseAreaClickHandler);
    handlers_.insert(Command::MouseAreaDblClick, new handlers::MouseAreaDblClickHandler);
    handlers_.insert(Command::SetText, new handlers::SetTextHandler);
    handlers_.insert(Command::TypeText, new handlers::TypeTextHandler);
    handlers_.insert(Command::KeyEvent, new handlers::KeyEventHandler);
    handlers_.insert(Command::SetValue, new handlers::SetValueHandler);
    handlers_.insert(Command::ChangeValue, new handlers::ChangeValueHandler);
}

PlaybackDispatcher::~PlaybackDispatcher() noexcept
{
    qDeleteAll(handlers_);
    handlers_.clear();
}

// -----------------------------------------------------------------------
// Cache lookup + maintenance
// -----------------------------------------------------------------------

QObject *PlaybackDispatcher::lookupObject(const QString &path) const noexcept
{
    QReadLocker lock(&cacheLock_);
    const auto it = pathToObject_.constFind(path);
    if (it == pathToObject_.constEnd()) {
        return nullptr;
    }
    // QPointer auto-clears on destruction; guard against a stale entry
    // we haven't pruned yet
    return it.value().data();
}

void PlaybackDispatcher::registerObject(QObject *object) noexcept
{
    if (object == nullptr) {
        return;
    }
    const auto path = utils::objectPath(object);
    if (path.isEmpty()) {
        return;
    }

    QWriteLocker lock(&cacheLock_);
    pathToObject_.insert(path, QPointer<QObject>(object));
    objectToPath_.insert(object, path);
}

void PlaybackDispatcher::updateObject(QObject *object) noexcept
{
    if (object == nullptr) {
        return;
    }
    const auto newPath = utils::objectPath(object);

    QWriteLocker lock(&cacheLock_);
    const auto oldIt = objectToPath_.constFind(object);
    if (oldIt != objectToPath_.constEnd()) {
        const auto oldPath = oldIt.value();
        if (oldPath == newPath) {
            return; // nothing changed
        }
        pathToObject_.remove(oldPath);
    }
    if (!newPath.isEmpty()) {
        pathToObject_.insert(newPath, QPointer<QObject>(object));
        objectToPath_.insert(object, newPath);
    }
    else {
        objectToPath_.remove(object);
    }
}

void PlaybackDispatcher::removeObject(QObject *object) noexcept
{
    if (object == nullptr) {
        return;
    }
    QWriteLocker lock(&cacheLock_);
    const auto it = objectToPath_.find(object);
    if (it == objectToPath_.end()) {
        return;
    }
    pathToObject_.remove(it.value());
    objectToPath_.erase(it);
}

// -----------------------------------------------------------------------
// Request maintenance
// -----------------------------------------------------------------------

void PlaybackDispatcher::handleRequest(const QJsonObject &msg) noexcept
{
    QJsonObject invalidResult;
    auto parsed = parseRequest(msg, &invalidResult);
    if (!parsed.has_value()) {
        emit resultReady(invalidResult);
        return;
    }

    PendingRequest request = std::move(*parsed);
    request.startedMs = nowMs();

    // Fast path: try to satisfy the request immediately, without
    // queueing it for polling. Common for short `waitFor` requests
    // whose target is already accessible when the daemon issues them.
    QJsonObject immediate;
    const auto attempt = tryProcess(request, &immediate);
    if (attempt == AttemptKind::Finalized) {
        emit resultReady(immediate);
        return;
    }

    // Condition not met yet - enqueue for polling until timeout
    pendingRequests_.insert(request.requestId, std::move(request));
    adjustPollTimer();
}

void PlaybackDispatcher::cancelAllPending() noexcept
{
    pendingRequests_.clear();
    adjustPollTimer();
}

void PlaybackDispatcher::pollTick() noexcept
{
    if (pendingRequests_.isEmpty()) {
        adjustPollTimer();
        return;
    }

    const auto now = nowMs();

    // Collect result-ready IDs first, then process and remove. Using a
    // separate pass avoids iterator invalidation and also avoids
    // re-entering onPollTick recursively via signal emission (though
    // with direct connections in one thread, recursion would still be
    // bounded - this is defensive).
    QList<QString> finalizedIds;
    QList<QJsonObject> finalizedResults;

    for (auto it = pendingRequests_.begin(), end = pendingRequests_.end(); it != end; ++it) {
        auto &req = it.value();

        QJsonObject result;
        const auto attempt = tryProcess(req, &result);
        if (attempt == AttemptKind::Finalized) {
            finalizedIds.append(req.requestId);
            finalizedResults.append(result);
            continue;
        }

        // KeepWaiting: check timeout.
        if (now - req.startedMs >= req.timeoutMs) {
            finalizedIds.append(req.requestId);
            finalizedResults.append(buildTimeoutResult(req));
        }
    }

    for (int i = 0; i < finalizedIds.size(); i++) {
        pendingRequests_.remove(finalizedIds[i]);
        emit resultReady(finalizedResults[i]);
    }
    adjustPollTimer();
}

PlaybackDispatcher::AttemptKind PlaybackDispatcher::tryProcess(const PendingRequest &request,
                                                               QJsonObject *result) noexcept
{
    auto *obj = lookupObject(request.targetPath);
    if (obj == nullptr) {
        // Object not (yet) tracked
        return AttemptKind::KeepWaiting;
    }

    // All readiness checks run in ONE sync call into the GUI thread:
    //  - handler-specific isReady (class check etc.)
    //  - accessibility (visible+enabled) for Accessible-condition handlers
    // Doing both in a single round-trip avoids a window where the
    // object's state changes between checks, and halves the IPC cost.
    //
    // perform() is NOT called here - it uses guiBridge_ itself, which
    // would deadlock inside a nested runInGuiThreadSync. We call
    // perform() after returning from this block.
    auto readiness = Readiness::NotReady;
    handlers::ActionOutcome hardOutcome;

    guiBridge_->runInGuiThreadSync([&request, obj, &readiness, &hardOutcome] {
        // (1) Handler-specific check (class etc.)
        if (!request.handler->isReady(obj, &hardOutcome)) {
            readiness = hardOutcome.ok() ? Readiness::NotReady : Readiness::HardError;
            return;
        }

        // (2) Accessibility, only for handlers that require it.
        if (request.handler->conditionKind() == handlers::ConditionKind::Accessible) {
            const auto acc = checkAccessibility(obj);
            if (!acc.ok()) {
                hardOutcome.errorCode = acc.hardErrorCode;
                hardOutcome.missingProperty = acc.missingProperty;
                readiness = Readiness::HardError;
                return;
            }
            if (!acc.accessible) {
                readiness = Readiness::NotReady;
                return;
            }
        }
        readiness = Readiness::Ready;
    });

    switch (readiness) {
    case Readiness::HardError:
        *result = buildResult(request, hardOutcome);
        return AttemptKind::Finalized;
    case Readiness::NotReady:
        return AttemptKind::KeepWaiting;
    case Readiness::Ready: {
        handlers::ActionContext ctx;
        ctx.target = obj;
        ctx.params = request.params;
        ctx.guiBridge = guiBridge_;
        ctx.guiTimeoutMs = kGuiRoundTripMs;

        const auto outcome = request.handler->perform(ctx);
        *result = buildResult(request, outcome);
        return AttemptKind::Finalized;
    }
    }
    Q_UNREACHABLE();
}

void PlaybackDispatcher::adjustPollTimer() noexcept
{
    const auto needed = !pendingRequests_.isEmpty();
    const auto active = pollTimer_->isActive();
    if (needed && !active) {
        pollTimer_->start();
    }
    else if (!needed && active) {
        pollTimer_->stop();
    }
}

// -----------------------------------------------------------------------
// Parsing
// -----------------------------------------------------------------------

std::optional<PlaybackDispatcher::PendingRequest>
PlaybackDispatcher::parseRequest(const QJsonObject &msg, QJsonObject *immediateResult) noexcept
{
    using namespace qtiva::ipc::playback;
    const auto requestId = msg.value(QLatin1String(key::kRequestId)).toString();
    // Command on the wire is an integer; absence (i.e. missing field)
    // gives toInt() default of 0 which maps to Command::Unknown.
    const auto commandWire = msg.value(QLatin1String(key::kCommandType)).toInt(0);
    const auto command = wireToCommand(commandWire);

    if (requestId.isEmpty()) {
        *immediateResult = buildEarlyErrorResult(requestId, command, Error::InvalidRequest,
                                                 QStringLiteral("missing request_id"));
        return std::nullopt;
    }
    if (command == Command::Unknown) {
        *immediateResult = buildEarlyErrorResult(requestId, command, Error::UnsupportedCommand,
                                                 QStringLiteral("missing or unknown command_type"));
        return std::nullopt;
    }

    const auto handlerIt = handlers_.constFind(command);
    if (handlerIt == handlers_.constEnd()) {
        *immediateResult = buildEarlyErrorResult(requestId, command, Error::UnsupportedCommand,
                                                 QStringLiteral("no handler registered"));
        return std::nullopt;
    }

    const auto targetPath = msg.value(QLatin1String(ipc::key::kTargetPath)).toString();
    if (targetPath.isEmpty()) {
        *immediateResult = buildEarlyErrorResult(requestId, command, Error::InvalidRequest,
                                                 QStringLiteral("missing target_path"));
        return std::nullopt;
    }

    const auto timeoutMs = msg.value(QLatin1String(key::kTimeoutMs)).toInt(0);
    if (timeoutMs <= 0) {
        *immediateResult
            = buildEarlyErrorResult(requestId, command, Error::InvalidRequest,
                                    QStringLiteral("missing or non-positive timeout_ms"));
        return std::nullopt;
    }

    PendingRequest req;
    req.requestId = requestId;
    req.command = command;
    req.targetPath = targetPath;
    req.params = msg;
    req.timeoutMs = timeoutMs;
    req.handler = handlerIt.value();
    return req;
}

// -----------------------------------------------------------------------
// Result builders
// -----------------------------------------------------------------------

QJsonObject PlaybackDispatcher::buildResult(const PendingRequest &request,
                                            const handlers::ActionOutcome &outcome) const noexcept
{
    using namespace qtiva::ipc::playback;
    QJsonObject result;
    result.insert(QLatin1String(ipc::key::kType), QLatin1String(msg::kPlaybackResult));
    result.insert(QLatin1String(key::kRequestId), request.requestId);
    result.insert(QLatin1String(key::kCommandType), commandToWire(request.command));
    result.insert(QLatin1String(key::kOk), outcome.ok());
    result.insert(QLatin1String(key::kElapsedMs), static_cast<qint64>(nowMs() - request.startedMs));
    if (!outcome.ok()) {
        result.insert(QLatin1String(key::kErrorCode), errorToWire(outcome.errorCode));
        putIfSet(result, key::kErrorObjectClass, outcome.objectClass);
        putIfSet(result, key::kErrorMissingProperty, outcome.missingProperty);
        putIfSet(result, key::kErrorDiagnostic, outcome.diagnostic);
    }
    if (!outcome.result.isNull() && !outcome.result.isUndefined()) {
        result.insert(QLatin1String(key::kResult), outcome.result);
    }
    return result;
}

QJsonObject PlaybackDispatcher::buildTimeoutResult(const PendingRequest &request) const noexcept
{
    handlers::ActionOutcome outcome;
    outcome.errorCode = qtiva::ipc::playback::Error::Timeout;
    return buildResult(request, outcome);
}

QJsonObject PlaybackDispatcher::buildEarlyErrorResult(const QString &requestId,
                                                      qtiva::ipc::playback::Command command,
                                                      qtiva::ipc::playback::Error error,
                                                      const QString &diagnostic) const noexcept
{
    using namespace qtiva::ipc::playback;
    QJsonObject result;
    result.insert(QLatin1String(ipc::key::kType), QLatin1String(msg::kPlaybackResult));
    result.insert(QLatin1String(key::kRequestId), requestId);
    result.insert(QLatin1String(key::kCommandType), commandToWire(command));
    result.insert(QLatin1String(key::kOk), false);
    result.insert(QLatin1String(key::kErrorCode), errorToWire(error));
    putIfSet(result, key::kErrorDiagnostic, diagnostic);
    result.insert(QLatin1String(key::kElapsedMs), qint64(0));
    return result;
}
} // namespace qtiva::agent::playback
