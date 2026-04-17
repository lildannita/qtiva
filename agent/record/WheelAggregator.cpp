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
    if (target_ != nullptr && target_ != target) {
        flush();
    }
    target_ = target;

    const auto pixel = event->pixelDelta();
    const auto angle = event->angleDelta();
    pixelDx_ += pixel.x();
    pixelDy_ += pixel.y();
    angleDx_ += angle.x();
    angleDy_ += angle.y();

    timer_.start();
}

void WheelAggregator::flush() noexcept
{
    if (target_ == nullptr) {
        reset();
        return;
    }
    timer_.stop();

    if (pixelDx_ != 0 || pixelDy_ != 0 || angleDx_ != 0 || angleDy_ != 0) {
        auto action = builder::wheelEvent(target_.data(), pixelDx_, pixelDy_, angleDx_, angleDy_);
        emit actionReady(action);
    }
    reset();
}
} // namespace qtiva::agent::record
