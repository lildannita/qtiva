# Script commands

A script is an ordinary JavaScript file. The commands are available as global functions, so you do not need to import them. `import`, `require`, `console`, `setTimeout` and other browser and Node.js functions are not available.

ES2016 (ECMAScript 7) is used. Newer features may not work.

In the descriptions, `[...]` marks an optional argument. You cannot skip an argument in the middle unless the description says so.

## Contents

- [General rules](#general-rules)
- [Apps](#apps) (`launch`, `use`, `close`, `waitForClose`, `appState`, `appPlatform`, `appLocale`, `appTranslate`)
- [Waiting and search](#waiting-and-search) (`waitFor`, `waitForCreation`, `findDelegate`, `findDelegates`)
- [Buttons](#buttons) (`buttonClick`, `buttonDblClick`, `buttonPress`, `buttonHold`, `checkButton`)
- [Mouse](#mouse) (`mouseClick`, `mouseDblClick`, `mouseHold`, `wheelEvent`, `mouseAreaClick`, `mouseAreaDblClick`, `mouseAreaPress`, `mouseAreaHold`, `clickOutside`)
- [Touch](#touch) (`touchClick`, `touchDblClick`, `touchHold`)
- [Text and keys](#text-and-keys) (`setText`, `typeText`, `keyEvent`)
- [Values](#values) (`setValue`, `changeValue`)
- [Selecting items](#selecting-items) (`selectItem`, `selectTabItem`, `selectViewItem`)
- [Lists, tables and trees](#lists-tables-and-trees) (`delegateClick`, `delegateDblClick`, `expandDelegate`, `collapseDelegate`, `setSelection`, `clearSelection`, `undoCommand`)
- [Menus, dialogs, windows](#menus-dialogs-windows) (`triggerAction`, `closeDialog`, `closeWindow`)
- [Properties and checks](#properties-and-checks) (`getProperty`, `verify`, `assert`)
- [Environment and time](#environment-and-time) (`getEnv`, `setEnv`, `unsetEnv`, `getAppEnv`, `sleep`, `setDefaultTimeout`)
- [Constants](#constants)

## General rules

**An object** (`target`) is given by an id from the [mapping file](mapping.md) of the current app or by a reference returned by `waitFor`, `waitForCreation`, `findDelegate` or `findDelegates`. An id is looked up in the app selected with `use()`. A reference stays tied to its app and keeps working after `use()` is called for another app.

**Waiting.** Before an action, a command waits until the object appears and becomes visible and enabled (`visible` and `enabled`). If the action needs a certain row, cell or state, the command waits for that too.

The timeout is set by `timeout` in the [config](config.md#playback-playback) (5 seconds by default) or by `setDefaultTimeout()`. After the wait, the action itself gets the same amount of time again.

For `getProperty`, `verify`, `waitForCreation`, `findDelegate`, `findDelegates`, `closeDialog` and `closeWindow` it is enough that the object exists. For actions (`QAction`, `Action`) and for `ListView` and `GridView` only `enabled` is checked. The [`triggerAction`](#triggeractionaction-checked) command also waits until a `QAction` becomes visible.

**Time.** The timeout is given in seconds. Fractions of at least 0.001 are allowed. The hold time in the `...Hold` commands is given in milliseconds.

**Coordinates** `x` and `y` are given in pixels. The fractional part is dropped.

**Scrolling.** If an object inside a scroll area is not visible, the mouse, touch and keyboard commands and `changeValue` first scroll the area to it.

**Errors.** A failed command throws an exception. If you do not catch it with `try/catch`, the script stops and counts as failed. Wrong arguments are also an error, most often `Incorrect API usage`.

**Modifiers** are given as a string of names joined with `+`, for example `"Ctrl"` or `"Ctrl+Shift"`. `Meta`, `Ctrl`, `Alt` and `Shift` are available. The case does not matter. Modifiers are passed as the last argument, and you can leave out the other optional arguments before them. On macOS `Ctrl` is the Command key and `Meta` is Control, as is usual in Qt.

**End of the script.** The remaining apps are closed automatically with the default timeout, as in `close()`. If an app did not close in time or crashed and the script did not notice it, the script counts as failed.

## Apps

If one app crashes, qtiva closes the others. You cannot launch new apps in this script. This does not apply to an app that did not close in time in `close()`.

An action command may close the app, for example by clicking an "Exit" button. If the app exited normally, the command counts as successful. Commands that wait or read (`waitFor`, `waitForCreation`, `findDelegate`, `findDelegates`, `getProperty`, `verify`, `getAppEnv`, `appLocale`, `appTranslate`) report an error in this case.

### `launch(appId[, profile][, timeout])` -> app

Launches an app from [`apps`](config.md#app-appsid) in the config and waits until it connects.

- `profile` is a full name (`"linux-debug"`) or a suffix (`"debug"`), see the [selection rules](config.md#profile-names).
- `timeout` sets how long to wait. If you leave it out, the default timeout is used. This time does not include preparing and installing an APK on Android. If the app did not connect in time, it is terminated and the command reports an error.
- You can launch several apps or several instances of one app. On one Android device, launching the same app again before the first one is closed is an error.
- A launched app does not become current automatically. To select it, call [`use()`](#useapp).

```js
let editor = launch("editor");
let demo = launch("editor", "debug", 20);
let slow = launch("editor", 30);
```

### `use(app)`

Makes the app current. The following commands look up ids in it. Without `use()`, commands with an id fail with `No current AUT selected`.

### `close(app)`

Asks the app to close and waits up to the default timeout.

- If the app did not close in this time, it is terminated by force. This is an error, and `appState()` returns `AppState.Failed`. On Android such a hang is not detected.
- If the app crashed earlier, this is also an error.
- If the app has already closed by itself or crashed while closing, there is no error.

### `waitForClose(app[, timeout])`

Waits until the app closes by itself, for example after you choose "Exit" in a menu. The command reports an error if the app crashed, is still running or was closed because another app failed.

```js
triggerAction("exit_action");
waitForClose(editor, 10);
```

### `appState(app)` -> `AppState`

Returns the current state without waiting.

| Value | What happened |
|---|---|
| `AppState.Running` | The app is running |
| `AppState.Closed` | The app has closed |
| `AppState.Failed` | The app crashed, did not close in time or the connection to it was lost |

An exit with a non-zero code that bypasses Qt, for example with `std::exit(1)`, also counts as a crash. After a normal exit from the Qt event loop (`QCoreApplication::exit(1)`) the code may be ignored.

If `appState()` returned `AppState.Failed`, qtiva assumes that the script knows about the failure. The script will not fail at the end because of this app. If this failure should make the test fail, check the state with [`assert`](#assertcondition-message).

### `appPlatform(app)` -> `Platform`

Returns the platform of the app as `Platform.Linux`, `Platform.MacOS`, `Platform.Windows` or `Platform.Android`. The command works after the app has closed too.

```js
if (appPlatform(editor) === Platform.Android) {
    touchClick("menu_button");
}
```

### `appLocale([app])` -> string

Returns the locale of the app (`QLocale()` in Qt), the current one by default, for example `"en_US"`. The language of the interface may be different, for example if a translation is not loaded or the language is chosen in the settings of the app. To check labels, use [`appTranslate`](#apptranslateapp-context-text---string).

### `appTranslate([app, ]context, text)` -> string

Translates a string with the translations that are now loaded in the app, the current one by default. This way one script checks labels in any language of the interface.

- `context` is the translation context. For `tr()` it is the class name with its namespace, for `qsTr()` it is the file name without `.qml`. The context is given in the `.ts` file.
- `text` is the source string from `tr()` or `qsTr()`.
- If there is no translation or the context is wrong, `text` is returned. This is not an error.
- Strings with a number (`%n`), strings with a `disambiguation` and translations by id (`qsTrId`) are not supported.

```js
verify("status", "text", appTranslate("MainWindow", "Ready"));
```

## Waiting and search

### `waitFor(id[, timeout])` -> reference

Waits until the object becomes visible and enabled. Accepts only an id. For a QML window (`Window`, `ApplicationWindow`) the command always fails, because a window has no `enabled` property. Use [`waitForCreation`](#waitforcreationid-timeout---reference). For the same reason, mouse, touch and keyboard commands need an element inside the window, not the window itself.

### `waitForCreation(id[, timeout])` -> reference

Waits until the object appears, even if it is not visible. Accepts only an id.

```js
let okButton = waitFor("ok_button", 20);
buttonClick(okButton);
```

### `findDelegate(view, query[, timeout])` -> reference

Finds the first delegate with the given properties in a QML list.

### `findDelegates(view, query[, timeout])` -> array of references

Waits until at least one such delegate is found and returns all matching ones. If none is found before the timeout, the command fails instead of returning an empty array.

- `view` accepts a `ListView`, `GridView`, `PathView` or `Repeater`.
- `query` is a non-empty object with the properties of the delegate and their values. All of them must match. Values are compared as in [`verify`](#verifytarget-property-expected-timeout).
- The list is scrolled to the rows that are not on the screen yet. The rows are in the same order as in the model.
- If no delegate has the property, the command reports an error.
- A reference stays tied to its row when the row moves. If the row was removed, or the model was reset (`modelReset`) or replaced with another one, a command with this reference fails.
- If the model does not inherit `QAbstractItemModel`, for example it is a number or an array, qtiva remembers the row number. It cannot track the row if it moves.
- `view` cannot be a delegate found by this same command.

```js
let row = findDelegate("contacts", { name: "Yana", online: true });
mouseClick(row);

for (let item of findDelegates("contacts", { online: true })) {
    verify(item, "enabled", true);
}
```

## Buttons

The commands work with `QAbstractButton` (`QPushButton`, `QCheckBox`, `QRadioButton`, `QToolButton` and others) and QML `AbstractButton` (`Button`, `CheckBox`, `RadioButton`, `Switch`, `MenuItem`, `TabButton` and others). The left mouse button is pressed at the center of the object.

| Command | What it does |
|---|---|
| `buttonClick(target[, modifiers])` | Clicks |
| `buttonDblClick(target[, modifiers])` | Double-clicks |
| `buttonPress(target[, modifiers])` | Presses the button and releases the mouse outside it, so no click happens |
| `buttonHold(target, holdMs)` | Presses, holds for `holdMs` milliseconds and releases |

`holdMs` is an integer from 1. The hold time is added to the timeout.

### `checkButton(target, checked)`

Brings the button to the given state. If it is already there, no click is made.

- With `true` or `false` the button must be `checkable`. The command makes one click and does not check the result.
- `CheckState.Unchecked`, `CheckState.PartiallyChecked` and `CheckState.Checked` are available only for a check box with three states (`tristate`). The command makes up to two clicks and reports an error if the state was not reached.

```js
buttonClick("ok_button");
buttonClick("list_button", "Ctrl+Shift");
buttonHold("record_button", 1500);
checkButton("autosave", true);
checkButton("select_all", CheckState.PartiallyChecked);
```

## Mouse

### `mouseClick(target[, button[, x, y]][, modifiers])`
### `mouseDblClick(target[, button[, x, y]][, modifiers])`

Click and double-click an object. In QtWidgets this is any widget (`QWidget`), in QtQuick any item (`Item`). The same objects are accepted by `mouseHold`, `wheelEvent` and the [touch commands](#touch).

- `button` accepts `MouseButton.*`. The left button is used by default.
- `x` and `y` set a point relative to the top left corner of the object. The default is the center. The coordinates are given together and only after `button`.

```js
mouseClick("canvas");
mouseClick("canvas", "Shift");
mouseClick("canvas", MouseButton.RightButton);
mouseClick("canvas", MouseButton.LeftButton, 10, 25, "Ctrl");
```

In QtWidgets apps a right click does not open the context menu.

### `mouseHold(target, button, x, y, holdMs)`

Presses the button at the given point, holds it and releases it.

### `wheelEvent(target, dx, dy[, angleDx, angleDy][, modifiers])`

Turns the mouse wheel at the center of the object. `dx` and `dy` set the scrolling in pixels (`pixelDelta`), and `angleDx` and `angleDy` the angle of the wheel (`angleDelta`, a usual step is 120). The angles are given together and are 0 by default.

```js
wheelEvent("page", 0, 0, 0, -120);
wheelEvent("map", 0, 0, 0, 120, "Ctrl");
```

### Commands for `MouseArea`

The commands work only with a QML `MouseArea` and use the left button at the center of the object.

| Command | What it does |
|---|---|
| `mouseAreaClick(target[, modifiers])` | Clicks |
| `mouseAreaDblClick(target[, modifiers])` | Double-clicks |
| `mouseAreaPress(target[, modifiers])` | Presses the area and releases the mouse outside it |
| `mouseAreaHold(target, holdMs)` | Presses, holds for `holdMs` milliseconds and releases |

### `clickOutside(popup[, button])`

Clicks outside a QML popup (`Popup`, `Menu`, `Dialog`, `Drawer`) to close it. Waits until the popup is fully open and finds a free place. If there is no such place, reports an error. Does not check whether the popup closed.

## Touch

| Command | What it does |
|---|---|
| `touchClick(target[, x, y])` | Touches |
| `touchDblClick(target[, x, y])` | Touches twice |
| `touchHold(target, x, y, holdMs)` | Touches, holds for `holdMs` milliseconds and releases |

`x` and `y` are given together. `touchClick` and `touchDblClick` use the center of the object by default.

## Text and keys

### `setText(target, text[, position[, column]])`

Replaces the text of a field. The command selects and deletes all the text, then types the new one. An empty string clears the field.

### `typeText(target, text[, position[, column]])`

Types text and deletes nothing.

In both commands `\n` in the text presses Return and `\t` presses Tab. The commands work with `QLineEdit`, `QTextEdit`, `QPlainTextEdit`, spin boxes (`QAbstractSpinBox`), `TextField`, `TextArea`, `TextInput`, `TextEdit`, and also with `QComboBox` and the QML `ComboBox` and `SpinBox` if they are editable (`editable`).

In date and time fields (`QDateTimeEdit`) `setText` sets the value at once. The text must match the format of the field, and an empty string is an error. The format often depends on the system language, so such a script may fail on another computer. `typeText` types the characters one by one, and because of separators such as `-` and `:` the date may turn out wrong without an error. It is more reliable to use [`setValue`](#setvaluetarget-value-second), which takes a date in the ISO format.

### `keyEvent(target, key[, position[, column]])`

Presses a key or a key combination in the object, for example `"Return"`, `"Esc"`, `"F5"`, `"Ctrl+S"`. The names are the same as in `QKeySequence`. Only the first combination of a sequence such as `"Ctrl+K, Ctrl+C"` is used.

### Cell editor

When `position` is given, the object is a list, a table or a tree, and the editor of the open cell gets the keys. Open the editor first, for example with a double click. If the cell always shows an input field, you do not need to open it. `position` and `column` are given as in [delegateClick](#lists-tables-and-trees), but you cannot look up a cell by its text. `PathView` is not supported.

```js
setText("name_field", "Anna");
keyEvent("name_field", "Return");

delegateDblClick("table", [2, 1]);
setText("table", "42", [2, 1]);
keyEvent("table", "Return", [2, 1]);
```

## Values

### `setValue(target, value[, second])`

| `value` | Objects |
|---|---|
| Number | `QSlider`, `QScrollBar`, `QDial` and other `QAbstractSlider`, as well as `QSpinBox`, `QDoubleSpinBox` and QML `Slider`, `Dial`, `SpinBox` |
| Number from 0 to 1 | QML `ScrollBar`, sets its `position` |
| Two numbers | QML `RangeSlider`, the lower and upper values |
| String with an ISO date or time | `QDateTimeEdit`, `QDateEdit`, `QTimeEdit`, `QCalendarWidget` (date only) |
| String | QML `SpinBox`. Its `valueFromText` function parses the text |

If a QML `SpinBox` has its own `valueFromText`, give the value as it is shown on the screen, for example `"50%"` or `1.5`. Without it, only integers are accepted.

For `QAbstractSlider` and `QSpinBox` the fractional part is dropped. The command does not check the final value. If it matters, add `verify`.

If you pass only a date to `QDateTimeEdit`, the time becomes `00:00`. If you pass only a time (`"10:30:00"`), the date does not change.

```js
setValue("volume", 70);
setValue("price_range", 100, 500);
setValue("start_date", "2026-12-31");
setValue("start_time", "2026-12-31T10:30:00");
```

### `changeValue(target, type)`

Changes the value by a step or takes it to the minimum or the maximum. Of the QtQuick items, the command works only with `SpinBox`. For `Slider`, `Dial`, `RangeSlider` and `ScrollBar` from QtQuick, set the value with [`setValue`](#setvaluetarget-value-second).

| Objects | Allowed `ChangeType` |
|---|---|
| `QSlider`, `QScrollBar`, `QDial` and other `QAbstractSlider` | `Up`, `Down`, `SingleStepAdd`, `SingleStepSub`, `PageStepAdd`, `PageStepSub`, `ToMinimum`, `ToMaximum` |
| `QSpinBox`, `QDoubleSpinBox`, QML `SpinBox` | `Up`, `DblUp`, `Down`, `DblDown` |

For `QAbstractSlider`, `Up` and `Down` are the same as `SingleStepAdd` and `SingleStepSub`. `DblUp` and `DblDown` change the value by two steps.

```js
changeValue("volume", ChangeType.PageStepAdd);
changeValue("count", ChangeType.DblUp);
```

## Selecting items

Indexes start from 0. If you give a text, the first item with this text is selected. If you give a text and an index, the item is selected by the index and the text is checked. A wrong index or text is an error at once, without waiting.

### `selectItem(target, index | text[, index])`

Selects an item in a `QComboBox`, a QML `ComboBox` or a `Tumbler`. A `Tumbler` accepts only an index.

The command changes `currentIndex` without opening the list. The `activated` signal is emitted only when a user acts, so the command does not emit it.

### `selectTabItem(target, index | text[, index])`

Selects a tab in a `QTabBar`.

### `selectViewItem(target, index)`

Selects a page in a QML `SwipeView` or an item in a `PathView`. Only an index is accepted.

```js
selectItem("color", 2);
selectItem("color", "Red");
selectItem("color", "Red", 2);
selectTabItem("tabs", "Settings");
selectViewItem("pages", 1);
```

## Lists, tables and trees

A cell is given in one of these ways.

| Notation | What it means |
|---|---|
| `5` | A row of a list |
| `[row, column]` | A cell of a table |
| `[0, 2, 1]` | A row of a tree, given by the path through the rows from the root |
| `[0, 2, 1], 3` | The same row of the tree and column 3. A separate column is given only for a tree |
| `"text"` | The first visible cell with this text |
| `"text", 5` | Row 5 with a check of the text. For a table or a tree, the same form is `"text", [2, 1]`, and for a column of a tree it is `"text", [0, 2, 1], 3` |

Indexes start from 0 and match the model. You can search by text only in widgets. QML lists accept only indexes. A cell in a hidden row or inside a collapsed node is not available, so the command waits for it to appear. The list scrolls to the cell by itself. For a `PathView`, first select the item with [`selectViewItem`](#selectviewitemtarget-index) if it is not on the screen.

### `delegateClick(view, cell...)`
### `delegateDblClick(view, cell...)`

Click and double-click a cell with the left button. They work with `QAbstractItemView` (`QListView`, `QTableView`, `QTreeView` and others) and QML `ListView`, `GridView`, `PathView`, `TableView`, `TreeView`.

```js
delegateClick("files", 5);
delegateClick("files", "readme.txt");
delegateClick("files", "readme.txt", 5);
delegateDblClick("table", [2, 1]);
delegateClick("tree", [0, 2, 1], 3);
```

### `expandDelegate(tree, node...)`
### `collapseDelegate(tree, node...)`

Expand and collapse a node of a `QTreeView` or a QML `TreeView`. A node is given like a cell but without a column. Before the action, the command waits until the node has child rows.

```js
expandDelegate("tree", [0]);
expandDelegate("tree", [0, 2]);
collapseDelegate("tree", "Documents");
```

### `setSelection(view, ranges[, current[, column]])`

Selects cells in a `QAbstractItemView` and clears the previous selection.

`ranges` is a non-empty array of ranges.

| Field | What it is |
|---|---|
| `rows` | **Required.** Rows: a number, `[first, last]` or `"ALL"` |
| `columns` | **Required for a table and a tree.** Columns in the same form. Not given for a list |
| `parent` | **Only for a tree.** Path to the parent. The top level is used by default |

`current` and `column` set the current cell as in `delegateClick`, but only by indexes. The view must allow such a selection. With `SingleSelection` you can select one cell. The ranges and `"ALL"` also include hidden rows and rows inside collapsed nodes.

```js
setSelection("files", [{ rows: [1, 4] }]);
setSelection("table", [{ rows: 0, columns: "ALL" }, { rows: [3, 5], columns: [0, 1] }], [5, 1]);
setSelection("tree", [{ parent: [0], rows: "ALL", columns: 0 }]);
```

### `clearSelection(view)`

Clears the selection in a `QAbstractItemView`.

### `undoCommand(view, row | text[, row])`

Clicks a row of a `QUndoView` and takes the app back to that state. Row 0 is the state before the first command.

## Menus, dialogs, windows

### `triggerAction(action[, checked])`

Triggers a `QAction` or a QML `Action`. Waits until the action becomes enabled, and for a `QAction` also visible. With `checked` the action must be `checkable`. If it is already in the given state, nothing happens. If the state does not match `checked` after the call, the command reports an error.

```js
triggerAction("save_action");
triggerAction("show_grid_action", true);
```

### `closeDialog(target)`

Closes any object with a `close()` method, for example a `QDialog` or a QML `Dialog`, `Popup`, `Menu` or `Drawer`.

### `closeWindow(target)`

Closes a window. In QtWidgets this is a top-level widget, for example `QMainWindow` or `QDialog`, in QtQuick it is `Window` or `ApplicationWindow`.

Both commands only ask to close and do not wait for the result. If you need to be sure that the window is closed, check the `visible` property with `verify`. This does not work for a window that is deleted when it closes.

## Properties and checks

### `getProperty(target, name)` -> value

Reads a property of an object at once, without waiting for a certain value. If there is no such property, returns `undefined`. Enums are returned as a number. A value of an unsupported type is an error.

### `verify(target, property, expected[, timeout])`

Waits until the value of the property matches `expected`. If this does not happen before the timeout, the command reports an error with the actual and expected values. The error is immediate if there is no such property, its type is not supported or the expected value is impossible for it, for example an unknown enum name.

The table shows how property values look in a script.

| Qt type | JavaScript value |
|---|---|
| `bool`, numbers, `QString` | `true` or `false`, a number, a string. The string `"5"` does not equal the number `5` |
| Enum | A number. In `verify` you can give a name, for example `"AlignLeft"` |
| Flags | A number. In `verify` you can list names with `\|`, for example `"AlignLeft\|AlignTop"` |
| `QUrl` | A string |
| `QPoint`, `QSize`, `QRect` | `{x, y}`, `{width, height}`, `{x, y, width, height}` |
| `QColor` | `"#rrggbb"` or `"#aarrggbb"`. In `verify` you can also give `"red"` |
| `QDate`, `QTime`, `QDateTime` | An ISO string, time with milliseconds, for example `"10:30:00.000"`. `QDateTime` is returned in UTC, and the moment in time is compared |
| Lists and maps | An array and an object, compared as a whole |
| Null pointer, invalid color, date or time | `null` |

References to other objects, `QByteArray`, `QFont` and other types that are not in the table are not supported. `NaN`, infinity and integers with an absolute value above 2^53 - 1 are not supported either.

```js
verify("status", "text", "Ready");
verify("status", "text", "Done", 30);
verify("panel", "geometry", { x: 0, y: 0, width: 200, height: 100 });
let count = getProperty("list", "count");
```

### `assert(condition[, message])`

Stops the script with an error if `condition` is `false`. The condition must be `true` or `false`. A number, `undefined` and other values are also an error. `message` is a string with an explanation.

```js
assert(getProperty("list", "count") > 3, "the list is too short");
```

## Environment and time

### `getEnv(name)` -> string

Reads an environment variable of qtiva itself without asking the app. If the variable is not set, returns `undefined`.

### `setEnv(name, value)`
### `unsetEnv(name)`

Change or remove a variable in the environment of qtiva itself. Linux, macOS and Windows apps launched after the call get the changed environment.

- `value` is a string and may be empty. On Windows an empty value removes the variable.
- At the end of the script the previous values are restored.
- The change also affects qtiva itself: `getEnv` returns the new value, and variables such as `PATH` and `HOME` affect the search for programs and files needed to launch apps.
- The environment of apps that are already running does not change. Android apps do not get the environment of qtiva.
- If the variable is set in `env` of the config or in `.env`, the app gets the value from there.
- The changes do not affect [`${VAR}`](config.md#variables-var) in the config, because the config has already been read.
- Names with the `QTIVA_` prefix are reserved.

### `getAppEnv([app, ]name)` -> string

Reads an environment variable of a running app, the current one by default. If the variable is not set, returns `undefined`.

```js
setEnv("APP_LANG", "ru");
let editor = launch("editor");
assert(getAppEnv(editor, "APP_LANG") === "ru");
```

### `sleep(seconds)`

Pauses the script. To wait for a certain state, use [`waitFor`](#waitforid-timeout---reference) or [`verify`](#verifytarget-property-expected-timeout).

### `setDefaultTimeout(seconds)`

Changes the default timeout until the end of this script.

## Constants

| Object | Values |
|---|---|
| `MouseButton` | `NoButton`, `LeftButton`, `RightButton`, `MiddleButton`, `BackButton`, `ForwardButton` |
| `CheckState` | `Unchecked`, `PartiallyChecked`, `Checked` |
| `ChangeType` | `Up`, `DblUp`, `Down`, `DblDown`, `SingleStepAdd`, `SingleStepSub`, `PageStepAdd`, `PageStepSub`, `ToMinimum`, `ToMaximum` |
| `AppState` | `Running`, `Closed`, `Failed` |
| `Platform` | `Linux`, `MacOS`, `Windows`, `Android` |
