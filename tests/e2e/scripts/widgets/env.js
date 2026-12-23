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

// --- App ---
let widgets_app = launch("widgets_app");
use(widgets_app);
assert(getAppEnv("E2E_APP_ONLY") === "from qtiva.yml");
assert(getAppEnv("E2E_SCRIPT") === getEnv("E2E_SCRIPT"), "the app inherits the environment");
assert(getAppEnv("E2E_NOT_SET") === undefined);

// --- Another app than the current one ---
let quick_app = launch("quick_app");
use(quick_app);
assert(getAppEnv(widgets_app, "E2E_APP_ONLY") === "from qtiva.yml");
assert(getAppEnv(quick_app, "E2E_APP_ONLY") === undefined);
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
