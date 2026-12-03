#pragma once

#include <QJsonObject>
#include <QJsonValue>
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

// Information about the press+release pair accompanying a mouse event
struct MouseEventInfo {
    bool isContinuous = false;
    QString targetPath; // path captured at release time
};

// Outcome of any single recording analysis step. A non-trivial result always
// travels as one unit: the optional comment precedes the ordered actions.
struct FilterResult {
    using Actions = QVarLengthArray<QJsonObject, 2>;

    QString comment;
    Actions actions;

    FilterResult() = default;
    explicit FilterResult(QString c)
        : comment(std::move(c))
    {
    }
    explicit FilterResult(QJsonObject action1)
    {
        actions.append(std::move(action1));
    }
    explicit FilterResult(QJsonObject action1, QJsonObject action2)
    {
        actions.append(std::move(action1));
        actions.append(std::move(action2));
    }
    explicit FilterResult(QString c, QJsonObject action1)
        : comment(std::move(c))
    {
        actions.append(std::move(action1));
    }
    explicit FilterResult(QString c, QJsonObject action1, QJsonObject action2)
        : comment(std::move(c))
    {
        actions.append(std::move(action1));
        actions.append(std::move(action2));
    }
    bool isEmpty() const noexcept
    {
        return comment.isEmpty() && actions.isEmpty();
    }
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

/// Where a cell sits in an item view, as a script addresses it. `path` is the
/// row for a list, [row, column] for a table and the rows from the root for a
/// tree ([0, 1]); `column` is used by trees only, whose `path` has no room for
/// it.
struct ViewPosition {
    QJsonValue path;
    int column = 0;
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
