# Limitations

## The app

- Qt must be linked dynamically. qtiva does not work with a static build of Qt.
- The agent and the app must have the same major and minor version of Qt.
- The agent needs the Qt Core, Widgets, Quick, Network and Test libraries. If the app lacks any of them, it will not start with the agent. Give the folder with the libraries in [`qt_libs`](reference/config.md#desktop-profile-linux-macos-windows) or turn on [`unsafe_pack_libs_fallback`](reference/config.md#root).
- qtiva sees only Qt objects. It has no access to system windows, for example the standard file dialog. In a test build of the app, you can replace them with Qt windows using the `Qt::AA_DontUseNativeDialogs` attribute. On Android with Qt 5.15 it does not affect `QMessageBox`, so also call `qputenv("QT_USE_ANDROID_NATIVE_DIALOGS", "0")` before you create `QApplication`.

## Platforms

| Platform | Limitation |
|---|---|
| macOS | The agent does not load into an app signed with the hardened runtime. For tests, you need a build without it |
| Windows | An antivirus may prevent the agent from loading |
| Android | Only the `arm64-v8a` and `x86_64` architectures are supported |
| Android | The data of the app on the device is [deleted](reference/environment.md#android) |
| Android | `args` and `env` are not passed to the app. Use [`intent_extras`](reference/config.md#intent_extras-parameters) |
| Android | qtiva does not notice that an app hangs while closing |
| Android | The same app cannot run twice on one device at the same time |
| Android | Only the app on the screen, that is, the last one launched, performs commands. `use()` does not bring another app to the screen |
| Android | A Qt 6.8 app [sometimes does not launch the first time](#launching-qt-68-apps-on-android) |

### Launching Qt 6.8 apps on Android

Sometimes [`launch()`](reference/script-api.md#launchappid-profile-timeout---app) fails with `Application launch timed out`, although the app has appeared on the screen. Android may recreate the app window right after the launch. In this case, Qt 6.8 restarts the whole app, and qtiva loses the connection to it.

A longer timeout does not help. Run the script again or repeat `launch()` in the script itself.

```js
let editor;
try {
    editor = launch("editor");
} catch (e) {
    editor = launch("editor");
}
```

## Recording

- [Wheel scrolling and dragging](reference/record.md#what-is-not-recorded) are not recorded.
- Opening a QtQuick submenu by hovering (Qt 5.15) and opening a `Drawer` with a gesture from the window edge are not recorded.
- The coordinates in `mouse...` and `touch...` commands are recorded in pixels. If the window size or the font is different, a command may hit another place.
- An object inside a QML delegate is recorded with the number of the delegate. If the order of rows changes, the path points to another row. It is more reliable to find the row with [`findDelegate`](reference/script-api.md#finddelegateview-query-timeout---reference).
- If a button in the app itself closed a QtQuick window, an extra [`closeWindow`](reference/script-api.md#closewindowtarget) may appear before [`waitForClose`](reference/script-api.md#waitforcloseapp-timeout). Delete it by hand.

## Playback

- A right click in QtWidgets apps does not open the context menu.
- The commands for buttons, lists and other elements simulate a mouse on Android too. For touches there are [separate commands](reference/script-api.md#touch).
- If one app crashes, qtiva also closes the other apps of this script.
- qtiva does not interrupt an infinite loop in a script. Stop the run by hand.
- Two runs of qtiva on one computer at the same time may interfere with each other.
