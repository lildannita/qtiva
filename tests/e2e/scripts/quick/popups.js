// The event log shows the last event of the app as "<objectName>: <event>".
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

let quick_app = launch("quick_app");
use(quick_app);
buttonClick("Popups");

// --- Popup ---
// Esc is left out: a Qt 6 popup without focus does not close on it, a Qt 5 one does
buttonClick("Popup_button");
buttonClick("Click_and_close");
expectEvent("popupsPopup: closed");

buttonClick("Popup_button");
clickOutside("obj_popupsPopup");
verify("obj_popupsPopup", "visible", "false");
expectEvent("popupsPopup: closed");

// A click past a popup that is not modal reaches the button under it too
buttonClick("Popup_button");
buttonClick("Dialog");
verify("obj_popupsPopup", "visible", "false");
verify("obj_popupsDialog", "visible", "true");
buttonClick("Dialog_cancel");
expectEvent("popupsDialog: rejected");

// --- Modal popup without dimming ---
buttonClick("Modal_popup_without_dimming");
clickOutside("obj_popupsUndimmedPopup");
verify("obj_popupsUndimmedPopup", "visible", "false");
expectEvent("popupsUndimmedPopup: closed");

// --- Dialog ---
buttonClick("Dialog");
setText("obj_popupsDialogName", "Yana");
buttonClick("OK");
expectEvent("popupsDialog: accepted name = Yana");

buttonClick("Dialog");
keyEvent("obj_popupsDialogName", "Esc");
verify("obj_popupsDialog", "visible", "false");
expectEvent("popupsDialog: rejected");

buttonClick("Dialog");
clickOutside("obj_popupsDialog");
verify("obj_popupsDialog", "visible", "false");
expectEvent("popupsDialog: rejected");

// --- Drawer ---
buttonClick("Drawer");
buttonClick("In_the_drawer");
expectEvent("popupsDrawerButton: clicked");
clickOutside("obj_popupsDrawer");
verify("obj_popupsDrawer", "visible", "false");

buttonClick("Drawer");
keyEvent("In_the_drawer", "Esc");
verify("obj_popupsDrawer", "visible", "false");

// --- Second window ---
buttonClick("Second_window");
buttonClick("Click_me");
expectEvent("secondWindowButton: clicked");
closeWindow("obj_popupsSecondWindow");
expectEvent("popupsSecondWindow: closed");

// --- Created later ---
// The button appears 2 s after the click: the step waits for it
buttonClick("Create_a_button_in_2_s");
buttonClick("Delayed");
expectEvent("popupsDelayedButton: clicked");

closeWindow("obj_mainWindow");
close(quick_app);
