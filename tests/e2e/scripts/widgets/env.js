// E2E_APP_ONLY is set in the "env" of widgets_app, the other variables by the runner
function expectError(command) {
    let failed = false;
    try {
        command();
    } catch (e) {
        failed = true;
    }
    assert(failed, "an error was expected");
}

// --- qtiva, no app is needed ---
assert(getEnv("E2E_SCRIPT") === "scripts/widgets/env.js");
assert(getEnv("E2E_ANDROID_ABI") === "", "a variable without a value is an empty string");
assert(getEnv("E2E_APP_ONLY") === undefined);
expectError(function() {
    getEnv("");
});
expectError(function() {
    getAppEnv("E2E_SCRIPT");
});

setEnv("E2E_SET", "before launch");
assert(getEnv("E2E_SET") === "before launch");
setEnv("E2E_APP_ONLY", "from the script");
unsetEnv("E2E_ANDROID_ABI");
assert(getEnv("E2E_ANDROID_ABI") === undefined);
unsetEnv("E2E_NOT_SET");
expectError(function() {
    setEnv("E2E_SET");
});
expectError(function() {
    setEnv("QTIVA_PACKS_DIR", "");
});
expectError(function() {
    unsetEnv("QTIVA_PACKS_DIR");
});

// --- App ---
let widgets_app = launch("widgets_app");
use(widgets_app);
assert(getAppEnv("E2E_APP_ONLY") === "from qtiva.yml", "qtiva.yml wins over setEnv()");
assert(getAppEnv("E2E_SCRIPT") === getEnv("E2E_SCRIPT"), "the app inherits the environment");
assert(getAppEnv("E2E_NOT_SET") === undefined);
assert(getAppEnv("E2E_SET") === "before launch");
assert(getAppEnv("E2E_ANDROID_ABI") === undefined);

// setEnv() and unsetEnv() do not touch an app that is running
unsetEnv("E2E_APP_ONLY");
setEnv("E2E_SET", "after launch");
assert(getAppEnv("E2E_SET") === "before launch");

// --- Another app than the current one ---
let quick_app = launch("quick_app");
use(quick_app);
assert(getAppEnv(widgets_app, "E2E_APP_ONLY") === "from qtiva.yml");
assert(getAppEnv(quick_app, "E2E_APP_ONLY") === undefined);
assert(getAppEnv(quick_app, "E2E_SET") === "after launch");
assert(getAppEnv("E2E_APP_ONLY") === undefined, "the current app stays the same");
expectError(function() {
    getAppEnv(undefined, "E2E_SCRIPT");
});
expectError(function() {
    getAppEnv(quick_app);
});

close(widgets_app);
expectError(function() {
    getAppEnv(widgets_app, "E2E_APP_ONLY");
});
close(quick_app);
