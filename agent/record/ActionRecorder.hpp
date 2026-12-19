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
class QQuickItem;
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
    };

    struct OverlayPress {
        std::unique_ptr<QMouseEvent> pending;
        QPointer<QQuickItem> overlay;
        bool taken = false;
        bool recorded = false;
        const QEvent *droppedRelease = nullptr;
    };

    TargetKind classify(QObject *receiver) const noexcept;
    bool isContinuousPressRelease() const noexcept;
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

    QTimer doubleClickTimer_;
    // Held transactionally while the double-click window is open. Emitted
    // whole on timeout; dropped whole on DblClick arrival.
    std::optional<FilterResult> delayedResult_;
    std::unique_ptr<QMouseEvent> delayedMouseEvent_;
    bool doubleClickDetected_ = false;
    // A second QtQuick press inside the double-click interval. Qt follows it with a double click
    // only if the mouse stayed near the first press; with none by the release, it is a new press.
    bool quickPressUndecided_ = false;
    OverlayPress overlayPress_;
    // A release only the window got, kept for deferWindowRelease()
    std::unique_ptr<QMouseEvent> windowRelease_;
    // A double click only the window got, kept for deferWindowDblClick():
    // lastPress_ points to it once it is handed to the pressed item
    std::unique_ptr<QMouseEvent> windowDblClick_;

    LastPress lastPress_;
    LastRelease lastRelease_;

    // Touch double-click detection (Qt does not synthesize TouchEndDblClick)
    qint64 lastTouchEndMs_ = 0;
    QPoint lastTouchEndPos_;

    bool suspended_ = false;
    bool nativeMenuActivated_ = false;
};
} // namespace qtiva::agent::record
