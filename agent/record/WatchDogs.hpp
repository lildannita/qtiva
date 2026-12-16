#pragma once

#include <QJsonObject>
#include <QMetaMethod>
#include <QMetaObject>
#include <QObject>
#include <QTimer>
#include <QVariant>
#include <QPointer>

#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "analyzer_utils.hpp"
#include "RecordTypes.hpp"

QT_BEGIN_NAMESPACE
class QEvent;
class QMouseEvent;
class QQuickItem;
class QWidget;
QT_END_NAMESPACE

namespace qtiva::agent::record {
// ---------------------------------------------------------------------------
// DelayedWatchDog -> signal-between-press-and-release
// ---------------------------------------------------------------------------
template <typename GuiComponent> struct DelayedWatchDog {
    QTIVA_CHECK_GUI_CLASS(GuiComponent);

    using Connections = std::vector<QMetaObject::Connection>;
    using FilterFn = std::function<FilterResult(const GuiComponent *, const QMouseEvent *,
                                                const ExtraInfoForDelayed &)>;

    const GuiComponent *causedComponent = nullptr;
    QEvent::Type causedEventType = QEvent::None;
    const QEvent *causedEvent = nullptr;

    std::optional<FilterFn> filter = std::nullopt;

    bool signalDetected = false;
    bool isFake = false;

    Connections connections;
    ExtraInfoForDelayed extra;

    FilterResult specificResult;
    /// The release has taken specificResult. It stays for a double click,
    /// whose second release takes it again, but reset() must not hand it
    /// over once more.
    bool specificResultReturned = false;

    void disconnectAll() noexcept
    {
        for (auto &c : connections) {
            QObject::disconnect(c);
        }
        connections.clear();
    }

    void processSignal(bool needDisconnect = true) noexcept
    {
        signalDetected = true;
        if (needDisconnect) {
            disconnectAll();
        }
    }

    bool connectionsLive() const noexcept
    {
        return utils::connectionsAreLive(connections);
    }

    void init(const GuiComponent *c, const QEvent *ev) noexcept
    {
        causedEvent = ev;
        causedEventType = ev->type();
        causedComponent = c;
    }

    void initDelay(const GuiComponent *c, const QEvent *ev, const FilterFn &f,
                   const Connections &cs) noexcept
    {
        init(c, ev);
        filter = f;
        connections = cs;
    }

    void initFakeDelay(const GuiComponent *c, const QEvent *ev, const FilterFn &f) noexcept
    {
        init(c, ev);
        filter = f;
        isFake = true;
    }

    void initSpecific(const GuiComponent *c, const QEvent *ev, FilterResult result) noexcept
    {
        init(c, ev);
        specificResult = std::move(result);
        specificResultReturned = false;
    }

    bool specificResultReady(const GuiComponent *component) const noexcept
    {
        auto *parent = qobject_cast<const GuiComponent *>(component->parent());
        return causedComponent != nullptr
               && (component == causedComponent || parent == causedComponent)
               && !specificResult.isEmpty();
    }

    bool canCallDelayed(const GuiComponent *component) const noexcept
    {
        return (isFake || signalDetected) && !connectionsLive() && filter.has_value()
               && causedComponent != nullptr && causedComponent == component;
    }

    bool isClobberingDblClick(const GuiComponent *component,
                              const QMouseEvent *event) const noexcept
    {
        // Avoid clobbering state when DblClick immediately follows Press on the same target
        return component == causedComponent && event == causedEvent
               && causedEventType == QEvent::MouseButtonPress
               && event->type() == QEvent::MouseButtonDblClick;
    }

    std::optional<FilterResult> callDelayed(const GuiComponent *component, const QMouseEvent *event,
                                            bool isContinuous) noexcept
    {
        disconnectAll();
        extra.isContinuous = isContinuous;
        if (!canCallDelayed(component)) {
            return std::nullopt;
        }
        return (*filter)(component, event, extra);
    }

    void clear() noexcept
    {
        specificResult = FilterResult{};
        specificResultReturned = false;
        causedEventType = QEvent::None;
        causedComponent = nullptr;
        causedEvent = nullptr;
        filter = std::nullopt;
        extra.clear();
        signalDetected = false;
        isFake = false;
        disconnectAll();
    }
};

// ---------------------------------------------------------------------------
// PostReleaseWatchDog - signal-after-release (currently only for QQuickItem)
// ---------------------------------------------------------------------------
template <typename GuiComponent> struct PostReleaseWatchDog {
    QTIVA_CHECK_GUI_CLASS(GuiComponent);

    using Connections = std::vector<QMetaObject::Connection>;
    using FilterFn = std::function<FilterResult(const GuiComponent *, const QMouseEvent *,
                                                const ExtraInfoForDelayed &)>;

    QTimer timer;
    const GuiComponent *causedComponent = nullptr;
    std::unique_ptr<QMouseEvent> causedEvent;
    Connections connections;
    std::optional<FilterFn> filter = std::nullopt;
    ExtraInfoForDelayed extra;
    bool needsTimer = false;

    void initPostRelease(const GuiComponent *c, const QEvent *ev, const FilterFn &f,
                         const Connections &cs, bool timerNeeded) noexcept
    {
        causedEvent = utils::cloneMouseEvent(ev);
        causedComponent = c;
        filter = f;
        connections = cs;
        needsTimer = timerNeeded;
    }

    void startTimer() noexcept
    {
        timer.start();
    }
    bool timerActive() const noexcept
    {
        return timer.isActive();
    }

    void disconnectAll() noexcept
    {
        for (auto &c : connections) {
            QObject::disconnect(c);
        }
        connections.clear();
    }

    bool isInitialized() const noexcept
    {
        return filter.has_value() && causedComponent != nullptr;
    }

    std::optional<FilterResult> callPostRelease(std::optional<QVariant> forExtra) noexcept
    {
        if (forExtra.has_value() && forExtra->canConvert<int>()) {
            extra.changeIndex = forExtra->toInt();
        }
        if (!isInitialized()) {
            return std::nullopt;
        }
        return (*filter)(causedComponent, causedEvent.get(), extra);
    }

    void clear() noexcept
    {
        timer.stop();
        disconnectAll();
        extra.clear();
        causedComponent = nullptr;
        causedEvent.reset();
        filter = std::nullopt;
        needsTimer = false;
    }
};

// ---------------------------------------------------------------------------
// KeyWatchDog - editingFinished-first with FocusAboutToChange
// ---------------------------------------------------------------------------
class KeyWatchDog : public QObject {
    Q_OBJECT

public:
    enum class Kind {
        None,
        HasEditingFinished,
        FocusOnly,
    };

    explicit KeyWatchDog(QObject *parent = nullptr) noexcept;

    // `text` is what the editor holds before the key that arms it
    void armForWidget(const QWidget *editor, WidgetClass cls, const QString &text) noexcept;
    void armForQuickItem(const QQuickItem *editor, QuickClass cls, const QString &text) noexcept;

    const QObject *armedEditor() const noexcept
    {
        return armedEditor_;
    }
    WidgetClass widgetClass() const noexcept
    {
        return widgetClass_;
    }
    QuickClass quickClass() const noexcept
    {
        return quickClass_;
    }
    Kind kind() const noexcept
    {
        return kind_;
    }
    const QString &armedText() const noexcept
    {
        return armedText_;
    }
    bool isArmed() const noexcept
    {
        return armedEditor_ != nullptr;
    }

    void disarm() noexcept;

signals:
    void flushRequested();

private:
    QPointer<const QObject> armedEditor_;
    WidgetClass widgetClass_ = WidgetClass::None;
    QuickClass quickClass_ = QuickClass::None;
    Kind kind_ = Kind::None;
    QString armedText_;

    QMetaObject::Connection editingFinishedConn_;
    QTimer safetyTimer_;

    void disconnectEditingFinished() noexcept;
};

} // namespace qtiva::agent::record
