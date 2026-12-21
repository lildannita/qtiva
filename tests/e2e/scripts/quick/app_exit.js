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
