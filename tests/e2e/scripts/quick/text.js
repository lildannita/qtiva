// The event log shows the last event of the app as "<objectName>: <event>".
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

let quick_app = launch("quick_app");
use(quick_app);
buttonClick("Text");

// --- Text fields ---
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
setText("obj_textTextArea", "line 1\nline 2");
verify("obj_textTextArea", "text", "line 1\nline 2");

setText("obj_textEdit", "line 1\nline 2");
verify("obj_textEdit", "text", "line 1\nline 2");

// --- Plain TextInput ---
setText("obj_textInput", "hello world");
keyEvent("obj_textInput", "Return");
expectEvent("textInput: finished hello world");

// --- Editable spin box and combo box ---
setText("obj_textSpin", "42");
keyEvent("obj_textSpin", "Return");
expectEvent("textSpin: value 42");
changeValue("obj_textSpin", ChangeType.Up);
expectEvent("textSpin: value 43");
changeValue("obj_textSpin", ChangeType.Down);
expectEvent("textSpin: value 42");
// A double click is two clicks for the spin box
changeValue("obj_textSpin", ChangeType.DblUp);
expectEvent("textSpin: value 44");
changeValue("obj_textSpin", ChangeType.DblDown);
expectEvent("textSpin: value 42");

setText("obj_textCombo", "Durian");
keyEvent("obj_textCombo", "Return");
expectEvent("textCombo: finished Durian");

closeWindow("obj_mainWindow");
close(quick_app);
