#pragma once

#include <QObject>
#include <QTimer>

#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "RecordTypes.hpp"
#include "WatchDogs.hpp"

QT_BEGIN_NAMESPACE
class QEvent;
class QMouseEvent;
class QWidget;
QT_END_NAMESPACE

namespace qtiva::agent::record {
class WidgetAnalyzer : public QObject {
    Q_OBJECT
public:
    using FilterFn = std::function<FilterResult(const QWidget *, const QMouseEvent *)>;
    using SignalFilterFn = DelayedWatchDog<QWidget>::FilterFn;

    explicit WidgetAnalyzer(QObject *parent = nullptr) noexcept;

    void setMousePressFilter(QObject *obj, const QEvent *event) noexcept;
    std::optional<FilterResult> handleMouseEvent(QObject *obj, const QEvent *event,
                                                 bool isContinuous, const QString &targetPath,
                                                 bool sourceIsTouch = false) noexcept;
    void handleKeyEvent(QObject *obj, const QEvent *event) noexcept;
    std::optional<FilterResult> handleCloseEvent(QObject *obj, const QEvent *event) noexcept;

    // Records the text typed into the armed field, if any, and disarms it
    void flushPendingText() noexcept;

    // The target of keys pressed while `focus` has the focus: a field in an
    // item view cell goes by the view and the cell, as its setText() does
    std::pair<const QObject *, std::optional<ViewPosition>>
    keysTarget(const QWidget *focus) const noexcept;

    // Drop all in-flight state, returning any results that should still be
    // emitted. Called on pause / mode switch / shutdown.
    std::vector<FilterResult> reset() noexcept;

signals:
    void keyResultReady(const qtiva::agent::record::FilterResult &result);

private:
    std::vector<FilterFn> mouseFilters_;
    std::vector<FilterFn> specificMouseFilters_;
    std::map<WidgetClass, SignalFilterFn> signalFilters_;

    DelayedWatchDog<QWidget> delayed_;
    KeyWatchDog *keyWatchDog_ = nullptr;

    std::pair<FilterResult, bool> callMouseFilters(QObject *obj, const QEvent *event,
                                                   bool isContinuous) noexcept;
};
} // namespace qtiva::agent::record
