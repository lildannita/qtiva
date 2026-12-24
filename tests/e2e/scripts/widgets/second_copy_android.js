// A second copy of a running app is an error of launch(), the first copy goes on
let first = launch("widgets_app");
let error = "";
try {
    launch("widgets_app");
} catch (e) {
    error = String(e);
}
assert(error.indexOf("is already running on") >= 0, "got: '" + error + "'");

assert(appState(first) == AppState.Running);
use(first);
selectTabItem("obj_qt_tabwidget_tabbar", "Windows", 6);
close(first);

let second = launch("widgets_app");
assert(appState(second) == AppState.Running);
close(second);
