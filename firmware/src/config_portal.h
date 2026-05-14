#pragma once
#include <Arduino.h>

namespace usage {

class Settings;

// Blocks forever (until reboot). Brings up SoftAP, serves the portal,
// writes form submissions to settings, reboots on success.
void runConfigPortal(Settings& settings);

}  // namespace usage
