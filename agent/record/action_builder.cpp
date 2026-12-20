#include "action_builder.hpp"

#include <QEvent>
#include <QJsonArray>
#include <QJsonValue>
#include <QLatin1String>
#include <QMouseEvent>
#include <QObject>
#include <QPoint>

#include "analyzer_utils.hpp"
#include "common/ipc_protocol.hpp"
#include "utils/object_path.hpp"
#include "utils/qt_compat.hpp"

namespace {
QJsonObject makeShell(const QString &actionName, const QString &targetPath) noexcept
{
    using namespace qtiva::ipc;
    QJsonObject msg;
    msg.insert(QLatin1String(key::kAction), actionName);
    msg.insert(QLatin1String(key::kTargetPath), targetPath);
    msg.insert(QLatin1String(key::kParams), QJsonObject{});
    return msg;
}

QJsonObject makeShell(const QString &actionName, const QObject *target) noexcept
{
    return makeShell(actionName, qtiva::agent::utils::objectPath(target));
}

void setParam(QJsonObject &action, QLatin1String name, const QJsonValue &value) noexcept
{
    using namespace qtiva::ipc;
    auto params = action.value(QLatin1String(key::kParams)).toObject();
    params.insert(name, value);
    action.insert(QLatin1String(key::kParams), params);
}

QString pathOr(const QObject *obj, const QString &override_) noexcept
{
    return override_.isEmpty() ? qtiva::agent::utils::objectPath(obj) : override_;
}

bool isDblClick(const QEvent *event) noexcept
{
    return event != nullptr && event->type() == QEvent::MouseButtonDblClick;
}

// The column goes apart only for a tree, and only when it is not the first
void setPosition(QJsonObject &action, const qtiva::agent::record::ViewPosition &position) noexcept
{
    setParam(action, QLatin1String("indexPath"), position.path);
    if (position.column != 0) {
        setParam(action, QLatin1String("column"), position.column);
    }
}

// Written only when a modifier is held, so a plain click keeps its short form
void setModifiers(QJsonObject &action, Qt::KeyboardModifiers modifiers) noexcept
{
    const auto names = qtiva::agent::record::utils::modifiersToString(modifiers);
    if (!names.isEmpty()) {
        setParam(action, QLatin1String("modifiers"), names);
    }
}

Qt::KeyboardModifiers mouseModifiers(const QEvent *event) noexcept
{
    if (event == nullptr) {
        return Qt::NoModifier;
    }
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick:
        return static_cast<const QMouseEvent *>(event)->modifiers();
    default:
        return Qt::NoModifier;
    }
}
} // namespace

namespace qtiva::agent::record::builder {

// ---------------------------------------------------------------------------
// Mouse / touch
// ---------------------------------------------------------------------------

QJsonObject mouseClick(const QObject *target, const QMouseEvent *event,
                       const QString &targetPathOverride) noexcept
{
    auto action = makeShell(isDblClick(event) ? QStringLiteral("mouseDblClick")
                                              : QStringLiteral("mouseClick"),
                            pathOr(target, targetPathOverride));

    QPoint local;
    if (auto *w = qobject_cast<const QWidget *>(target)) {
        local = w->mapFromGlobal(agent::utils::mouseGlobalPos(event));
    }
    else if (auto *i = qobject_cast<const QQuickItem *>(target)) {
        local = i->mapFromGlobal(agent::utils::mouseGlobalPosF(event)).toPoint();
    }
    else {
        local = agent::utils::mouseLocalPos(event);
    }

    setParam(action, QLatin1String("button"), utils::mouseButtonToString(event->button()));
    setParam(action, QLatin1String("x"), local.x());
    setParam(action, QLatin1String("y"), local.y());
    setModifiers(action, event->modifiers());
    return action;
}

QJsonObject touchClick(const QObject *target, const QMouseEvent *synthesized,
                       const QString &targetPathOverride) noexcept
{
    auto action = makeShell(isDblClick(synthesized) ? QStringLiteral("touchDblClick")
                                                    : QStringLiteral("touchClick"),
                            pathOr(target, targetPathOverride));

    QPoint local;
    if (auto *w = qobject_cast<const QWidget *>(target)) {
        local = w->mapFromGlobal(agent::utils::mouseGlobalPos(synthesized));
    }
    else if (auto *i = qobject_cast<const QQuickItem *>(target)) {
        local = i->mapFromGlobal(agent::utils::mouseGlobalPosF(synthesized)).toPoint();
    }
    else {
        local = agent::utils::mouseLocalPos(synthesized);
    }
    setParam(action, QLatin1String("x"), local.x());
    setParam(action, QLatin1String("y"), local.y());
    return action;
}

QJsonObject clickOutside(const QObject *popup, Qt::MouseButton button) noexcept
{
    auto action = makeShell(QStringLiteral("clickOutside"), popup);
    setParam(action, QLatin1String("button"), utils::mouseButtonToString(button));
    return action;
}

// ---------------------------------------------------------------------------
// Buttons
// ---------------------------------------------------------------------------

QJsonObject buttonClick(const QObject *target, const QEvent *event, bool isReleaseInside,
                        const QString &buttonText) noexcept
{
    QString name;
    if (!isReleaseInside) {
        name = QStringLiteral("buttonPress");
    }
    else if (isDblClick(event)) {
        name = QStringLiteral("buttonDblClick");
    }
    else {
        name = QStringLiteral("buttonClick");
    }

    auto action = makeShell(name, target);
    setModifiers(action, mouseModifiers(event));
    if (!buttonText.isEmpty()) {
        markHint(action, buttonText);
    }
    return action;
}

QJsonObject mouseAreaClick(const QObject *target, const QEvent *event,
                           bool isReleaseInside) noexcept
{
    QString name;
    if (!isReleaseInside) {
        name = QStringLiteral("mouseAreaPress");
    }
    else if (isDblClick(event)) {
        name = QStringLiteral("mouseAreaDblClick");
    }
    else {
        name = QStringLiteral("mouseAreaClick");
    }
    auto action = makeShell(name, target);
    setModifiers(action, mouseModifiers(event));
    return action;
}

QJsonObject checkButton(const QObject *target, bool isChecked, const QString &buttonText) noexcept
{
    auto action = makeShell(QStringLiteral("checkButton"), target);
    setParam(action, QLatin1String("checked"), isChecked);
    if (!buttonText.isEmpty()) {
        markHint(action, buttonText);
    }
    return action;
}

QJsonObject checkButton(const QObject *target, Qt::CheckState state,
                        const QString &buttonText) noexcept
{
    auto action = makeShell(QStringLiteral("checkButton"), target);
    QLatin1String name;
    switch (state) {
    case Qt::Unchecked:
        name = QLatin1String("Unchecked");
        break;
    case Qt::PartiallyChecked:
        name = QLatin1String("PartiallyChecked");
        break;
    case Qt::Checked:
        name = QLatin1String("Checked");
        break;
    }
    setParam(action, QLatin1String("check_state"), QString(name));
    if (!buttonText.isEmpty()) {
        markHint(action, buttonText);
    }
    return action;
}

// ---------------------------------------------------------------------------
// Selection / list-like
// ---------------------------------------------------------------------------

QJsonObject selectItem(const QObject *target, int index, const QString &text) noexcept
{
    auto action = makeShell(QStringLiteral("selectItem"), target);
    setParam(action, QLatin1String("index"), index);
    if (!text.isEmpty()) {
        setParam(action, QLatin1String("text"), text);
    }
    return action;
}

QJsonObject selectTabItem(const QObject *target, int index, const QString &text) noexcept
{
    auto action = makeShell(QStringLiteral("selectTabItem"), target);
    setParam(action, QLatin1String("index"), index);
    if (!text.isEmpty()) {
        setParam(action, QLatin1String("text"), text);
    }
    return action;
}

QJsonObject selectViewItem(const QObject *target, int index) noexcept
{
    auto action = makeShell(QStringLiteral("selectViewItem"), target);
    setParam(action, QLatin1String("index"), index);
    return action;
}

// ---------------------------------------------------------------------------
// Delegates / trees
// ---------------------------------------------------------------------------

QJsonObject delegateClick(const QObject *target, const ViewPosition &position, bool isDouble,
                          const QString &text) noexcept
{
    auto action = makeShell(
        isDouble ? QStringLiteral("delegateDblClick") : QStringLiteral("delegateClick"), target);
    setPosition(action, position);
    if (!text.isEmpty()) {
        setParam(action, QLatin1String("text"), text);
    }
    return action;
}

QJsonObject expandDelegate(const QObject *target, const ViewPosition &position,
                           const QString &text) noexcept
{
    auto action = makeShell(QStringLiteral("expandDelegate"), target);
    setPosition(action, position);
    if (!text.isEmpty()) {
        setParam(action, QLatin1String("text"), text);
    }
    return action;
}

QJsonObject collapseDelegate(const QObject *target, const ViewPosition &position,
                             const QString &text) noexcept
{
    auto action = makeShell(QStringLiteral("collapseDelegate"), target);
    setPosition(action, position);
    if (!text.isEmpty()) {
        setParam(action, QLatin1String("text"), text);
    }
    return action;
}

QJsonObject undoCommand(const QObject *target, int index, const QString &text) noexcept
{
    auto action = makeShell(QStringLiteral("undoCommand"), target);
    setParam(action, QLatin1String("index"), index);
    if (!text.isEmpty()) {
        setParam(action, QLatin1String("text"), text);
    }
    return action;
}

QJsonObject setSelection(const QObject *target, const QJsonArray &ranges,
                         const std::optional<ViewPosition> &current) noexcept
{
    auto action = makeShell(QStringLiteral("setSelection"), target);
    setParam(action, QLatin1String("cells"), ranges);
    if (current.has_value()) {
        setPosition(action, *current);
    }
    return action;
}

QJsonObject clearSelection(const QObject *target) noexcept
{
    return makeShell(QStringLiteral("clearSelection"), target);
}

// ---------------------------------------------------------------------------
// Values
// ---------------------------------------------------------------------------

QJsonObject setValueInt(const QObject *target, qint64 value) noexcept
{
    auto action = makeShell(QStringLiteral("setValue"), target);
    setParam(action, QLatin1String("value"), value);
    return action;
}

QJsonObject setValueDouble(const QObject *target, double value) noexcept
{
    auto action = makeShell(QStringLiteral("setValue"), target);
    setParam(action, QLatin1String("value"), value);
    return action;
}

QJsonObject setValueString(const QObject *target, const QString &value) noexcept
{
    auto action = makeShell(QStringLiteral("setValue"), target);
    setParam(action, QLatin1String("value"), value);
    return action;
}

QJsonObject setValueRange(const QObject *target, double first, double second) noexcept
{
    auto action = makeShell(QStringLiteral("setValue"), target);
    setParam(action, QLatin1String("value"), first);
    setParam(action, QLatin1String("secondValue"), second);
    return action;
}

QJsonObject changeValue(const QObject *target, common::ChangeType type) noexcept
{
    auto action = makeShell(QStringLiteral("changeValue"), target);
    setParam(action, QLatin1String("type"), utils::changeTypeToString(type));
    return action;
}

// ---------------------------------------------------------------------------
// Text editing
// ---------------------------------------------------------------------------

QJsonObject setText(const QObject *target, const QString &text,
                    const std::optional<ViewPosition> &position) noexcept
{
    auto action = makeShell(QStringLiteral("setText"), target);
    setParam(action, QLatin1String("text"), text);
    if (position.has_value()) {
        setPosition(action, *position);
    }
    return action;
}

QJsonObject keyEvent(const QObject *target, const QString &keySequence,
                     const std::optional<ViewPosition> &position) noexcept
{
    auto action = makeShell(QStringLiteral("keyEvent"), target);
    setParam(action, QLatin1String("key"), keySequence);
    if (position.has_value()) {
        setPosition(action, *position);
    }
    return action;
}

// ---------------------------------------------------------------------------
// Menus
// ---------------------------------------------------------------------------

QJsonObject triggerAction(const QObject *action, const QString &text, bool isSeparator, bool isMenu,
                          std::optional<bool> checked) noexcept
{
    auto msg = makeShell(QStringLiteral("triggerAction"), action);
    if (!text.isEmpty()) {
        // setParam(msg, QLatin1String("text"), text.simplified());
        markHint(msg, text);
    }
    if (checked.has_value()) {
        setParam(msg, QLatin1String("checked"), *checked);
    }
    if (isSeparator || isMenu) {
        markCommented(msg);
    }
    return msg;
}

// ---------------------------------------------------------------------------
// Windows
// ---------------------------------------------------------------------------

QJsonObject closeWindow(const QObject *target) noexcept
{
    return makeShell(QStringLiteral("closeWindow"), target);
}

QJsonObject closeDialog(const QObject *target) noexcept
{
    return makeShell(QStringLiteral("closeDialog"), target);
}

// ---------------------------------------------------------------------------
// Wheel
// ---------------------------------------------------------------------------

QJsonObject wheelEvent(const QObject *target, QPoint pixelDelta, QPoint angleDelta,
                       Qt::KeyboardModifiers modifiers) noexcept
{
    auto action = makeShell(QStringLiteral("wheelEvent"), target);
    setParam(action, QLatin1String("dx"), pixelDelta.x());
    setParam(action, QLatin1String("dy"), pixelDelta.y());
    if (!angleDelta.isNull()) {
        setParam(action, QLatin1String("angleDx"), angleDelta.x());
        setParam(action, QLatin1String("angleDy"), angleDelta.y());
    }
    setModifiers(action, modifiers);
    return action;
}

// ---------------------------------------------------------------------------
// Modifier
// ---------------------------------------------------------------------------

void markCommented(QJsonObject &action) noexcept
{
    using namespace qtiva::ipc;
    auto params = action.value(QLatin1String(key::kParams)).toObject();
    params.insert(QLatin1String(key::kCommented), true);
    action.insert(QLatin1String(key::kParams), params);
}

void markHint(QJsonObject &action, const QString &hint) noexcept
{
    using namespace qtiva::ipc;
    auto clearHint = hint.simplified();
    if (clearHint.isEmpty()) {
        return;
    }

    auto params = action.value(QLatin1String(key::kParams)).toObject();
    params.insert(QLatin1String(key::kTargetHint), std::move(clearHint));
    action.insert(QLatin1String(key::kParams), params);
}
} // namespace qtiva::agent::record::builder
