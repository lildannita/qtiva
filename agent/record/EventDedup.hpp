#pragma once

#include <QEvent>

QT_BEGIN_NAMESPACE
class QObject;
class QInputEvent;
QT_END_NAMESPACE

namespace qtiva::agent::record {
class EventDedup {
public:
    bool shouldProcess(QObject *receiver, const QEvent *event) noexcept;
    void reset() noexcept
    {
        lastEvent_ = nullptr;
        lastTimestamp_ = 0;
    }

private:
    struct DebounceSlot {
        QEvent::Type lastType = QEvent::None;
        int discriminator = 0;
        qint64 lastMs = 0;
    };

    const QEvent *lastEvent_ = nullptr;
    quint64 lastTimestamp_ = 0;
    DebounceSlot mouseSlot_;
    DebounceSlot keySlot_;
    DebounceSlot wheelSlot_;

    static const QInputEvent *asInputEvent(const QEvent *event) noexcept;
    bool passesDebounce(const QEvent *event) noexcept;
};
} // namespace qtiva::agent::record
