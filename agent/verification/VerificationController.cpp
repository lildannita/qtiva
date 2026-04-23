#include "VerificationController.hpp"

#include <QCoreApplication>
#include <QEvent>
#include <QJsonArray>
#include <QLoggingCategory>
#include <QMetaObject>
#include <QMouseEvent>
#include <QObject>
#include <QQuickItem>
#include <QTouchEvent>
#include <QWidget>
#include <QWindow>

#include "tree_builder.hpp"
#include "HighlightOverlay.hpp"
#include "selection.hpp"
#include "common/ipc_protocol.hpp"
#include "utils/object_path.hpp"
#include "utils/property_serializer.hpp"
#include "utils/qt_compat.hpp"

Q_LOGGING_CATEGORY(lcVerification, "qtiva.agent.verification")

namespace {
inline constexpr qint64 kEventDedupWindowMs = 100;
bool classifyBlocked(QEvent::Type t) noexcept
{
    switch (t) {
    // Mouse (press/touch are handled via dedicated branch, not here)
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseMove:
    case QEvent::Wheel:
    case QEvent::ContextMenu:
    // Keyboard
    case QEvent::KeyPress:
    case QEvent::KeyRelease:
    case QEvent::ShortcutOverride:
    case QEvent::Shortcut:
    case QEvent::InputMethod:
    case QEvent::InputMethodQuery:
    // Touch
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    case QEvent::TouchCancel:
    // Tablet
    case QEvent::TabletPress:
    case QEvent::TabletMove:
    case QEvent::TabletRelease:
    case QEvent::TabletEnterProximity:
    case QEvent::TabletLeaveProximity:
    case QEvent::TabletTrackingChange:
    // Gestures
    case QEvent::Gesture:
    case QEvent::GestureOverride:
    case QEvent::NativeGesture:
    // Drag-and-drop
    case QEvent::DragEnter:
    case QEvent::DragMove:
    case QEvent::DragLeave:
    case QEvent::Drop:
        return true;
    default:
        return false;
    }
}
} // namespace

namespace qtiva::agent::verification {
bool VerificationController::LastPress::isDuplicateAndUpdate(QEvent::Type t, Qt::MouseButton button,
                                                             const QPoint &pos,
                                                             const QString &path) noexcept
{
    const auto now = QDateTime::currentDateTime();
    const auto withinWindow
        = type != QEvent::None && std::llabs(now.msecsTo(timestamp)) < kEventDedupWindowMs;

    // Qt may sendEvent multiple times as it bubbles a press through the
    // parent chain when the deepest accepting item returns without
    // consuming. Collapse those into one logical user interaction. Also
    // on Android, Qt can synthesize a QMouseEvent just after a QTouchEvent
    // for the same gesture; the dedup window catches that too.
    if (withinWindow && type == t && mouseButton == button) {
        if (targetPath == path && globalPos == pos) {
            return true;
        }
        const auto storedParent = targetPath.left(targetPath.lastIndexOf(QLatin1Char('/')));
        const auto incomingParent = path.left(path.lastIndexOf(QLatin1Char('/')));
        if (storedParent == path || incomingParent == targetPath) {
            if (path.count(QLatin1Char('/')) > targetPath.count(QLatin1Char('/'))) {
                targetPath = path;
            }
            timestamp = now;
            return true;
        }
    }

    type = t;
    mouseButton = button;
    timestamp = now;
    globalPos = pos;
    targetPath = path;
    return false;
}

void VerificationController::LastPress::reset() noexcept
{
    type = QEvent::None;
    mouseButton = Qt::NoButton;
    timestamp = {};
    globalPos = {};
    targetPath.clear();
}

VerificationController::VerificationController(QObject *parent) noexcept
    : QObject(parent)
{
    overlay_ = new HighlightOverlay(this);
}

bool VerificationController::isOverlayObject(const QObject *obj) const noexcept
{
    return overlay_ != nullptr && overlay_->isOverlayObject(obj);
}

bool VerificationController::handleEvent(QObject *receiver, QEvent *event) noexcept
{
    Q_ASSERT(receiver != nullptr);
    Q_ASSERT(event != nullptr);

    if (isOverlayObject(receiver)) {
        return false;
    }

    const auto type = event->type();
    switch (type) {
    case QEvent::MouseButtonPress: {
        const auto *me = static_cast<const QMouseEvent *>(event);
        if (me->button() != Qt::LeftButton && me->button() != Qt::RightButton) {
            return true;
        }

        const auto isOverlay = [this](const QObject *o) noexcept { return isOverlayObject(o); };
        const auto globalPos = utils::mouseGlobalPos(me);
        QObject *target = findTargetAtGlobalPos(globalPos, isOverlay);

        if (target == nullptr) {
            scheduleGrabRelease(receiver);
            return true;
        }

        const auto path = qtiva::agent::utils::objectPath(target);
        if (lastPress_.isDuplicateAndUpdate(QEvent::MouseButtonPress, me->button(), globalPos,
                                            path)) {
            scheduleGrabRelease(receiver);
            return true;
        }

        const auto intent = me->button() == Qt::RightButton ? SelectionIntent::ResetToBase
                                                            : SelectionIntent::PrimarySelect;
        processReceiver(target, intent);
        scheduleGrabRelease(receiver);
        return true;
    }
    case QEvent::TouchBegin: {
        const auto *te = static_cast<const QTouchEvent *>(event);
        const auto isOverlay = [this](const QObject *o) noexcept { return isOverlayObject(o); };
        const auto globalPos = utils::firstTouchGlobalPos(te);
        QObject *target = findTargetAtGlobalPos(globalPos, isOverlay);

        if (target == nullptr) {
            scheduleGrabRelease(receiver);
            return true;
        }

        const auto path = qtiva::agent::utils::objectPath(target);
        if (lastPress_.isDuplicateAndUpdate(QEvent::TouchBegin, Qt::NoButton, globalPos, path)) {
            scheduleGrabRelease(receiver);
            return true;
        }

        processReceiver(target, SelectionIntent::PrimarySelect);
        scheduleGrabRelease(receiver);
        return true;
    }
    default:
        if (classifyBlocked(type)) {
            return true;
        }
        return false;
    }
}

void VerificationController::processReceiver(QObject *receiver, SelectionIntent intent) noexcept
{
    const auto candidates = buildSelectionCandidates(receiver);

    auto *bestTarget = candidates.isEmpty() ? findMostSuitableParent(receiver) : candidates.front();
    if (bestTarget == nullptr) {
        bestTarget = receiver;
    }

    const auto sameRawHit = lastRawHit_.data() == receiver;
    if (!candidates.isEmpty()) {
        const auto currentIndex = candidates.indexOf(currentSelected_.data());

        if (intent == SelectionIntent::ResetToBase) {
            bestTarget = candidates.front();
            qCDebug(lcVerification)
                << "Right-click reset to base target: raw =" << receiver->metaObject()->className()
                << "base =" << bestTarget->metaObject()->className();
        }
        else if (sameRawHit && currentIndex >= 0) {
            if (currentIndex + 1 < candidates.size()) {
                bestTarget = candidates.at(currentIndex + 1);
                qCDebug(lcVerification)
                    << "Repeated hit escalation: raw =" << receiver->metaObject()->className()
                    << "from =" << currentSelected_->metaObject()->className()
                    << "to =" << bestTarget->metaObject()->className();
            }
            else {
                qCDebug(lcVerification) << "Repeated hit already at topmost candidate, skipping";
                return;
            }
        }
    }

    lastRawHit_ = receiver;

    if (currentSelected_.data() == bestTarget) {
        qCDebug(lcVerification) << "Same target as current selection, skipping";
        return;
    }

    // Clear overlay BEFORE sampling
    overlay_->clear();

    emitDataForTarget(bestTarget);

    overlay_->attachTo(bestTarget);
    currentSelected_ = bestTarget;
}

void VerificationController::scheduleGrabRelease(QObject *receiver) noexcept
{
    if (receiver == nullptr) {
        return;
    }

    // Deferred via queued invocation on this controller. Why not
    // synchronous: when the event filter returns true for a press, Qt's
    // post-delivery code (QApplicationPrivate::sendMouseEvent for widgets,
    // QQuickDeliveryAgentPrivate for Quick) auto-establishes a pointer /
    // exclusive grab on the receiver. That happens AFTER filter return,
    // so a synchronous ungrab from inside the filter is immediately
    // overwritten by Qt. Queuing the ungrab pushes it past Qt's post-
    // delivery code; by the time the closure runs, any auto-grab Qt set
    // is already in place, and ungrabMouse / releaseMouse actually stick.
    //
    // QPointer guards against the receiver being destroyed between filter
    // return and queued execution (e.g. AUT dismisses a popup in response
    // to our input-blocking inaction).
    QPointer<QObject> guarded(receiver);
    QMetaObject::invokeMethod(
        this,
        [guarded]() noexcept {
            auto *r = guarded.data();
            if (r == nullptr) {
                return;
            }
            if (auto *item = qobject_cast<QQuickItem *>(r)) {
                item->ungrabMouse();
                item->ungrabTouchPoints();
                return;
            }
            if (auto *widget = qobject_cast<QWidget *>(r)) {
                if (widget == QWidget::mouseGrabber()) {
                    widget->releaseMouse();
                }
            }
        },
        Qt::QueuedConnection);
}

void VerificationController::emitDataForTarget(QObject *target) noexcept
{
    using namespace qtiva::ipc;
    Q_ASSERT(target != nullptr);

    const auto isOverlay = [this](const QObject *o) noexcept { return isOverlayObject(o); };

    const auto tree = buildElementTree(target, isOverlay);
    const auto properties = qtiva::agent::utils::serializeAllProperties(target);

    indexElementTree(target);

    QJsonObject payload;
    payload.insert(QLatin1String(key::kElementTree), tree);
    payload.insert(QLatin1String(key::kProperties), properties);
    payload.insert(QLatin1String(key::kSelectedPath), qtiva::agent::utils::objectPath(target));

    qCDebug(lcVerification) << "Emitting verification_data:"
                            << "path =" << qtiva::agent::utils::objectPath(target)
                            << "tree size =" << tree.size() << "properties =" << properties.size();
    emit verificationDataReady(payload);
}

void VerificationController::emitPropertiesForTarget(QObject *target) noexcept
{
    using namespace qtiva::ipc;
    Q_ASSERT(target != nullptr);

    const auto properties = qtiva::agent::utils::serializeAllProperties(target);

    QJsonObject payload;
    payload.insert(QLatin1String(key::kProperties), properties);
    payload.insert(QLatin1String(key::kSelectedPath), qtiva::agent::utils::objectPath(target));

    qCDebug(lcVerification) << "Emitting verification_properties:"
                            << "path =" << qtiva::agent::utils::objectPath(target)
                            << "properties =" << properties.size();
    emit verificationPropertiesReady(payload);
}

void VerificationController::indexElementTree(QObject *root) noexcept
{
    lastTreeIndex_.clear();
    if (root == nullptr) {
        return;
    }

    QList<QObject *> stack;
    stack.append(root);
    while (!stack.isEmpty()) {
        auto *obj = stack.takeLast();
        if (obj == nullptr || isOverlayObject(obj)) {
            continue;
        }
        lastTreeIndex_.insert(addressToString(obj), QPointer<QObject>(obj));

        if (auto *item = qobject_cast<QQuickItem *>(obj)) {
            const auto children = item->childItems();
            for (auto *vc : children) {
                if (vc != nullptr) {
                    stack.append(vc);
                }
            }
        }
        else {
            const auto children = obj->children();
            for (auto *child : children) {
                if (child != nullptr) {
                    stack.append(child);
                }
            }
        }
    }
}

QObject *VerificationController::resolveByAddress(const QString &address) const noexcept
{
    const auto it = lastTreeIndex_.constFind(address);
    if (it == lastTreeIndex_.constEnd()) {
        return nullptr;
    }
    return it.value().data();
}

void VerificationController::selectElement(const QJsonObject &msg) noexcept
{
    using namespace qtiva::ipc;
    const auto address = msg.value(QLatin1String(key::kAddress)).toString();
    const auto path = msg.value(QLatin1String(key::kPath)).toString();

    QObject *target = nullptr;
    if (!address.isEmpty()) {
        target = resolveByAddress(address);
    }
    if (target == nullptr && !path.isEmpty()) {
        for (auto it = lastTreeIndex_.constBegin(); it != lastTreeIndex_.constEnd(); ++it) {
            auto *obj = it.value().data();
            if (obj == nullptr) {
                continue;
            }
            if (qtiva::agent::utils::objectPath(obj) == path) {
                target = obj;
                break;
            }
        }
    }

    if (target == nullptr) {
        qCDebug(lcVerification) << "select_element: object not found, address =" << address
                                << "path =" << path;
        return;
    }

    // Whether it's a new target or a refresh of the current one, the
    // invariant is the same: clear overlay, sample, re-attach
    overlay_->clear();
    emitPropertiesForTarget(target);
    overlay_->attachTo(target);
    currentSelected_ = target;
    lastRawHit_.clear();
}

void VerificationController::clearVerification() noexcept
{
    qCDebug(lcVerification) << "Clearing verification state";
    overlay_->clear();
    currentSelected_.clear();
    lastRawHit_.clear();
    lastTreeIndex_.clear();
    lastPress_.reset();
}

void VerificationController::changeMode(bool active) noexcept
{
    qCDebug(lcVerification) << "Mode changed to" << (active ? "verification" : "record");
    active_ = active;
    if (!active) {
        overlay_->clear();
        currentSelected_.clear();
        lastRawHit_.clear();
        lastTreeIndex_.clear();
    }
    lastPress_.reset();
}
} // namespace qtiva::agent::verification
