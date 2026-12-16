#include "WidgetAnalyzer.hpp"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCalendarWidget>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QDial>
#include <QDialog>
#include <QEvent>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QJsonObject>
#include <QKeySequenceEdit>
#include <QLineEdit>
#include <QListView>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QRadioButton>
#include <QSpinBox>
#include <QStyle>
#include <QStyleOptionButton>
#include <QTabBar>
#include <QTableView>
#include <QTextEdit>
#include <QTreeView>
#include <QUndoStack>
#include <QUndoView>
#include <QWidget>

#include "action_builder.hpp"
#include "analyzer_utils.hpp"
#include "common/ipc_protocol.hpp"
#include "common/change_type.hpp"
#include "utils/object_path.hpp"
#include "utils/qt_compat.hpp"

namespace {
using namespace qtiva::agent::utils;
using namespace qtiva::agent::record;

// ===========================================================================
// Mouse filters (release-time)
// ===========================================================================

FilterResult qButtonsFilter(const QWidget *widget, const QMouseEvent *event) noexcept
{
    if (!utils::mouseEventCanBeFiltered(widget, event)) {
        return {};
    }

    // Process specific checkable subclasses first - their "clickable area"
    // differs from the generic button's bounding rect
    static const std::vector<WidgetClass> ordered = {
        WidgetClass::RadioButton,
        WidgetClass::CheckBox,
        WidgetClass::Button,
    };

    WidgetClass cls = WidgetClass::None;
    const QWidget *w = nullptr;
    for (auto c : ordered) {
        w = utils::searchSpecificComponent(widget, widgetMetaMap().at(c));
        if (w != nullptr) {
            cls = c;
            break;
        }
    }
    if (cls == WidgetClass::None) {
        return {};
    }

    auto *button = qobject_cast<const QAbstractButton *>(w);
    if (button == nullptr) {
        return {};
    }

    const auto localPos = button->mapFromGlobal(mouseGlobalPos(event));
    bool rectContains = false;
    if (cls == WidgetClass::CheckBox || cls == WidgetClass::RadioButton) {
        QStyleOptionButton opt;
        opt.initFrom(button);
        opt.text = button->text();
        opt.icon = button->icon();
        // Using QStyle::subElementRect with the appropriate sub-element
        // for QCheckBox/QRadioButton - this is the same rect that Qt's internal
        // hitButton() consults. For generic QPushButton the whole rect is the
        // hit-zone (hitButton default is rect().contains(pos)).
        const auto sub = (cls == WidgetClass::CheckBox) ? QStyle::SE_CheckBoxClickRect
                                                        : QStyle::SE_RadioButtonClickRect;
        rectContains = button->style()->subElementRect(sub, &opt, button).contains(localPos);
    }
    else {
        rectContains = button->rect().contains(localPos);
    }

    // Radio is always "checked" on activation, so treat it as non-checkable
    // for the purposes of checkButton action emission
    const auto isCheckable = (cls != WidgetClass::RadioButton) && button->isCheckable();
    // At release time the checked state has not yet flipped
    const bool incomingChecked = !button->isChecked();
    const auto text = button->text();

    auto *checkBox = qobject_cast<const QCheckBox *>(button);
    if (rectContains && checkBox != nullptr && checkBox->isTristate()) {
        // Tristate cycles Unchecked -> PartiallyChecked -> Checked, and the state
        // has not yet changed at release time
        const auto next = static_cast<Qt::CheckState>((checkBox->checkState() + 1) % 3);
        if (event->type() == QEvent::MouseButtonDblClick) {
            const auto afterNext = static_cast<Qt::CheckState>((next + 1) % 3);
            return FilterResult(builder::checkButton(button, next, text),
                                builder::checkButton(button, afterNext, text));
        }
        return FilterResult(builder::checkButton(button, next, text));
    }
    if (rectContains && isCheckable) {
        if (event->type() == QEvent::MouseButtonDblClick) {
            // DblClick on a checkable: emit both toggles to faithfully replay user intent
            return FilterResult(builder::checkButton(button, !incomingChecked, text),
                                builder::checkButton(button, incomingChecked, text));
        }
        return FilterResult(builder::checkButton(button, incomingChecked, text));
    }
    return FilterResult(builder::buttonClick(button, event, rectContains, text));
}

FilterResult qComboBoxFilter(const QWidget *widget, const QMouseEvent *event) noexcept
{
    if (!utils::mouseEventCanBeFiltered(widget, event)) {
        return {};
    }

    auto [w, iter] = utils::searchSpecificComponentWithIteration(
        widget, widgetMetaMap().at(WidgetClass::ComboBox));
    if (w == nullptr) {
        return {};
    }
    if (iter <= 2) {
        auto action = builder::mouseClick(w, event);
        builder::markCommented(action);
        return FilterResult(QStringLiteral("Looks like QComboBox container clicked"),
                            std::move(action));
    }

    auto *comboBox = qobject_cast<const QComboBox *>(w);
    if (comboBox == nullptr) {
        return {};
    }

    auto *view = comboBox->view();
    if (view == nullptr) {
        return {};
    }
    const auto localPos = view->mapFromGlobal(mouseGlobalPos(event));
    const auto hitIndex = view->indexAt(localPos);
    if (hitIndex.isValid()) {
        const int row = hitIndex.row();
        return FilterResult(builder::selectItem(comboBox, row, comboBox->itemText(row)));
    }

    auto action = builder::mouseClick(w, event);
    builder::markCommented(action);
    return FilterResult(QStringLiteral("Release event is outside of QComboBox, list stays open"),
                        action);
}

FilterResult qSliderFilter(const QWidget *widget, const QMouseEvent *event,
                           const ExtraInfoForDelayed &extra) noexcept
{
    if (!utils::mouseEventCanBeFiltered(widget, event)) {
        return {};
    }
    widget = utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::Slider));
    if (widget == nullptr) {
        return {};
    }
    if (!extra.changeType.has_value() || *extra.changeType == QAbstractSlider::SliderNoAction) {
        return {};
    }

    auto *slider = qobject_cast<const QAbstractSlider *>(widget);
    if (slider == nullptr) {
        return {};
    }
    if (qobject_cast<const QDial *>(widget) != nullptr) {
        return FilterResult(builder::setValueInt(slider, slider->value()));
    }

    using namespace qtiva::common;
    switch (*extra.changeType) {
    case QAbstractSlider::SliderSingleStepAdd:
        return FilterResult(builder::changeValue(slider, ChangeType::SingleStepAdd));
    case QAbstractSlider::SliderSingleStepSub:
        return FilterResult(builder::changeValue(slider, ChangeType::SingleStepSub));
    case QAbstractSlider::SliderPageStepAdd:
        return FilterResult(builder::changeValue(slider, ChangeType::PageStepAdd));
    case QAbstractSlider::SliderPageStepSub:
        return FilterResult(builder::changeValue(slider, ChangeType::PageStepSub));
    case QAbstractSlider::SliderToMinimum:
        return FilterResult(builder::changeValue(slider, ChangeType::ToMinimum));
    case QAbstractSlider::SliderToMaximum:
        return FilterResult(builder::changeValue(slider, ChangeType::ToMaximum));
    case QAbstractSlider::SliderMove:
        return FilterResult(builder::setValueInt(slider, slider->value()));
    default:
        return {};
    }
}

FilterResult qSpinBoxFilter(const QWidget *widget, const QMouseEvent *event,
                            const ExtraInfoForDelayed &extra) noexcept
{
    if (!utils::mouseEventCanBeFiltered(widget, event)) {
        return {};
    }
    widget = utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::SpinBox));
    if (widget == nullptr) {
        return {};
    }

    if (auto *dte = qobject_cast<const QDateEdit *>(widget)) {
        return FilterResult(builder::setValueString(dte, dte->date().toString(Qt::ISODate)));
    }
    else if (auto *tte = qobject_cast<const QTimeEdit *>(widget)) {
        return FilterResult(builder::setValueString(tte, tte->time().toString(Qt::ISODate)));
    }
    else if (auto *dtte = qobject_cast<const QDateTimeEdit *>(widget)) {
        return FilterResult(builder::setValueString(dtte, dtte->dateTime().toString(Qt::ISODate)));
    }

    if (!extra.isContinuous) {
        const QRect upRect(0, 0, widget->width(), widget->height() / 2);
        const QRect downRect(0, widget->height() / 2, widget->width(), widget->height() / 2);
        const auto localPos = mouseLocalPos(event);
        const auto isDbl = event->type() == QEvent::MouseButtonDblClick;
        using namespace qtiva::common;
        if (upRect.contains(localPos)) {
            return FilterResult(
                builder::changeValue(widget, isDbl ? ChangeType::DblUp : ChangeType::Up));
        }
        if (downRect.contains(localPos)) {
            return FilterResult(
                builder::changeValue(widget, isDbl ? ChangeType::DblDown : ChangeType::Down));
        }
    }

    if (auto *spin = qobject_cast<const QSpinBox *>(widget)) {
        return FilterResult(builder::setValueInt(spin, spin->value()));
    }
    if (auto *dspin = qobject_cast<const QDoubleSpinBox *>(widget)) {
        return FilterResult(builder::setValueDouble(dspin, dspin->value()));
    }
    return {};
}

FilterResult qCalendarFilter(const QWidget *widget, const QMouseEvent *event,
                             const ExtraInfoForDelayed &) noexcept
{
    if (!utils::mouseEventCanBeFiltered(widget, event)) {
        return {};
    }
    widget = utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::Calendar));
    if (widget == nullptr) {
        return {};
    }

    const auto *calendar = qobject_cast<const QCalendarWidget *>(widget->parentWidget());
    const auto *calendarView = qobject_cast<const QAbstractItemView *>(widget);
    if (calendar == nullptr || calendarView == nullptr) {
        return {};
    }

    const auto localPos = calendarView->mapFromGlobal(mouseGlobalPos(event));
    const auto clickedIndex = calendarView->indexAt(localPos);
    if (!clickedIndex.isValid()) {
        return {};
    }

    const auto currentCellIndex = calendarView->currentIndex();
    const auto selectedIndexes = calendarView->selectionModel()
                                     ? calendarView->selectionModel()->selectedIndexes()
                                     : QModelIndexList{};
    const auto selectedCellIndex
        = selectedIndexes.size() == 1 ? selectedIndexes.first() : QModelIndex{};
    const auto dateChanged
        = (currentCellIndex != selectedCellIndex && event->type() == QEvent::MouseButtonRelease)
          || event->type() == QEvent::MouseButtonDblClick;

    if (!currentCellIndex.isValid() || !currentCellIndex.data().canConvert<int>()) {
        return {};
    }
    const auto day = currentCellIndex.data().toInt();
    auto month = calendar->monthShown();
    auto year = calendar->yearShown();

    const auto *model = calendarView->model();
    if (model == nullptr) {
        return {};
    }
    QModelIndex firstDayOfMonth;
    QModelIndex lastDayOfMonth;
    QModelIndex previous;
    const auto rows = model->rowCount();
    const auto cols = model->columnCount();
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            auto idx = model->index(r, c);
            if (!idx.isValid() || !idx.data().canConvert<int>()) {
                continue;
            }
            if (idx.data().toInt() == 1) {
                if (!firstDayOfMonth.isValid()) {
                    firstDayOfMonth = idx;
                }
                else if (!lastDayOfMonth.isValid()) {
                    lastDayOfMonth = previous;
                }
            }
            previous = idx;
        }
    }
    if (!lastDayOfMonth.isValid()) {
        lastDayOfMonth = model->index(rows - 1, cols - 1);
    }
    if (!firstDayOfMonth.isValid()) {
        return {};
    }

    if (currentCellIndex.row() < firstDayOfMonth.row()
        || (currentCellIndex.row() == firstDayOfMonth.row()
            && currentCellIndex.column() < firstDayOfMonth.column())) {
        if (--month < 1) {
            month = 12;
            --year;
        }
    }
    else if (currentCellIndex.row() > lastDayOfMonth.row()
             || (currentCellIndex.row() == lastDayOfMonth.row()
                 && currentCellIndex.column() > lastDayOfMonth.column())) {
        if (++month > 12) {
            month = 1;
            ++year;
        }
    }

    const auto date = calendar->calendar().dateFromParts(year, month, day);
    if (!date.isValid()) {
        return {};
    }
    auto action = builder::setValueString(calendar, date.toString(Qt::ISODate));
    if (!dateChanged) {
        builder::markCommented(action);
        return FilterResult(QStringLiteral("Looks like this date was not selected"),
                            std::move(action));
    }
    return FilterResult(std::move(action));
}

FilterResult qTreeViewFilter(const QWidget *widget, const QMouseEvent *event,
                             const ExtraInfoForDelayed &extra) noexcept
{
    if (!utils::mouseEventCanBeFiltered(widget, event)) {
        return {};
    }
    widget = utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::TreeView));
    if (widget == nullptr) {
        return {};
    }
    if (!extra.changeType.has_value() || !extra.changeModelIndex.isValid()) {
        return {};
    }

    auto *view = qobject_cast<const QAbstractItemView *>(widget);
    if (view == nullptr || view->model() == nullptr) {
        return {};
    }
    const auto variant = view->model()->data(extra.changeModelIndex);
    const auto text = variant.canConvert<QString>() ? variant.toString() : QString{};
    // A node expands as a whole row, its column does not matter
    const ViewPosition position{ utils::treeIndexPath(extra.changeModelIndex, view->rootIndex()) };

    const auto expanded = *extra.changeType == ExtraInfoForDelayed::Expanded;
    return FilterResult(expanded ? builder::expandDelegate(widget, position, text)
                                 : builder::collapseDelegate(widget, position, text));
}

// Helper used by qItemViewFilter and qItemViewSelectionFilter. Returns the
// raw action (or empty) - the caller decides whether/how to wrap it
QJsonObject qItemViewClickInner(const QAbstractItemView *view, const QMouseEvent *event) noexcept
{
    auto *selectionModel = view->selectionModel();
    if (selectionModel == nullptr) {
        return {};
    }
    const auto currentIndex = view->currentIndex();
    const auto selectedIndexes = selectionModel->selectedIndexes();
    auto selectedIndex = selectedIndexes.size() == 1 ? selectedIndexes.first() : QModelIndex{};
    // A view that selects whole rows selects every cell of the clicked row
    if (view->selectionBehavior() == QAbstractItemView::SelectRows) {
        const auto selectedRows = selectionModel->selectedRows();
        if (selectedRows.size() == 1 && currentIndex.isValid()
            && selectedRows.first().row() == currentIndex.row()
            && selectedRows.first().parent() == currentIndex.parent()) {
            selectedIndex = currentIndex;
        }
    }
    const auto clickedIndex = view->indexAt(mouseLocalPos(event));

    const auto noSelection = view->selectionMode() == QAbstractItemView::NoSelection;
    if ((noSelection || selectedIndex == currentIndex) && currentIndex.isValid()
        && clickedIndex.isValid()) {
        auto itemData = view->model()->data(currentIndex);
        const auto text = itemData.canConvert<QString>() ? itemData.toString() : QString{};
        return builder::delegateClick(view, utils::viewPosition(view, currentIndex),
                                      event->type() == QEvent::MouseButtonDblClick, text);
    }
    return {};
}

FilterResult qItemViewFilter(const QWidget *widget, const QMouseEvent *event) noexcept
{
    if (!utils::mouseEventCanBeFiltered(widget, event)) {
        return {};
    }

    if (utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::ColumnViewGrip))) {
        auto action = builder::mouseClick(widget, event);
        builder::markCommented(action);
        return FilterResult(QStringLiteral("Looks like QColumnViewGrip moved"), std::move(action));
    }

    widget = utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::ItemView));
    if (widget == nullptr) {
        return {};
    }

    const auto *target = widget;
    if (auto *hdr = qobject_cast<const QHeaderView *>(widget)) {
        if (auto *parent = qobject_cast<const QAbstractItemView *>(hdr->parentWidget())) {
            target = parent;
        }
    }

    const auto isUndoView
        = utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::UndoView))
          != nullptr;
    const auto isCalendar
        = utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::Calendar))
          != nullptr;

    auto *view = qobject_cast<const QAbstractItemView *>(widget);
    if (view == nullptr) {
        return {};
    }

    auto action = qItemViewClickInner(view, event);
    if (action.isEmpty()) {
        const auto mode = view->selectionMode();
        if (mode == QAbstractItemView::ExtendedSelection
            || mode == QAbstractItemView::ContiguousSelection) {
            return FilterResult(builder::clearSelection(target));
        }
        return {};
    }

    action.insert(QLatin1String(qtiva::ipc::key::kTargetPath),
                  qtiva::agent::utils::objectPath(target));

    if (isUndoView) {
        builder::markCommented(action);
        return FilterResult(QStringLiteral("Looks like QUndoView useless delegate click"),
                            std::move(action));
    }
    if (isCalendar) {
        builder::markCommented(action);
        return FilterResult(QStringLiteral("Looks like QCalendarView useless click"),
                            std::move(action));
    }
    return FilterResult(std::move(action));
}

FilterResult qUndoViewFilter(const QWidget *widget, const QMouseEvent *event,
                             const ExtraInfoForDelayed &extra) noexcept
{
    if (!utils::mouseEventCanBeFiltered(widget, event) || extra.collectedIndexes.empty()) {
        return {};
    }
    widget = utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::ItemView));
    if (widget == nullptr) {
        return {};
    }

    auto *view = qobject_cast<const QAbstractItemView *>(widget);
    if (view == nullptr || view->model() == nullptr) {
        return {};
    }

    // Emit undoCommand for the *last* collected index
    const auto index = extra.collectedIndexes.back();
    auto data = view->model()->data(view->model()->index(index, 0));
    const auto text = data.canConvert<QString>() ? data.toString() : QString{};
    return FilterResult(builder::undoCommand(widget, index, text));
}

FilterResult qItemViewSelectionFilter(const QWidget *widget, const QMouseEvent *event,
                                      const ExtraInfoForDelayed &) noexcept
{
    if (!utils::mouseEventCanBeFiltered(widget, event)) {
        return {};
    }
    widget = utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::ItemView));
    if (widget == nullptr) {
        return {};
    }
    auto *view = qobject_cast<const QAbstractItemView *>(widget);
    if (view == nullptr) {
        return {};
    }
    auto click = qItemViewClickInner(view, event);
    if (!click.isEmpty()) {
        return FilterResult(std::move(click));
    }
    const auto ranges = utils::selectedCellRanges(view);
    if (ranges.isEmpty()) {
        return FilterResult(builder::clearSelection(view));
    }
    // A Ctrl+click makes the clicked cell current, select() in playback does not
    std::optional<ViewPosition> current;
    if (view->currentIndex().isValid()) {
        current = utils::viewPosition(view, view->currentIndex());
    }
    return FilterResult(builder::setSelection(view, ranges, current));
}

std::optional<bool> checkedAfterClick(const QAction *action) noexcept
{
    if (!action->isCheckable()) {
        return std::nullopt;
    }
    const auto *group = action->actionGroup();
    if (action->isChecked() && group != nullptr
        && group->exclusionPolicy() == QActionGroup::ExclusionPolicy::Exclusive) {
        return std::nullopt;
    }
    return !action->isChecked();
}

FilterResult qMenuBarFilter(const QWidget *widget, const QMouseEvent *event) noexcept
{
    if (!utils::mouseEventCanBeFiltered(widget, event, /*shouldBePressEvent=*/true)) {
        return {};
    }
    widget = utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::MenuBar));
    if (widget == nullptr) {
        return {};
    }
    auto *menuBar = qobject_cast<const QMenuBar *>(widget);
    if (menuBar == nullptr) {
        return {};
    }
    auto *action = menuBar->actionAt(menuBar->mapFromGlobal(mouseGlobalPos(event)));
    if (action == nullptr) {
        return {};
    }
    return FilterResult(builder::triggerAction(action, action->text(), action->isSeparator(),
                                               action->menu() != nullptr,
                                               checkedAfterClick(action)));
}

FilterResult qMenuFilter(const QWidget *widget, const QMouseEvent *event) noexcept
{
    if (!utils::mouseEventCanBeFiltered(widget, event)) {
        return {};
    }
    widget = utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::Menu));
    if (widget == nullptr) {
        return {};
    }
    auto *menu = qobject_cast<const QMenu *>(widget);
    if (menu == nullptr) {
        return {};
    }
    auto *action = menu->actionAt(widget->mapFromGlobal(mouseGlobalPos(event)));
    if (action != nullptr) {
        return FilterResult(builder::triggerAction(action, action->text(), action->isSeparator(),
                                                   action->menu() != nullptr,
                                                   checkedAfterClick(action)));
    }
    auto *menuAction = menu->menuAction();
    return FilterResult(builder::triggerAction(menuAction, menuAction->text(),
                                               menuAction->isSeparator(), /*isMenu=*/true,
                                               checkedAfterClick(menuAction)));
}

FilterResult qTabBarFilter(const QWidget *widget, const QMouseEvent *event) noexcept
{
    if (!utils::mouseEventCanBeFiltered(widget, event)) {
        return {};
    }
    widget = utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::TabBar));
    if (widget == nullptr) {
        return {};
    }
    auto *tabBar = qobject_cast<const QTabBar *>(widget);
    if (tabBar == nullptr) {
        return {};
    }
    const auto idx = tabBar->currentIndex();
    return FilterResult(builder::selectTabItem(tabBar, idx, tabBar->tabText(idx)));
}

FilterResult qTextFocusFilter(const QWidget *widget, const QMouseEvent *event) noexcept
{
    for (auto cls : processedTextWidgets()) {
        if (auto *found = utils::searchSpecificComponent(widget, widgetMetaMap().at(cls))) {
            // A click in a read-only editor is not a focus click: it may follow
            // a link in QTextBrowser, so it stays a plain mouseClick
            if (auto *edit = qobject_cast<const QTextEdit *>(found); edit && edit->isReadOnly()) {
                return {};
            }
            if (auto *edit = qobject_cast<const QPlainTextEdit *>(found);
                edit && edit->isReadOnly()) {
                return {};
            }
            QLatin1String name;
            switch (cls) {
            case WidgetClass::TextEdit:
                name = QLatin1String("QTextEdit");
                break;
            case WidgetClass::PlainTextEdit:
                name = QLatin1String("QPlainTextEdit");
                break;
            case WidgetClass::LineEdit:
                name = QLatin1String("QLineEdit");
                break;
            case WidgetClass::SpinBox:
                name = QLatin1String("QAbstractSpinBox");
                break;
            case WidgetClass::KeySequenceEdit:
                name = QLatin1String("QKeySequenceEdit");
                break;
            case WidgetClass::ComboBox:
                name = QLatin1String("QComboBox");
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
// Text extraction from a Widget editor
// ===========================================================================

QString pullCurrentText(const QObject *editor, WidgetClass cls) noexcept
{
    switch (cls) {
    case WidgetClass::TextEdit:
        if (auto *e = qobject_cast<const QTextEdit *>(editor)) {
            return e->toPlainText();
        }
        break;
    case WidgetClass::PlainTextEdit:
        if (auto *e = qobject_cast<const QPlainTextEdit *>(editor)) {
            return e->toPlainText();
        }
        break;
    case WidgetClass::LineEdit:
        if (auto *e = qobject_cast<const QLineEdit *>(editor)) {
            return e->text();
        }
        break;
    case WidgetClass::ComboBox:
        if (auto *e = qobject_cast<const QComboBox *>(editor)) {
            return e->currentText();
        }
        break;
    case WidgetClass::KeySequenceEdit:
        if (auto *e = qobject_cast<const QKeySequenceEdit *>(editor)) {
            return e->keySequence().toString();
        }
        break;
    case WidgetClass::SpinBox:
        // Typed back key by key: a date in the format the field shows, a
        // number without the prefix and suffix the field adds itself
        if (auto *e = qobject_cast<const QAbstractSpinBox *>(editor)) {
            if (auto *spin = qobject_cast<const QSpinBox *>(e)) {
                return spin->cleanText();
            }
            if (auto *dspin = qobject_cast<const QDoubleSpinBox *>(e)) {
                return dspin->cleanText();
            }
            return e->text();
        }
        break;
    default:
        break;
    }
    return {};
}

// The target of an action on a field: the field itself, or for the editor
// of an item view cell the view with the position of the current cell
std::pair<const QWidget *, std::optional<ViewPosition>> fieldTarget(const QWidget *field) noexcept
{
    auto *view = qobject_cast<const QAbstractItemView *>(
        utils::searchSpecificComponent(field, widgetMetaMap().at(WidgetClass::ItemView)));
    if (view != nullptr) {
        const auto idx = view->currentIndex();
        if (idx.isValid()) {
            return { view, utils::viewPosition(view, idx) };
        }
    }
    return { field, std::nullopt };
}

// The actions for what was typed into the armed field, to be typed again
// on playback: setText() with its text, or the chords of a key sequence
// editor as keys, or for a combo box that cannot be edited the item its
// keys chose
FilterResult buildArmedEditorAction(const KeyWatchDog *keyWatchDog) noexcept
{
    const auto *editor = qobject_cast<const QWidget *>(keyWatchDog->armedEditor());
    const auto cls = keyWatchDog->widgetClass();
    const auto target = fieldTarget(editor);
    if (cls == WidgetClass::KeySequenceEdit) {
        FilterResult result;
        const auto sequence = qobject_cast<const QKeySequenceEdit *>(editor)->keySequence();
        for (const auto &chord : utils::keySequenceChords(sequence)) {
            result.actions.append(builder::keyEvent(target.first, chord, target.second));
        }
        return result;
    }
    if (cls == WidgetClass::ComboBox && !target.second.has_value()) {
        // TODO: a person chose the item with keys; playing them back
        // depends on the pause between letters, selectItem() does not
        auto *combo = qobject_cast<const QComboBox *>(editor);
        if (!combo->isEditable()) {
            return FilterResult(
                builder::selectItem(combo, combo->currentIndex(), combo->currentText()));
        }
    }
    return FilterResult(
        builder::setText(target.first, pullCurrentText(editor, cls), target.second));
}

// A key that does not edit the text of a field but ends or leaves the
// editing: it is recorded as itself, after the text typed so far. A
// multi-line field takes Enter and Tab as text, unless Tab moves the
// focus there; a key sequence editor takes every key as text. A key in a
// popup of the field, the list of a combo box, chooses in it.
bool isLeavingKey(const QKeyEvent *event, const QWidget *receiver, const QWidget *field,
                  WidgetClass cls) noexcept
{
    if (cls == WidgetClass::KeySequenceEdit || receiver->window() != field->window()) {
        return false;
    }
    const auto isMultiLine = cls == WidgetClass::TextEdit || cls == WidgetClass::PlainTextEdit;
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
    case Qt::Key_Backtab: {
        if ((modifiers & ~Qt::ShiftModifier) != Qt::NoModifier) {
            return false;
        }
        if (const auto *edit = qobject_cast<const QTextEdit *>(field)) {
            return edit->tabChangesFocus();
        }
        if (const auto *edit = qobject_cast<const QPlainTextEdit *>(field)) {
            return edit->tabChangesFocus();
        }
        return true;
    }
    case Qt::Key_Escape:
        return modifiers == Qt::NoModifier;
    default:
        return false;
    }
}
} // anonymous namespace

namespace qtiva::agent::record {
WidgetAnalyzer::WidgetAnalyzer(QObject *parent) noexcept
    : QObject(parent)
{
    mouseFilters_ = {
        qComboBoxFilter,  qMenuFilter, qTabBarFilter, qItemViewFilter,
        qButtonsFilter, // must stay after ItemView to avoid false button matches
        qTextFocusFilter,
    };

    // setMousePressFilter-time filters: the filter runs on press already,
    // and its result is stashed as specificResult to be returned at release
    specificMouseFilters_ = {
        qMenuBarFilter,
    };

    signalFilters_ = {
        { WidgetClass::Slider, qSliderFilter },
        { WidgetClass::SpinBox, qSpinBoxFilter },
        { WidgetClass::Calendar, qCalendarFilter },
        { WidgetClass::TreeView, qTreeViewFilter },
        { WidgetClass::UndoView, qUndoViewFilter },
        { WidgetClass::ItemView, qItemViewSelectionFilter },
    };

    keyWatchDog_ = new KeyWatchDog(this);
    connect(keyWatchDog_, &KeyWatchDog::flushRequested, this, &WidgetAnalyzer::flushPendingText);
}

void WidgetAnalyzer::setMousePressFilter(QObject *obj, const QEvent *event) noexcept
{
    auto *widget = qobject_cast<QWidget *>(obj);
    auto *mouseEvent = static_cast<const QMouseEvent *>(event);
    if (mouseEvent == nullptr || widget == nullptr) {
        return;
    }

    if (delayed_.isClobberingDblClick(widget, mouseEvent)) {
        return;
    }

    delayed_.clear();

    for (auto &f : specificMouseFilters_) {
        auto result = f(widget, mouseEvent);
        if (!result.isEmpty()) {
            delayed_.initSpecific(widget, event, std::move(result));
            return;
        }
    }

    WidgetClass found = WidgetClass::None;
    std::vector<QMetaObject::Connection> connections;

    if (auto *w
        = utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::SpinBox))) {
        auto slot = [this] { delayed_.processSignal(); };
        found = WidgetClass::SpinBox;
        auto c = utils::connectIfType<QSpinBox>(
            widget, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged), this, slot);
        if (!c) {
            c = utils::connectIfType<QDoubleSpinBox>(
                w, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged),
                this, slot);
        }
        if (!c) {
            c = utils::connectIfType<QDateTimeEdit>(
                w,
                static_cast<void (QDateTimeEdit::*)(const QDateTime &)>(
                    &QDateTimeEdit::dateTimeChanged),
                this, slot);
        }
        connections.push_back(c);
    }
    else if (auto *w
             = utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::Slider))) {
        found = WidgetClass::Slider;
        connections.push_back(utils::connectIfType<QAbstractSlider>(
            w, static_cast<void (QAbstractSlider::*)(int)>(&QAbstractSlider::actionTriggered), this,
            [this](int type) {
                delayed_.extra.changeType = type;
                delayed_.processSignal();
            }));
    }
    else if (auto *w
             = utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::Calendar))) {
        auto *view = qobject_cast<const QAbstractItemView *>(w);
        if (view && view->selectionModel()) {
            found = WidgetClass::Calendar;
            connections.push_back(
                utils::connectObject(view->selectionModel(),
                                     static_cast<void (QItemSelectionModel::*)(
                                         const QModelIndex &, const QModelIndex &)>(
                                         &QItemSelectionModel::currentChanged),
                                     this, [this] { delayed_.processSignal(); }));
        }
    }
    else if (auto *w
             = utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::TreeView))) {
        found = WidgetClass::TreeView;
        connections.push_back(utils::connectIfType<QTreeView>(
            w, static_cast<void (QTreeView::*)(const QModelIndex &)>(&QTreeView::expanded), this,
            [this](const QModelIndex &idx) {
                delayed_.extra.changeModelIndex = idx;
                delayed_.extra.changeType = ExtraInfoForDelayed::Expanded;
                delayed_.processSignal();
            }));
        connections.push_back(utils::connectIfType<QTreeView>(
            w, static_cast<void (QTreeView::*)(const QModelIndex &)>(&QTreeView::collapsed), this,
            [this](const QModelIndex &idx) {
                delayed_.extra.changeModelIndex = idx;
                delayed_.extra.changeType = ExtraInfoForDelayed::Collapsed;
                delayed_.processSignal();
            }));
    }
    else if (auto *w
             = utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::UndoView))) {
        auto *undo = qobject_cast<const QUndoView *>(w);
        if (undo && undo->stack()) {
            found = WidgetClass::UndoView;
            connections.push_back(utils::connectObject(
                undo->stack(), static_cast<void (QUndoStack::*)(int)>(&QUndoStack::indexChanged),
                this, [this](int idx) {
                    delayed_.extra.collectedIndexes.push_back(idx);
                    delayed_.processSignal(false);
                }));
        }
    }
    else if (auto *w
             = utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::ItemView))) {
        if (!utils::searchSpecificComponent(w, widgetMetaMap().at(WidgetClass::ComboBox))) {
            auto *view = qobject_cast<const QAbstractItemView *>(w);
            if (view && view->selectionModel()) {
                found = WidgetClass::ItemView;
                connections.push_back(
                    QObject::connect(view->selectionModel(),
                                     static_cast<void (QItemSelectionModel::*)(
                                         const QItemSelection &, const QItemSelection &)>(
                                         &QItemSelectionModel::selectionChanged),
                                     this, [this] { delayed_.processSignal(); }));
            }
        }
    }

    if (found != WidgetClass::None && utils::connectionsAreLive(connections)) {
        delayed_.initDelay(widget, event, signalFilters_.at(found), connections);
    }
}

std::pair<FilterResult, bool> WidgetAnalyzer::callMouseFilters(QObject *obj, const QEvent *event,
                                                               bool isContinuous) noexcept
{
    auto *widget = qobject_cast<QWidget *>(obj);
    if (widget == nullptr) {
        return { {}, false };
    }

    flushPendingText();

    if (delayed_.specificResultReady(widget)) {
        delayed_.specificResultReturned = true;
        return { delayed_.specificResult, false };
    }

    auto *mouseEvent = static_cast<const QMouseEvent *>(event);
    if (mouseEvent == nullptr) {
        return { {}, false };
    }

    auto delayedResult = delayed_.callDelayed(widget, mouseEvent, isContinuous);
    if (delayedResult.has_value() && !delayedResult->isEmpty()) {
        return { *delayedResult, false };
    }

    for (auto &f : mouseFilters_) {
        auto result = f(widget, mouseEvent);
        if (!result.isEmpty()) {
            return { result, false };
        }
    }
    return { {}, false };
}

std::optional<FilterResult> WidgetAnalyzer::handleMouseEvent(QObject *obj, const QEvent *event,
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
    auto *widget = qobject_cast<QWidget *>(obj);
    if (widget == nullptr) {
        return std::nullopt;
    }
    auto *mouseEvent = static_cast<const QMouseEvent *>(event);
    if (mouseEvent == nullptr) {
        return std::nullopt;
    }
    return FilterResult(sourceIsTouch ? builder::touchClick(widget, mouseEvent, targetPath)
                                      : builder::mouseClick(widget, mouseEvent, targetPath));
}

void WidgetAnalyzer::handleKeyEvent(QObject *obj, const QEvent *event) noexcept
{
    auto *widget = qobject_cast<const QWidget *>(obj);
    if (widget == nullptr || event == nullptr) {
        return;
    }

    if (event->type() == QEvent::FocusAboutToChange && widget == keyWatchDog_->armedEditor()) {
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
    if (keyWatchDog_->armedEditor() != widget) {
        flushPendingText();
    }

    auto *keyEvent = static_cast<const QKeyEvent *>(event);
    const auto keySequence = utils::keyToString(keyEvent->key(), keyEvent->modifiers());
    for (auto cls : processedTextWidgets()) {
        if (auto *found = utils::searchSpecificComponent(widget, widgetMetaMap().at(cls))) {
            if (!isLeavingKey(keyEvent, widget, found, cls) || keySequence.isEmpty()) {
                keyWatchDog_->armForWidget(found, cls, pullCurrentText(found, cls));
                return;
            }
            // The field is not armed again: its editingFinished on this key
            // would record the text once more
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
    emit keyResultReady(FilterResult(builder::keyEvent(widget, keySequence)));
}

std::pair<const QObject *, std::optional<ViewPosition>>
WidgetAnalyzer::keysTarget(const QWidget *focus) const noexcept
{
    for (auto cls : processedTextWidgets()) {
        if (auto *found = utils::searchSpecificComponent(focus, widgetMetaMap().at(cls))) {
            const auto target = fieldTarget(found);
            return { target.first, target.second };
        }
    }
    return { focus, std::nullopt };
}

void WidgetAnalyzer::flushPendingText() noexcept
{
    if (!keyWatchDog_->isArmed()) {
        return;
    }
    // Keys that left the text as it was (Ctrl+A, arrows) record nothing
    if (pullCurrentText(keyWatchDog_->armedEditor(), keyWatchDog_->widgetClass())
        != keyWatchDog_->armedText()) {
        emit keyResultReady(buildArmedEditorAction(keyWatchDog_));
    }
    keyWatchDog_->disarm();
}

std::optional<FilterResult> WidgetAnalyzer::handleCloseEvent(QObject *obj,
                                                             const QEvent *event) noexcept
{
    if (obj == nullptr || event == nullptr || event->type() != QEvent::Close) {
        return std::nullopt;
    }
    auto *widget = qobject_cast<const QWidget *>(obj);
    if (widget == nullptr) {
        return std::nullopt;
    }
    // A popup (a menu, the list of a combo box) closes on its own after the
    // action that closed it, which is what gets recorded: a choice in it, Esc,
    // or a press outside it.
    // TODO: check what a press outside a popup records. If it is lost, the
    // popup stays open on playback and takes the next input: record the
    // close here instead.
    if (widget->windowType() == Qt::Popup) {
        return std::nullopt;
    }
    // A tool tip hides by itself when the mouse leaves its widget
    if (widget->windowType() == Qt::ToolTip) {
        return std::nullopt;
    }
    // Only the window system (a person at the title bar) sends a spontaneous close. A close
    // from the application, such as a dialog closed by its own OK button, follows the action
    // that is recorded instead.
    if (!event->spontaneous()) {
        return std::nullopt;
    }
    if (utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::Dialog))) {
        return FilterResult(builder::closeDialog(widget));
    }
    if (utils::searchSpecificComponent(widget, widgetMetaMap().at(WidgetClass::Window))) {
        return FilterResult(builder::closeWindow(widget));
    }
    if (widget->isWindow()) {
        return FilterResult(builder::closeWindow(widget));
    }
    return std::nullopt;
}

std::vector<FilterResult> WidgetAnalyzer::reset() noexcept
{
    std::vector<FilterResult> out;

    // Only a press that got no release: a released one is recorded already
    if (!delayed_.specificResult.isEmpty() && !delayed_.specificResultReturned) {
        out.push_back(delayed_.specificResult);
    }
    delayed_.clear();

    if (keyWatchDog_ != nullptr && keyWatchDog_->isArmed()) {
        if (pullCurrentText(keyWatchDog_->armedEditor(), keyWatchDog_->widgetClass())
            != keyWatchDog_->armedText()) {
            out.push_back(buildArmedEditorAction(keyWatchDog_));
        }
        keyWatchDog_->disarm();
    }

    return out;
}
} // namespace qtiva::agent::record
