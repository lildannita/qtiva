// The app crashes after the last command to it. The script has no error of its own, but it must
// fail: see "fails_with" in the manifest
let widgets_app = launch("widgets_app");
use(widgets_app);
selectTabItem("obj_qt_tabwidget_tabbar", "Windows", 6);
buttonClick("Crash_in_1_s");
sleep(3);
