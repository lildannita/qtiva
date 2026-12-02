#pragma once

#include <QObject>
#include <QPointer>

namespace qtiva::agent::playback {
/// The object a command acts on. The dispatcher builds it on the GUI thread
/// from the object it has just found, so a LiveTarget always started out
/// non-null: get() returning nullptr means the AUT destroyed the object
/// since, never that no object was given. There is deliberately no default
/// constructor.
class LiveTarget {
public:
    /// GUI thread only: `object` must be alive.
    explicit LiveTarget(QObject *object) noexcept
        : object_(object)
    {
        Q_ASSERT_X(object != nullptr, "LiveTarget::LiveTarget", "built from a null object");
    }

    /// GUI thread only: an object is destroyed on the GUI thread, so the
    /// result stays valid until control returns to the event loop.
    QObject *get() const noexcept
    {
        return object_.data();
    }

private:
    QPointer<QObject> object_;
};
} // namespace qtiva::agent::playback
