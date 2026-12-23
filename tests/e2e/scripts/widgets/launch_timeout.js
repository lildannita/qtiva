// An app that does not start in time is stopped: the script may launch it again
let error = "";
try {
    launch("widgets_app", 0.001);
} catch (e) {
    error = String(e);
}
assert(error.indexOf("Application launch timed out (1 ms)") >= 0, "got: '" + error + "'");

let app = launch("widgets_app");
assert(appState(app) == AppState.Running);
close(app);
