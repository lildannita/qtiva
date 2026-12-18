#include "QuickAnalyzer.hpp"

#include <QEvent>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLocale>
#include <QModelIndex>
#include <QMouseEvent>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>

#include <optional>
#include <utility>

#include "action_builder.hpp"
#include "analyzer_utils.hpp"
#include "utils/qt_compat.hpp"
#include "utils/table_view_cells.hpp"
#include "common/change_type.hpp"

namespace {
constexpr int kPostReleaseTimeoutMs = 500;
using namespace qtiva::agent::utils;
using namespace qtiva::agent::record;

// ===========================================================================
// Mouse filters (release-time)
// ===========================================================================

FilterResult qButtonsFilter(const QQuickItem *item, const QMouseEvent *event) noexcept
{
    if (!utils::mouseEventCanBeFiltered(item, event)) {
        return {};
    }

    static const std::vector<QuickClass> ordered = {
        QuickClass::MouseArea, QuickClass::TabButton,   QuickClass::RadioButton,
        QuickClass::CheckBox,  QuickClass::Switch,      QuickClass::MenuBarItem,
        QuickClass::MenuItem,  QuickClass::DelayButton,
        QuickClass::Button, // must stay last
    };

    QuickClass cls = QuickClass::None;
    const QQuickItem *cur = nullptr;
    for (auto c : ordered) {
        cur = utils::searchSpecificComponent(item, quickMetaMap().at(c));
        if (cur != nullptr) {
            cls = c;
            break;
        }
    }
    if (cls == QuickClass::None) {
        return {};
    }

    const auto rect = cur->boundingRect();
    const auto local = cur->mapFromGlobal(mouseGlobalPosF(event));
    const auto rectContains = rect.contains(local);

    if (cls == QuickClass::MouseArea) {
        return FilterResult(builder::mouseAreaClick(cur, event, rectContains));
    }

    // RadioButton/TabButton: always "checked" on press, so skip checkable path. DelayButton
    // gets checked by the hold that activates it: a hold, not a check.
    const auto isCheckable = (cls != QuickClass::RadioButton && cls != QuickClass::TabButton
                              && cls != QuickClass::DelayButton)
                                 ? utils::fromVariant<bool>(QQmlProperty::read(cur, "checkable"))
                                 : false;
    const auto incomingChecked = !utils::fromVariant<bool>(QQmlProperty::read(cur, "checked"));
    const auto text = utils::fromVariant<QString>(QQmlProperty::read(cur, "text"));

    if (rectContains && cls == QuickClass::CheckBox
        && utils::fromVariant<bool>(QQmlProperty::read(cur, "tristate"))) {
        // Same cycle as in QCheckBox, the state has not yet changed at release time
        const auto state = utils::fromVariant<int>(QQmlProperty::read(cur, "checkState"));
        return FilterResult(
            builder::checkButton(cur, static_cast<Qt::CheckState>((state + 1) % 3), text));
    }
    if (rectContains && isCheckable) {
        return FilterResult(builder::checkButton(cur, incomingChecked, text));
    }
    return FilterResult(builder::buttonClick(cur, event, rectContains, text));
}

FilterResult qSliderFilter(const QQuickItem *item, const QMouseEvent *event,
                           const ExtraInfoForDelayed &) noexcept
{
    if (!utils::mouseEventCanBeFiltered(item, event)) {
        return {};
    }
    const QQuickItem *found = nullptr;
    for (auto c : processedQuickSliders()) {
        if (c == QuickClass::RangeSlider) {
            continue;
        }
        found = utils::searchSpecificComponent(item, quickMetaMap().at(c));
        if (found != nullptr) {
            break;
        }
    }
    if (found == nullptr) {
        return {};
    }
    return FilterResult(builder::setValueDouble(
        found, utils::fromVariant<double>(QQmlProperty::read(found, "value"))));
}

FilterResult qRangeSliderFilter(const QQuickItem *item, const QMouseEvent *event,
                                const ExtraInfoForDelayed &) noexcept
{
    if (!utils::mouseEventCanBeFiltered(item, event)) {
        return {};
    }
    item = utils::searchSpecificComponent(item, quickMetaMap().at(QuickClass::RangeSlider));
    if (item == nullptr) {
        return {};
    }
    const auto first = utils::fromVariant<double>(QQmlProperty::read(item, "first.value"));
    const auto second = utils::fromVariant<double>(QQmlProperty::read(item, "second.value"));
    return FilterResult(builder::setValueRange(item, first, second));
}

FilterResult qScrollBarFilter(const QQuickItem *item, const QMouseEvent *event) noexcept
{
    if (!utils::mouseEventCanBeFiltered(item, event)) {
        return {};
    }
    item = utils::searchSpecificComponent(item, quickMetaMap().at(QuickClass::ScrollBar));
    if (item == nullptr) {
        return {};
    }
    return FilterResult(builder::setValueDouble(
        item, utils::fromVariant<double>(QQmlProperty::read(item, "position"))));
}

FilterResult qSpinBoxFilter(const QQuickItem *item, const QMouseEvent *event,
                            const ExtraInfoForDelayed &extra) noexcept
{
    if (!utils::mouseEventCanBeFiltered(item, event)) {
        return {};
    }
    item = utils::searchSpecificComponent(item, quickMetaMap().at(QuickClass::SpinBox));
    if (item == nullptr) {
        return {};
    }

    if (!extra.isContinuous) {
        // As QQuickSpinBox decides on release: by the indicator under the point. The hovered
        // properties follow hover events, which a platform may not send.
        const auto onIndicator = [item, event](const char *name) {
            const auto *indicator
                = QQmlProperty::read(item, QLatin1String(name)).value<QQuickItem *>();
            return indicator != nullptr && indicator->isEnabled()
                   && indicator->contains(indicator->mapFromGlobal(mouseGlobalPosF(event)));
        };
        const auto isDbl = event->type() == QEvent::MouseButtonDblClick;
        using namespace qtiva::common;
        if (onIndicator("up.indicator")) {
            return FilterResult(
                builder::changeValue(item, isDbl ? ChangeType::DblUp : ChangeType::Up));
        }
        if (onIndicator("down.indicator")) {
            return FilterResult(
                builder::changeValue(item, isDbl ? ChangeType::DblDown : ChangeType::Down));
        }
    }

    const auto value = utils::fromVariant<int>(QQmlProperty::read(item, "value"));
    const auto raw = QQmlProperty::read(item, "textFromValue");
    if (raw.canConvert<QJSValue>()) {
        auto jsVal = raw.value<QJSValue>();
        if (jsVal.isCallable()) {
            if (auto *engine = qmlEngine(item)) {
                auto jsLocale = engine->toScriptValue(QLocale::system());
                auto mapped = jsVal.call(QJSValueList() << value << jsLocale).toVariant();
                if (mapped.canConvert<double>()) {
                    return FilterResult(
                        builder::setValueDouble(item, utils::fromVariant<double>(mapped)));
                }
                if (mapped.canConvert<int>()) {
                    return FilterResult(
                        builder::setValueInt(item, utils::fromVariant<int>(mapped)));
                }
                if (mapped.canConvert<QString>()) {
                    return FilterResult(
                        builder::setValueString(item, utils::fromVariant<QString>(mapped)));
                }
            }
        }
    }
    return FilterResult(builder::setValueInt(item, value));
}

FilterResult qComboBoxContainerFilter(const QQuickItem *item, const QMouseEvent *event) noexcept
{
    if (!utils::mouseEventCanBeFiltered(item, event)) {
        return {};
    }
    item = utils::searchSpecificComponent(item, quickMetaMap().at(QuickClass::ComboBox));
    if (item == nullptr) {
        return {};
    }
    const auto rect = item->boundingRect();
    const auto local = item->mapFromGlobal(mouseGlobalPosF(event));
    if (!rect.contains(local)) {
        return {};
    }
    auto action = builder::mouseClick(item, event);
    builder::markCommented(action);
    return FilterResult(QStringLiteral("Looks like QComboBox container clicked"),
                        std::move(action));
}

FilterResult qComboBoxFilter(const QQuickItem *item, const QMouseEvent *event,
                             const ExtraInfoForDelayed &extra) noexcept
{
    if (!utils::mouseEventCanBeFiltered(item, event, /*shouldBePressEvent=*/true)) {
        return {};
    }
    item = utils::searchSpecificComponent(item, quickMetaMap().at(QuickClass::ComboBox));
    if (item == nullptr || !extra.changeIndex.has_value()) {
        return {};
    }
    const auto count = utils::fromVariant<int>(QQmlProperty::read(item, "count"));
    if (*extra.changeIndex < 0 || *extra.changeIndex >= count) {
        return {};
    }
    QString text;
    QMetaObject::invokeMethod(const_cast<QQuickItem *>(item), "textAt", Q_RETURN_ARG(QString, text),
                              Q_ARG(int, *extra.changeIndex));
    return FilterResult(builder::selectItem(item, *extra.changeIndex, text));
}

FilterResult qTumblerFilter(const QQuickItem *item, const QMouseEvent *event) noexcept
{
    if (!utils::mouseEventCanBeFiltered(item, event)) {
        return {};
    }
    item = utils::searchSpecificComponent(item, quickMetaMap().at(QuickClass::Tumbler));
    if (item == nullptr) {
        return {};
    }
    const auto idx = utils::fromVariant<int>(QQmlProperty::read(item, "currentIndex"));
    return FilterResult(builder::selectItem(item, idx));
}

// The click point in the coordinates of a Flickable's content, which
// indexAt() and cellAtPosition() take. The view's own coordinates differ
// from them as soon as it is scrolled.
QPointF contentPos(const QQuickItem *view, const QMouseEvent *event) noexcept
{
    const auto *content = view->property("contentItem").value<QQuickItem *>();
    Q_ASSERT_X(content != nullptr, "contentPos", "a Flickable without a contentItem");
    if (content == nullptr) {
        return view->mapFromGlobal(mouseGlobalPosF(event));
    }
    return content->mapFromGlobal(mouseGlobalPosF(event));
}

FilterResult qItemViewFilter(const QQuickItem *item, const QMouseEvent *event) noexcept
{
    if (!utils::mouseEventCanBeFiltered(item, event)) {
        return {};
    }
    item = utils::searchSpecificComponent(item, quickMetaMap().at(QuickClass::ItemView));
    if (item == nullptr) {
        return {};
    }
    // Swipes are recorded by qSwipeViewFilter
    if (utils::searchSpecificComponent(item, quickMetaMap().at(QuickClass::SwipeView)) != nullptr) {
        return {};
    }
    const auto local = contentPos(item, event);
    int index = -1;
    QMetaObject::invokeMethod(const_cast<QQuickItem *>(item), "indexAt", Q_RETURN_ARG(int, index),
                              Q_ARG(double, local.x()), Q_ARG(double, local.y()));
    if (index == -1) {
        return FilterResult(builder::mouseClick(item, event));
    }
    return FilterResult(builder::delegateClick(item, ViewPosition{ index },
                                               event->type() == QEvent::MouseButtonDblClick));
}

FilterResult qPathViewClickFilter(const QQuickItem *item, const QMouseEvent *event) noexcept
{
    if (!utils::mouseEventCanBeFiltered(item, event)) {
        return {};
    }
    item = utils::searchSpecificComponent(item, quickMetaMap().at(QuickClass::PathView));
    if (item == nullptr) {
        return {};
    }
    // The release of a drag comes before the view stops it: qPathViewFilter
    // records where the path stops, on movementEnded()
    if (utils::fromVariant<bool>(QQmlProperty::read(item, "moving"))) {
        return {};
    }
    const auto local = item->mapFromGlobal(mouseGlobalPosF(event));
    int index = -1;
    QMetaObject::invokeMethod(const_cast<QQuickItem *>(item), "indexAt", Q_RETURN_ARG(int, index),
                              Q_ARG(double, local.x()), Q_ARG(double, local.y()));
    if (index == -1) {
        return FilterResult(builder::mouseClick(item, event));
    }
    return FilterResult(builder::delegateClick(item, ViewPosition{ index },
                                               event->type() == QEvent::MouseButtonDblClick));
}

FilterResult qTableViewFilter(const QQuickItem *item, const QMouseEvent *event) noexcept
{
    if (!utils::mouseEventCanBeFiltered(item, event)) {
        return {};
    }
    item = utils::searchSpecificComponent(item, quickMetaMap().at(QuickClass::TableView));
    if (item == nullptr) {
        return {};
    }
    const auto local = contentPos(item, event);
    const auto cell = tableCellAtPosition(item, local).value_or(QPoint(-1, -1));
    if (cell.x() < 0 || cell.y() < 0) {
        return FilterResult(builder::mouseClick(item, event));
    }
    const auto isDouble = event->type() == QEvent::MouseButtonDblClick;
    if (isQuickTreeView(item)) {
        // A TreeView row is a row of the expanded tree, which moves as nodes
        // expand and collapse: the node is recorded by its path in the model
        const auto index = treeIndexAtCell(item, cell);
        if (!index.isValid()) {
            return FilterResult(builder::mouseClick(item, event));
        }
        const ViewPosition position{ utils::treeIndexPath(index, QModelIndex()), cell.x() };
        return FilterResult(builder::delegateClick(item, position, isDouble));
    }
    const ViewPosition position{ QJsonArray{ cell.y(), cell.x() } };
    return FilterResult(builder::delegateClick(item, position, isDouble));
}

// A node the TreeView expanded or collapsed on the click, see
// QuickAnalyzer::handleTreeExpanded()
FilterResult qTreeViewFilter(const QQuickItem *item, const QMouseEvent *event,
                             const ExtraInfoForDelayed &extra) noexcept
{
    if (!utils::mouseEventCanBeFiltered(item, event)) {
        return {};
    }
    if (!extra.changeType.has_value() || !extra.changeModelIndex.isValid()) {
        return {};
    }
    // A node expands as a whole row, its column does not matter
    const ViewPosition position{ utils::treeIndexPath(extra.changeModelIndex, QModelIndex()) };
    return FilterResult(*extra.changeType == ExtraInfoForDelayed::Expanded
                            ? builder::expandDelegate(item, position, QString())
                            : builder::collapseDelegate(item, position, QString()));
}

// The nearest Flickable above `item`, the view whose content it is
QQuickItem *flickableOf(QQuickItem *item) noexcept
{
    auto *found = item;
    while (found != nullptr && !found->inherits("QQuickFlickable")) {
        found = found->parentItem();
    }
    return found;
}

FilterResult qPathViewFilter(const QQuickItem *item, const QMouseEvent *event,
                             const ExtraInfoForDelayed &) noexcept
{
    if (!utils::mouseEventCanBeFiltered(item, event, /*shouldBePressEvent=*/true)) {
        return {};
    }
    item = utils::searchSpecificComponent(item, quickMetaMap().at(QuickClass::PathView));
    if (item == nullptr) {
        return {};
    }
    const auto idx = utils::fromVariant<int>(QQmlProperty::read(item, "currentIndex"));
    const auto count = utils::fromVariant<int>(QQmlProperty::read(item, "count"));
    if (idx < 0 || idx >= count) {
        return {};
    }
    return FilterResult(builder::selectViewItem(item, idx));
}

FilterResult qSwipeViewFilter(const QQuickItem *item, const QMouseEvent *event,
                              const ExtraInfoForDelayed &) noexcept
{
    if (!utils::mouseEventCanBeFiltered(item, event, /*shouldBePressEvent=*/true)) {
        return {};
    }
    item = utils::searchSpecificComponent(item, quickMetaMap().at(QuickClass::SwipeView));
    if (item == nullptr) {
        return {};
    }
    const auto idx = utils::fromVariant<int>(QQmlProperty::read(item, "currentIndex"));
    const auto count = utils::fromVariant<int>(QQmlProperty::read(item, "count"));
    if (idx < 0 || idx >= count) {
        return {};
    }
    return FilterResult(QStringLiteral("It's better to check the set SwipeView index"),
                        builder::selectViewItem(item, idx));
}

FilterResult qTextFocusFilter(const QQuickItem *item, const QMouseEvent *event) noexcept
{
    for (auto c : processedTextItems()) {
        if (auto *found = utils::searchSpecificComponent(item, quickMetaMap().at(c))) {
            QLatin1String name;
            switch (c) {
            case QuickClass::TextInput:
                name = QLatin1String("TextInput");
                break;
            case QuickClass::TextEdit:
                name = QLatin1String("TextEdit");
                break;
            default:
                name = QLatin1String("<unknown>");
                break;
            }
            auto action = builder::mouseClick(found, event);
            builder::markCommented(action);
            return FilterResult(QStringLiteral("Looks like focus click on %1").arg(QString(name)),
                                std::move(action));
        }
    }
    return {};
}

// ===========================================================================
// Text extraction from a Quick editor
// ===========================================================================

QString pullCurrentText(const QQuickItem *editor, QuickClass cls) noexcept
{
    switch (cls) {
    case QuickClass::TextInput:
    case QuickClass::TextEdit:
        return utils::fromVariant<QString>(QQmlProperty::read(editor, "text"));
    default:
        return {};
    }
}

// The QML item view whose cell holds a field, and the position of that cell.
// The edit delegate of a TableView is put into the delegate it edits, a
// field of a delegate is inside it: either way the walk up from the field
// reaches a delegate, a child of the view's contentItem. Empty for a field
// outside any view, or when its cell cannot be told.
std::optional<std::pair<const QQuickItem *, ViewPosition>>
fieldViewCell(const QQuickItem *field) noexcept
{
    const auto &listClass = quickMetaMap().at(QuickClass::ItemView).first;
    const auto &tableClass = quickMetaMap().at(QuickClass::TableView).first;
    for (const auto *delegate = field; delegate != nullptr; delegate = delegate->parentItem()) {
        const auto *content = delegate->parentItem();
        const auto *view = content != nullptr ? content->parentItem() : nullptr;
        if (view == nullptr) {
            return std::nullopt;
        }
        const auto isList = metaObjectInherits(view->metaObject(), listClass);
        const auto isTable = metaObjectInherits(view->metaObject(), tableClass);
        if ((!isList && !isTable)
            || view->property("contentItem").value<QQuickItem *>() != content) {
            continue;
        }
        // indexAt() and cellAtPosition() take the content coordinates
        const auto centre = delegate->mapToItem(content, delegate->boundingRect().center());
        if (isList) {
            int index = -1;
            QMetaObject::invokeMethod(const_cast<QQuickItem *>(view), "indexAt",
                                      Q_RETURN_ARG(int, index), Q_ARG(double, centre.x()),
                                      Q_ARG(double, centre.y()));
            if (index < 0) {
                return std::nullopt;
            }
            return std::make_pair(view, ViewPosition{ index });
        }
        const auto cell = tableCellAtPosition(view, centre).value_or(QPoint(-1, -1));
        if (cell.x() < 0 || cell.y() < 0) {
            return std::nullopt;
        }
        if (isQuickTreeView(view)) {
            const auto index = treeIndexAtCell(view, cell);
            if (!index.isValid()) {
                return std::nullopt;
            }
            return std::make_pair(
                view, ViewPosition{ utils::treeIndexPath(index, QModelIndex()), cell.x() });
        }
        return std::make_pair(view, ViewPosition{ QJsonArray{ cell.y(), cell.x() } });
    }
    return std::nullopt;
}

// The target of an action on a field. A field in a cell, a TableView edit
// delegate among them, goes by the view and the cell: the view makes its
// delegates anew or reuses them for other cells, so a path to the field
// finds no field or another cell's. Inner text inputs of
// QQuickSpinBox/QQuickComboBox retarget to the enclosing component (setting
// text on contentItem breaks those widgets); the cell goes first, as those
// can be edit delegates too.
std::pair<const QObject *, std::optional<ViewPosition>>
fieldTarget(const QQuickItem *field) noexcept
{
    if (const auto cell = fieldViewCell(field); cell.has_value()) {
        return { cell->first, cell->second };
    }
    const auto &comboExt = quickMetaMap().at(QuickClass::ExtComboBox);
    const auto &spinExt = quickMetaMap().at(QuickClass::ExtSpinBox);
    auto comboSearch = utils::searchSpecificComponentWithIteration(field, comboExt);
    auto spinSearch = utils::searchSpecificComponentWithIteration(field, spinExt);
    const auto useParent
        = (comboSearch.first != nullptr || spinSearch.first != nullptr)
          && (comboSearch.second == comboExt.second || spinSearch.second == spinExt.second);
    return { useParent ? field->parent() : qobject_cast<const QObject *>(field), std::nullopt };
}

// Build a setText action for an armed Quick editor
FilterResult buildArmedEditorSetText(const QQuickItem *editor, QuickClass cls) noexcept
{
    const auto target = fieldTarget(editor);
    return FilterResult(
        builder::setText(target.first, pullCurrentText(editor, cls), target.second));
}

// A key that does not edit the text of a field but ends or leaves the
// editing: it is recorded as itself, after the text typed so far. A
// multi-line field takes Enter and Tab as text.
// TODO: a TextEdit may move the focus on Tab; check when it does.
bool isLeavingKey(const QKeyEvent *event, QuickClass cls) noexcept
{
    const auto isMultiLine = cls == QuickClass::TextEdit;
    const auto modifiers = event->modifiers() & ~Qt::KeypadModifier;
    switch (event->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        // A line break the platform types with a modifier stays text:
        // Shift+Enter, and Meta+Enter on macOS
        if (isMultiLine && event->matches(QKeySequence::InsertLineSeparator)) {
            return false;
        }
        // With Ctrl, Alt or Meta otherwise it is no text even in a multi-line
        // field: an application takes it as a command, "send" for one
        if ((modifiers & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) != 0) {
            return true;
        }
        return modifiers == Qt::NoModifier && !isMultiLine;
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
        return (modifiers & ~Qt::ShiftModifier) == Qt::NoModifier && !isMultiLine;
    case Qt::Key_Escape:
        return modifiers == Qt::NoModifier;
    default:
        return false;
    }
}
} // anonymous namespace

namespace qtiva::agent::record {
QuickAnalyzer::QuickAnalyzer(QObject *parent) noexcept
    : QObject(parent)
{
    mouseFilters_ = {
        qScrollBarFilter, qComboBoxContainerFilter, qTumblerFilter,
        qButtonsFilter, // must stay in this position
        qItemViewFilter,  qPathViewClickFilter,     qTableViewFilter, qTextFocusFilter,
    };

    signalFilters_ = {
        { QuickClass::Slider, qSliderFilter },     { QuickClass::RangeSlider, qRangeSliderFilter },
        { QuickClass::Dial, qSliderFilter },       { QuickClass::SpinBox, qSpinBoxFilter },
        { QuickClass::ComboBox, qComboBoxFilter }, { QuickClass::PathView, qPathViewFilter },
        { QuickClass::TreeView, qTreeViewFilter }, { QuickClass::SwipeView, qSwipeViewFilter },
    };

    postRelease_.timer.setSingleShot(true);
    postRelease_.timer.setInterval(kPostReleaseTimeoutMs);
    connect(&postRelease_.timer, &QTimer::timeout, this, &QuickAnalyzer::handlePostReleaseTimeout);

    keyWatchDog_ = new KeyWatchDog(this);
    connect(keyWatchDog_, &KeyWatchDog::flushRequested, this, &QuickAnalyzer::flushPendingText);
}

void QuickAnalyzer::setMousePressFilter(QObject *obj, const QEvent *event) noexcept
{
    auto *item = qobject_cast<QQuickItem *>(obj);
    auto *mouseEvent = static_cast<const QMouseEvent *>(event);
    if (mouseEvent == nullptr || item == nullptr) {
        return;
    }
    if (delayed_.isClobberingDblClick(item, mouseEvent)) {
        return;
    }

    delayed_.clear();
    if (postRelease_.isInitialized() && !postRelease_.needsTimer) {
        postRelease_.clear();
    }

    PressKind pressKind = PressKind::Default;
    QuickClass found = QuickClass::None;
    std::vector<QMetaObject::Connection> connections;

    const QQuickItem *slider = nullptr;
    for (auto c : processedQuickSliders()) {
        slider = utils::searchSpecificComponent(item, quickMetaMap().at(c));
        if (slider != nullptr) {
            found = c;
            break;
        }
    }

    switch (found) {
    case QuickClass::Slider:
    case QuickClass::Dial:
        connections.push_back(
            utils::connectObject(slider, SIGNAL(moved()), this, SLOT(processDelayedSignal())));
        break;
    case QuickClass::RangeSlider: {
        auto *first = QQmlProperty::read(slider, "first").value<QObject *>();
        auto *second = QQmlProperty::read(slider, "second").value<QObject *>();
        if (first != nullptr) {
            connections.push_back(
                utils::connectObject(first, SIGNAL(moved()), this, SLOT(processDelayedSignal())));
        }
        if (second != nullptr) {
            connections.push_back(
                utils::connectObject(second, SIGNAL(moved()), this, SLOT(processDelayedSignal())));
        }
        break;
    }
    case QuickClass::None:
        if (utils::searchSpecificComponent(item, quickMetaMap().at(QuickClass::SpinBox))) {
            // QQuickSpinBox signals arrive off-phase - use fake delay
            found = QuickClass::SpinBox;
            pressKind = PressKind::Fake;
        }
        else if (auto *combo
                 = utils::searchSpecificComponent(item, quickMetaMap().at(QuickClass::ComboBox))) {
            found = QuickClass::ComboBox;
            pressKind = PressKind::PostReleaseWithTimer;
            connections.push_back(utils::connectObject(combo, SIGNAL(activated(int)), this,
                                                       SLOT(handlePostReleaseIntArg(int))));
        }
        else if (auto *path
                 = utils::searchSpecificComponent(item, quickMetaMap().at(QuickClass::PathView))) {
            found = QuickClass::PathView;
            pressKind = PressKind::PostReleaseWithoutTimer;
            connections.push_back(utils::connectObject(path, SIGNAL(movementEnded()), this,
                                                       SLOT(handlePostReleaseNoArgs())));
        }
        else if (auto *swipe
                 = utils::searchSpecificComponent(item, quickMetaMap().at(QuickClass::SwipeView))) {
            found = QuickClass::SwipeView;
            pressKind = PressKind::PostReleaseWithoutTimer;
            const auto *list = QQmlProperty::read(swipe, "contentItem").value<QQuickItem *>();
            connections.push_back(utils::connectObject(list, SIGNAL(movementEnded()), this,
                                                       SLOT(handlePostReleaseNoArgs())));
        }
        else if (auto *flickable = flickableOf(item);
                 flickable != nullptr && isQuickTreeView(flickable)) {
            // The TreeView gets the release: Qt 6 delivers it to no item of
            // a plain delegate, and ActionRecorder hands it to the view; on
            // Qt 5 the view grabs the mouse itself
            found = QuickClass::TreeView;
            item = flickable;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            const auto *expandedSignal = SIGNAL(expanded(int, int));
            const auto *collapsedSignal = SIGNAL(collapsed(int, bool));
#else
            // qttreeview
            const auto *expandedSignal = SIGNAL(expanded(int));
            const auto *collapsedSignal = SIGNAL(collapsed(int));
#endif
            connections.push_back(utils::connectObject(flickable, expandedSignal, this,
                                                       SLOT(handleTreeExpanded(int))));
            connections.push_back(utils::connectObject(flickable, collapsedSignal, this,
                                                       SLOT(handleTreeCollapsed(int))));
        }
        break;
    default:
        break;
    }

    if (found == QuickClass::None) {
        return;
    }

    switch (pressKind) {
    case PressKind::Default:
        if (utils::connectionsAreLive(connections)) {
            delayed_.initDelay(item, event, signalFilters_.at(found), connections);
        }
        break;
    case PressKind::Fake:
        delayed_.initFakeDelay(item, event, signalFilters_.at(found));
        break;
    case PressKind::PostReleaseWithTimer:
    case PressKind::PostReleaseWithoutTimer:
        if (utils::connectionsAreLive(connections)) {
            postRelease_.initPostRelease(item, event, signalFilters_.at(found), connections,
                                         pressKind == PressKind::PostReleaseWithTimer);
        }
        break;
    }
}

std::pair<FilterResult, bool> QuickAnalyzer::callMouseFilters(QObject *obj, const QEvent *event,
                                                              bool isContinuous) noexcept
{
    auto *item = qobject_cast<QQuickItem *>(obj);
    if (item == nullptr) {
        return { {}, false };
    }

    flushPendingText();

    auto *mouseEvent = static_cast<const QMouseEvent *>(event);
    if (mouseEvent == nullptr) {
        return { {}, false };
    }

    auto delayedResult = delayed_.callDelayed(item, mouseEvent, isContinuous);
    if (delayedResult.has_value() && !delayedResult->isEmpty()) {
        return { *delayedResult, false };
    }

    // The combo box records the pick itself, on activated()
    if (postRelease_.isInitialized()) {
        const auto *combo = utils::searchSpecificComponent(
            postRelease_.causedComponent, quickMetaMap().at(QuickClass::ExtComboBox));
        const auto *popup
            = combo != nullptr ? QQmlProperty::read(combo, "popup").value<QObject *>() : nullptr;
        const auto *content = popup != nullptr
                                  ? QQmlProperty::read(popup, "contentItem").value<QQuickItem *>()
                                  : nullptr;
        // A delegate of a view is a child of the contentItem of the view
        for (const auto *d = item; content != nullptr && d != nullptr; d = d->parentItem()) {
            const auto *parent = d->parentItem();
            const auto *view = parent != nullptr ? parent->parentItem() : nullptr;
            if (view != nullptr
                && agent::utils::metaObjectInherits(view->metaObject(),
                                                    quickMetaMap().at(QuickClass::ItemView).first)
                && QQmlProperty::read(view, "contentItem").value<QQuickItem *>() == parent) {
                if (view == content || content->isAncestorOf(view)) {
                    return { {}, true };
                }
                break;
            }
        }
    }

    for (auto &f : mouseFilters_) {
        auto result = f(item, mouseEvent);
        if (!result.isEmpty()) {
            // A click on a PathView: no movementEnded() follows it
            if (postRelease_.isInitialized()
                && utils::searchSpecificComponent(postRelease_.causedComponent,
                                                  quickMetaMap().at(QuickClass::PathView))
                       != nullptr) {
                postRelease_.clear();
            }
            return { result, false };
        }
    }

    // PostRelease pathway: decide whether to skip release (wait for signal),
    // emit a "useless" click, or fall through
    if (postRelease_.isInitialized()) {
        if (!postRelease_.needsTimer) {
            return { {}, true };
        }
        const auto clickInfo = utils::getClickInformation(
            item, mouseEvent, quickMetaMap().at(QuickClass::ItemDelegate));
        switch (clickInfo) {
        case utils::ClickInformation::ClickInsideComponent:
            if (!postRelease_.timerActive()) {
                postRelease_.startTimer();
                return { {}, true };
            }
            return { {}, false };
        case utils::ClickInformation::ClickOutsideComponent: {
            auto action = builder::mouseClick(item, mouseEvent);
            builder::markCommented(action);
            return { FilterResult(std::move(action)), false };
        }
        case utils::ClickInformation::ClickOnAnotherComponent: {
            if (utils::isObjectAncestor(postRelease_.causedComponent, item)) {
                auto action = builder::mouseClick(item, mouseEvent);
                builder::markCommented(action);
                return { FilterResult(std::move(action)), false };
            }
            postRelease_.clear();
            return { {}, false };
        }
        case utils::ClickInformation::None:
            break;
        }
    }

    return { {}, false };
}

std::optional<FilterResult> QuickAnalyzer::handleMouseEvent(QObject *obj, const QEvent *event,
                                                            bool isContinuous,
                                                            const QString &targetPath,
                                                            bool sourceIsTouch) noexcept
{
    auto [result, skip] = callMouseFilters(obj, event, isContinuous);

    if (skip) {
        return std::nullopt;
    }
    if (!result.isEmpty()) {
        return result;
    }

    auto *mouseEvent = static_cast<const QMouseEvent *>(event);
    if (mouseEvent == nullptr) {
        return std::nullopt;
    }

    // Fallback: build a click on a meaningful target. If the event reached
    // us as a QQuickWindow (empty QML area - Qt routes input to the window
    // first), fall back to its contentItem so we still get a placeholder
    // click on "background"
    QObject *target = obj;
    if (qobject_cast<QQuickItem *>(obj) == nullptr) {
        if (auto *win = qobject_cast<QQuickWindow *>(obj)) {
            target = win->contentItem();
            if (target == nullptr) {
                return std::nullopt;
            }
        }
        else {
            return std::nullopt;
        }
    }
    auto fallback = sourceIsTouch ? builder::touchClick(target, mouseEvent, targetPath)
                                  : builder::mouseClick(target, mouseEvent, targetPath);
    return FilterResult(std::move(fallback));
}

void QuickAnalyzer::handleKeyEvent(QObject *obj, const QEvent *event) noexcept
{
    auto *item = qobject_cast<const QQuickItem *>(obj);
    if (item == nullptr || event == nullptr) {
        return;
    }

    if (event->type() == QEvent::FocusAboutToChange && item == keyWatchDog_->armedEditor()) {
        flushPendingText();
    }

    if (event->type() != QEvent::KeyPress) {
        return;
    }
    // A bare modifier does not edit the field: arming it on Ctrl held for a
    // Ctrl+click elsewhere would record a setText of the unchanged text
    if (utils::isModifierOrLockKey(static_cast<const QKeyEvent *>(event)->key())) {
        return;
    }
    // If focus moved to a different editor, flush the previous one first
    if (keyWatchDog_->armedEditor() != item) {
        flushPendingText();
    }

    auto *keyEvent = static_cast<const QKeyEvent *>(event);
    const auto keySequence = utils::keyToString(keyEvent->key(), keyEvent->modifiers());
    for (auto cls : processedTextItems()) {
        if (auto *found = utils::searchSpecificComponent(item, quickMetaMap().at(cls))) {
            if (!isLeavingKey(keyEvent, cls) || keySequence.isEmpty()) {
                keyWatchDog_->armForQuickItem(found, cls, pullCurrentText(found, cls));
                return;
            }
            // The field is not armed again: its editingFinished on this key
            // would record the text once more. A TableView takes Enter from
            // its edit delegate and drops the delegate, which then has no
            // editingFinished at all: the text goes now.
            flushPendingText();
            const auto target = fieldTarget(found);
            emit keyResultReady(
                FilterResult(builder::keyEvent(target.first, keySequence, target.second)));
            return;
        }
    }

    if (keySequence.isEmpty()) {
        return;
    }
    emit keyResultReady(FilterResult(builder::keyEvent(item, keySequence)));
}

std::pair<const QObject *, std::optional<ViewPosition>>
QuickAnalyzer::keysTarget(const QQuickItem *focus) const noexcept
{
    // TODO: an item of a delegate that is no field goes by its path, which
    // the view's reuse of delegates breaks
    for (auto cls : processedTextItems()) {
        if (auto *found = utils::searchSpecificComponent(focus, quickMetaMap().at(cls))) {
            return fieldTarget(found);
        }
    }
    return { focus, std::nullopt };
}

void QuickAnalyzer::flushPendingText() noexcept
{
    if (!keyWatchDog_->isArmed()) {
        return;
    }
    auto *editor = qobject_cast<const QQuickItem *>(keyWatchDog_->armedEditor());
    if (editor == nullptr) {
        keyWatchDog_->disarm();
        return;
    }
    // Keys that left the text as it was (Ctrl+A, arrows) record nothing
    if (pullCurrentText(editor, keyWatchDog_->quickClass()) != keyWatchDog_->armedText()) {
        emit keyResultReady(buildArmedEditorSetText(editor, keyWatchDog_->quickClass()));
    }
    keyWatchDog_->disarm();
}

void QuickAnalyzer::processDelayedSignal() noexcept
{
    delayed_.processSignal();
}

void QuickAnalyzer::handleTreeExpanded(int row) noexcept
{
    // A Qt6 TreeView emits expanded() for a node without children too,
    // which stays as it was: that is no expansion
    auto *view = qobject_cast<QQuickItem *>(sender());
    Q_ASSERT_X(view != nullptr, "handleTreeExpanded", "a tree signal not from a TreeView");
    auto expanded = false;
    if (view != nullptr) {
        [[maybe_unused]] const auto called = QMetaObject::invokeMethod(
            view, "isExpanded", Q_RETURN_ARG(bool, expanded), Q_ARG(int, row));
        Q_ASSERT_X(called, "handleTreeExpanded", "a TreeView without isExpanded()");
    }
    if (!expanded) {
        return;
    }
    processTreeSignal(row, ExtraInfoForDelayed::Expanded);
}

void QuickAnalyzer::handleTreeCollapsed(int row) noexcept
{
    processTreeSignal(row, ExtraInfoForDelayed::Collapsed);
}

void QuickAnalyzer::processTreeSignal(int row, int changeType) noexcept
{
    // The row is a row of the view; the model index stays right as other
    // nodes expand and collapse later
    const auto *view = qobject_cast<const QQuickItem *>(sender());
    Q_ASSERT_X(view != nullptr, "processTreeSignal", "a tree signal not from a TreeView");
    delayed_.extra.changeModelIndex
        = view != nullptr ? treeIndexAtCell(view, QPoint(0, row)) : QModelIndex();
    delayed_.extra.changeType = changeType;
    delayed_.processSignal();
}

void QuickAnalyzer::callPostRelease(std::optional<QVariant> forExtra) noexcept
{
    auto result = postRelease_.callPostRelease(forExtra);
    if (result.has_value() && !result->isEmpty()) {
        emit postReleaseResultReady(*result);
    }
    postRelease_.clear();
}

void QuickAnalyzer::handlePostReleaseNoArgs() noexcept
{
    callPostRelease(std::nullopt);
}

void QuickAnalyzer::handlePostReleaseIntArg(int data) noexcept
{
    callPostRelease(QVariant::fromValue(data));
}

void QuickAnalyzer::handlePostReleaseTimeout() noexcept
{
    if (postRelease_.causedComponent != nullptr && postRelease_.causedEvent != nullptr) {
        emit postReleaseResultReady(FilterResult(
            builder::mouseClick(postRelease_.causedComponent, postRelease_.causedEvent.get())));
    }
    postRelease_.clear();
}

std::optional<FilterResult> QuickAnalyzer::handleCloseEvent(QObject *obj,
                                                            const QEvent *event) noexcept
{
    if (obj == nullptr || event == nullptr || event->type() != QEvent::Close) {
        return std::nullopt;
    }
    if (agent::utils::metaObjectInherits(obj->metaObject(),
                                         quickMetaMap().at(QuickClass::Dialog).first)) {
        return FilterResult(builder::closeDialog(obj));
    }
    if (agent::utils::metaObjectInherits(obj->metaObject(),
                                         quickMetaMap().at(QuickClass::Window).first)) {
        return FilterResult(builder::closeWindow(obj));
    }
    return std::nullopt;
}

std::vector<FilterResult> QuickAnalyzer::reset() noexcept
{
    std::vector<FilterResult> out;

    // post-release: if signal already fired or we can still synthesize a
    // fallback mouseClick from the stashed event, emit it
    if (postRelease_.isInitialized() && postRelease_.causedComponent != nullptr
        && postRelease_.causedEvent != nullptr) {
        out.push_back(FilterResult(
            builder::mouseClick(postRelease_.causedComponent, postRelease_.causedEvent.get())));
    }
    postRelease_.clear();

    delayed_.clear();

    if (keyWatchDog_ != nullptr && keyWatchDog_->isArmed()) {
        auto *editor = qobject_cast<const QQuickItem *>(keyWatchDog_->armedEditor());
        if (editor != nullptr
            && pullCurrentText(editor, keyWatchDog_->quickClass()) != keyWatchDog_->armedText()) {
            out.push_back(buildArmedEditorSetText(editor, keyWatchDog_->quickClass()));
        }
        keyWatchDog_->disarm();
    }

    return out;
}
} // namespace qtiva::agent::record
