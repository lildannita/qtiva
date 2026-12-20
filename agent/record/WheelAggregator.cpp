#include "WheelAggregator.hpp"

#include <QWheelEvent>
#include "action_builder.hpp"

namespace {
constexpr int kAggregationWindowMs = 300;
} // namespace

namespace qtiva::agent::record {
WheelAggregator::WheelAggregator(QObject *parent) noexcept
    : QObject(parent)
{
    timer_.setSingleShot(true);
    timer_.setInterval(kAggregationWindowMs);
    connect(&timer_, &QTimer::timeout, this, &WheelAggregator::flush);
}

void WheelAggregator::accumulate(QObject *target, const QWheelEvent *event) noexcept
{
    if (target == nullptr || event == nullptr) {
        return;
    }
    // A wheel turn with another modifier held is another action (Ctrl+wheel
    // zooms where a plain turn scrolls)
    if (target_ != nullptr && (target_ != target || modifiers_ != event->modifiers())) {
        flush();
    }
    target_ = target;
    modifiers_ = event->modifiers();

    pixelDelta_ += event->pixelDelta();
    angleDelta_ += event->angleDelta();

    timer_.start();
}

void WheelAggregator::flush() noexcept
{
    if (target_ == nullptr) {
        reset();
        return;
    }
    timer_.stop();

    if (!pixelDelta_.isNull() || !angleDelta_.isNull()) {
        auto action = builder::wheelEvent(target_.data(), pixelDelta_, angleDelta_, modifiers_);
        emit actionReady(action);
    }
    reset();
}
} // namespace qtiva::agent::record
