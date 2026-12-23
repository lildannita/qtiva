// close() kills an app that does not close in time and reports it. The script may go on
let hung = launch("widgets_app");
use(hung);
selectTabItem("obj_qt_tabwidget_tabbar", "Windows", 6);
buttonClick("Hang_in_1_s");
sleep(2);
assert(appState(hung) == AppState.Running);

let error = "";
setDefaultTimeout(2);
try {
    close(hung);
} catch (e) {
    error = String(e);
}
setDefaultTimeout(5);
assert(error.indexOf("Application did not close in 2000 ms and was killed") >= 0,
       "got: '" + error + "'");
assert(appState(hung) == AppState.Failed);

let next = launch("widgets_app");
close(next);
assert(appState(next) == AppState.Closed);
