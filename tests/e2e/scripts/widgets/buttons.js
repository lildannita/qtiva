// The event log shows the last event of the app as "<objectName>: <event>"
function expectEvent(text) {
    verify("lastEvent", "text", text);
}

let widgets_app = launch("widgets_app");
use(widgets_app);

// --- Push buttons ---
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

triggerAction("First");
expectEvent("buttonsMenuFirst: triggered");

// --- Tool and command link buttons ---
buttonClick("Tool");
expectEvent("buttonsTool: clicked (1)");

checkButton("Tool_toggle", true);
expectEvent("buttonsToolToggle: on");

buttonClick("Command_link");
expectEvent("buttonsCommandLink: clicked (1)");

// --- Check boxes ---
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

// --- Radio buttons ---
buttonClick("Option_A");
expectEvent("buttonsRadioA: selected");
buttonClick("Option_B");
expectEvent("buttonsRadioB: selected");
buttonClick("Option_C");
expectEvent("buttonsRadioC: selected");

closeWindow("obj_mainWindow");
close(widgets_app);
