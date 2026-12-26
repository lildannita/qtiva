# Recording a script

```bash
qtiva qtiva.yml --record
```

The config needs a [`record`](config.md#recording-record) section with the `output_dir` field. Recording opens the `<project> | qtiva` panel, and you launch apps from it.

## Panel

| Button | What it does |
|---|---|
| **Applications** | Opens the [applications panel](#applications-panel): launching apps and the list of running ones |
| **Verifications** | Opens the [verification panel](#verification-panel): choosing properties to check |
| **Comments** | Opens the [comments panel](#comments-panel) |
| **Complete** | Closes the apps, saves the script and the mapping files |
| **Cancel** | Ends the recording without saving. Everything recorded is lost |

**Complete** and **Cancel** ask for confirmation.

If one of the apps crashes, the recording stops and nothing is saved. If an app closed by itself, the recording goes on.

During recording, qtiva prints the output of Linux, macOS and Windows apps to the terminal. The output of Android apps is not printed.

### Applications panel

1. Select an app, a platform (Desktop or Android) and a profile.
2. Check the **Instance ID**. It is filled in automatically and becomes the name of the variable in the script. Latin letters, digits, `_` and `$` are allowed. The name must not start with a digit or match the name of a running app. In the script, qtiva removes `$`, repeated `_` and any `_` at the beginning and the end of the name.
3. Click **Launch**.

You can pause and resume the recording and close apps. These actions are available for each app separately or for all of them at once.

### Verification panel

While this panel is open, the apps do not respond to the mouse, touches or the keyboard. A click only selects an object.

1. Click an element in the app. The panel shows the object tree and the properties. Click the same place again to select the parent, or right-click to go back to the original object. You can also select another object in the tree.
2. Mark the properties. There is a filter for searching. **Select All** and **Clear Selection** act on the visible rows. You cannot mark properties that qtiva cannot verify.
3. Click **Accept Selection**. For each marked property, even one hidden by the filter, qtiva adds a `verify(...)` call to the script.

### Comments panel

Type the text and click **Save Comment**. If the **Block comment** check box is on, the comment is written in `/* */`, otherwise after `//`.

## What you get

```js
let editor = launch("editor", "linux");

use(editor);
buttonClick("Open");
verify("obj_status", "text", "Ready");

close(editor);
```

- [`use()`](script-api.md#useapp) is written each time you move to another app.
- If an app closed by itself, [`waitForClose()`](script-api.md#waitforcloseapp-timeout) is written instead of [`close()`](script-api.md#closeapp).
- Clicks that change nothing are recorded as comments. These are, for example, clicks outside any element, clicks that only set the focus or open the list of a `QComboBox`, clicks on menu separators and on items with a submenu. If you need such a click, remove `//`.
- If you turn on `generate_cycles` in the [`record`](config.md#recording-record) section of the config, identical actions in a row are folded into `for (let i = 0; i < N; ++i)` when there are at least `cycle_min_count` of them. This applies to clicks, touches, holds, `changeValue`, `clearSelection`, `closeDialog`, `closeWindow` and actions with cells and nodes. Other actions, for example typing text, keys, selecting items and setting values, are not folded.
- New objects are added to the [mapping file](mapping.md).

## What is not recorded

- Wheel scrolling. In playback, commands scroll the area to the object by themselves. If you need the wheel itself, add [`wheelEvent`](script-api.md#wheeleventtarget-dx-dy-angledx-angledy-modifiers).
- Dragging. A comment `drag on ... is not recorded` is left in its place. Moving a slider is recorded as [`setValue`](script-api.md#setvaluetarget-value-second).

Add these [commands](script-api.md) to a script by hand: `waitFor`, `waitForCreation`, `findDelegate`, `findDelegates`, `getProperty`, `typeText`, `assert`, `sleep`, `setDefaultTimeout`, `appState`, `appPlatform`, `appLocale`, `appTranslate`, `getEnv`, `setEnv`, `unsetEnv`, `getAppEnv`.
