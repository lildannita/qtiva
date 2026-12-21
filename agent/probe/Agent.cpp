#include "Agent.hpp"

#include <QLoggingCategory>
#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QGuiApplication>
#include <QWindow>
#include <QEvent>
#include <QChildEvent>
#include <QJsonObject>
#include <QMetaObject>
#include <QMetaMethod>
#include <QThread>
#include <QTimer>
#include <QMutexLocker>
#include <QRecursiveMutex>
#include <QAbstractSocket>

#include <private/qhooks_p.h>

#include "AgentGuard.hpp"
#include "ipc/IpcClient.hpp"
#include "record/ActionRecorder.hpp"
#include "verification/VerificationController.hpp"
#include "playback/GuiBridge.hpp"
#include "playback/PlaybackDispatcher.hpp"

Q_LOGGING_CATEGORY(lcAgentProbe, "qtiva.agent.probe")

namespace qtiva::agent {
struct LilAgent {
    LilAgent() = default;

    std::vector<QObject *> objsAddedBeforeAgentInit;
    bool hooksInstalled = false;
    bool agentInitialized = false; // just for double check
};
Q_GLOBAL_STATIC(LilAgent, s_lilAgent)

QAtomicPointer<Agent> Agent::s_agentInstance_ = QAtomicPointer<Agent>(nullptr);
Q_GLOBAL_STATIC(QRecursiveMutex, s_mutex)

static constexpr size_t kLoopDetectionCount = 100;

Agent::Agent(LaunchEnv launchEnv) noexcept
    : QObject(nullptr)
    , mode_(launchEnv.mode)
    , queueTimer_{ new QTimer(this) }
{
    Q_ASSERT(qApp != nullptr);
    Q_ASSERT(thread() == qApp->thread());

    // TODO: quick fix for:
    // QObject::connect: Cannot queue arguments of type 'QAbstractSocket::SocketState'
    // (Make sure 'QAbstractSocket::SocketState' is registered using qRegisterMetaType().)
    qRegisterMetaType<QAbstractSocket::SocketState>("QAbstractSocket::SocketState");
    qRegisterMetaType<QAbstractSocket::SocketError>("QAbstractSocket::SocketError");

    queueTimer_->setSingleShot(false);
    queueTimer_->setInterval(0);
    connect(queueTimer_, &QTimer::timeout, this, &Agent::handleObjectsQueue);

    ipcClient_ = new ipc::IpcClient(nullptr); // setting parent only in Record mode
    connect(ipcClient_, &ipc::IpcClient::connected, this, [this] {
        qCDebug(lcAgentProbe) << "Handshake complete, agent ready";
        // TODO: do we need to handle pre-handshake actions?
    });
    connect(ipcClient_, &ipc::IpcClient::disconnected, this, &Agent::handleCloseRequest);
    connect(ipcClient_, &ipc::IpcClient::closingRequired, this, [this] {
        closeInitiatedOutside_.store(true, std::memory_order_release);
        handleCloseRequest();
    });
    connect(ipcClient_, &ipc::IpcClient::errorOccured, this, [this] {
        ipcErrorOccured_.store(true, std::memory_order_release);
        handleCloseRequest();
    });

    switch (mode_) {
    case LaunchMode::Record: {
        // As in Record mode IpcClient works in GUI thread, we can set Agent as parent
        ipcClient_->setParent(this);

        recorder_ = new record::ActionRecorder(this);
        verification_ = new verification::VerificationController(this);

        connect(recorder_, &record::ActionRecorder::actionRecorded, ipcClient_,
                &ipc::IpcClient::sendActionRecorded);
        connect(recorder_, &record::ActionRecorder::commentRecorded, ipcClient_,
                &ipc::IpcClient::sendCommentRecorded);
        connect(this, &Agent::objectCreated, recorder_, &record::ActionRecorder::watchObject);

        connect(verification_, &verification::VerificationController::verificationDataReady,
                ipcClient_, &ipc::IpcClient::sendVerificationData);
        connect(verification_, &verification::VerificationController::verificationPropertiesReady,
                ipcClient_, &ipc::IpcClient::sendVerificationProperties);

        connect(ipcClient_, &ipc::IpcClient::modeUpdated, this, [this](bool isVerificationMode) {
            Q_ASSERT(mode_ == LaunchMode::Record);
            Q_ASSERT(recorder_ != nullptr);
            verificationMode_ = isVerificationMode;
            verification_->changeMode(isVerificationMode);
            recorder_->resetAll();
            recorder_->setSuspended(verificationMode_ || paused_);
            qCDebug(lcAgentProbe) << "Mode changed:"
                                  << (verificationMode_ ? "verification" : "record");
        });

        connect(ipcClient_, &ipc::IpcClient::pauseOrResumeRecording, this, [this](bool isResume) {
            Q_ASSERT(mode_ == LaunchMode::Record);
            Q_ASSERT(recorder_ != nullptr);
            paused_ = !isResume;
            if (paused_) {
                recorder_->resetAll();
            }
            recorder_->setSuspended(verificationMode_ || paused_);
            qCDebug(lcAgentProbe) << "Recording" << (paused_ ? "paused" : "resumed");
        });
        connect(ipcClient_, &ipc::IpcClient::clearVerification, verification_,
                &verification::VerificationController::clearVerification);
        connect(ipcClient_, &ipc::IpcClient::selectElement, verification_,
                &verification::VerificationController::selectElement);

        ipcClient_->start(launchEnv.ipcServerName);

        break;
    }
    case LaunchMode::Playback: {
        // Playback runs dispatcher + IpcClient on a dedicated worker thread
        // (that lets us call QTest-based synchronous gestures via
        // GuiBridge without blocking the GUI thread's event loop)
        playbackThread_ = new QThread(this);
        guiBridge_ = new playback::GuiBridge(this);
        ipcClient_->moveToThread(playbackThread_);

        // Dispatcher is owned by no one in the QObject hierarchy - it
        // gets cleaned up manually in harakiri after the thread stops
        playbackDispatcher_ = new playback::PlaybackDispatcher(guiBridge_);
        playbackDispatcher_->moveToThread(playbackThread_);

        // Object tracking: the GUI thread emits Agent::object* under
        // Agent::s_mutex(); DirectConnection means the slot runs right
        // there. The dispatcher's set of tracked objects is touched on
        // the GUI thread only (these slots and the target lookup it
        // runs through GuiBridge), so it needs no lock of its own
        connect(this, &Agent::objectCreated, playbackDispatcher_,
                &playback::PlaybackDispatcher::registerObject, Qt::DirectConnection);
        connect(this, &Agent::objectDestroyed, playbackDispatcher_,
                &playback::PlaybackDispatcher::removeObject, Qt::DirectConnection);
        connect(this, &Agent::objectReparented, playbackDispatcher_,
                &playback::PlaybackDispatcher::updateObject, Qt::DirectConnection);

        // Request pipeline: IpcClient and dispatcher live on the same
        // thread, so AutoConnection collapses to direct calls, but for
        // reliability we still indicate it explicitly
        connect(ipcClient_, &ipc::IpcClient::playbackRequestReceived, playbackDispatcher_,
                &playback::PlaybackDispatcher::handleRequest, Qt::DirectConnection);
        connect(playbackDispatcher_, &playback::PlaybackDispatcher::resultReady, ipcClient_,
                &ipc::IpcClient::sendPlaybackResult, Qt::DirectConnection);

        // On IPC drop, stop polling outstanding waits so we don't emit
        // results into a closed channel
        connect(ipcClient_, &ipc::IpcClient::disconnected, playbackDispatcher_,
                &playback::PlaybackDispatcher::cancelAllPending);

        playbackThread_->start();

        // Defer IpcClient::start() until the playback thread's event loop is live
        const QString serverName = launchEnv.ipcServerName;
        QMetaObject::invokeMethod(
            ipcClient_, [ic = ipcClient_, serverName] { ic->start(serverName); },
            Qt::QueuedConnection);

        break;
    }
    default:
        Q_UNREACHABLE();
    }
}

Agent::~Agent() noexcept
{
    Q_ASSERT(s_lilAgent()->agentInitialized);

    qtHookData[QHooks::AddQObject] = 0;
    qtHookData[QHooks::RemoveQObject] = 0;
    qtHookData[QHooks::Startup] = 0;

    s_lilAgent()->agentInitialized = false;
    s_agentInstance_ = QAtomicPointer<Agent>(nullptr);
}

void Agent::handleCloseRequest() noexcept
{
    bool kill = false;
    if (ipcErrorOccured_.load(std::memory_order_acquire)) {
        qCDebug(lcAgentProbe) << "Manually closing app: after error";
        kill = true;
    }
    else if (closeInitiatedOutside_.load(std::memory_order_acquire)) {
        qCDebug(lcAgentProbe) << "Manually closing app: after request";
    }
    else {
        // TODO: this situation can be if IPC disconnected, but do we need
        // handle it on AUT's side?
        qCDebug(lcAgentProbe) << "Manually closing app: unknown reason";
    }

    if (!qApp) {
        std::_Exit(9223);
    }
    else if (kill) {
        qApp->exit(9222);
    }
    else {
        // In Qt 6 quit() may emit aboutToQuit() right away, which deletes the agent and its
        // socket. When recording, this runs in a signal handler of that socket
        QMetaObject::invokeMethod(qApp, [] { QCoreApplication::quit(); }, Qt::QueuedConnection);
    }
}

void Agent::harakiri() noexcept
{
    switch (mode_) {
    case LaunchMode::Record: {
        // Notify before tearing down if the AUT is closing on its own
        if (!closeInitiatedOutside_.load(std::memory_order_acquire) && ipcClient_ != nullptr
            && ipcClient_->isReady()) {
            if (recorder_ != nullptr) {
                Q_ASSERT(mode_ == LaunchMode::Record);
                recorder_->resetAll();
            }
            ipcClient_->sendAgentClosing();
            ipcClient_->flushOutgoing();
        }
        break;
    }
    case LaunchMode::Playback: {
        if (!closeInitiatedOutside_.load(std::memory_order_acquire) && ipcClient_ != nullptr
            && ipcClient_->isReady()) {
            QMetaObject::invokeMethod(
                ipcClient_,
                [ic = ipcClient_] {
                    ic->sendAgentClosing();
                    ic->flushOutgoing();
                },
                Qt::QueuedConnection);
        }

        if (playbackThread_ != nullptr) {
            // Posted after the send above, so the send completes first: a direct quit() can
            // stop the event loop before it. The poll timer has to be stopped in its own thread
            QMetaObject::invokeMethod(
                playbackDispatcher_,
                [dispatcher = playbackDispatcher_] {
                    dispatcher->cancelAllPending();
                    QThread::currentThread()->quit();
                },
                Qt::QueuedConnection);

            // The thread may be waiting for the GUI thread in a GuiBridge call: serve these calls
            // until it stops
            constexpr int kShutdownWaitMs = 2000;
            constexpr int kServeIntervalMs = 5;
            const QDeadlineTimer deadline(kShutdownWaitMs);
            bool stopped = false;
            while (!stopped && !deadline.hasExpired()) {
                QCoreApplication::sendPostedEvents(guiBridge_);
                stopped = playbackThread_->wait(kServeIntervalMs);
            }
            if (!stopped) {
                playbackThread_->terminate();
                playbackThread_->wait();
                // Qt keeps pointers to the stack of the killed thread in the objects it was
                // running, so deleting them crashes: they are left to the end of the process
                break;
            }
        }

        // IpcClient and dispatcher were unparented for the moveToThread - clean them up explicitly
        delete playbackDispatcher_;
        playbackDispatcher_ = nullptr;
        delete ipcClient_;
        ipcClient_ = nullptr;
        break;
    }
    default:
        Q_UNREACHABLE();
    }

    delete this;
}

void Agent::startup() noexcept
{
    Q_ASSERT(!s_lilAgent()->hooksInstalled);
    s_lilAgent()->hooksInstalled = true;
}

Agent *Agent::instance() noexcept
{
    return s_agentInstance_.loadRelaxed();
}

bool Agent::initialized() noexcept
{
    Q_ASSERT(s_lilAgent()->agentInitialized || instance() == nullptr);
    return instance() != nullptr;
}

void Agent::initializeAgent(LaunchEnv launchEnv) noexcept
{
    Q_ASSERT(qApp != nullptr);
    Q_ASSERT(!initialized());
    Q_ASSERT(!s_lilAgent()->agentInitialized);

    Agent *agent = nullptr;
    {
        AgentGuard guard;
        agent = new Agent(std::move(launchEnv));
    }

    connect(qApp, &QCoreApplication::aboutToQuit, agent, &Agent::harakiri);
    connect(qApp, &QCoreApplication::destroyed, agent, &Agent::harakiri);

    {
        QMutexLocker lock(s_mutex());

        Q_ASSERT(instance() == nullptr);
        s_agentInstance_ = QAtomicPointer<Agent>(agent);
        s_lilAgent()->agentInitialized = true;

        for (QObject *obj : s_lilAgent()->objsAddedBeforeAgentInit) {
            addObject(obj, false);
        }
        s_lilAgent()->objsAddedBeforeAgentInit.clear();

        agent->findObjectsFromAUTGui();
    }

    QMetaObject::invokeMethod(agent, "finishInitialization", Qt::QueuedConnection);
}

void Agent::finishInitialization() noexcept
{
    QCoreApplication::instance()->installEventFilter(this);
}

bool Agent::isKnownObject(QObject *obj) const noexcept
{
    return obj != nullptr && knownObjects_.find(obj) != knownObjects_.end();
}

bool Agent::isInternalObject(QObject *obj) const noexcept
{
    if (obj == nullptr) {
        return false;
    }

    std::set<QObject *> checked; // only for loop detection
    size_t iteration = 0;
    auto *current = obj;

    do {
        if (iteration > kLoopDetectionCount) {
            // Seems like loop, so we break loop, if we already checked current object
            if (checked.find(current) != checked.end()) {
                return true;
            }
            checked.insert(current);
        }
        ++iteration;

        if (current == this || (qstrncmp(current->metaObject()->className(), "qtiva::", 7) == 0)) {
            return true;
        }
        current = current->parent();
    } while (current);

    return false;
}

bool Agent::isIgnoredObject(QObject *obj) const noexcept
{
    if (obj == nullptr) {
        return false;
    }

    static const std::array<const char *, 1> ignoredClasses = {
        "QWidgetWindow",
    };

    for (const char *name : ignoredClasses) {
        if (obj->inherits(name)) {
            return true;
        }
    }
    return false;
}

void Agent::introduceObjectAndItsChildren(QObject *obj) noexcept
{
    if (obj == nullptr) {
        return;
    }

    QMutexLocker lock(s_mutex());
    if (isKnownObject(obj)) {
        return;
    }

    addObject(obj, false);
    for (auto *childObj : obj->children()) {
        introduceObjectAndItsChildren(childObj);
    }
}

void Agent::findObjectsFromAUTGui() noexcept
{
    introduceObjectAndItsChildren(QCoreApplication::instance());

    if (auto guiApp = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        const auto windows = guiApp->allWindows();
        for (auto *window : windows) {
            introduceObjectAndItsChildren(window);
        }
    }
}

void Agent::addObject(QObject *obj, bool embryo) noexcept
{
    if (obj == nullptr) {
        return;
    }

    QMutexLocker lock(s_mutex());

    // Attempt to ignore qtiva::agent::Agent creation
    if (AgentGuard::locked() && obj->thread() == QThread::currentThread()) {
        return;
    }
    // Global static destroyed -> app closing -> ignore obj
    if (s_lilAgent.isDestroyed()) {
        return;
    }
    if (!initialized()) {
        s_lilAgent()->objsAddedBeforeAgentInit.push_back(obj);
        return;
    }
    if (instance()->isInternalObject(obj) || instance()->isKnownObject(obj)) {
        return;
    }

    auto *parent = obj->parent();
    if (parent && !instance()->isKnownObject(parent)) {
        addObject(parent, embryo);
    }
    Q_ASSERT(!parent || instance()->isKnownObject(parent));

    instance()->knownObjects_.insert(obj);

    if (!embryo && parent && instance()->isObjectInCreationQueue(parent)) {
        // If parent is not fully constructed we must put current object in the queue
        embryo = true;
    }

    if (embryo) {
        instance()->addObjectToQueue(obj, QueuedObject::Type::Create);
    }
    else {
        instance()->explicitObjectCreation(obj);
    }
}

void Agent::removeObject(QObject *obj) noexcept
{
    QMutexLocker lock(s_mutex());

    if (!initialized()) {
        if (!s_lilAgent()) {
            return;
        }

        auto &beforeObjects = s_lilAgent()->objsAddedBeforeAgentInit;
        beforeObjects.erase(std::remove(beforeObjects.begin(), beforeObjects.end(), obj),
                            beforeObjects.end());
        return;
    }

    bool successErase = instance()->knownObjects_.erase(obj);
    if (!successErase) {
        // If obj is not known, so it's maybe qtiva object -> additional check:
        Q_ASSERT(!instance()->isObjectInCreationQueue(obj));
        return;
    }

    instance()->removeObjectCreationFromQueue(obj);
    Q_ASSERT(!instance()->isObjectInCreationQueue(obj));

    if (instance()->thread() == QThread::currentThread()) {
        emit instance() -> objectDestroyed(obj);
    }
    else {
        instance()->addObjectToQueue(obj, QueuedObject::Type::Destroy);
    }
}

void Agent::addObjectToQueue(QObject *obj, QueuedObject::Type type) noexcept
{
    Q_ASSERT(type != QueuedObject::Type::Create || !isObjectInCreationQueue(obj));
    queuedObjects_.push_back({ obj, type });
    notifyQueueTimer();
}

void Agent::removeObjectCreationFromQueue(QObject *obj) noexcept
{
    auto it = std::find_if(queuedObjects_.begin(), queuedObjects_.end(),
                           [obj](const QueuedObject &qObj) {
                               return qObj.obj == obj && qObj.type == QueuedObject::Create;
                           });
    if (it != queuedObjects_.end()) {
        queuedObjects_.erase(it);
    }
}

bool Agent::isObjectInCreationQueue(QObject *obj) const noexcept
{
    auto it = std::find_if(queuedObjects_.begin(), queuedObjects_.end(),
                           [obj](const QueuedObject &qObj) {
                               return qObj.obj == obj && qObj.type == QueuedObject::Create;
                           });
    return it != queuedObjects_.end();
}

void Agent::explicitObjectCreation(QObject *obj) noexcept
{
    assert(thread() == QThread::currentThread());

    if (!isKnownObject(obj)) {
        return;
    }

    if (isInternalObject(obj)) {
        const auto successErase = knownObjects_.erase(obj);
        Q_ASSERT(successErase == true);
        return;
    }

    for (auto *parent = obj->parent(); parent != nullptr; parent = parent->parent()) {
        if (!isKnownObject(parent)) {
            addObject(parent, false);
            break;
        }
    }
    Q_ASSERT(!obj->parent() || isKnownObject(obj->parent()));

    emit objectCreated(obj);
}

void Agent::notifyQueueTimer() noexcept
{
    if (queueTimer_->isActive()) {
        return;
    }

    if (thread() == QThread::currentThread()) {
        queueTimer_->start();
    }
    else {
        static QMetaMethod startMethod;
        if (startMethod.methodIndex() < 0) {
            const auto methodIdx = QTimer::staticMetaObject.indexOfMethod("start()");
            Q_ASSERT(methodIdx >= 0);
            startMethod = QTimer::staticMetaObject.method(methodIdx);
            Q_ASSERT(startMethod.methodIndex() >= 0);
        }
        startMethod.invoke(queueTimer_, Qt::QueuedConnection);
    }
}

void Agent::handleObjectsQueue() noexcept
{
    QMutexLocker lock(s_mutex());
    Q_ASSERT(thread() == QThread::currentThread());

    const auto queuedObjects = queuedObjects_;
    for (const auto &o : queuedObjects) {
        switch (o.type) {
        case QueuedObject::Create:
            explicitObjectCreation(o.obj);
            continue;
        case QueuedObject::Destroy:
            emit objectDestroyed(o.obj);
            continue;
        }
        Q_UNREACHABLE();
    }
    queuedObjects_.clear();

    const auto reparentedObjects = reparentedObjects_;
    for (auto *obj : reparentedObjects_) {
        if (!isKnownObject(obj)) {
            continue;
        }
        else if (isInternalObject(obj)) {
            removeObject(obj);
        }
        else {
            emit objectReparented(obj);
        }
    }
    reparentedObjects_.clear();
}

bool Agent::eventFilter(QObject *receiver, QEvent *event)
{
    if (AgentGuard::locked() && receiver->thread() == QThread::currentThread()) {
        return QObject::eventFilter(receiver, event);
    }

    const auto eventType = event->type();

    if (eventType == QEvent::ChildAdded || eventType == QEvent::ChildRemoved) {
        auto *childEvent = static_cast<QChildEvent *>(event);
        auto *childObj = childEvent->child();

        QMutexLocker lock(s_mutex());
        if (!isInternalObject(childObj) && childEvent->added()) {
            if (!isKnownObject(childObj)) {
                // This happens when we learn about a new object earlier than through the
                // QHooks::AddQObject hook, because the QEvent::ChildAdded event is delivered
                // before the hook is triggered.
                addObject(childObj, true);
            }
            else if (!isObjectInCreationQueue(childObj)
                     && !isObjectInCreationQueue(childObj->parent())
                     && isKnownObject(childObj->parent())) {
                // This happens when both the object and its new parent have already been
                // initialized. In this case, we only need to update the object's position
                // in the element tree.
                reparentedObjects_.erase(
                    std::remove(reparentedObjects_.begin(), reparentedObjects_.end(), childObj),
                    reparentedObjects_.end());
                emit objectReparented(childObj);
            }
            else if (!isKnownObject(childObj->parent())) {
                // This happens when the object gets a new parent that was previously unknown
                // to us. Therefore, we need to add the new parent and update the object's
                // position in the element
                addObject(childObj->parent(), false);
                reparentedObjects_.push_back(childObj);
                notifyQueueTimer();
            }
        }
        else if (isKnownObject(childObj)) {
            // For now, we cannot determine the final position of the object in the tree,
            // so we postpone its processing.
            reparentedObjects_.push_back(childObj);
            notifyQueueTimer();
        }
    }

    const auto isNonInternal = !isInternalObject(receiver);

    // Works only for QtWidgets
    if (eventType == QEvent::ParentChange) {
        QMutexLocker lock(s_mutex());
        const auto parentIsKnown = isKnownObject(receiver->parent());
        if (isNonInternal && isKnownObject(receiver) && parentIsKnown
            && !isObjectInCreationQueue(receiver) && !isObjectInCreationQueue(receiver->parent())) {
            // This happens when both the object and its new parent have already been
            // initialized. In this case, we only need to update the object's position
            // in the element tree.
            reparentedObjects_.erase(
                std::remove(reparentedObjects_.begin(), reparentedObjects_.end(), receiver),
                reparentedObjects_.end());
            emit objectReparented(receiver);
        }
        else if (!parentIsKnown) {
            // This happens when the object gets a new parent that was previously unknown
            // to us. Therefore, we need to add the new parent and update the object's
            // position in the element tree.
            addObject(receiver->parent(), false);
            reparentedObjects_.push_back(receiver);
            notifyQueueTimer();
        }
    }

    /*
     * If hook overriding is not installed, addObject/removeObject will not work either,
     * so we have to build the element tree based on the received signals. In theory,
     * this situation should not happen, but it may still be useful in the future,
     * for example when writing unit tests.
     */
    if (!s_lilAgent()->hooksInstalled
        // Events that have already been handled
        && eventType != QEvent::ChildAdded && eventType != QEvent::ChildRemoved
        && eventType != QEvent::ParentChange
        // Signals emitted by destructors that are pointless to handle
        && eventType != QEvent::Destroy
        && eventType != QEvent::WinIdChange
        // Do not process internal objects
        && isNonInternal) {
        QMutexLocker lock(s_mutex());
        if (!isKnownObject(receiver)) {
            introduceObjectAndItsChildren(receiver);
        }
    }

    switch (mode_) {
    case LaunchMode::Record: {
        if (isNonInternal && !isIgnoredObject(receiver)) {
            if (verificationMode_) {
                if (verification_->handleEvent(receiver, event)) {
                    return true;
                }
            }
            else if (!paused_) {
                recorder_->handleEvent(receiver, event);
            }
        }
        break;
    }
    case LaunchMode::Playback:
        break;
    default:
        Q_UNREACHABLE();
    }

    return QObject::eventFilter(receiver, event);
}
} // namespace qtiva::agent
