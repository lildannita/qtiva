// The event log shows the last event of the app as "<objectName>: <event>".
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

let quick_app = launch("quick_app");
use(quick_app);
buttonClick("Menus");

// --- Menu bar ---
// The menu bar is native on macOS since Qt 6.8 and is recorded there as triggerAction(),
// in the window it is recorded as clicks on its items. triggerAction() plays on both.
triggerAction("Save");
expectEvent("menusSave: triggered");
triggerAction("second_txt");
expectEvent("menusRecentSecond: triggered");
triggerAction("Word_wrap", true);
expectEvent("menusWordWrap: on");
triggerAction("Word_wrap", false);
expectEvent("menusWordWrap: off");

// --- Tool bar and button menu ---
buttonClick("Cut");
expectEvent("menusCut: clicked");
buttonClick("Paste");
expectEvent("menusPaste: clicked");

buttonClick("Popup");
buttonClick("Second");
expectEvent("menusPopupSecond: triggered");
verify("obj_menusPopupMenu", "visible", "false");

buttonClick("Popup");
keyEvent("obj_menusPopupList", "Esc");
verify("obj_menusPopupMenu", "visible", "false");

// --- Context menu ---
mouseClick("obj_menusContextArea", MouseButton.RightButton);
buttonClick("Rename");
expectEvent("menusContextRename: triggered");

// A click past the menu closes it; the event log under the click does not react to it
mouseClick("obj_menusContextArea", MouseButton.RightButton);
mouseClick("lastEvent");
verify("obj_menusContextMenu", "visible", "false");
expectEvent("menusContextRename: triggered");

// --- Shortcuts ---
keyEvent("obj_menusContextGroup", "F5");
expectEvent("menusRefresh: activated");
keyEvent("obj_menusContextGroup", "Ctrl+K");
keyEvent("obj_menusContextGroup", "Ctrl+C");
expectEvent("menusChord: activated");
keyEvent("obj_menusContextGroup", "Ctrl+S");
expectEvent("menusSave: triggered");

closeWindow("obj_mainWindow");
close(quick_app);
