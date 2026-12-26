// widgets_app translates only "Ready" of "TestContext"
function expectError(command) {
    let failed = false;
    try {
        command();
    } catch (e) {
        failed = true;
    }
    assert(failed, "an error was expected");
}

// --- No current app ---
expectError(function() {
    appLocale();
});
expectError(function() {
    appTranslate("TestContext", "Ready");
});

let widgets_app = launch("widgets_app");
use(widgets_app);

// --- Locale: depends on the system ---
assert(/^(C|[a-z]{2,3}(_\w+)*)$/.test(appLocale()), "unexpected locale: " + appLocale());
assert(appLocale(widgets_app) === appLocale());
expectError(function() {
    appLocale("widgets_app");
});

// --- Translation ---
assert(appTranslate("TestContext", "Ready") === "Готово");
assert(appTranslate(widgets_app, "TestContext", "Ready") === "Готово");
assert(appTranslate("TestContext", "Not translated") === "Not translated");
assert(appTranslate("OtherContext", "Ready") === "Ready", "the context matters");
expectError(function() {
    appTranslate("Ready");
});
expectError(function() {
    appTranslate("", "Ready");
});
expectError(function() {
    appTranslate("TestContext", "");
});
expectError(function() {
    appTranslate(widgets_app, "TestContext");
});

close(widgets_app);
expectError(function() {
    appLocale(widgets_app);
});
