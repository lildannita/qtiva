#pragma once

#include <QJsonObject>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QTimer>

#include <memory>
#include <optional>

#include "EventDedup.hpp"
#include "RecordTypes.hpp"
#include "WatchDogs.hpp"

QT_BEGIN_NAMESPACE
class QAction;
class QEvent;
class QMouseEvent;
class QQuickWindow;
class QShortcutEvent;
QT_END_NAMESPACE

namespace qtiva::agent::record {
class QuickAnalyzer;
class WheelAggregator;
class WidgetAnalyzer;

class ActionRecorder : public QObject {
    Q_OBJECT
public:
    explicit ActionRecorder(QObject *parent = nullptr) noexcept;

    void handleEvent(QObject *watched, QEvent *event) noexcept;
    void resetAll() noexcept;
    void watchObject(QObject *object) noexcept;
    void setSuspended(bool suspended) noexcept;

signals:
    void actionRecorded(const QJsonObject &action);
    void commentRecorded(const QString &text);

private slots:
    void quickActionTriggered(QObject *source) noexcept;
    void nativeMenuItemActivated() noexcept;
    void menuBarTriggered(QAction *action) noexcept;

private:
    enum class TargetKind { Widget, Quick, Neither };

    struct LastPress {
        const QEvent *event = nullptr;
        qint64 timestampMs = 0;
        QString targetPath;
        QPointF globalPos;
        // For a release that reaches no item, see deferWindowRelease()
        QPointer<QObject> receiver;
    };

    struct LastRelease {
        qint64 timestampMs = 0;
        QString targetPath;
        QPointF globalPos;
    };

    // Touch double-click detection (Qt does not synthesize TouchEndDblClick)
    struct LastTouchEnd {
        qint64 timestampMs = 0;
        QPoint globalPos;
    };

    // The wait for a double click after a click. The click is held whole while the double-click
    // interval lasts: emitted on timeout, dropped when a double click comes.
    struct DoubleClickWait {
        QTimer timer;
        std::optional<FilterResult> delayedResult;
        std::unique_ptr<QMouseEvent> delayedMouseEvent;
        bool detected = false;
        // A second QtQuick press inside the double-click interval. Qt follows it with a double
        // click only if the mouse stayed near the first press; with none by the release, it is
        // a new press.
        bool quickPressUndecided = false;
    };

    struct OverlayPress {
        std::unique_ptr<QMouseEvent> pending;
        QPointer<QObject> popup;
        bool taken = false;
        bool recorded = false;
        const QEvent *droppedRelease = nullptr;
    };

    TargetKind classify(QObject *receiver) const noexcept;
    bool isContinuousPressRelease() const noexcept;
    void markDrag(std::optional<FilterResult> &result) const noexcept;
    void markHold(std::optional<FilterResult> &result) const noexcept;
    void emitDelayedClick() noexcept;
    void flushPendingMouse() noexcept;

    void handleMousePress(QObject *receiver, QMouseEvent *event, TargetKind kind) noexcept;
    void handleMouseRelease(QObject *receiver, QMouseEvent *event, TargetKind kind,
                            bool sourceIsTouch) noexcept;
    void handleMouseDblClick(QObject *receiver, QMouseEvent *event, TargetKind kind) noexcept;
    void deferMouseRelease(QObject *receiver, const QMouseEvent *event, TargetKind kind) noexcept;
    void deferWindowPress(QQuickWindow *window, const QMouseEvent *event) noexcept;
    void settleWindowPress() noexcept;
    void deferWindowRelease(const QMouseEvent *event) noexcept;
    void deferWindowDblClick(const QMouseEvent *event) noexcept;
    void handleKeyEvent(QObject *receiver, QEvent *event, TargetKind kind) noexcept;
    void handleCloseEvent(QObject *receiver, QEvent *event, TargetKind kind) noexcept;
    void handleShortcutEvent(QObject *owner, const QShortcutEvent *event) noexcept;
    void handleTouchEvent(QObject *receiver, QEvent *event, TargetKind kind) noexcept;
    void handleWheelEvent(QObject *receiver, QEvent *event, TargetKind kind) noexcept;

    void forwardMouseForAnalyzer(QObject *receiver, QEvent *event, TargetKind kind,
                                 bool isContinuous, const QString &targetPath,
                                 bool sourceIsTouch) noexcept;

    void emitFilterResult(const FilterResult &result) noexcept;
    void emitAction(const QJsonObject &action) noexcept;

    EventDedup dedup_;

    WidgetAnalyzer *widgetAnalyzer_ = nullptr;
    QuickAnalyzer *quickAnalyzer_ = nullptr;
    WheelAggregator *wheelAggregator_ = nullptr;

    DoubleClickWait doubleClick_;
    OverlayPress overlayPress_;
    // A release only the window got, kept for deferWindowRelease()
    std::unique_ptr<QMouseEvent> windowRelease_;
    // A double click only the window got, kept for deferWindowDblClick():
    // lastPress_ points to it once it is handed to the pressed item
    std::unique_ptr<QMouseEvent> windowDblClick_;

    LastPress lastPress_;
    LastRelease lastRelease_;
    LastTouchEnd lastTouchEnd_;

    bool suspended_ = false;
    bool nativeMenuActivated_ = false;
};
} // namespace qtiva::agent::record
