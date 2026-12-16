#include "EventDedup.hpp"

#include <QObject>
#include <QQuickItem>
#include <QWidget>
#include <QDateTime>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QDateTime>
#include <QInputEvent>

#include <algorithm>

namespace {
static constexpr qint64 kDebounceMs = 30;
}

namespace qtiva::agent::record {
bool EventDedup::shouldProcess(QObject *receiver, const QEvent *event) noexcept
{
    if (event == nullptr || receiver == nullptr) {
        return false;
    }

    // Non-GUI receiver: do not consume the QEvent* slot; let a later
    // bubble level (which will cast to QWidget/QQuickItem) handle it
    if (qobject_cast<QWidget *>(receiver) == nullptr
        && qobject_cast<QQuickItem *>(receiver) == nullptr) {
        return false;
    }

    // QQuickOverlay lies over the whole scene and gets every press first. Without an open popup
    // it lets the press pass to the item under the point, which is the one to record.
    if (const auto *overlay = qobject_cast<QQuickItem *>(receiver);
        overlay != nullptr && receiver->inherits("QQuickOverlay")) {
        const auto children = overlay->childItems();
        if (std::none_of(children.cbegin(), children.cend(),
                         [](const QQuickItem *child) { return child->isVisible(); })) {
            return false;
        }
    }

    // Layer 1: bubbling dedup. A physical user action produces one
    // QEvent pointer that Qt re-delivers up the parent chain — pointer
    // alone cannot be trusted because Qt allocates QEvent on the stack
    // and reuses the same slot for the next action. We combine pointer
    // with QInputEvent::timestamp(): same pointer + same timestamp is
    // a bubbling duplicate; same pointer + different timestamp is a
    // stack-reused slot holding a genuinely new event.
    if (auto *input = asInputEvent(event)) {
        const auto ts = input->timestamp();
        if (event == lastEvent_ && ts == lastTimestamp_) {
            return false;
        }
        lastEvent_ = event;
        lastTimestamp_ = ts;
    }
    else {
        // Non-input events (Close, FocusAboutToChange, ...) do not
        // bubble in our sense; accept without Layer 1 dedup.
        lastEvent_ = event;
        lastTimestamp_ = 0;
    }

    // Layer 2: hardware/OS debounce. Different QEvent* instances may
    // carry identical semantic content within a few ms.
    if (!passesDebounce(event)) {
        return false;
    }
    return true;
}

bool EventDedup::passesDebounce(const QEvent *event) noexcept
{
    const auto t = event->type();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    DebounceSlot *slot = nullptr;
    int disc = 0;

    switch (t) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick: {
        auto *me = static_cast<const QMouseEvent *>(event);
        disc = static_cast<int>(me->button());
        slot = &mouseSlot_;
        break;
    }
    case QEvent::KeyPress:
    case QEvent::KeyRelease: {
        auto *ke = static_cast<const QKeyEvent *>(event);
        disc = ke->key();
        slot = &keySlot_;
        break;
    }
    case QEvent::Wheel:
        slot = &wheelSlot_;
        disc = 0;
        break;
    default:
        return true;
    }

    if (slot->lastType == t && slot->discriminator == disc && (now - slot->lastMs) < kDebounceMs) {
        return false;
    }
    slot->lastType = t;
    slot->discriminator = disc;
    slot->lastMs = now;
    return true;
}

const QInputEvent *EventDedup::asInputEvent(const QEvent *event) noexcept
{
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseMove:
    case QEvent::KeyPress:
    case QEvent::KeyRelease:
    case QEvent::Wheel:
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    case QEvent::TouchCancel:
        return static_cast<const QInputEvent *>(event);
    default:
        return nullptr;
    }
}
} // namespace qtiva::agent::record
