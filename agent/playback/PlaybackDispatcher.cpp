#include "PlaybackDispatcher.hpp"

#include <QDeadlineTimer>
#include <QJsonArray>
#include <QJsonValue>
#include <QLatin1String>
#include <QQuickItem>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <atomic>
#include <memory>

#include "accessibility.hpp"
#include "GuiBridge.hpp"
#include "ModelWatcher.hpp"
#include "common/ipc_protocol.hpp"
#include "common/ipc_playback_protocol.hpp"
#include "handlers/ButtonHandlers.hpp"
#include "handlers/DelegateHandlers.hpp"
#include "handlers/ItemSelectorHandlers.hpp"
#include "handlers/MouseAreaHandlers.hpp"
#include "handlers/MouseHandlers.hpp"
#include "handlers/TouchHandlers.hpp"
#include "handlers/TextHandlers.hpp"
#include "handlers/TriggerActionHandler.hpp"
#include "handlers/ViewSelectionHandlers.hpp"
#include "handlers/ValueHandlers.hpp"
#include "handlers/MetaHandlers.hpp"
#include "handlers/WaitForHandlers.hpp"
#include "handlers/WindowHandlers.hpp"
#include "utils/object_path.hpp"

namespace {
// Poll cadence for outstanding pending requests. Nothing else wakes a
// waiting request: registerObject only records the object, and a change
// of visible/enabled emits no signal we observe, so every pending request
// is retried on this timer until it finishes or times out.
constexpr int kPollIntervalMs = 25;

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
    // Created before the dispatcher moves to the playback thread:
    // it stays on the GUI thread!!!
    , modelWatcher_(new ModelWatcher)
{
    pollTimer_->setInterval(kPollIntervalMs);
    pollTimer_->setTimerType(Qt::PreciseTimer);
    connect(pollTimer_, &QTimer::timeout, this, &PlaybackDispatcher::pollTick);

    using namespace qtiva::ipc::playback;
    handlers_.insert(Command::WaitForCreation, new handlers::WaitForCreationHandler);
    handlers_.insert(Command::WaitFor, new handlers::WaitForHandler);
    handlers_.insert(Command::FindDelegate, new handlers::FindDelegateHandler);
    handlers_.insert(Command::FindDelegates, new handlers::FindDelegateHandler);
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
    handlers_.insert(Command::ButtonHold, new handlers::ButtonHoldHandler);
    handlers_.insert(Command::MouseAreaHold, new handlers::MouseAreaHoldHandler);
    handlers_.insert(Command::MouseHold, new handlers::MouseHoldHandler);
    handlers_.insert(Command::ClickOutside, new handlers::ClickOutsideHandler);
    handlers_.insert(Command::TouchHold, new handlers::TouchHoldHandler);
    handlers_.insert(Command::SetText, new handlers::SetTextHandler);
    handlers_.insert(Command::TypeText, new handlers::TypeTextHandler);
    handlers_.insert(Command::KeyEvent, new handlers::KeyEventHandler);
    handlers_.insert(Command::SetValue, new handlers::SetValueHandler);
    handlers_.insert(Command::ChangeValue, new handlers::ChangeValueHandler);
    handlers_.insert(Command::GetProperty, new handlers::GetPropertyHandler);
    handlers_.insert(Command::GetAppEnv, new handlers::GetAppEnvHandler);
    handlers_.insert(Command::AppLocale, new handlers::AppLocaleHandler);
    handlers_.insert(Command::AppTranslate, new handlers::AppTranslateHandler);
    handlers_.insert(Command::Verify, new handlers::VerifyHandler);
    handlers_.insert(Command::CloseDialog, new handlers::CloseDialogHandler);
    handlers_.insert(Command::CloseWindow, new handlers::CloseWindowHandler);
    handlers_.insert(Command::WheelEvent, new handlers::WheelEventHandler);
    handlers_.insert(Command::SelectItem, new handlers::SelectItemHandler);
    handlers_.insert(Command::SelectTabItem, new handlers::SelectTabItemHandler);
    handlers_.insert(Command::SelectViewItem, new handlers::SelectViewItemHandler);
    handlers_.insert(Command::DelegateClick, new handlers::DelegateClickHandler);
    handlers_.insert(Command::DelegateDblClick, new handlers::DelegateDblClickHandler);
    handlers_.insert(Command::ExpandDelegate, new handlers::ExpandDelegateHandler);
    handlers_.insert(Command::CollapseDelegate, new handlers::CollapseDelegateHandler);
    handlers_.insert(Command::UndoCommand, new handlers::UndoCommandHandler);
    handlers_.insert(Command::TriggerAction, new handlers::TriggerActionHandler);
    handlers_.insert(Command::SetSelection, new handlers::SetSelectionHandler);
    handlers_.insert(Command::ClearSelection, new handlers::ClearSelectionHandler);
}

PlaybackDispatcher::~PlaybackDispatcher() noexcept
{
    qDeleteAll(handlers_);
    handlers_.clear();
    // The agent deletes the dispatcher on the GUI thread
    delete modelWatcher_;
}

// -----------------------------------------------------------------------
// Object tracking + path resolution
// -----------------------------------------------------------------------

QObject *PlaybackDispatcher::resolveTarget(const QString &path) const noexcept
{
    QObjectList roots;
    roots.reserve(rootCandidates_.size());
    // Newest first: when several top-level objects produce the same path,
    // the one created last wins
    for (auto it = rootCandidates_.crbegin(), end = rootCandidates_.crend(); it != end; ++it) {
        const auto tracked = trackedObjects_.constFind(*it);
        Q_ASSERT_X(tracked != trackedObjects_.constEnd(), "PlaybackDispatcher::resolveTarget",
                   "root candidate is not a tracked object");
        if (tracked == trackedObjects_.constEnd()) {
            continue; // release builds: Q_ASSERT_X is compiled out
        }
        auto *root = tracked->guard.data();
        // An object that has left the GUI thread must not be walked from here
        if (root != nullptr && root->thread() == QThread::currentThread()) {
            roots.push_back(root);
        }
    }

    auto *found = utils::objectByPath(
        path, roots, [this](QObject *object) { return trackedObjects_.contains(object); });
    // The walk applies the rules objectPath() builds paths with. Letting
    // objectPath() have the final word keeps "found" equal to "recording
    // this object gives this path" even if the two ever drift apart: a
    // mismatch means not found, never a different object.
    if (found == nullptr || utils::objectPath(found) != path) {
        return nullptr;
    }
    return found;
}

QJsonArray
PlaybackDispatcher::delegateKeysFor(QObject *view,
                                    const std::vector<handlers::QuickDelegateRow> &rows) noexcept
{
    Q_ASSERT_X(!rows.empty(), "PlaybackDispatcher::delegateKeysFor", "no rows to give keys to");
    if (rows.empty()) {
        return {};
    }
    // One search finds the rows of one model generation
    const auto generation = rows.front().modelGeneration;
    auto &keys = delegateKeysByView_[view];

    // The entries that can show no delegate anymore go: the model was replaced
    // or reset, or the row was removed. The others are indexed by the row they
    // show now, so a search over the same rows (findDelegates() in a loop)
    // gives the same keys.
    std::unordered_map<int, quint64> known;
    std::vector<quint64> kept;
    kept.reserve(keys.size());
    for (const auto key : keys) {
        const auto entry = delegateEntries_.find(key);
        Q_ASSERT_X(entry != delegateEntries_.end(), "PlaybackDispatcher::delegateKeysFor",
                   "a key of a view without its entry");
        if (entry == delegateEntries_.end()) {
            continue;
        }
        const auto &row = entry->second.row;
        if (row.modelGeneration != generation || (row.byModel && !row.row.isValid())) {
            delegateEntries_.erase(entry);
            continue;
        }
        known.emplace(row.byModel ? row.row.row() : row.index, key);
        kept.push_back(key);
    }
    keys.swap(kept);

    QJsonArray result;
    for (const auto &row : rows) {
        const auto index = row.byModel ? row.row.row() : row.index;
        auto key = quint64(0);
        const auto it = known.find(index);
        if (it != known.end()) {
            key = it->second;
        }
        else {
            key = nextDelegateKey_++;
            delegateEntries_.emplace(key, DelegateEntry{ view, row });
            keys.push_back(key);
        }
        result.push_back(QString::number(key));
    }
    return result;
}

void PlaybackDispatcher::eraseDelegateEntry(quint64 key) noexcept
{
    const auto entry = delegateEntries_.find(key);
    if (entry == delegateEntries_.end()) {
        return;
    }
    const auto keys = delegateKeysByView_.find(entry->second.view.data());
    if (keys != delegateKeysByView_.end()) {
        auto &list = keys->second;
        list.erase(std::remove(list.begin(), list.end(), key), list.end());
        if (list.empty()) {
            delegateKeysByView_.erase(keys);
        }
    }
    delegateEntries_.erase(entry);
}

QObject *PlaybackDispatcher::delegateByKey(quint64 key, ActionOutcome &outcome) noexcept
{
    const auto entry = delegateEntries_.find(key);
    if (entry == delegateEntries_.end() || entry->second.view.isNull()) {
        outcome.errorCode = qtiva::ipc::playback::Error::ObjectNotFound;
        outcome.diagnostic = QStringLiteral("the delegate is gone");
        return nullptr;
    }
    // Copies: scrolling to the delegate may destroy the view, and its entry with it
    auto *view = entry->second.view.data();
    const auto row = entry->second.row;
    auto *delegate = handlers::showQuickDelegate(view, row, generationsOf(view), outcome);
    if (delegate == nullptr && outcome.errorCode == qtiva::ipc::playback::Error::ObjectNotFound) {
        // The row will not come back
        eraseDelegateEntry(key);
    }
    return delegate;
}

handlers::ViewGenerationsGetter PlaybackDispatcher::generationsOf(QObject *view) noexcept
{
    // Called first once the view is known to be one: then it is watched
    return [watcher = modelWatcher_, view] {
        watcher->watch(view);
        return watcher->generations(view);
    };
}

void PlaybackDispatcher::registerObject(QObject *object) noexcept
{
    // Script targets live on the GUI thread, and only such objects can be
    // inspected from here
    if (object == nullptr || object->thread() != QThread::currentThread()) {
        return;
    }

    auto &tracked = trackedObjects_[object];
    tracked.guard = object;
    if (!tracked.rootCandidate && object->parent() == nullptr) {
        tracked.rootCandidate = true;
        rootCandidates_.append(object);
    }
}

void PlaybackDispatcher::updateObject(QObject *object) noexcept
{
    // A move inside the tree needs no bookkeeping, the next lookup sees
    // it. What has to be caught is an object that lost its parent: paths
    // can start at it from now on.
    const auto it = trackedObjects_.find(object);
    if (it == trackedObjects_.end() || it->rootCandidate) {
        return;
    }
    if (object->parent() == nullptr) {
        it->rootCandidate = true;
        rootCandidates_.append(object);
    }
}

void PlaybackDispatcher::removeObject(QObject *object) noexcept
{
    const auto keys = delegateKeysByView_.find(object);
    if (keys != delegateKeysByView_.end()) {
        for (const auto key : keys->second) {
            delegateEntries_.erase(key);
        }
        delegateKeysByView_.erase(keys);
    }

    // `object` is only compared here, never dereferenced: for an object
    // destroyed on another thread this call arrives after the fact
    const auto it = trackedObjects_.find(object);
    if (it == trackedObjects_.end()) {
        return;
    }
    if (it->rootCandidate) {
        rootCandidates_.removeOne(object);
    }
    trackedObjects_.erase(it);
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
    request.started.start();

    // Fast path: try to satisfy the request immediately, without
    // queueing it for polling. Common for short `waitFor` requests
    // whose target is already accessible when the daemon issues them.
    QJsonObject immediate;
    const auto attempt = tryProcess(request, &immediate);
    if (attempt == AttemptKind::Finalized) {
        emit resultReady(immediate);
        return;
    }

    // The attempt itself may have used up the whole wait (GUI thread busy)
    if (remainingMs(request) <= 0) {
        emit resultReady(buildTimeoutResult(request));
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

        // KeepWaiting: check timeout. The clock is read after the attempt,
        // which can take a while when the GUI thread is busy.
        if (remainingMs(req) <= 0) {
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

PlaybackDispatcher::AttemptKind PlaybackDispatcher::tryProcess(PendingRequest &request,
                                                               QJsonObject *result) noexcept
{
    // Targetless command: no target lookup, no readiness checks - hand
    // the request straight to perform() with no target.
    if (request.handler->conditionKind() == handlers::ConditionKind::None) {
        handlers::ActionContext ctx;
        ctx.params = request.params;
        ctx.guiBridge = guiBridge_;
        ctx.actionDeadline = QDeadlineTimer(request.timeoutMs);
        const auto outcome = request.handler->perform(ctx);
        *result = buildResult(request, outcome);
        return AttemptKind::Finalized;
    }

    // Everything the GUI-thread step reads or writes sits in one heap
    // block shared with it. The wait for that step is bounded, so the
    // step may still be queued or running after this function has given
    // up on it, when this stack frame and the request itself can be gone.
    struct Attempt {
        handlers::ActionHandler *handler = nullptr;
        QString targetPath;
        QJsonObject delegateQuery;
        handlers::DelegateSearch delegateSearch = handlers::DelegateSearch::First;
        quint64 delegateKey = 0;
        handlers::ActionContext ctx;
        Readiness readiness = Readiness::NotReady;
        ActionOutcome hardOutcome;
        std::atomic_bool abandoned{ false };
    };
    const auto attempt = std::make_shared<Attempt>();
    attempt->handler = request.handler;
    attempt->targetPath = request.targetPath;
    attempt->delegateQuery = request.delegateQuery;
    if (request.command == ipc::playback::Command::FindDelegates) {
        attempt->delegateSearch = handlers::DelegateSearch::All;
    }
    attempt->delegateKey = request.delegateKey;
    attempt->ctx.params = request.params;
    attempt->ctx.guiBridge = guiBridge_;

    // The target lookup and all readiness checks run in ONE call into
    // the GUI thread:
    //  - the path is resolved against the live object tree
    //  - handler-specific isReady (class check etc., possibly using params)
    //  - accessibility (visible+enabled) for Accessible-condition handlers
    // A single round-trip leaves no window for the object to change
    // between the steps.
    //
    // perform() is NOT called here - it uses guiBridge_ itself, which
    // would deadlock inside a nested GUI-thread call. We call perform()
    // after returning from this block.
    //
    // The wait ends at the request's deadline: a GUI thread that is busy
    // for longer must not keep the timeout from being reported. One poll
    // interval is the floor, so the last attempt still gets a fair chance.
    const auto budgetMs = static_cast<int>(qMax<qint64>(remainingMs(request), kPollIntervalMs));
    const auto answered = guiBridge_->tryRunInGuiThreadSync(
        [this, attempt] {
            if (attempt->abandoned.load()) {
                return;
            }

            auto &hardOutcome = attempt->hardOutcome;
            QObject *obj = nullptr;
            if (attempt->delegateKey != 0) {
                // The view is the one the delegate was found in, whatever
                // the path leads to now
                obj = delegateByKey(attempt->delegateKey, hardOutcome);
                if (obj == nullptr) {
                    attempt->readiness
                        = hardOutcome.ok() ? Readiness::NotReady : Readiness::HardError;
                    return;
                }
            }
            else {
                obj = resolveTarget(attempt->targetPath);
                if (obj == nullptr) {
                    // No such object (yet): stays NotReady
                    return;
                }
            }
            if (!attempt->delegateQuery.isEmpty()) {
                const auto found = handlers::findQuickDelegates(obj, attempt->delegateQuery,
                                                                attempt->delegateSearch,
                                                                generationsOf(obj), hardOutcome);
                if (found.empty()) {
                    attempt->readiness
                        = hardOutcome.ok() ? Readiness::NotReady : Readiness::HardError;
                    return;
                }
                // FindDelegateHandler gives the keys back to the script. The
                // view stays the target: the delegates of the first rows may
                // be gone after a scroll to the last ones.
                const auto keys = delegateKeysFor(obj, found);
                switch (attempt->delegateSearch) {
                case handlers::DelegateSearch::First:
                    attempt->ctx.targetInfo.insert(QLatin1String(ipc::playback::key::kDelegateKey),
                                                   keys.first());
                    break;
                case handlers::DelegateSearch::All:
                    attempt->ctx.targetInfo.insert(QLatin1String(ipc::playback::key::kDelegateKeys),
                                                   keys);
                    break;
                }
            }
            attempt->ctx.target = LiveTarget(obj);

            // (1) Handler-specific check (class etc., may consult ctx.params).
            if (!attempt->handler->isReady(attempt->ctx, &hardOutcome)) {
                attempt->readiness = hardOutcome.ok() ? Readiness::NotReady : Readiness::HardError;
                return;
            }

            // (2) Accessibility, only for handlers that require it.
            if (attempt->handler->conditionKind() == handlers::ConditionKind::Accessible) {
                const auto acc = checkAccessibility(obj);
                if (!acc.ok()) {
                    hardOutcome.errorCode = acc.hardErrorCode;
                    hardOutcome.missingProperty = acc.missingProperty;
                    attempt->readiness = Readiness::HardError;
                    return;
                }
                if (!acc.accessible) {
                    return;
                }
            }
            attempt->readiness = Readiness::Ready;
        },
        budgetMs);
    if (!answered) {
        // Nothing in `attempt` may be read from here on: the GUI thread
        // can be writing to it. Should the step start after this point,
        // the flag makes it a no-op.
        attempt->abandoned.store(true);
        return AttemptKind::KeepWaiting;
    }

    const auto &hardOutcome = attempt->hardOutcome;
    const auto &ctx = attempt->ctx;
    switch (attempt->readiness) {
    case Readiness::HardError:
        *result = buildResult(request, hardOutcome);
        return AttemptKind::Finalized;
    case Readiness::NotReady:
        // Snapshot the soft-outcome the handler may have populated even
        // when returning false - VerifyHandler uses this to remember the
        // last observed property value so the timeout result can carry
        // accurate actual / expected fields, the delegate handlers to tell
        // which cell never showed up.
        if (!hardOutcome.ok() || hardOutcome.mismatch || !hardOutcome.diagnostic.isEmpty()) {
            request.lastSoftOutcome = hardOutcome;
        }
        return AttemptKind::KeepWaiting;
    case Readiness::Ready: {
        // The GUI step sets the target before it can report Ready
        Q_ASSERT_X(ctx.target.has_value(), "PlaybackDispatcher::tryProcess",
                   "ready without a target");
        if (!ctx.target.has_value()) {
            ActionOutcome missing;
            missing.errorCode = qtiva::ipc::playback::Error::InternalError;
            missing.diagnostic = QStringLiteral("ready without a target");
            *result = buildResult(request, missing);
            return AttemptKind::Finalized;
        }
        attempt->ctx.actionDeadline = QDeadlineTimer(request.timeoutMs);
        const auto outcome = request.handler->perform(ctx);
        *result = buildResult(request, outcome);
        return AttemptKind::Finalized;
    }
    }
    Q_UNREACHABLE();
}

qint64 PlaybackDispatcher::remainingMs(const PendingRequest &request) noexcept
{
    return request.timeoutMs - request.started.elapsed();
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

    // Targetless commands don't carry a target_path - they query AUT-process state,
    // not a specific QObject. The dispatcher skips the target lookup and accessibility checks for
    // them.
    const bool requiresTarget = handlerIt.value()->conditionKind() != handlers::ConditionKind::None;
    const auto targetPath = msg.value(QLatin1String(ipc::key::kTargetPath)).toString();
    if (requiresTarget && targetPath.isEmpty()) {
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

    const auto isFindDelegate
        = command == Command::FindDelegate || command == Command::FindDelegates;
    const auto delegateQueryValue = msg.value(QLatin1String(key::kDelegateQuery));
    const auto delegateQuery = delegateQueryValue.toObject();
    const auto delegateKeyValue = msg.value(QLatin1String(key::kDelegateKey));
    auto delegateKeyOk = true;
    const auto delegateKey = delegateKeyValue.isUndefined()
                                 ? quint64(0)
                                 : delegateKeyValue.toString().toULongLong(&delegateKeyOk);
    // The values are checked as verify() checks them, when a delegate is compared
    const bool invalidQuery = isFindDelegate
                                  ? delegateQuery.isEmpty() || delegateQuery.contains(QString())
                                  : !delegateQueryValue.isUndefined();
    const bool unexpectedKey = isFindDelegate && delegateKey != 0;
    const bool invalidKey = !delegateKeyOk || (!delegateKeyValue.isUndefined() && delegateKey == 0);
    if (invalidQuery || unexpectedKey || invalidKey) {
        *immediateResult
            = buildEarlyErrorResult(requestId, command, Error::InvalidRequest,
                                    QStringLiteral("findDelegate() and findDelegates() take a "
                                                   "non-empty delegate_query, other commands "
                                                   "may take a delegate_key"));
        return std::nullopt;
    }

    PendingRequest req;
    req.requestId = requestId;
    req.command = command;
    req.targetPath = targetPath;
    req.delegateQuery = delegateQuery;
    req.delegateKey = delegateKey;
    req.params = msg;
    req.timeoutMs = timeoutMs;
    req.handler = handlerIt.value();
    return req;
}

// -----------------------------------------------------------------------
// Result builders
// -----------------------------------------------------------------------

QJsonObject PlaybackDispatcher::buildResult(const PendingRequest &request,
                                            const ActionOutcome &outcome) const noexcept
{
    using namespace qtiva::ipc::playback;
    QJsonObject result;
    result.insert(QLatin1String(ipc::key::kType), QLatin1String(msg::kPlaybackResult));
    result.insert(QLatin1String(key::kRequestId), request.requestId);
    result.insert(QLatin1String(key::kCommandType), commandToWire(request.command));
    result.insert(QLatin1String(key::kOk), outcome.ok());
    result.insert(QLatin1String(key::kElapsedMs), request.started.elapsed());
    if (!outcome.ok()) {
        result.insert(QLatin1String(key::kErrorCode), errorToWire(outcome.errorCode));
        putIfSet(result, key::kErrorObjectClass, outcome.objectClass);
        putIfSet(result, key::kErrorMissingProperty, outcome.missingProperty);
        putIfSet(result, key::kErrorDiagnostic, outcome.diagnostic);
        if (outcome.mismatch) {
            // An undefined actual value is left out
            result.insert(QLatin1String(key::kErrorActual), outcome.actualValue);
            putIfSet(result, key::kErrorActualType, outcome.actualType);
            result.insert(QLatin1String(key::kErrorExpected), outcome.expectedValue);
        }
    }
    if (!outcome.result.isUndefined()) {
        result.insert(QLatin1String(key::kResult), outcome.result);
    }
    return result;
}

QJsonObject PlaybackDispatcher::buildTimeoutResult(const PendingRequest &request) const noexcept
{
    ActionOutcome outcome;

    // Verify-style soft outcome: actual/expected populated by isReady on
    // mismatch. If we time out in that state, the request didn't fail
    // because the AUT was unavailable - it failed because the value never
    // matched. Surface VerificationFailed with the last observed values.
    const auto &soft = request.lastSoftOutcome;
    if (soft.mismatch) {
        outcome.errorCode = qtiva::ipc::playback::Error::VerificationFailed;
        outcome.mismatch = true;
        outcome.actualValue = soft.actualValue;
        outcome.actualType = soft.actualType;
        outcome.expectedValue = soft.expectedValue;
        outcome.missingProperty = soft.missingProperty;
        return buildResult(request, outcome);
    }

    // What the handler waited for, if it said
    outcome.diagnostic = soft.diagnostic;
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
