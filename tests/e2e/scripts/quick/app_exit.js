// The app exits on its own, with code 0, while `command` waits: the command fails
function expectClosedDuring(command, name) {
    let quick_app = launch("quick_app");
    use(quick_app);
    buttonClick("Popups");
    buttonClick("Exit_in_1_s");

    const text = "closed while '" + name + "' was pending";
    let error = "";
    try {
        command();
    } catch (e) {
        error = String(e);
    }
    if (error.indexOf(text) < 0) {
        throw new Error("expected an error with '" + text + "', got: '" + error + "'");
    }
    close(quick_app);
}

// --- Commands that wait ---
expectClosedDuring(function() {
    verify("lastEvent", "text", "never shown");
}, "verify");
// The button is never created: nothing starts its timer
expectClosedDuring(function() {
    waitForCreation("Delayed");
}, "waitForCreation");

// --- An action that closes the app ---
let quick_app = launch("quick_app");
use(quick_app);
closeWindow("obj_mainWindow");
close(quick_app);

// --- A closed app does not take away the selection of another one ---
function expectClosed(command) {
    const text = "Application is already closed";
    let error = "";
    try {
        command();
    } catch (e) {
        error = String(e);
    }
    assert(error.indexOf(text) >= 0, "expected '" + text + "', got: '" + error + "'");
}

// Two different apps: Android keeps one copy of an app at a time. The selected one is launched
// last: Android suspends the app that is not in front.
let closed = launch("widgets_app");
use(closed);
let closedLog = waitFor("lastEvent");
let selected = launch("quick_app");
close(closed);
use(selected);
expectClosed(function() {
    mouseClick(closedLog);
});
buttonClick("Popups");
expectClosed(function() {
    use(closed);
});
buttonClick("Mouse");
close(selected);
