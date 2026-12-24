#include "scroll_gesture.hpp"

#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QColumnView>
#include <QComboBox>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScrollBar>
#include <QScroller>
#include <QStyleHints>
#include <QThread>
#include <QWheelEvent>
#include <QWidget>
#include <QWindow>
#include <QtTest/QTest>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include "utils/qt_compat.hpp"

namespace {
using namespace qtiva::agent::playback;

// Android has no wheel: a finger drags the content
#ifdef Q_OS_ANDROID
constexpr bool kScrollByTouch = true;
#else
constexpr bool kScrollByTouch = false;
#endif

// The angle of one notch of a mouse wheel, in 1/8 degree
constexpr int kNotchAngle = 120;
// The pause between notches of a run, as a person turns the wheel
constexpr int kNotchGapMs = 50;
// How often a moving area is checked for having stopped
constexpr int kPollMs = 30;
// The most notches or drags one action may take; then the position is set directly
constexpr int kMaxNudges = 200;
// The most times one action may set the position directly: each sets it exactly
constexpr int kMaxJumps = 8;
// The part of the distance a run of notches covers: a run carries the content further than
// the same notches one by one, the rest is done by single notches
constexpr qreal kRunShare = 0.7;
// The most turns back and forth before the position is set directly: a notch is too coarse
// to stop with the target in sight
constexpr int kMaxReversals = 2;
// The smallest width and height of a visible part that counts as seen
constexpr qreal kMinVisible = 4.0;
// How far inside the visible part of an area a point to act on is brought, room permitting
constexpr qreal kPointMargin = 4.0;
// Where on the visible part of an area the input goes: the middle first, then nearer the edges
constexpr qreal kSpreadFractions[] = { 0.5, 0.2, 0.8 };
// The id of the finger of a drag
constexpr int kTouchPointId = 0;
// A drag: so many moves, so many ms apart
constexpr int kDragSteps = 10;
constexpr int kDragStepMs = 16;
// A finger kept still before lifting: the content does not fly on
constexpr int kDragStillMs = 200;
// The time a lift may take past the deadline: a finger left down would take the next touches
constexpr int kLiftMs = 1000;

enum class Axis { X, Y };

struct ScrollPlan {
    enum class Kind { Done, Moving, Scroll };
    Kind kind = Kind::Done;
    QPointer<QObject> area;
    Axis axis = Axis::Y;
    qreal position = 0.0;
    // The change of the position that brings the target into sight, within the bounds
    qreal distance = 0.0;
    // A widget area without QScroller does not follow a finger: Qt turns the touch into a mouse
    // press, which clicks what is under it and takes the focus
    bool followsFinger = true;
};

struct AreaState {
    bool gone = false;
    bool moving = false;
    qreal position = 0.0;
};

struct Drag {
    QPointer<QWindow> window;
    QPointF from;
    QPointF to;
};

bool isFlickable(const QObject *object) noexcept
{
    return object->inherits("QQuickFlickable");
}

const char *positionName(Axis axis) noexcept
{
    switch (axis) {
    case Axis::X:
        return "contentX";
    case Axis::Y:
        return "contentY";
    }
    Q_UNREACHABLE();
}

QScrollBar *scrollBar(const QAbstractScrollArea *area, Axis axis) noexcept
{
    switch (axis) {
    case Axis::X:
        return area->horizontalScrollBar();
    case Axis::Y:
        return area->verticalScrollBar();
    }
    Q_UNREACHABLE();
}

// Whether the scroll bar of `area` counts in pixels, as the plan does. An item view scrolling
// per item counts in rows or columns.
bool countsPixels(const QAbstractScrollArea *area, Axis axis) noexcept
{
    const auto *view = qobject_cast<const QAbstractItemView *>(area);
    // QColumnView scrolls its columns in pixels whatever the mode says
    if (view == nullptr || qobject_cast<const QColumnView *>(area) != nullptr) {
        return true;
    }
    switch (axis) {
    case Axis::X:
        return view->horizontalScrollMode() == QAbstractItemView::ScrollPerPixel;
    case Axis::Y:
        return view->verticalScrollMode() == QAbstractItemView::ScrollPerPixel;
    }
    Q_UNREACHABLE();
}

bool isSeen(const QRectF &rect) noexcept
{
    return rect.width() >= kMinVisible && rect.height() >= kMinVisible;
}

// The change of the scroll `position` that brings the target into sight.
// [low, high]: the target along the axis, in the coordinates of the visible part [0, extent].
// [min, max]: the bounds of the position.
qreal shiftIntoView(qreal low, qreal high, qreal extent, qreal position, qreal min,
                    qreal max) noexcept
{
    qreal shift = 0.0;
    if (low < 0.0) {
        // Above the visible part: its top comes to the top edge
        shift = low;
    }
    else if (high > extent) {
        // Below: its bottom comes to the bottom edge, unless it is taller than the visible
        // part, then its top comes to the top edge
        shift = std::min(high - extent, low);
    }
    // Content shorter than the area has max < min
    const auto wanted = std::clamp(position + shift, min, std::max(min, max));
    return wanted - position;
}

// `rect` (window coordinates) without the scroll bars among the children of `parent` that lie
// over it: a bar of a ScrollView or a Flickable takes the presses there, even when it is
// transparent or has nothing to scroll. A bar that is `item` or holds it stays.
QRectF cutScrollBars(QRectF rect, const QQuickItem *parent, const QQuickItem *item) noexcept
{
    const auto children = parent->childItems();
    for (const auto *bar : children) {
        if (!bar->inherits("QQuickScrollBar") || bar == item || bar->isAncestorOf(item)) {
            continue;
        }
        // A non-interactive bar accepts no button and no touch
        if (!bar->isVisible() || !bar->isEnabled()
            || (bar->acceptedMouseButtons() == Qt::NoButton && !bar->acceptTouchEvents())) {
            continue;
        }
        const auto barRect = bar->mapRectToScene(bar->boundingRect());
        if (!rect.intersects(barRect)) {
            continue;
        }
        if (bar->property("orientation").toInt() == Qt::Vertical) {
            if (barRect.center().x() > rect.center().x()) {
                rect.setRight(std::min(rect.right(), barRect.left()));
            }
            else {
                rect.setLeft(std::max(rect.left(), barRect.right()));
            }
        }
        else if (barRect.center().y() > rect.center().y()) {
            rect.setBottom(std::min(rect.bottom(), barRect.top()));
        }
        else {
            rect.setTop(std::max(rect.top(), barRect.bottom()));
        }
        // A bar over the whole of it leaves nothing, not a rect turned inside out
        if (rect.isEmpty()) {
            return {};
        }
    }
    return rect;
}

// The part of the window where `item` can be seen, in window coordinates: the window, the
// ancestors that clip and the scroll bars over the content cut it
QRectF quickSightRect(const QQuickItem *item) noexcept
{
    const auto *window = item->window();
    if (window == nullptr) {
        return {};
    }
    QRectF rect(0.0, 0.0, window->width(), window->height());
    for (auto *parent = item; parent != nullptr; parent = parent->parentItem()) {
        // A Flickable without clip shows its content past its bounds too
        if (parent != item && parent->clip()) {
            rect &= parent->mapRectToScene(parent->boundingRect());
        }
        rect = cutScrollBars(rect, parent, item);
        if (rect.isEmpty()) {
            return {};
        }
    }
    return rect;
}

// The part of `item` a person sees, in window coordinates
QRectF quickVisibleRect(const QQuickItem *item) noexcept
{
    return item->mapRectToScene(item->boundingRect()) & quickSightRect(item);
}

QRectF widgetSightRect(const QWidget *widget) noexcept
{
    const auto *top = widget->window();
    auto rect = top->rect();
    // A dialog or a popup has the window it belongs to as its parent: the walk stops at its own
    for (const auto *w = widget; w != top;) {
        w = w->parentWidget();
        rect &= QRect(w->mapTo(top, QPoint(0, 0)), w->size());
    }
    return QRectF(rect);
}

QRectF widgetVisibleRect(const QWidget *widget) noexcept
{
    const QRect rect(widget->mapTo(widget->window(), QPoint(0, 0)), widget->size());
    return QRectF(rect) & widgetSightRect(widget);
}

QRectF areaVisibleRect(QObject *area) noexcept
{
    if (auto *scrollArea = qobject_cast<QAbstractScrollArea *>(area)) {
        return widgetVisibleRect(scrollArea->viewport());
    }
    return quickVisibleRect(qobject_cast<QQuickItem *>(area));
}

ScrollPlan planWidgetScroll(QWidget *widget, const std::optional<QPoint> &localPos) noexcept
{
    ScrollPlan plan;
    if (!widget->window()->isVisible()) {
        return plan;
    }
    const QWidget *subject = widget;
    auto wanted = localPos.has_value() ? QRect(*localPos, QSize(1, 1)) : widget->rect();
    if (wanted.isEmpty()) {
        return plan;
    }
    for (auto *parent = widget->parentWidget(); parent != nullptr;
         parent = parent->parentWidget()) {
        auto *area = qobject_cast<QAbstractScrollArea *>(parent);
        const auto *viewport = area != nullptr ? area->viewport() : nullptr;
        // The scroll bars of an area are its children too, but they do not scroll with it
        if (area == nullptr || !viewport->isAncestorOf(subject)) {
            continue;
        }
        const QRect inView(subject->mapTo(viewport, wanted.topLeft()), wanted.size());
        const auto seen = isSeen(widgetVisibleRect(viewport));
        auto hidden = false;
        for (const auto axis : { Axis::Y, Axis::X }) {
            if (!countsPixels(area, axis)) {
                continue;
            }
            const auto *bar = scrollBar(area, axis);
            const auto isY = axis == Axis::Y;
            const auto distance
                = shiftIntoView(isY ? inView.y() : inView.x(),
                                isY ? inView.y() + inView.height() : inView.x() + inView.width(),
                                isY ? viewport->height() : viewport->width(), bar->value(),
                                bar->minimum(), bar->maximum());
            if (std::abs(distance) < 1.0) {
                continue;
            }
            if (!seen) {
                hidden = true;
                break;
            }
            plan.kind = ScrollPlan::Kind::Scroll;
            plan.area = area;
            plan.axis = axis;
            plan.position = bar->value();
            plan.distance = distance;
            plan.followsFinger
                = QScroller::hasScroller(area->viewport()) || QScroller::hasScroller(area);
            return plan;
        }
        // The area itself is out of sight: the areas around it bring it in first
        if (hidden) {
            subject = area;
            wanted = area->rect();
        }
    }
    return plan;
}

ScrollPlan planQuickScroll(QQuickItem *item, const std::optional<QPoint> &localPos) noexcept
{
    ScrollPlan plan;
    const auto *window = item->window();
    if (window == nullptr || !window->isVisible() || item->boundingRect().isEmpty()) {
        return plan;
    }
    const QQuickItem *subject = item;
    auto wanted = localPos.has_value() ? QRectF(QPointF(*localPos), QSizeF(1.0, 1.0))
                                       : item->boundingRect();
    for (auto *flickable = item->parentItem(); flickable != nullptr;
         flickable = flickable->parentItem()) {
        if (!isFlickable(flickable)) {
            continue;
        }
        if (flickable->property("moving").toBool()) {
            plan.kind = ScrollPlan::Kind::Moving;
            return plan;
        }
        const auto inView = subject->mapRectToItem(flickable, wanted);
        const auto seen = isSeen(quickVisibleRect(flickable));
        // The part of the area its own scroll bars, or those of its ScrollView, leave free
        auto usable = cutScrollBars(flickable->mapRectToScene(flickable->boundingRect()), flickable,
                                    subject);
        if (auto *parent = flickable->parentItem(); parent != nullptr) {
            usable = cutScrollBars(usable, parent, subject);
        }
        usable = usable.isEmpty() ? flickable->boundingRect() : flickable->mapRectFromScene(usable);
        auto hidden = false;
        for (const auto axis : { Axis::Y, Axis::X }) {
            const auto isY = axis == Axis::Y;
            // The bounds of the position come from the whole area, the place of the target
            // from its usable part
            const auto fullExtent = isY ? flickable->height() : flickable->width();
            const auto start = isY ? usable.top() : usable.left();
            const auto extent = isY ? usable.height() : usable.width();
            const auto low = (isY ? inView.top() : inView.left()) - start;
            const auto high = (isY ? inView.bottom() : inView.right()) - start;
            // A point goes a little inside, not onto the last pixel: an event takes a whole
            // pixel, and a person aims inside too
            const auto margin
                = localPos.has_value() && subject == item
                      ? std::min(kPointMargin, std::max(qreal(0), (extent - (high - low)) / 2))
                      : 0.0;
            const auto position = flickable->property(positionName(axis)).toReal();
            const auto origin = flickable->property(isY ? "originY" : "originX").toReal();
            const auto size = flickable->property(isY ? "contentHeight" : "contentWidth").toReal();
            const auto before = flickable->property(isY ? "topMargin" : "leftMargin").toReal();
            const auto after = flickable->property(isY ? "bottomMargin" : "rightMargin").toReal();
            const auto distance
                = shiftIntoView(low - margin, high - margin, extent - 2.0 * margin, position,
                                origin - before, origin + size + after - fullExtent);
            if (std::abs(distance) < 1.0) {
                continue;
            }
            if (!seen) {
                hidden = true;
                break;
            }
            plan.kind = ScrollPlan::Kind::Scroll;
            plan.area = flickable;
            plan.axis = axis;
            plan.position = position;
            plan.distance = distance;
            return plan;
        }
        if (hidden) {
            subject = flickable;
            wanted = flickable->boundingRect();
        }
    }
    return plan;
}

ScrollPlan planScroll(QObject *object, const std::optional<QPoint> &localPos) noexcept
{
    if (auto *widget = qobject_cast<QWidget *>(object)) {
        return planWidgetScroll(widget, localPos);
    }
    if (auto *item = qobject_cast<QQuickItem *>(object)) {
        return planQuickScroll(item, localPos);
    }
    return {};
}

AreaState readArea(QObject *area, Axis axis) noexcept
{
    if (area == nullptr) {
        return { true, false, 0.0 };
    }
    if (auto *scrollArea = qobject_cast<QAbstractScrollArea *>(area)) {
        return { false, false, static_cast<qreal>(scrollBar(scrollArea, axis)->value()) };
    }
    return { false, area->property("moving").toBool(),
             area->property(positionName(axis)).toReal() };
}

// The topmost item at `scenePos`, the one a wheel or a press goes to first
QQuickItem *quickItemAt(QQuickItem *item, const QPointF &scenePos) noexcept
{
    if (!item->isVisible() || !item->isEnabled()) {
        return nullptr;
    }
    const auto local = item->mapFromScene(scenePos);
    if (item->clip() && !item->contains(local)) {
        return nullptr;
    }
    auto children = item->childItems();
    std::stable_sort(children.begin(), children.end(),
                     [](const QQuickItem *a, const QQuickItem *b) { return a->z() < b->z(); });
    for (auto it = children.crbegin(); it != children.crend(); ++it) {
        if (auto *found = quickItemAt(*it, scenePos)) {
            return found;
        }
    }
    return item->contains(local) ? item : nullptr;
}

// Whether the input at `pos` (window coordinates) gets to `area`: nothing on the way takes it
// itself. A MouseArea with onWheel cannot be told: a nudge that moves nothing tells it.
bool reachesArea(QObject *area, Axis axis, const QPointF &pos) noexcept
{
    if (auto *scrollArea = qobject_cast<QAbstractScrollArea *>(area)) {
        for (auto *widget = scrollArea->window()->childAt(pos.toPoint()); widget != nullptr;
             widget = widget->parentWidget()) {
            if (widget == scrollArea || widget == scrollBar(scrollArea, axis)) {
                return true;
            }
            if (qobject_cast<QAbstractScrollArea *>(widget) != nullptr
                || qobject_cast<QAbstractSpinBox *>(widget) != nullptr
                || qobject_cast<QAbstractSlider *>(widget) != nullptr
                || qobject_cast<QComboBox *>(widget) != nullptr) {
                return false;
            }
        }
        return false;
    }
    auto *flickable = qobject_cast<QQuickItem *>(area);
    for (auto *item = quickItemAt(flickable->window()->contentItem(), pos); item != nullptr;
         item = item->parentItem()) {
        if (item == flickable) {
            return true;
        }
        if (isFlickable(item) || item->property("wheelEnabled").toBool()) {
            return false;
        }
    }
    return false;
}

std::vector<QPointF> spreadPoints(const QRectF &rect) noexcept
{
    std::vector<QPointF> points;
    for (const auto fy : kSpreadFractions) {
        for (const auto fx : kSpreadFractions) {
            points.emplace_back(rect.left() + rect.width() * fx, rect.top() + rect.height() * fy);
        }
    }
    return points;
}

// The `index`-th point (window coordinates) where a wheel scrolls `area`: its scroll bar
// first, then points spread over it, the middle first
std::optional<QPointF> wheelPoint(QObject *area, Axis axis, int index) noexcept
{
    std::vector<QPointF> points;
    if (auto *scrollArea = qobject_cast<QAbstractScrollArea *>(area)) {
        if (const auto *bar = scrollBar(scrollArea, axis); bar->isVisible()) {
            if (const auto rect = widgetVisibleRect(bar); !rect.isEmpty()) {
                points.push_back(rect.center());
            }
        }
    }
    const auto spread = spreadPoints(areaVisibleRect(area));
    points.insert(points.end(), spread.cbegin(), spread.cend());
    for (const auto &point : points) {
        if (reachesArea(area, axis, point)) {
            if (index == 0) {
                return point;
            }
            index--;
        }
    }
    return std::nullopt;
}

void sendWheel(QObject *area, Axis axis, int notch, const QPointF &pos) noexcept
{
    QObject *receiver = nullptr;
    QPointF local;
    QPointF global;
    if (auto *scrollArea = qobject_cast<QAbstractScrollArea *>(area)) {
        auto *top = scrollArea->window();
        auto *widget = top->childAt(pos.toPoint());
        if (widget == nullptr) {
            widget = top;
        }
        receiver = widget;
        local = widget->mapFrom(top, pos.toPoint());
        global = top->mapToGlobal(pos.toPoint());
    }
    else {
        auto *window = qobject_cast<QQuickItem *>(area)->window();
        receiver = window;
        local = pos;
        global = window->mapToGlobal(pos.toPoint());
    }
    const auto angle
        = axis == Axis::Y ? QPoint(0, notch * kNotchAngle) : QPoint(notch * kNotchAngle, 0);
    QWheelEvent event(local, global, QPoint(), angle, Qt::NoButton, Qt::NoModifier,
                      Qt::NoScrollPhase, /*inverted=*/false, Qt::MouseEventNotSynthesized);
    // Flickable takes the speed of a run of notches from their time stamps, on the clock of
    // QTest mouse events
    QTest::lastMouseTimestamp += kNotchGapMs;
    event.setTimestamp(QTest::lastMouseTimestamp);
    QCoreApplication::sendEvent(receiver, &event);
}

// A drag by a finger that moves the position of `area` by `distance`, as far as the visible
// part of it allows, starting at the `index`-th point where a touch gets to it
std::optional<Drag> planDrag(QObject *area, Axis axis, qreal distance, int index) noexcept
{
    QWindow *window = nullptr;
    if (auto *scrollArea = qobject_cast<QAbstractScrollArea *>(area)) {
        window = scrollArea->window()->windowHandle();
    }
    else {
        window = qobject_cast<QQuickItem *>(area)->window();
    }
    if (window == nullptr) {
        return std::nullopt;
    }
    const auto rect = areaVisibleRect(area);
    const auto isY = axis == Axis::Y;
    const auto extent = isY ? rect.height() : rect.width();
    // The content follows the finger: to move the position on, the finger goes back. A drag
    // starts once the finger passed the drag distance.
    const auto threshold = QGuiApplication::styleHints()->startDragDistance();
    const auto length = std::min(std::abs(distance) + threshold, extent * 0.8);
    const auto sign = distance > 0.0 ? -1.0 : 1.0;
    const auto start = sign < 0.0 ? (isY ? rect.bottom() : rect.right()) - extent * 0.1
                                  : (isY ? rect.top() : rect.left()) + extent * 0.1;
    for (const auto f : kSpreadFractions) {
        const auto from = isY ? QPointF(rect.left() + rect.width() * f, start)
                              : QPointF(start, rect.top() + rect.height() * f);
        if (reachesArea(area, axis, from) && index-- == 0) {
            const auto shift = isY ? QPointF(0.0, sign * length) : QPointF(sign * length, 0.0);
            return Drag{ window, from, from + shift };
        }
    }
    return std::nullopt;
}

ActionOutcome turnWheel(GuiBridge *bridge, const ScrollPlan &plan, int direction, int point,
                        int count, const std::function<int()> &timeLeft, bool &sent) noexcept
{
    // Turning the wheel towards oneself (a negative angle) shows what lies further on
    const auto notch = (plan.distance > 0.0 ? -1 : 1) * direction;
    for (int i = 0; i < count; ++i) {
        if (i > 0) {
            QThread::msleep(kNotchGapMs);
        }
        auto delivered = std::make_shared<bool>(false);
        auto outcome = ActionOutcome::dispatch(
            bridge, timeLeft(),
            [area = plan.area, axis = plan.axis, notch, point, delivered](ActionOutcome &) {
                if (area.isNull()) {
                    return;
                }
                if (const auto pos = wheelPoint(area.data(), axis, point); pos.has_value()) {
                    sendWheel(area.data(), axis, notch, *pos);
                    *delivered = true;
                }
            });
        if (!outcome.ok() || !*delivered) {
            return outcome;
        }
        sent = true;
    }
    return {};
}

ActionOutcome dragOnce(GuiBridge *bridge, const ScrollPlan &plan, int point,
                       const std::function<int()> &timeLeft, bool &sent) noexcept
{
    auto drag = std::make_shared<std::optional<Drag>>();
    auto outcome
        = ActionOutcome::dispatch(bridge, timeLeft(),
                                  [area = plan.area, axis = plan.axis, distance = plan.distance,
                                   point, drag](ActionOutcome &) {
                                      if (!area.isNull()) {
                                          *drag = planDrag(area.data(), axis, distance, point);
                                      }
                                  });
    if (!outcome.ok() || !drag->has_value()) {
        return outcome;
    }
    sent = true;

    enum class Touch { Press, Move, Release };
    const auto touch = [bridge, window = (*drag)->window](Touch kind, const QPointF &pos,
                                                          int timeoutMs) {
        return ActionOutcome::dispatch(bridge, timeoutMs, [window, kind, pos](ActionOutcome &) {
            auto *device = qtiva::agent::utils::playbackTouchDevice();
            if (window.isNull() || device == nullptr) {
                return;
            }
            switch (kind) {
            case Touch::Press:
                QTest::touchEvent(window.data(), device)
                    .press(kTouchPointId, pos.toPoint(), window.data());
                return;
            case Touch::Move:
                QTest::touchEvent(window.data(), device)
                    .move(kTouchPointId, pos.toPoint(), window.data());
                return;
            case Touch::Release:
                QTest::touchEvent(window.data(), device)
                    .release(kTouchPointId, pos.toPoint(), window.data());
                return;
            }
        });
    };
    const auto from = (*drag)->from;
    const auto to = (*drag)->to;
    outcome = touch(Touch::Press, from, timeLeft());
    if (!outcome.ok()) {
        return outcome;
    }
    // The last point the application got
    auto last = from;
    for (int i = 1; outcome.ok() && i <= kDragSteps; ++i) {
        QThread::msleep(kDragStepMs);
        const auto pos = from + (to - from) * (static_cast<qreal>(i) / kDragSteps);
        outcome = touch(Touch::Move, pos, timeLeft());
        if (outcome.ok()) {
            last = pos;
        }
    }
    if (outcome.ok()) {
        QThread::msleep(kDragStillMs);
    }
    // Lifted after a failed move too, where the finger stopped: a jump to the end would fling
    const auto lifted = touch(Touch::Release, last, std::max(timeLeft(), kLiftMs));
    return outcome.ok() ? lifted : outcome;
}

// Waits until `area` stops and gives its position then. A gone area gives none: the next plan
// does without it.
ActionOutcome waitSettled(GuiBridge *bridge, const QPointer<QObject> &area, Axis axis,
                          const std::function<int()> &timeLeft, qreal &position) noexcept
{
    std::optional<qreal> last;
    while (true) {
        auto state = std::make_shared<AreaState>();
        auto outcome
            = ActionOutcome::dispatch(bridge, timeLeft(), [area, axis, state](ActionOutcome &) {
                  *state = readArea(area.data(), axis);
              });
        if (!outcome.ok() || state->gone) {
            return outcome;
        }
        if (!state->moving && last.has_value() && std::abs(*last - state->position) < 0.5) {
            position = state->position;
            return {};
        }
        last = state->position;
        QThread::msleep(kPollMs);
    }
}
} // namespace

namespace qtiva::agent::playback::gestures {
ActionOutcome scrollIntoSight(GuiBridge *bridge, const LiveTarget &object,
                              std::optional<QPoint> localPos, int timeoutMs) noexcept
{
    QElapsedTimer timer;
    timer.start();
    const std::function<int()> timeLeft
        = [&timer, timeoutMs] { return timeoutMs - static_cast<int>(timer.elapsed()); };

    struct AreaProgress {
        // How far one notch moves the content, measured on the first notch; 0 until then
        qreal notchShift = 0.0;
        // 1, or -1 once the area turned out to scroll the other way for the same notch
        int direction = 1;
        // The index of the input point (wheelPoint, planDrag): the next one when a nudge
        // moved nothing
        int point = 0;
        // How many times the content went past the target and the distance changed its sign
        int reversals = 0;
        // The distance of the previous plan, to see the sign change
        qreal lastDistance = 0.0;
        // The content has moved once, so `direction` is known
        bool directionKnown = false;
        // At this point the other direction has been tried too
        bool triedOther = false;
        // The wheel or a finger cannot bring the target into sight: the position is set directly
        bool jump = false;
        // The area has been seen holding still before the first nudge
        bool settled = false;
    };
    // A notch moves the content of an area by its own step along each axis
    std::map<std::pair<const QObject *, Axis>, AreaProgress> progress;

    auto nudges = 0;
    auto jumps = 0;
    while (true) {
        auto plan = std::make_shared<ScrollPlan>();
        auto outcome = ActionOutcome::dispatch(bridge, timeLeft(),
                                               [object, localPos, plan](ActionOutcome &inner) {
                                                   auto *target = object.get();
                                                   if (target == nullptr) {
                                                       inner.setTargetGone();
                                                       return;
                                                   }
                                                   *plan = planScroll(target, localPos);
                                               });
        if (!outcome.ok()) {
            return outcome;
        }
        switch (plan->kind) {
        case ScrollPlan::Kind::Done:
            return {};
        case ScrollPlan::Kind::Moving:
            QThread::msleep(kPollMs);
            continue;
        case ScrollPlan::Kind::Scroll:
            break;
        }

        auto &area = progress[{ plan->area.data(), plan->axis }];
        // A widget area tells nothing while it moves, as QColumnView sliding to a new column:
        // the plan is made again once it holds still
        if (!area.settled) {
            area.settled = true;
            auto position = plan->position;
            outcome = waitSettled(bridge, plan->area, plan->axis, timeLeft, position);
            if (!outcome.ok()) {
                return outcome;
            }
            if (std::abs(position - plan->position) >= 0.5) {
                continue;
            }
        }
        if (area.lastDistance != 0.0 && (area.lastDistance > 0.0) != (plan->distance > 0.0)) {
            ++area.reversals;
        }
        area.lastDistance = plan->distance;
        const auto isDragUseless = kScrollByTouch && !plan->followsFinger;
        if (isDragUseless || area.reversals > kMaxReversals || nudges >= kMaxNudges) {
            area.jump = true;
        }
        if (area.jump) {
            if (jumps == kMaxJumps) {
                outcome.errorCode = qtiva::ipc::playback::Error::ObjectNotInteractable;
                outcome.diagnostic = QStringLiteral("the target does not come into sight");
                return outcome;
            }
            ++jumps;
            // TODO: scroll as a person does when the wheel does not: with the scroll bar
            outcome = ActionOutcome::dispatch(bridge, timeLeft(), [plan](ActionOutcome &) {
                if (auto *scrollArea = qobject_cast<QAbstractScrollArea *>(plan->area.data())) {
                    auto *bar = scrollBar(scrollArea, plan->axis);
                    bar->setValue(bar->value() + qRound(plan->distance));
                }
                else if (!plan->area.isNull()) {
                    plan->area->setProperty(positionName(plan->axis),
                                            plan->position + plan->distance);
                }
            });
            if (!outcome.ok()) {
                return outcome;
            }
            continue;
        }

        auto count = 1;
        const auto magnitude = std::abs(plan->distance);
        if (!kScrollByTouch && area.notchShift > 0.0 && magnitude > area.notchShift) {
            count = std::max(1, static_cast<int>(kRunShare * magnitude / area.notchShift));
        }
        count = std::min(count, kMaxNudges - nudges);
        nudges += count;

        auto sent = false;
        outcome = kScrollByTouch
                      ? dragOnce(bridge, *plan, area.point, timeLeft, sent)
                      : turnWheel(bridge, *plan, area.direction, area.point, count, timeLeft, sent);
        if (!outcome.ok()) {
            return outcome;
        }
        // No point left where the input gets to the area
        if (!sent) {
            area.jump = true;
            continue;
        }
        auto position = plan->position;
        outcome = waitSettled(bridge, plan->area, plan->axis, timeLeft, position);
        if (!outcome.ok()) {
            return outcome;
        }
        const auto moved = position - plan->position;
        if (std::abs(moved) < 0.5) {
            // At a bound a notch the wrong way moves nothing too, as a point the wheel misses
            if (!kScrollByTouch && !area.directionKnown && !area.triedOther) {
                area.direction = -area.direction;
                area.triedOther = true;
                continue;
            }
            area.triedOther = false;
            ++area.point;
            continue;
        }
        area.directionKnown = true;
        if ((moved > 0.0) != (plan->distance > 0.0)) {
            area.direction = -area.direction;
            continue;
        }
        if (count == 1 && area.notchShift == 0.0) {
            area.notchShift = std::abs(moved);
        }
    }
}

QRectF sightRect(QObject *object) noexcept
{
    if (auto *widget = qobject_cast<QWidget *>(object)) {
        return widgetSightRect(widget);
    }
    if (auto *item = qobject_cast<QQuickItem *>(object)) {
        return quickSightRect(item);
    }
    return {};
}

ActionOutcome
dispatchInSight(GuiBridge *bridge, const LiveTarget &object, std::optional<QPoint> localPos,
                int timeoutMs, std::function<void(ActionOutcome &)> work,
                std::function<std::optional<QPoint>(ActionOutcome &)> findPos) noexcept
{
    // A target may be shown before it reaches its place: a Drawer slides in, a page moves in.
    // A person waits until the point to act on comes into sight, so does playback, within the
    // time of the step. Only the gesture is retried: it refused before it acted.
    constexpr int kSightPollMs = 25;
    QElapsedTimer timer;
    timer.start();
    for (;;) {
        ActionOutcome outcome;
        if (findPos) {
            auto found = std::make_shared<std::optional<QPoint>>();
            outcome = ActionOutcome::dispatch(
                bridge, timeoutMs - static_cast<int>(timer.elapsed()),
                [findPos, found](ActionOutcome &inner) { *found = findPos(inner); });
            if (!outcome.ok()) {
                return outcome;
            }
            localPos = *found;
        }
        outcome = scrollIntoSight(bridge, object, localPos,
                                  timeoutMs - static_cast<int>(timer.elapsed()));
        if (!outcome.ok()) {
            return outcome;
        }
        outcome
            = ActionOutcome::dispatch(bridge, timeoutMs - static_cast<int>(timer.elapsed()), work);
        if (!outcome.outOfSight || timer.elapsed() + kSightPollMs >= timeoutMs) {
            return outcome;
        }
        QThread::msleep(kSightPollMs);
    }
}
} // namespace qtiva::agent::playback::gestures
