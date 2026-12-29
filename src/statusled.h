#pragma once
#include "paradox.h"

// RGB status LED (ESP32-S3 boards). Colours: ledcolor.h. Does nothing on boards without one.
void statusLedBegin();
void statusLedLoop(const paradox::Panel& panel);
void statusLedResetHeld(bool held);  // factory reset button
void statusLedUpdating();            // firmware update running: purple
