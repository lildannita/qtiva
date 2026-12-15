#pragma once

#include <QString>

class MainWindow;

// Record test drivers: with --drive=<name> the app performs fixed actions while qtiva records
// them, then quits. Events go to the window, not to the widget, to take the path of real input.
namespace drivers {
// false: the app did not react as expected, the reason is in qCritical
using Driver = bool (*)(MainWindow &window);

Driver find(const QString &name);

void run(MainWindow &window, Driver driver);

// --- Helpers for drivers ---

void openArea(MainWindow &window, const QString &title);
bool clickAndExpect(MainWindow &window, const char *objectName, const QString &expectedEvent);

// --- Drivers, one per area ---

bool driveButtons(MainWindow &window);
} // namespace drivers
