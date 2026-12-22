// A script that finds out about a crash decides what to do about it: this one passes
function expectError(command, text) {
    let error = "";
    try {
        command();
    } catch (e) {
        error = String(e);
    }
    assert(error.indexOf(text) >= 0, "expected '" + text + "', got: '" + error + "'");
}

let other = launch("widgets_app");
let crashed = launch("widgets_app");
use(crashed);
selectTabItem("obj_qt_tabwidget_tabbar", "Windows", 6);
buttonClick("Crash_in_1_s");
assert(appState(crashed) == AppState.Running);

// The crash of one app closes the others
expectError(function() {
    waitForClose(other);
}, "Application was closed because another application failed");
assert(appState(crashed) == AppState.Failed);
