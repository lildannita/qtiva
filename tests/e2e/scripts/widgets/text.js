// The event log shows the last event of the app as "<objectName>: <event>".
// A field logs its text when editing finishes, here on Enter.
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

let widgets_app = launch("widgets_app");
use(widgets_app);
selectTabItem("obj_qt_tabwidget_tabbar", "Text", 1);

// --- Line edits ---
setText("obj_textLine", "hello world");
keyEvent("obj_textLine", "Return");
expectEvent("textLine: finished hello world");

setText("obj_textPassword", "secret");
keyEvent("obj_textPassword", "Return");
expectEvent("textPassword: finished secret");

setText("obj_textMask", "123-456");
keyEvent("obj_textMask", "Return");
expectEvent("textMask: finished 123-456");

setText("obj_textValidated", "123");
keyEvent("obj_textValidated", "Return");
expectEvent("textValidated: finished 123");

// The field logs these keys itself, Tab moves the focus on
keyEvent("obj_textKeys", "Return");
expectEvent("textKeys: key Return");
keyEvent("obj_textKeys", "Esc");
expectEvent("textKeys: key Esc");
keyEvent("obj_textKeys", "Tab");
expectEvent("textKeys: key Tab");

// --- Multi-line editors: no log, the text is checked directly ---
setText("obj_textRich", "line 1\nline 2");
verify("obj_textRich", "plainText", "line 1\nline 2");

setText("obj_textPlain", "line 1\nline 2");
verify("obj_textPlain", "plainText", "line 1\nline 2");

// --- Numbers, dates and times ---
setText("obj_textSpin", "42");
keyEvent("obj_textSpin", "Return");
expectEvent("textSpin: finished 42 pcs");

setText("obj_textDoubleSpin", "3.14");
keyEvent("obj_textDoubleSpin", "Return");
expectEvent("textDoubleSpin: finished 3.14");

setText("obj_textDate", "2026-02-20");
keyEvent("obj_textDate", "Return");
expectEvent("textDate: finished 2026-02-20");

setText("obj_textTime", "08:05:30");
keyEvent("obj_textTime", "Return");
expectEvent("textTime: finished 08:05:30");

setText("obj_textDateTime", "2027-03-01 09:15");
keyEvent("obj_textDateTime", "Return");
expectEvent("textDateTime: finished 2027-03-01 09:15");

// --- Key sequence and editable combo box ---
keyEvent("obj_textKeySequence", "Ctrl+K");
expectEvent("textKeySequence: finished Ctrl+K");

setText("obj_textCombo", "Durian");
keyEvent("obj_textCombo", "Return");
expectEvent("textCombo: finished Durian");

closeWindow("obj_mainWindow");
close(widgets_app);
