let qtquick_app = launch("qtquick_app");
let qtwidgets_app = launch("qtwidgets_app");
// let android_app = launch("qtquick_app", "android");

sleep(2.5);
setDefaultTimeout(2);

use(qtquick_app);
close(qtquick_app);

use(qtwidgets_app);
close(qtwidgets_app);

// use(android_app);
// close(android_app);
