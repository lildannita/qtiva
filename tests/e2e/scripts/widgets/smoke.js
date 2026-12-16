let widgets_app = launch("widgets_app", "macos");

use(widgets_app);
buttonClick("Push");
checkButton("Toggle", true);
checkButton("Toggle", false);
checkButton("Check_box", true);
checkButton("Tristate_check_box", true);
buttonClick("Option_C");
closeWindow("obj_mainWindow");

close(widgets_app);
