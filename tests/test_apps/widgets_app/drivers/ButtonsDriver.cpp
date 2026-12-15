#include "drivers/Drivers.hpp"

namespace drivers {
bool driveButtons(MainWindow &window)
{
    openArea(window, QStringLiteral("Buttons"));
    return clickAndExpect(window, "buttonsPush", QStringLiteral("buttonsPush: clicked (1)"))
           && clickAndExpect(window, "buttonsToggle", QStringLiteral("buttonsToggle: on"))
           && clickAndExpect(window, "buttonsTool", QStringLiteral("buttonsTool: clicked (1)"))
           && clickAndExpect(window, "buttonsCheck", QStringLiteral("buttonsCheck: checked"))
           && clickAndExpect(window, "buttonsTristate",
                             QStringLiteral("buttonsTristate: partially checked"))
           && clickAndExpect(window, "buttonsRadioB", QStringLiteral("buttonsRadioB: selected"));
}
} // namespace drivers
