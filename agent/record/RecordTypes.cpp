#include "RecordTypes.hpp"

namespace qtiva::agent::record {
const std::map<WidgetClass, std::pair<QLatin1String, std::size_t>> &widgetMetaMap() noexcept
{
    static const std::map<WidgetClass, std::pair<QLatin1String, std::size_t>> map = {
        { WidgetClass::Button, { QLatin1String("QAbstractButton"), 1 } },
        { WidgetClass::RadioButton, { QLatin1String("QRadioButton"), 1 } },
        { WidgetClass::CheckBox, { QLatin1String("QCheckBox"), 1 } },
        { WidgetClass::Slider, { QLatin1String("QAbstractSlider"), 1 } },
        { WidgetClass::ComboBox, { QLatin1String("QComboBox"), 4 } },
        { WidgetClass::SpinBox, { QLatin1String("QAbstractSpinBox"), 1 } },
        { WidgetClass::Menu, { QLatin1String("QMenu"), 1 } },
        { WidgetClass::MenuBar, { QLatin1String("QMenuBar"), 1 } },
        { WidgetClass::TabBar, { QLatin1String("QTabBar"), 1 } },
        { WidgetClass::ItemView, { QLatin1String("QAbstractItemView"), 3 } },
        { WidgetClass::TreeView, { QLatin1String("QTreeView"), 2 } },
        { WidgetClass::UndoView, { QLatin1String("QUndoView"), 2 } },
        // QCalendarView is the inner item-view owned by QCalendarWidget; its
        // depth is 2 because the click bubbles from a delegate through the
        // calendar view itself
        { WidgetClass::Calendar, { QLatin1String("QCalendarView"), 2 } },
        { WidgetClass::ColumnViewGrip, { QLatin1String("QColumnViewGrip"), 1 } },
        { WidgetClass::Dialog, { QLatin1String("QDialog"), 1 } },
        { WidgetClass::Window, { QLatin1String("QMainWindow"), 1 } },
        { WidgetClass::KeySequenceEdit, { QLatin1String("QKeySequenceEdit"), 1 } },
        { WidgetClass::TextEdit, { QLatin1String("QTextEdit"), 1 } },
        { WidgetClass::PlainTextEdit, { QLatin1String("QPlainTextEdit"), 1 } },
        { WidgetClass::LineEdit, { QLatin1String("QLineEdit"), 1 } },
    };
    return map;
}

const std::map<QuickClass, std::pair<QLatin1String, std::size_t>> &quickMetaMap() noexcept
{
    static const std::map<QuickClass, std::pair<QLatin1String, std::size_t>> map = {
        { QuickClass::Button, { QLatin1String("QQuickButton"), 1 } },
        { QuickClass::TabButton, { QLatin1String("QQuickTabButton"), 1 } },
        { QuickClass::MouseArea, { QLatin1String("QQuickMouseArea"), 1 } },
        { QuickClass::RadioButton, { QLatin1String("QQuickRadioButton"), 1 } },
        { QuickClass::CheckBox, { QLatin1String("QQuickCheckBox"), 1 } },
        { QuickClass::Switch, { QLatin1String("QQuickSwitch"), 1 } },
        { QuickClass::DelayButton, { QLatin1String("QQuickDelayButton"), 1 } },
        { QuickClass::Slider, { QLatin1String("QQuickSlider"), 1 } },
        { QuickClass::RangeSlider, { QLatin1String("QQuickRangeSlider"), 1 } },
        { QuickClass::Dial, { QLatin1String("QQuickDial"), 1 } },
        { QuickClass::ScrollBar, { QLatin1String("QQuickScrollBar"), 1 } },
        { QuickClass::SpinBox, { QLatin1String("QQuickSpinBox"), 1 } },
        { QuickClass::ComboBox, { QLatin1String("QQuickComboBox"), 1 } },
        { QuickClass::ItemDelegate, { QLatin1String("QQuickItemDelegate"), 1 } },
        { QuickClass::Tumbler, { QLatin1String("QQuickTumbler"), 3 } },
        { QuickClass::MenuBarItem, { QLatin1String("QQuickMenuBarItem"), 1 } },
        { QuickClass::MenuItem, { QLatin1String("QQuickMenuItem"), 1 } },
        { QuickClass::ItemView, { QLatin1String("QQuickItemView"), 1 } },
        { QuickClass::PathView, { QLatin1String("QQuickPathView"), 1 } },
        { QuickClass::SwipeView, { QLatin1String("QQuickSwipeView"), 2 } },
        { QuickClass::TextInput, { QLatin1String("QQuickTextInput"), 1 } },
        { QuickClass::TextEdit, { QLatin1String("QQuickTextEdit"), 1 } },
        { QuickClass::Window, { QLatin1String("QQuickWindow"), 1 } },
        { QuickClass::Dialog, { QLatin1String("QQuickDialog"), 1 } },
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        { QuickClass::TableView, { QLatin1String("QQuickTableView"), 1 } },
#endif
        { QuickClass::ExtSpinBox, { QLatin1String("QQuickSpinBox"), 2 } },
        { QuickClass::ExtComboBox, { QLatin1String("QQuickComboBox"), 2 } },
    };
    return map;
}

const std::vector<WidgetClass> &processedTextWidgets() noexcept
{
    static const std::vector<WidgetClass> list = {
        WidgetClass::TextEdit,        WidgetClass::PlainTextEdit, WidgetClass::LineEdit,
        WidgetClass::KeySequenceEdit, WidgetClass::ComboBox,      WidgetClass::SpinBox,
    };
    return list;
}

const std::vector<QuickClass> &processedTextItems() noexcept
{
    static const std::vector<QuickClass> list = {
        QuickClass::TextEdit,
        QuickClass::TextInput,
    };
    return list;
}

const std::vector<QuickClass> &processedQuickSliders() noexcept
{
    static const std::vector<QuickClass> list = {
        QuickClass::RangeSlider,
        QuickClass::Dial,
        QuickClass::Slider,
    };
    return list;
}

QString changeTypeToString(ChangeType type) noexcept
{
    switch (type) {
    case ChangeType::Up:
        return QStringLiteral("Up");
    case ChangeType::DblUp:
        return QStringLiteral("DblUp");
    case ChangeType::Down:
        return QStringLiteral("Down");
    case ChangeType::DblDown:
        return QStringLiteral("DblDown");
    case ChangeType::SingleStepAdd:
        return QStringLiteral("SingleStepAdd");
    case ChangeType::SingleStepSub:
        return QStringLiteral("SingleStepSub");
    case ChangeType::PageStepAdd:
        return QStringLiteral("PageStepAdd");
    case ChangeType::PageStepSub:
        return QStringLiteral("PageStepSub");
    case ChangeType::ToMinimum:
        return QStringLiteral("ToMinimum");
    case ChangeType::ToMaximum:
        return QStringLiteral("ToMaximum");
    }
    Q_UNREACHABLE();
}
} // namespace qtiva::agent::record
