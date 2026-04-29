#pragma once

#include <QMetaObject>
#include <QMouseEvent>
#include <QPoint>
#include <QPointF>
#include <QTouchEvent>
#include <QtGlobal>
#include <QRegularExpression>
#include <QtTest/QTest>

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QPointingDevice>
#else
#include <QTouchDevice>
#endif

namespace qtiva::agent::utils {
inline QString correctedClassName(const QObject *obj) noexcept
{
    if (obj == nullptr) {
        return {};
    }
    static const QRegularExpression s_qmlRegex = QRegularExpression(QStringLiteral(
        "(?<=.)(_(QMLTYPE|QML)_\\d+)|(_QMLTYPE_\\d+_QML_\\d+)|(_QML_\\d+_QMLTYPE_\\d+)$"));
    return QString::fromUtf8(obj->metaObject()->className()).remove(s_qmlRegex);
}

// ============================================================================
// Qt5/Qt6 compatibility helpers for event positions
// ============================================================================

inline QPointF mouseGlobalPosF(const QMouseEvent *e) noexcept
{
    if (e == nullptr) {
        return {};
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return e->globalPosition();
#else
    return QPointF(e->globalPos());
#endif
}

inline QPoint mouseGlobalPos(const QMouseEvent *e) noexcept
{
    return mouseGlobalPosF(e).toPoint();
}

inline QPointF mouseLocalPosF(const QMouseEvent *e) noexcept
{
    if (e == nullptr) {
        return {};
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return e->position();
#else
    return e->localPos();
#endif
}

inline QPoint mouseLocalPos(const QMouseEvent *e) noexcept
{
    return mouseLocalPosF(e).toPoint();
}

// First touch point's global screen position. Used as the "anchor" of a
// multi-touch gesture for hit-testing and dedup - verification cares only
// about the initial touch, not the whole multi-touch set.
inline QPointF firstTouchGlobalPosF(const QTouchEvent *e) noexcept
{
    if (e == nullptr) {
        return {};
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const auto &points = e->points();
    return points.isEmpty() ? QPointF{} : points.first().globalPosition();
#else
    const auto &points = e->touchPoints();
    return points.isEmpty() ? QPointF{} : points.first().screenPos();
#endif
}

inline QPoint firstTouchGlobalPos(const QTouchEvent *e) noexcept
{
    return firstTouchGlobalPosF(e).toPoint();
}

// ============================================================================
// Qt5/Qt6 compatibility for Touch device
// ============================================================================

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
using PlaybackTouchDevice = QPointingDevice;
#else
using PlaybackTouchDevice = QTouchDevice;
#endif
inline PlaybackTouchDevice *playbackTouchDevice() noexcept
{
    // Lazily creates (on first call) a single shared touch device for synthetic touch events
    static PlaybackTouchDevice *device = [] {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        return QTest::createTouchDevice(QInputDevice::DeviceType::TouchScreen);
#else
        return QTest::createTouchDevice(QTouchDevice::TouchScreen);
#endif
    }();
    return device;
}

// ============================================================================
// Meta-object helpers
// ============================================================================

inline bool classNameEquals(const QMetaObject *meta, const char *className) noexcept
{
    return qstrcmp(meta->className(), className) == 0;
}

inline bool classNameEquals(const QMetaObject *meta, QLatin1String className) noexcept
{
    return className == meta->className();
}

template <typename ClassName>
inline bool metaObjectInherits(const QMetaObject *meta, ClassName className) noexcept
{
    while (meta != nullptr) {
        if (classNameEquals(meta, className)) {
            return true;
        }
        meta = meta->superClass();
    }
    return false;
}
} // namespace qtiva::agent::utils
