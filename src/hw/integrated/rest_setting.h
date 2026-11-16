#pragma once

// Auto-sleep on or off, stored in internal flash bank 2 (specs/auto-sleep.md 3.5
// and 8), and the "Tap held at power-on" word from the Audrey bootloader.
// Main loop only, never from the audio callback.

#include <cstdint>

namespace synthux {
namespace rest {

// The setting as stored; on when nothing readable is stored (as delivered)
bool LoadAutoSleep();
// Appends a record; erases the sector first when it is full (1-2 s, blocking).
// False if the flash reported an error or the read-back differs.
bool SaveAutoSleep(bool on);

// True once if the Audrey bootloader saw Tap held 5 s at power-on: it then starts
// the app at once, with Tap still down (DaisyBootloader audrey/boot_layout.h,
// AUDREY_TAP_FLAG_*, AUDREY_TAP_HOLD_MS). Clears the word.
bool TakeTapAtPowerOn();

} // namespace rest
} // namespace synthux
