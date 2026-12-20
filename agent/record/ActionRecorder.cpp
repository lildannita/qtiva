#include "ActionRecorder.hpp"

#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QGuiApplication>
#include <QHash>
#include <QDateTime>
#include <QEvent>
#include <QFocusEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMenuBar>
#include <QMetaObject>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScrollArea>
#include <QShortcutEvent>
#include <QStringList>
#include <QStyleHints>
#include <QStyle>
#include <QStyleOptionTabBarBase>
#include <QTabBar>
#include <QTouchEvent>
#include <QTreeView>
#include <QWheelEvent>
#include <QWidget>

#include <algorithm>
#include <memory>

#include "action_builder.hpp"
#include "analyzer_utils.hpp"
#include "QuickAnalyzer.hpp"
#include "RecordTypes.hpp"
#include "WheelAggregator.hpp"
#include "WidgetAnalyzer.hpp"
#include "common/ipc_playback_protocol.hpp"
#include "common/ipc_protocol.hpp"
#include "utils/object_path.hpp"
#include "utils/qt_compat.hpp"
#include "utils/quick_popups.hpp"
#include "utils/table_view_cells.hpp"

namespace {
constexpr qint64 kPressReleaseHoldMs = 100;
constexpr int kTouchDblClickDistancePx = 10;

bool isQQuickFlickable(QObject *obj) noexcept
{
    // QtQuick scroll containers inherit from QQuickFlickable
    return obj != nullptr && obj->inherits("QQuickFlickable");
}

// Some widgets act on a click in their own mouseReleaseEvent() when the
// style says so (the macOS one does), after the recorder has seen the
// release: QTreeView expands or collapses a node, QTabBar selects a tab.
// True for a release on such a tab bar or on the viewport of such a tree.
// The qttreeview TreeView of Qt 5 expands a node from a TapHandler of the
// delegate, which may get the release after the view: true for any release
// on it.
bool actsOnRelease(QObject *receiver) noexcept
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    if (qtiva::agent::utils::isQuickTreeView(receiver)) {
        return true;
    }
#endif
    auto *widget = qobject_cast<QWidget *>(receiver);
    if (widget == nullptr) {
        return false;
    }
    if (auto *tabBar = qobject_cast<QTabBar *>(widget)) {
        // QTabBar asks the style with an option that carries its document mode
        QStyleOptionTabBarBase option;
        option.initFrom(tabBar);
        option.documentMode = tabBar->documentMode();
        return tabBar->style()->styleHint(QStyle::SH_TabBar_SelectMouseType, &option, tabBar)
               == QEvent::MouseButtonRelease;
    }
    auto *tree = qobject_cast<QTreeView *>(widget->parentWidget());
    return tree != nullptr && tree->viewport() == widget
           && tree->style()->styleHint(QStyle::SH_ListViewExpand_SelectMouseType, nullptr, tree)
                  == QEvent::MouseButtonRelease;
}

bool wheelTargetShouldBeIgnored(QObject *receiver) noexcept
{
    if (receiver == nullptr) {
        return true;
    }
    // A scroll area gets the wheel in its viewport
    if (auto *area = qobject_cast<QAbstractScrollArea *>(receiver->parent());
        area != nullptr && area->viewport() == receiver) {
        receiver = area;
    }

    // TODO: currently, we handle events for the elements listed below only via
    // mouse clicks, but in the future we will need to do so via QWheelEvent

    // Widgets that absorb wheel into value changes - signal pipeline catches
    // the state via setMousePressFilter equivalents, we don't want a separate
    // wheelEvent action
    if (qobject_cast<QAbstractSpinBox *>(receiver) != nullptr
        || qobject_cast<QAbstractSlider *>(receiver) != nullptr) {
        return true;
    }
    // Navigation surfaces - wheel is just scrolling, not a recordable step
    if (qobject_cast<QAbstractItemView *>(receiver) != nullptr
        || qobject_cast<QScrollArea *>(receiver) != nullptr || isQQuickFlickable(receiver)) {
        return true;
    }
    // Quick counterparts of the above via metaObject names
    const char *name = receiver->metaObject()->className();
    if (qstrcmp(name, "QQuickSlider") == 0 || qstrcmp(name, "QQuickDial") == 0
        || qstrcmp(name, "QQuickRangeSlider") == 0 || qstrcmp(name, "QQuickSpinBox") == 0
        || qstrcmp(name, "QQuickScrollBar") == 0 || qstrcmp(name, "QQuickScrollView") == 0) {
        return true;
    }
    return false;
}
} // namespace

namespace qtiva::agent::record {
ActionRecorder::ActionRecorder(QObject *parent) noexcept
    : QObject(parent)
{
    widgetAnalyzer_ = new WidgetAnalyzer(this);
    quickAnalyzer_ = new QuickAnalyzer(this);
    wheelAggregator_ = new WheelAggregator(this);

    connect(widgetAnalyzer_, &WidgetAnalyzer::keyResultReady, this,
            &ActionRecorder::emitFilterResult);
    connect(quickAnalyzer_, &QuickAnalyzer::keyResultReady, this,
            &ActionRecorder::emitFilterResult);
    connect(quickAnalyzer_, &QuickAnalyzer::postReleaseResultReady, this,
            &ActionRecorder::emitFilterResult);
    connect(wheelAggregator_, &WheelAggregator::actionReady, this, &ActionRecorder::emitAction);

    doubleClick_.timer.setSingleShot(true);
    connect(&doubleClick_.timer, &QTimer::timeout, this, &ActionRecorder::emitDelayedClick);
}

void ActionRecorder::emitDelayedClick() noexcept
{
    if (doubleClick_.delayedResult.has_value()) {
        emitFilterResult(*doubleClick_.delayedResult);
    }
    doubleClick_.delayedResult.reset();
    doubleClick_.delayedMouseEvent.reset();
    doubleClick_.detected = false;
}

void ActionRecorder::flushPendingMouse() noexcept
{
    if (doubleClick_.timer.isActive()) {
        doubleClick_.timer.stop();
        emitDelayedClick();
    }
    wheelAggregator_->flush();
}

void ActionRecorder::resetAll() noexcept
{
    // Flush any pending double-click delayed result first - it's a fully
    // formed (comment + actions) unit that was waiting for a potential DblClick.
    if (doubleClick_.delayedResult.has_value()) {
        emitFilterResult(*doubleClick_.delayedResult);
    }

    if (widgetAnalyzer_ != nullptr) {
        const auto fr = widgetAnalyzer_->reset();
        for (const auto &r : fr) {
            emitFilterResult(r);
        }
    }
    if (quickAnalyzer_ != nullptr) {
        const auto fr = quickAnalyzer_->reset();
        for (const auto &r : fr) {
            emitFilterResult(r);
        }
    }
    if (wheelAggregator_ != nullptr) {
        wheelAggregator_->flush();
    }

    dedup_.reset();
    doubleClick_.timer.stop();
    doubleClick_.delayedResult.reset();
    doubleClick_.delayedMouseEvent.reset();
    doubleClick_.detected = false;
    doubleClick_.quickPressUndecided = false;
    overlayPress_ = {};
    windowRelease_.reset();
    windowDblClick_.reset();
    lastPress_ = {};
    lastRelease_ = {};
    lastTouchEnd_ = {};
}

ActionRecorder::TargetKind ActionRecorder::classify(QObject *receiver) const noexcept
{
    if (qobject_cast<QWidget *>(receiver) != nullptr) {
        Q_ASSERT(qobject_cast<QQuickItem *>(receiver) == nullptr);
        return TargetKind::Widget;
    }
    if (qobject_cast<QQuickItem *>(receiver) != nullptr) {
        return TargetKind::Quick;
    }
    // QQuickWindow is a QWindow, not a QQuickItem - but its Close event
    // must reach QuickAnalyzer::handleCloseEvent for QML window/dialog
    // close recording
    if (receiver != nullptr && receiver->inherits("QQuickWindow")) {
        return TargetKind::Quick;
    }
    return TargetKind::Neither;
}

bool ActionRecorder::isContinuousPressRelease() const noexcept
{
    // Press was held long enough before release, on the same target
    return lastPress_.event != nullptr && lastRelease_.targetPath == lastPress_.targetPath
           && (lastRelease_.timestampMs - lastPress_.timestampMs) > kPressReleaseHoldMs;
}

void ActionRecorder::markDrag(std::optional<FilterResult> &result) const noexcept
{
    if (!result.has_value() || lastPress_.event == nullptr) {
        return;
    }
    const auto moved = (lastRelease_.globalPos - lastPress_.globalPos).manhattanLength();
    if (moved < QGuiApplication::styleHints()->startDragDistance()) {
        return;
    }
    using qtiva::ipc::playback::Command;
    static const QStringList kClicks = {
        QString::fromLatin1(qtiva::ipc::playback::commandName(Command::MouseClick)),
        QString::fromLatin1(qtiva::ipc::playback::commandName(Command::TouchClick)),
    };
    const auto actionKey = QLatin1String(qtiva::ipc::key::kAction);
    const auto pathKey = QLatin1String(qtiva::ipc::key::kTargetPath);
    for (auto it = result->actions.begin(); it != result->actions.end();) {
        if (!kClicks.contains(it->value(actionKey).toString())) {
            ++it;
            continue;
        }
        const auto target = it->value(pathKey).toString().section(QLatin1Char('/'), -1);
        result->comment = QStringLiteral("drag on %1 is not recorded").arg(target);
        it = result->actions.erase(it);
    }
}

void ActionRecorder::markHold(std::optional<FilterResult> &result) const noexcept
{
    if (!result.has_value() || lastPress_.event == nullptr) {
        return;
    }
    const auto heldMs = lastRelease_.timestampMs - lastPress_.timestampMs;
    if (heldMs < QGuiApplication::styleHints()->mousePressAndHoldInterval()) {
        return;
    }
    // A click released where it was pressed. A press released elsewhere (buttonPress) or
    // an action of its own (checkButton, delegateClick) is left as it is.
    using qtiva::ipc::playback::Command;
    const auto name = [](Command command) {
        return QString::fromLatin1(qtiva::ipc::playback::commandName(command));
    };
    static const QHash<QString, QString> kHolds = {
        { name(Command::ButtonClick), name(Command::ButtonHold) },
        { name(Command::MouseAreaClick), name(Command::MouseAreaHold) },
        { name(Command::MouseClick), name(Command::MouseHold) },
        { name(Command::TouchClick), name(Command::TouchHold) },
    };
    const auto actionKey = QLatin1String(qtiva::ipc::key::kAction);
    const auto paramsKey = QLatin1String(qtiva::ipc::key::kParams);
    for (auto &action : result->actions) {
        const auto hold = kHolds.constFind(action.value(actionKey).toString());
        if (hold == kHolds.cend()) {
            continue;
        }
        action.insert(actionKey, *hold);
        auto params = action.value(paramsKey).toObject();
        params.insert(QLatin1String(qtiva::ipc::playback::key::kHoldMs), static_cast<int>(heldMs));
        action.insert(paramsKey, params);
    }
}

void ActionRecorder::emitAction(const QJsonObject &action) noexcept
{
    Q_ASSERT(!action.isEmpty());
    if (!action.isEmpty()) {
        emit actionRecorded(action);
    }
}

void ActionRecorder::emitFilterResult(const FilterResult &result) noexcept
{
    if (!result.comment.isEmpty()) {
        emit commentRecorded(result.comment);
    }
    for (const auto &a : result.actions) {
        emitAction(a);
    }
}

void ActionRecorder::watchObject(QObject *object) noexcept
{
    // A native menu bar is a menu of the system: QMenuBar on macOS with any Qt, a QtQuick
    // MenuBar on macOS since Qt 6.8. Clicks on its items and their shortcuts reach the
    // application only as the triggered() of the action.
    if (object->inherits("QQuickAction")) {
        connect(object, SIGNAL(triggered(QObject *)), this, SLOT(quickActionTriggered(QObject *)));
    }
    else if (object->inherits("QPlatformMenuItem")) {
        connect(object, SIGNAL(activated()), this, SLOT(nativeMenuItemActivated()));
    }
    else if (auto *menuBar = qobject_cast<QMenuBar *>(object)) {
        connect(menuBar, &QMenuBar::triggered, this, &ActionRecorder::menuBarTriggered);
    }
}

void ActionRecorder::nativeMenuItemActivated() noexcept
{
    // QMenu connects activated() to QAction::trigger() queued, and before this slot: its call is
    // posted before the one below. The mark is up while the action triggers and is dropped
    // right after, whether the action fired or not.
    nativeMenuActivated_ = true;
    QMetaObject::invokeMethod(
        this, [this]() { nativeMenuActivated_ = false; }, Qt::QueuedConnection);
}

void ActionRecorder::menuBarTriggered(QAction *action) noexcept
{
    // A QAction tells no source: a trigger right after a native menu item is the one of that
    // item. Any other trigger, by a click in the window or a shortcut, is recorded already.
    if (suspended_ || !nativeMenuActivated_) {
        return;
    }
    nativeMenuActivated_ = false;
    flushPendingMouse();
    std::optional<bool> checked;
    const auto *group = action->actionGroup();
    if (action->isCheckable()
        && (group == nullptr
            || group->exclusionPolicy() != QActionGroup::ExclusionPolicy::Exclusive)) {
        checked = action->isChecked();
    }
    emitAction(builder::triggerAction(action, action->text(), action->isSeparator(),
                                      action->menu() != nullptr, checked));
}

void ActionRecorder::setSuspended(bool suspended) noexcept
{
    suspended_ = suspended;
}

void ActionRecorder::quickActionTriggered(QObject *source) noexcept
{
    // Only a native menu triggers the action with itself as the source. A MenuItem, a button or
    // a shortcut in the window triggers it too, but their events are recorded already.
    if (suspended_ || source == nullptr || !source->inherits("QQuickMenu")) {
        return;
    }
    auto *action = sender();
    flushPendingMouse();
    std::optional<bool> checked;
    if (action->property("checkable").toBool()) {
        checked = action->property("checked").toBool();
    }
    emitAction(builder::triggerAction(action, action->property("text").toString(),
                                      /*isSeparator=*/false, /*isMenu=*/false, checked));
}

void ActionRecorder::handleEvent(QObject *watched, QEvent *event) noexcept
{
    if (watched == nullptr || event == nullptr) {
        return;
    }

    const auto type = event->type();
    // Close on a QtQuick window/dialog arrives on QQuickWindow, which
    // EventDedup drops so the per-QQuickItem delivery passes. Route the
    // close path manually, before dedup.
    if (type == QEvent::Close && watched->inherits("QQuickWindow")) {
        handleCloseEvent(watched, event, TargetKind::Quick);
        return;
    }

    if (type == QEvent::Shortcut) {
        handleShortcutEvent(watched, static_cast<QShortcutEvent *>(event));
        return;
    }

    // The window gets a mouse event before its items do
    if (watched->inherits("QQuickWindow")) {
        switch (type) {
        case QEvent::MouseButtonPress: {
            deferWindowPress(static_cast<QQuickWindow *>(watched),
                             static_cast<QMouseEvent *>(event));
            break;
        }
        case QEvent::MouseButtonRelease: {
            settleWindowPress();
            overlayPress_.droppedRelease = overlayPress_.recorded ? event : nullptr;
            overlayPress_.recorded = false;
            if (overlayPress_.droppedRelease == nullptr) {
                deferWindowRelease(static_cast<QMouseEvent *>(event));
            }
            break;
        }
        case QEvent::MouseButtonDblClick: {
            deferWindowDblClick(static_cast<QMouseEvent *>(event));
            break;
        }
        default: {
            break;
        }
        }
    }
    if (type == QEvent::MouseButtonRelease && event == overlayPress_.droppedRelease) {
        return;
    }

    if (!dedup_.shouldProcess(watched, event)) {
        return;
    }

    const auto kind = classify(watched);
    // TODO: a QtQuick pointer handler (a TapHandler) gets its event from its item without a
    // QEvent, so the recorder sees only the item that let the event pass: QQuickOverlay or
    // the Flickable of a ScrollView. The click is then recorded on that item at window
    // coordinates. Record it on the item that holds the handler under the point.
    switch (type) {
    case QEvent::MouseButtonPress:
        handleMousePress(watched, static_cast<QMouseEvent *>(event), kind);
        break;
    case QEvent::MouseButtonRelease:
        if (actsOnRelease(watched)) {
            deferMouseRelease(watched, static_cast<QMouseEvent *>(event), kind);
        }
        else {
            handleMouseRelease(watched, static_cast<QMouseEvent *>(event), kind, false);
        }
        break;
    case QEvent::MouseButtonDblClick:
        handleMouseDblClick(watched, static_cast<QMouseEvent *>(event), kind);
        break;
    case QEvent::KeyPress:
        // A modifier alone may be held for a Ctrl+click or a Ctrl+wheel
        if (!utils::isModifierOrLockKey(static_cast<QKeyEvent *>(event)->key())) {
            flushPendingMouse();
        }
        handleKeyEvent(watched, event, kind);
        break;
    case QEvent::KeyRelease:
        // Only needed to reset dedup state; nothing else to do here.
        break;
    case QEvent::FocusAboutToChange:
        // FocusAboutToChange flushes pending text via the same handler as a key
        // press - analyzers check the event type internally
        handleKeyEvent(watched, event, kind);
        break;
    case QEvent::Close:
        handleCloseEvent(watched, event, kind);
        break;
    case QEvent::TouchBegin:
    case QEvent::TouchEnd:
        handleTouchEvent(watched, event, kind);
        break;
    case QEvent::TouchUpdate:
    case QEvent::TouchCancel:
        // TouchUpdate/Cancel not needed for click recording
        break;
    case QEvent::Wheel:
        // TODO: the wheel is not recorded. It went to the item under the cursor, so scrolling a
        // page over a button recorded a wheelEvent on the button, in pixels that differ between
        // devices; playback scrolls to its targets itself. Record what the wheel changed instead
        // (a value, a scroll to an edge).
        // handleWheelEvent(watched, event, kind);
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------------------
// Mouse
// ---------------------------------------------------------------------------

void ActionRecorder::handleMousePress(QObject *receiver, QMouseEvent *event,
                                      TargetKind kind) noexcept
{
    // Past an open popup a press on an empty place of the page only closes the popup
    if (overlayPress_.pending != nullptr && kind == TargetKind::Quick
        && agent::utils::ignoresStillClick(receiver)) {
        auto *item = static_cast<QQuickItem *>(receiver)->parentItem();
        while (item != nullptr && !item->inherits("QQuickOverlay")) {
            item = item->parentItem();
        }
        // Not a popup or a Flickable in it
        if (item == nullptr) {
            return;
        }
    }
    overlayPress_.taken = true;
    if (kind == TargetKind::Neither) {
        return;
    }
    lastPress_.event = event;
    lastPress_.timestampMs = QDateTime::currentMSecsSinceEpoch();
    lastPress_.targetPath = agent::utils::objectPath(receiver);
    lastPress_.globalPos = agent::utils::mouseGlobalPosF(event);
    lastPress_.receiver = receiver;
    lastRelease_ = {};

    /*
     * GUIs built on QWidgets and QQuickItem react differently to DblClick.
     * (P - Press, R - Release, D - DblClick)
     * For QtWidgets: P -> R -> *D* -> R
     * For QtQuick: P -> R -> P -> *D* -> R
     * This means that in QtQuick, an "unnecessary" Press event is generated.
     */
    if (doubleClick_.timer.isActive()) {
        if (kind == TargetKind::Widget && doubleClick_.delayedResult.has_value()) {
            emitFilterResult(*doubleClick_.delayedResult);
            doubleClick_.delayedResult.reset();
            doubleClick_.delayedMouseEvent.reset();
            doubleClick_.detected = false;
            doubleClick_.timer.start(QApplication::doubleClickInterval());
            widgetAnalyzer_->setMousePressFilter(receiver, event);
        }
        else if (kind == TargetKind::Quick) {
            doubleClick_.timer.stop();
            // The press may turn out a new one, so it gets its filter; a double click resets it
            quickAnalyzer_->setMousePressFilter(receiver, event);
            doubleClick_.quickPressUndecided = true;
        }
    }
    else {
        doubleClick_.timer.start(QApplication::doubleClickInterval());
        if (kind == TargetKind::Widget) {
            widgetAnalyzer_->setMousePressFilter(receiver, event);
        }
        else {
            quickAnalyzer_->setMousePressFilter(receiver, event);
        }
    }
}

void ActionRecorder::handleMouseRelease(QObject *receiver, QMouseEvent *event, TargetKind kind,
                                        bool sourceIsTouch) noexcept
{
    if (kind == TargetKind::Neither) {
        return;
    }

    // A press that opens a popup (a context menu) has its release delivered to the popup,
    // which grabs the mouse. The person clicked the pressed widget, so the release is
    // recorded there, at the press point. The left button is left as it is: the menu and
    // combo box filters handle a release in their popups themselves.
    std::unique_ptr<QMouseEvent> redirected;
    if (kind == TargetKind::Widget && event->button() != Qt::LeftButton) {
        auto *released = qobject_cast<QWidget *>(receiver);
        auto *pressed = qobject_cast<QWidget *>(lastPress_.receiver.data());
        if (released != nullptr && pressed != nullptr
            && released->window()->windowType() == Qt::Popup
            && pressed->window() != released->window()) {
            const auto globalPos = lastPress_.globalPos;
            const auto localPos = QPointF(pressed->mapFromGlobal(globalPos.toPoint()));
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            redirected = std::make_unique<QMouseEvent>(
                QEvent::MouseButtonRelease, localPos, localPos, globalPos, event->button(),
                event->buttons(), event->modifiers(), Qt::MouseEventSynthesizedByApplication);
#else
            redirected = std::make_unique<QMouseEvent>(QEvent::MouseButtonRelease, localPos,
                                                       globalPos, event->button(), event->buttons(),
                                                       event->modifiers());
#endif
            receiver = pressed;
            event = redirected.get();
        }
    }

    // No double click followed the press: the first click is recorded, the press is a new one
    if (doubleClick_.quickPressUndecided) {
        doubleClick_.quickPressUndecided = false;
        if (doubleClick_.delayedResult.has_value()) {
            emitFilterResult(*doubleClick_.delayedResult);
        }
        doubleClick_.delayedResult.reset();
        doubleClick_.delayedMouseEvent.reset();
        doubleClick_.timer.start(QApplication::doubleClickInterval());
    }

    lastRelease_.timestampMs = QDateTime::currentMSecsSinceEpoch();
    lastRelease_.targetPath = agent::utils::objectPath(receiver);
    lastRelease_.globalPos = agent::utils::mouseGlobalPosF(event);

    if (doubleClick_.timer.isActive()) {
        std::optional<FilterResult> result;
        if (kind == TargetKind::Widget) {
            result = widgetAnalyzer_->handleMouseEvent(receiver, event, isContinuousPressRelease(),
                                                       lastRelease_.targetPath, sourceIsTouch);
        }
        else {
            result = quickAnalyzer_->handleMouseEvent(receiver, event, isContinuousPressRelease(),
                                                      lastRelease_.targetPath, sourceIsTouch);
        }
        markDrag(result);
        markHold(result);
        doubleClick_.delayedResult = std::move(result);
    }
    else {
        if (doubleClick_.detected) {
            doubleClick_.detected = false;
            if (isContinuousPressRelease()) {
                forwardMouseForAnalyzer(receiver, event, kind, isContinuousPressRelease(),
                                        lastRelease_.targetPath, sourceIsTouch);
            }
            else if (doubleClick_.delayedMouseEvent) {
                forwardMouseForAnalyzer(receiver, doubleClick_.delayedMouseEvent.get(), kind,
                                        isContinuousPressRelease(), lastRelease_.targetPath,
                                        sourceIsTouch);
            }
            doubleClick_.delayedResult.reset();
            doubleClick_.delayedMouseEvent.reset();
        }
        else {
            forwardMouseForAnalyzer(receiver, event, kind, isContinuousPressRelease(),
                                    lastRelease_.targetPath, sourceIsTouch);
        }
    }

    lastPress_ = {};
}

void ActionRecorder::handleMouseDblClick(QObject *receiver, QMouseEvent *event,
                                         TargetKind kind) noexcept
{
    if (kind == TargetKind::Neither) {
        return;
    }
    lastPress_.event = event;
    lastPress_.timestampMs = QDateTime::currentMSecsSinceEpoch();
    lastPress_.targetPath = agent::utils::objectPath(receiver);
    lastPress_.globalPos = agent::utils::mouseGlobalPosF(event);
    lastPress_.receiver = receiver;

    if (kind == TargetKind::Widget) {
        widgetAnalyzer_->setMousePressFilter(receiver, event);
    }
    else {
        quickAnalyzer_->setMousePressFilter(receiver, event);
    }
    doubleClick_.timer.stop();
    doubleClick_.detected = true;
    doubleClick_.quickPressUndecided = false;
    doubleClick_.delayedMouseEvent = utils::cloneMouseEvent(event);
    lastRelease_ = {};
}

// The release is analysed once the receiver has handled it, so what it does
// in its handler, a QTreeView expanding a node or a QTabBar selecting a tab,
// has happened
void ActionRecorder::deferMouseRelease(QObject *receiver, const QMouseEvent *event,
                                       TargetKind kind) noexcept
{
    // The item has the release: the fallback of deferWindowRelease(), queued
    // first since the window sees the release first, must not analyse it too
    windowRelease_.reset();
    std::shared_ptr<QMouseEvent> release = utils::cloneMouseEvent(event);
    QTimer::singleShot(0, this, [this, target = QPointer<QObject>(receiver), release, kind] {
        if (target != nullptr) {
            handleMouseRelease(target, release.get(), kind, false);
        }
    });
}

// A press past a modal popup goes to its dimmer, and QQuickOverlay::childMouseEventFilter()
// takes it there: no item gets it, and the popup may close on it. A press that no item has got
// once the window has delivered it is recorded as a click outside the topmost popup: the point
// past it differs from one screen to another, playback finds its own.
void ActionRecorder::deferWindowPress(QQuickWindow *window, const QMouseEvent *event) noexcept
{
    overlayPress_.pending.reset();
    auto *root = window->contentItem();
    while (root->parentItem() != nullptr) {
        root = root->parentItem();
    }
    const auto rootChildren = root->childItems();
    const auto overlayIt
        = std::find_if(rootChildren.cbegin(), rootChildren.cend(),
                       [](const QQuickItem *child) { return child->inherits("QQuickOverlay"); });
    if (overlayIt == rootChildren.cend()) {
        return;
    }
    // The popup the press may close on is drawn on top: the highest z, the last child of those
    // with the same z
    const auto popupItems = agent::utils::visiblePopupItems(*overlayIt);
    if (popupItems.isEmpty()) {
        return;
    }
    const auto topmostIt = std::max_element(
        popupItems.crbegin(), popupItems.crend(),
        [](const QQuickItem *a, const QQuickItem *b) { return a->z() < b->z(); });
    overlayPress_.pending = utils::cloneMouseEvent(event);
    // The popup item is a child of its QQuickPopup
    overlayPress_.popup = (*topmostIt)->parent();
    overlayPress_.taken = false;
    QTimer::singleShot(0, this, &ActionRecorder::settleWindowPress);
}

// Called once the window has delivered the press, or by its release, whichever comes first
void ActionRecorder::settleWindowPress() noexcept
{
    const auto press = std::move(overlayPress_.pending);
    if (press == nullptr || overlayPress_.taken || overlayPress_.popup == nullptr || suspended_) {
        return;
    }
    flushPendingMouse();
    emitAction(builder::clickOutside(overlayPress_.popup, press->button()));
    // The release may go to an item that grabbed the mouse (a Drawer does)
    overlayPress_.recorded = true;
}

// Qt 6 delivers a release only to the item with the exclusive grab. A
// Flickable sees a press on a child that takes no mouse through its
// childMouseEventFilter() and grabs only once a drag starts, so a click on
// such a child, a TableView cell with a plain delegate say, leaves no grabber
// and only the window gets the release. Once the window has delivered the
// release, a press no item released is handed to the nearest Flickable, as
// in Qt 5, where the Flickable itself took the press. Qt 5 too delivers no
// release to an item once a pointer handler, the TapHandler of a qttreeview
// indicator say, has grabbed the press.
void ActionRecorder::deferWindowRelease(const QMouseEvent *event) noexcept
{
    if (qobject_cast<QQuickItem *>(lastPress_.receiver.data()) == nullptr) {
        return;
    }
    windowRelease_ = utils::cloneMouseEvent(event);
    const auto pressMs = lastPress_.timestampMs;
    QTimer::singleShot(0, this, [this, pressMs] {
        auto *pressed = qobject_cast<QQuickItem *>(lastPress_.receiver.data());
        // handleMouseRelease() drops the press once an item gets the release
        if (windowRelease_ == nullptr || pressed == nullptr || lastPress_.timestampMs != pressMs) {
            return;
        }
        auto *flickable = pressed;
        while (flickable != nullptr && !flickable->filtersChildMouseEvents()) {
            flickable = flickable->parentItem();
        }
        if (flickable != nullptr) {
            handleMouseRelease(flickable, windowRelease_.get(), TargetKind::Quick, false);
        }
    });
}

// A pointer handler that has the press, the TapHandler of a Qt 6 TableView
// or TreeView say, takes the double click too, and no item gets it: only the
// window does, ahead of the items. When no item has got it once the window
// has delivered it, the double click is handed to the pressed item, which
// then records a double click rather than a second click.
void ActionRecorder::deferWindowDblClick(const QMouseEvent *event) noexcept
{
    // The press was part of a double click, even if no item gets it
    doubleClick_.quickPressUndecided = false;
    if (qobject_cast<QQuickItem *>(lastPress_.receiver.data()) == nullptr) {
        return;
    }
    windowDblClick_ = utils::cloneMouseEvent(event);
    const auto pressMs = lastPress_.timestampMs;
    QTimer::singleShot(0, this, [this, pressMs] {
        auto *pressed = qobject_cast<QQuickItem *>(lastPress_.receiver.data());
        // handleMouseDblClick() takes over the press once an item gets the
        // double click
        if (windowDblClick_ == nullptr || doubleClick_.detected || pressed == nullptr
            || lastPress_.timestampMs != pressMs) {
            return;
        }
        handleMouseDblClick(pressed, windowDblClick_.get(), TargetKind::Quick);
    });
}

void ActionRecorder::forwardMouseForAnalyzer(QObject *receiver, QEvent *event, TargetKind kind,
                                             bool isContinuous, const QString &targetPath,
                                             bool sourceIsTouch) noexcept
{
    std::optional<FilterResult> result;
    if (kind == TargetKind::Widget) {
        result = widgetAnalyzer_->handleMouseEvent(receiver, event, isContinuous, targetPath,
                                                   sourceIsTouch);
    }
    else if (kind == TargetKind::Quick) {
        result = quickAnalyzer_->handleMouseEvent(receiver, event, isContinuous, targetPath,
                                                  sourceIsTouch);
    }
    if (event->type() == QEvent::MouseButtonRelease) {
        markDrag(result);
        markHold(result);
    }
    if (result.has_value() && !result->isEmpty()) {
        emitFilterResult(*result);
    }
}

// ---------------------------------------------------------------------------
// Keyboard / focus
// ---------------------------------------------------------------------------

void ActionRecorder::handleKeyEvent(QObject *receiver, QEvent *event, TargetKind kind) noexcept
{
    switch (kind) {
    case TargetKind::Widget:
        widgetAnalyzer_->handleKeyEvent(receiver, event);
        break;
    case TargetKind::Quick:
        quickAnalyzer_->handleKeyEvent(receiver, event);
        break;
    case TargetKind::Neither:
        break;
    }
}

void ActionRecorder::handleShortcutEvent(QObject *owner, const QShortcutEvent *event) noexcept
{
    // The mouse actions and the text before go first: a row clicked and
    // copied with Ctrl+C, a form saved with Ctrl+S
    flushPendingMouse();
    widgetAnalyzer_->flushPendingText();
    quickAnalyzer_->flushPendingText();

    const auto sequence = event->key().toString(QKeySequence::PortableText);
    QString name;
    if (auto *action = qobject_cast<QAction *>(owner)) {
        name = action->iconText();
    }
    else {
        name = owner->property("text").toString();
    }
    if (name.isEmpty()) {
        name = owner->objectName();
    }
    const auto comment = name.isEmpty() ? QStringLiteral("Shortcut %1").arg(sequence)
                                        : QStringLiteral("Shortcut %1: %2").arg(sequence, name);

    // A QQuickWindow is the focus object when no item has the focus
    QObject *focus = QGuiApplication::focusObject();
    if (auto *window = qobject_cast<QQuickWindow *>(focus)) {
        focus = window->contentItem();
    }
    if (focus == nullptr) {
        focus = QApplication::activeWindow();
    }
    if (focus == nullptr
        || (!focus->isWidgetType() && qobject_cast<QQuickItem *>(focus) == nullptr)) {
        emit commentRecorded(
            comment + QStringLiteral(": no focused widget or item to press it in, not recorded"));
        return;
    }

    // A field in an item view cell goes by the view and the cell
    const auto target = focus->isWidgetType()
                            ? widgetAnalyzer_->keysTarget(static_cast<QWidget *>(focus))
                            : quickAnalyzer_->keysTarget(qobject_cast<QQuickItem *>(focus));
    FilterResult result(comment);
    for (const auto &chord : utils::keySequenceChords(event->key())) {
        result.actions.append(builder::keyEvent(target.first, chord, target.second));
    }
    emitFilterResult(result);
}

// ---------------------------------------------------------------------------
// Close
// ---------------------------------------------------------------------------

void ActionRecorder::handleCloseEvent(QObject *receiver, QEvent *event, TargetKind kind) noexcept
{
    std::optional<FilterResult> result;
    if (kind == TargetKind::Widget) {
        result = widgetAnalyzer_->handleCloseEvent(receiver, event);
    }
    else {
        // QQuickWindow/Dialog reach us as non-QQuickItem QObjects; QuickAnalyzer
        // handles those too (its handleCloseEvent uses metaObjectInherits)
        result = quickAnalyzer_->handleCloseEvent(receiver, event);
    }
    if (result.has_value() && !result->isEmpty()) {
        // The click and the text before the close go first: closed with them unflushed, the
        // window would get them only at the end of the recording, after its close
        flushPendingMouse();
        widgetAnalyzer_->flushPendingText();
        quickAnalyzer_->flushPendingText();
        emitFilterResult(*result);
    }
}

// ---------------------------------------------------------------------------
// Touch - synthesize QMouseEvent from the primary touch point and delegate
// to the mouse pipeline, so component-specific analyzers (button, combobox,
// etc.) get to run. On platforms where Qt already synthesizes mouse from
// touch, those widgets never reach here (they don't accept touch natively);
// on platforms where touch is accepted natively (QtQuick controls, custom
// touch-aware widgets) the touch->mouse synthesis is done by us.
// ---------------------------------------------------------------------------

void ActionRecorder::handleTouchEvent(QObject *receiver, QEvent *event, TargetKind kind) noexcept
{
    if (kind == TargetKind::Neither) {
        return;
    }
    const auto type = event->type();

    auto *touch = static_cast<QTouchEvent *>(event);
    const auto globalPos = agent::utils::firstTouchGlobalPosF(touch);

    QPointF localPos;
    if (auto *w = qobject_cast<QWidget *>(receiver)) {
        localPos = QPointF(w->mapFromGlobal(globalPos.toPoint()));
    }
    else if (auto *i = qobject_cast<QQuickItem *>(receiver)) {
        localPos = i->mapFromGlobal(globalPos);
    }

    if (type == QEvent::TouchBegin) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        QMouseEvent synth(QEvent::MouseButtonPress, localPos, localPos, globalPos, Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier, Qt::MouseEventSynthesizedByApplication);
#else
        QMouseEvent synth(QEvent::MouseButtonPress, localPos, globalPos, Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
#endif
        handleMousePress(receiver, &synth, kind);
        return;
    }

    const auto now = QDateTime::currentMSecsSinceEpoch();
    const auto isDouble = lastTouchEnd_.timestampMs != 0
                          && (now - lastTouchEnd_.timestampMs) < QApplication::doubleClickInterval()
                          && (globalPos.toPoint() - lastTouchEnd_.globalPos).manhattanLength()
                                 < kTouchDblClickDistancePx;

    if (isDouble) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        QMouseEvent synth(QEvent::MouseButtonDblClick, localPos, localPos, globalPos,
                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier,
                          Qt::MouseEventSynthesizedByApplication);
#else
        QMouseEvent synth(QEvent::MouseButtonDblClick, localPos, globalPos, Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
#endif
        handleMouseDblClick(receiver, &synth, kind);

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        QMouseEvent synthRel(QEvent::MouseButtonRelease, localPos, localPos, globalPos,
                             Qt::LeftButton, Qt::LeftButton, Qt::NoModifier,
                             Qt::MouseEventSynthesizedByApplication);
#else
        QMouseEvent synthRel(QEvent::MouseButtonRelease, localPos, globalPos, Qt::LeftButton,
                             Qt::LeftButton, Qt::NoModifier);
#endif
        handleMouseRelease(receiver, &synthRel, kind, true);

        lastTouchEnd_.timestampMs = 0;
    }
    else {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        QMouseEvent synth(QEvent::MouseButtonRelease, localPos, localPos, globalPos, Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier, Qt::MouseEventSynthesizedByApplication);
#else
        QMouseEvent synth(QEvent::MouseButtonRelease, localPos, globalPos, Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
#endif
        handleMouseRelease(receiver, &synth, kind, /*sourceIsTouch=*/true);
        lastTouchEnd_.timestampMs = now;
        lastTouchEnd_.globalPos = globalPos.toPoint();
    }
}

// ---------------------------------------------------------------------------
// Wheel
// ---------------------------------------------------------------------------

void ActionRecorder::handleWheelEvent(QObject *receiver, QEvent *event, TargetKind kind) noexcept
{
    if (kind == TargetKind::Neither) {
        return;
    }
    if (wheelTargetShouldBeIgnored(receiver)) {
        return;
    }
    // TODO: later need to connect to signals and handle changes in values due
    // to scrolling
    wheelAggregator_->accumulate(receiver, static_cast<QWheelEvent *>(event));
}
} // namespace qtiva::agent::record
