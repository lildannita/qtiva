#pragma once

#include <QLatin1String>
#include <QModelIndex>
#include <QString>
#include <QtGlobal>

#include <cstddef>
#include <map>
#include <optional>
#include <utility>
#include <vector>

QT_BEGIN_NAMESPACE
class QQuickItem;
class QWidget;
QT_END_NAMESPACE

namespace qtiva::agent::record {
enum class WidgetClass {
    Button,
    RadioButton,
    CheckBox,
    Slider,
    ComboBox,
    SpinBox,
    Calendar,
    Menu,
    MenuBar,
    TabBar,
    TreeView,
    UndoView,
    ItemView,
    ColumnViewGrip,
    Dialog,
    Window,
    KeySequenceEdit,
    TextEdit,
    PlainTextEdit,
    LineEdit,
    None,
};

enum class QuickClass {
    Button,
    MouseArea,
    TabButton,
    RadioButton,
    CheckBox,
    Switch,
    DelayButton,
    Slider,
    RangeSlider,
    Dial,
    ScrollBar,
    SpinBox,
    ComboBox,
    ItemDelegate,
    Tumbler,
    MenuBarItem,
    MenuItem,
    ItemView,
    PathView,
    SwipeView,
    TextInput,
    TextEdit,
    Window,
    Dialog,
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    TableView,
#endif
    // Meta-only entries used by processKeyEvent to re-target the text to the
    // outer SpinBox/ComboBox instead of the inner text input
    ExtSpinBox,
    ExtComboBox,
    None,
};

// ChangeType describes *how* a value was changed, for actions like changeValue
enum class ChangeType {
    Up,
    DblUp,
    Down,
    DblDown,
    SingleStepAdd,
    SingleStepSub,
    PageStepAdd,
    PageStepSub,
    ToMinimum,
    ToMaximum,
};
QString changeTypeToString(ChangeType type) noexcept;

// Information about the press+release pair accompanying a mouse event
struct MouseEventInfo {
    bool isContinuous = false;
    QString targetPath; // path captured at release time
};

// Extra data accumulated between setMousePressFilter (at press) and the
// release, filled in by signals emitted during the gap
struct ExtraInfoForDelayed {
    enum TreeViewExtra {
        Expanded,
        Collapsed,
    };

    bool isContinuous = false;
    std::optional<int> changeType = std::nullopt;
    QModelIndex changeModelIndex;
    std::optional<int> changeIndex;
    std::vector<int> collectedIndexes;

    void clear() noexcept
    {
        isContinuous = false;
        changeType = std::nullopt;
        changeModelIndex = QModelIndex();
        changeIndex = std::nullopt;
        collectedIndexes.clear();
    }
};

// Class -> (className, max-lookup-depth) meta-maps
const std::map<WidgetClass, std::pair<QLatin1String, std::size_t>> &widgetMetaMap() noexcept;
const std::map<QuickClass, std::pair<QLatin1String, std::size_t>> &quickMetaMap() noexcept;

// Text-editing classes to scan through when deciding whether a key press was
// delivered to a text editor. Order matters: more-specific classes first.
const std::vector<WidgetClass> &processedTextWidgets() noexcept;
const std::vector<QuickClass> &processedTextItems() noexcept;

// Slider/dial-like classes, scanned in order when setMousePressFilter decides
// which signal to hook.
const std::vector<QuickClass> &processedQuickSliders() noexcept;

// Compile-time GUI-class constraint helpers
#define QTIVA_CHECK_GUI_CLASS(T)                                                                   \
    static_assert(std::is_same_v<T, ::QWidget> || std::is_same_v<T, ::QQuickItem>,                 \
                  "GuiComponent must be QWidget or QQuickItem")
#define QTIVA_CHECK_GUI_ENUM(T)                                                                    \
    static_assert(std::is_same_v<T, WidgetClass> || std::is_same_v<T, QuickClass>,                 \
                  "Enum must be WidgetClass or QuickClass")
} // namespace qtiva::agent::record
