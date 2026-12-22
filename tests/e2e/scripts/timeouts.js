// Wrong timeouts fail at once. No app is launched
function expectError(command, text) {
    let error = "";
    try {
        command();
    } catch (e) {
        error = String(e);
    }
    assert(error.indexOf(text) >= 0, "expected '" + text + "', got: '" + error + "'");
}

function expectWrongTimeout(command) {
    [undefined, NaN, "abc"].forEach(function(value) {
        expectError(function() {
            command(value);
        }, "Timeout value must be a number");
    });
    [0, -1].forEach(function(value) {
        expectError(function() {
            command(value);
        }, "Timeout value must be >= 1 millisecond");
    });
    [1e10, Infinity].forEach(function(value) {
        expectError(function() {
            command(value);
        }, "Timeout value must be <= 2147483 seconds");
    });
}

expectWrongTimeout(sleep);
expectWrongTimeout(setDefaultTimeout);

// The commands with an optional timeout check it the same way
expectError(function() {
    launch("quick_app", NaN);
}, "Timeout value must be a number");
expectError(function() {
    launch("quick_app", 1e10);
}, "Timeout value must be <= 2147483 seconds");

sleep(0.001);
