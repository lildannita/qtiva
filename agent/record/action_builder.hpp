#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QPoint>
#include <QString>
#include <Qt>
#include <optional>

#include "RecordTypes.hpp"
#include "common/change_type.hpp"

QT_BEGIN_NAMESPACE
class QEvent;
class QMouseEvent;
class QObject;
QT_END_NAMESPACE

namespace qtiva::agent::record::builder {
// ---------------------------------------------------------------------------
// Mouse / touch fallback
// ---------------------------------------------------------------------------
QJsonObject mouseClick(const QObject *target, const QMouseEvent *event,
                       const QString &targetPathOverride = QString()) noexcept;
QJsonObject touchClick(const QObject *target, const QMouseEvent *synthesized,
                       const QString &targetPathOverride = QString()) noexcept;
QJsonObject clickOutside(const QObject *popup, Qt::MouseButton button) noexcept;

// ---------------------------------------------------------------------------
// Buttons
// ---------------------------------------------------------------------------
QJsonObject buttonClick(const QObject *target, const QEvent *event, bool isReleaseInside,
                        const QString &buttonText) noexcept;
QJsonObject mouseAreaClick(const QObject *target, const QEvent *event,
                           bool isReleaseInside) noexcept;
QJsonObject checkButton(const QObject *target, bool isChecked, const QString &buttonText) noexcept;
QJsonObject checkButton(const QObject *target, Qt::CheckState state,
                        const QString &buttonText) noexcept;

// ---------------------------------------------------------------------------
// Selection / list-like
// ---------------------------------------------------------------------------
QJsonObject selectItem(const QObject *target, int index, const QString &text = QString()) noexcept;
QJsonObject selectTabItem(const QObject *target, int index,
                          const QString &text = QString()) noexcept;
QJsonObject selectViewItem(const QObject *target, int index) noexcept;

// ---------------------------------------------------------------------------
// Delegates / trees
// ---------------------------------------------------------------------------
QJsonObject delegateClick(const QObject *target, const ViewPosition &position, bool isDouble,
                          const QString &text = QString()) noexcept;
QJsonObject expandDelegate(const QObject *target, const ViewPosition &position,
                           const QString &text = QString()) noexcept;
QJsonObject collapseDelegate(const QObject *target, const ViewPosition &position,
                             const QString &text = QString()) noexcept;
QJsonObject undoCommand(const QObject *target, int index, const QString &text = QString()) noexcept;
QJsonObject setSelection(const QObject *target, const QJsonArray &ranges,
                         const std::optional<ViewPosition> &current) noexcept;
QJsonObject clearSelection(const QObject *target) noexcept;

// ---------------------------------------------------------------------------
// Values / scalars
// ---------------------------------------------------------------------------
QJsonObject setValueInt(const QObject *target, qint64 value) noexcept;
QJsonObject setValueDouble(const QObject *target, double value) noexcept;
QJsonObject setValueString(const QObject *target, const QString &value) noexcept;
QJsonObject setValueRange(const QObject *target, double first, double second) noexcept;
QJsonObject changeValue(const QObject *target, common::ChangeType type) noexcept;

// ---------------------------------------------------------------------------
// Text editing
// ---------------------------------------------------------------------------
QJsonObject setText(const QObject *target, const QString &text,
                    const std::optional<ViewPosition> &position = std::nullopt) noexcept;
/// With a position the target is an item view and the key went to the editor
/// of that cell
QJsonObject keyEvent(const QObject *target, const QString &keySequence,
                     const std::optional<ViewPosition> &position = std::nullopt) noexcept;

// ---------------------------------------------------------------------------
// Menus / actions
// ---------------------------------------------------------------------------
QJsonObject triggerAction(const QObject *action, const QString &text, bool isSeparator, bool isMenu,
                          std::optional<bool> checked) noexcept;

// ---------------------------------------------------------------------------
// Windows
// ---------------------------------------------------------------------------
QJsonObject closeWindow(const QObject *target) noexcept;
QJsonObject closeDialog(const QObject *target) noexcept;

// ---------------------------------------------------------------------------
// Wheel
// ---------------------------------------------------------------------------
QJsonObject wheelEvent(const QObject *target, QPoint pixelDelta, QPoint angleDelta,
                       Qt::KeyboardModifiers modifiers) noexcept;

// ---------------------------------------------------------------------------
// Modifier
// ---------------------------------------------------------------------------
void markCommented(QJsonObject &action) noexcept;
void markHint(QJsonObject &action, const QString &hint) noexcept;
} // namespace qtiva::agent::record::builder
