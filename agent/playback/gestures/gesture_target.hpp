#pragma once

#include <QPoint>
#include <QPointer>
#include <QSize>
#include <QString>
#include <optional>

#include "common/ipc_playback_protocol.hpp"

QT_BEGIN_NAMESPACE
class QObject;
class QWidget;
class QWindow;
QT_END_NAMESPACE

namespace qtiva::agent::playback::gestures {
// ============================================================================
// Target resolution
// ============================================================================

/// Geometry/targeting info for a gesture (mouse or touch). One of two shapes:
///
///  - Widget variant (isWidget == true, widget != null):
///      localPos is in widget-local coordinates (suitable for
///      QTest::mouseClick(QWidget*, ..., localPos, ...)).
///
///  - Quick variant (isWidget == false, window != null):
///      QQuickItem targets are always addressed via their enclosing QWindow;
///      localPos is ALREADY mapped from item-local to window-local (via
///      item->mapToScene(...)). That makes it directly usable with
///      QTest::mouseClick(QWindow*, ..., localPos, ...).
///
/// size stores the source rect (widget rect / item boundingRect) - useful
/// for gestures that need to place a release point far outside the target
/// (e.g. mousePressReleaseOutside).
struct ResolvedTarget {
    QPointer<QObject> object;
    bool isWidget = false;
    QPointer<QWidget> widget;
    QPointer<QWindow> window;
    QPoint localPos;
    QSize size;

    bool isWidgetValid() const noexcept;
    bool isWindowValid() const noexcept;
};

struct TargetResolution {
    ResolvedTarget target;
    qtiva::ipc::playback::Error errorCode = qtiva::ipc::playback::Error::None;
    QString objectClass; // only for UnsupportedObject (names the class we couldn't handle)
    QString diagnostic; // for InternalError or other shapes with no structured field

    bool ok() const noexcept
    {
        return errorCode == qtiva::ipc::playback::Error::None;
    }
};

/// GUI thread only!
TargetResolution resolveGestureTarget(QObject *object,
                                      std::optional<QPoint> explicitLocal = std::nullopt) noexcept;

// ============================================================================
// Window projection
// ============================================================================

struct WindowProjection {
    QWindow *window = nullptr;
    QPoint pos;
    qtiva::ipc::playback::Error errorCode = qtiva::ipc::playback::Error::None;
    QString diagnostic;

    bool ok() const noexcept
    {
        return errorCode == qtiva::ipc::playback::Error::None;
    }
};

/// Projects a resolved target into a (QWindow*, window-local QPoint) pair.
/// Needed by touch gestures: QTest::touchEvent only accepts QWindow*.
///
/// GUI thread only!
WindowProjection projectToWindow(const ResolvedTarget &target) noexcept;
} // namespace qtiva::agent::playback::gestures
