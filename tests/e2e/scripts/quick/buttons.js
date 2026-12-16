// The event log shows the last event of the app as "<objectName>: <event>".
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

let quick_app = launch("quick_app");
use(quick_app);

// --- Buttons ---
buttonClick("Push");
expectEvent("buttonsPush: clicked (1)");
buttonDblClick("Push");
expectEvent("buttonsPush: clicked (3)");
buttonClick("Press_and_release");
expectEvent("buttonsPressRelease: released");
checkButton("Toggle", true);
expectEvent("buttonsToggle: on");
checkButton("Toggle", false);
expectEvent("buttonsToggle: off");
buttonClick("Mnemonic");
expectEvent("buttonsMnemonic: clicked (1)");
buttonClick("obj_buttonsRound");
expectEvent("buttonsRound: clicked (1)");
buttonClick("Tool");
expectEvent("buttonsTool: clicked (1)");
// The delay of the button is 1 s, but its progress runs on frames of the scene: a slow scene
// fills it later. A person holds until it fills.
buttonHold("obj_buttonsDelay", 2000);
expectEvent("buttonsDelay: activated");

// --- Check boxes and switch ---
checkButton("Check_box", true);
expectEvent("buttonsCheck: checked");
checkButton("Check_box", false);
expectEvent("buttonsCheck: unchecked");
checkButton("Tristate_check_box", CheckState.PartiallyChecked);
expectEvent("buttonsTristate: partially checked");
checkButton("Tristate_check_box", CheckState.Checked);
expectEvent("buttonsTristate: checked");
checkButton("Tristate_check_box", CheckState.Unchecked);
expectEvent("buttonsTristate: unchecked");
checkButton("Switch", true);
expectEvent("buttonsSwitch: on");
checkButton("Switch", false);
expectEvent("buttonsSwitch: off");

// --- Radio buttons ---
buttonClick("Option_A");
expectEvent("buttonsRadioA: selected");
buttonClick("Option_B");
expectEvent("buttonsRadioB: selected");
buttonClick("Option_C");
expectEvent("buttonsRadioC: selected");

// --- MouseArea and TapHandler ---
mouseAreaClick("obj_buttonsMouseArea");
expectEvent("buttonsMouseArea: clicked (1)");
mouseAreaDblClick("obj_buttonsMouseArea");
expectEvent("buttonsMouseArea: double clicked");
mouseAreaHold("obj_buttonsMouseArea", 1400);
expectEvent("buttonsMouseArea: pressed and held");

closeWindow("obj_mainWindow");
close(quick_app);
