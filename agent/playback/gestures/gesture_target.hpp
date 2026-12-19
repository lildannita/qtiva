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
class QQuickItem;
QT_END_NAMESPACE

namespace qtiva::agent::playback::gestures {
// ============================================================================
// Target resolution
// ============================================================================

/// Common identification info shared by mouse / touch / keyboard gestures.
/// One of two shapes after a successful resolve:
///
///  - Widget mode (isWidget == true): widget points to the target QWidget.
///  - Quick mode (isWidget == false): quickItem points to the target
///    QQuickItem and window points to its enclosing QWindow.
///
/// Pointers held as QPointer to survive AUT-side destruction races between
/// resolution and the actual gesture call.
struct ResolvedTargetBase {
    QPointer<QObject> object;
    bool isWidget = false;
    QPointer<QWidget> widget;
    QPointer<QQuickItem> quickItem;
    QPointer<QWindow> window;

    bool isWidgetValid() const noexcept;
    bool isWindowValid() const noexcept;
};
/// Mouse / touch resolved target: adds the hit-test geometry the gesture needs.
///  - Widget mode: localPos is widget-local.
///  - Quick mode: localPos has ALREADY been mapped from item-local to window-local.
struct ResolvedTarget : ResolvedTargetBase {
    QPoint localPos;
    QSize size;
};
/// Keyboard resolved target.
struct ResolvedKbdTarget : ResolvedTargetBase {};

struct TargetResolutionBase {
    qtiva::ipc::playback::Error errorCode = qtiva::ipc::playback::Error::None;
    QString objectClass; // only for UnsupportedObject (names the class we couldn't handle)
    QString diagnostic; // for InternalError or other shapes with no structured field
    // The target is shown, but the point to act on is not in the visible part of it (yet)
    bool outOfSight = false;

    bool ok() const noexcept
    {
        return errorCode == qtiva::ipc::playback::Error::None;
    }
};
struct TargetResolution : TargetResolutionBase {
    ResolvedTarget target;
};
struct KbdTargetResolution : TargetResolutionBase {
    ResolvedKbdTarget target;
};

/// Mouse / touch resolver.
/// GUI thread only!
TargetResolution resolveGestureTarget(QObject *object,
                                      std::optional<QPoint> explicitLocal = std::nullopt) noexcept;
/// Keyboard resolver.
/// GUI thread only!
KbdTargetResolution resolveKbdTarget(QObject *object) noexcept;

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
