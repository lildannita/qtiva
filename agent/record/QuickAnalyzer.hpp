#pragma once

#include <QObject>
#include <QVariant>

#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "RecordTypes.hpp"
#include "WatchDogs.hpp"

QT_BEGIN_NAMESPACE
class QEvent;
class QMouseEvent;
class QQuickItem;
QT_END_NAMESPACE

namespace qtiva::agent::record {
class QuickAnalyzer : public QObject {
    Q_OBJECT

public:
    using FilterFn = std::function<FilterResult(const QQuickItem *, const QMouseEvent *)>;
    using SignalFilterFn = DelayedWatchDog<QQuickItem>::FilterFn;

    explicit QuickAnalyzer(QObject *parent = nullptr) noexcept;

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
    keysTarget(const QQuickItem *focus) const noexcept;

    // Drop all in-flight state, returning any results that should still be
    // emitted. Called on pause / mode switch / shutdown.
    std::vector<FilterResult> reset() noexcept;

signals:
    void keyResultReady(const qtiva::agent::record::FilterResult &result);
    void postReleaseResultReady(const qtiva::agent::record::FilterResult &result);

private slots:
    void processDelayedSignal() noexcept;
    void handlePostReleaseNoArgs() noexcept;
    void handlePostReleaseIntArg(int data) noexcept;
    void handlePostReleaseTimeout() noexcept;
    // QML TreeView. A row of the view; the Qt 6 signals carry more
    // arguments, which are not needed
    void handleTreeExpanded(int row) noexcept;
    void handleTreeCollapsed(int row) noexcept;

private:
    enum class PressKind {
        Default,
        Fake,
        PostReleaseWithTimer,
        PostReleaseWithoutTimer,
    };

    std::vector<FilterFn> mouseFilters_;
    std::map<QuickClass, SignalFilterFn> signalFilters_;

    DelayedWatchDog<QQuickItem> delayed_;
    PostReleaseWatchDog<QQuickItem> postRelease_;
    KeyWatchDog *keyWatchDog_ = nullptr;

    std::pair<FilterResult, bool> callMouseFilters(QObject *obj, const QEvent *event,
                                                   bool isContinuous) noexcept;
    void callPostRelease(std::optional<QVariant> forExtra) noexcept;
    void processTreeSignal(int row, int changeType) noexcept;
};
} // namespace qtiva::agent::record
