// The event log shows the last event of the app as "<objectName>: <event>".
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

let widgets_app = launch("widgets_app");
use(widgets_app);
selectTabItem("obj_qt_tabwidget_tabbar", "Windows", 6);

// --- Modal dialogs ---
// The dialogs run exec(): their own event loop, while the click that opened them goes on
buttonClick("Dialog");
setText("obj_windowsDialogName", "Yana");
buttonClick("OK");
expectEvent("windowsDialog: accepted name = Yana");
buttonClick("Dialog");
buttonClick("Cancel");
expectEvent("windowsDialog: rejected");
buttonClick("Dialog");
closeDialog("obj_windowsDialog");
expectEvent("windowsDialog: rejected");

buttonClick("Message_box");
buttonClick("No");
expectEvent("windowsMessageBox: answer No");
buttonClick("Message_box");
buttonClick("Yes");
expectEvent("windowsMessageBox: answer Yes");

// --- Second window ---
buttonClick("Second_window");
buttonClick("Click_me");
expectEvent("secondWindowButton: clicked");
closeWindow("obj_windowsSecondWindow");
expectEvent("windowsSecondWindow: closed");

// --- Created later ---
// The button appears 2 s after the click: the step waits for it
buttonClick("Create_a_button_in_2_s");
buttonClick("Delayed");
expectEvent("windowsDelayedButton: clicked");

closeWindow("obj_mainWindow");
close(widgets_app);
