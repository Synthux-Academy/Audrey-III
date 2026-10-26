#pragma once

// Audrey Core module (make BOARD=core): board-level support that the Daisy
// doesn't need. All of it is app-side; libDaisy is unchanged.
//
//  - Start-up (core_board.cpp, runs before main): a clean reset when the ST ROM
//    loader jumped here after flashing, the ITCM copy of the audio code, and
//    stack painting.
//  - USB on the internal full-speed port (PA11/PA12): no VBUS sensing (the
//    module has no VBUS pin) and HSI48 trimmed by the CRS from USB start-of-frame.
//  - The user LED on PC7: a heartbeat, or a blink code on errors.
//  - Stack and heap use, for the log and the hardware test.

#include <stddef.h>
#include <stdint.h>

namespace synthux {
namespace core_board {

// Call right after anything that starts USB on the internal port
// (Logger<LOGGER_INTERNAL>::StartLog, MidiUsbHandler INTERNAL, UsbHandle FS_INTERNAL).
// libDaisy starts that port with VBUS sensing on; the module has no VBUS pin,
// so without this the device never connects. Also switches on the CRS.
void UsbInternalNoVbus();

// HSI48 clock recovery from USB SOF (as the ST ROM loader does). Called by
// UsbInternalNoVbus(); poll CrsPoll() from the main loop now and then.
void EnableCrs();
// Returns true once the CRS has seen USB start-of-frame pulses. If none arrive
// for 3 s while USB is configured, it tries the other SYNCSRC encoding (RM0433
// and the HAL disagree on it, see core_board.cpp).
bool CrsPoll(uint32_t now_ms);
bool CrsSynced();

// Core voltage: 0 = VOS0 (480 MHz allowed), 1-3 = scale 1-3; Oden() = SYSCFG_PWRCR.ODEN
int  Vos();
bool Oden();
uint32_t CrsSyncSource(); // CRS_CFGR SYNCSRC field, 0-3

// User LED (PC7) blink codes
enum class Status : uint8_t
{
    Ok           = 0, // heartbeat: one 60 ms flash per second
    AudioStalled = 2, // the audio callback stopped
    StackLow     = 3, // less than 1 KB of stack left unused
    BoardStraps  = 4, // PD4 not low or PD3 not high: not wired as a Seed2 DFM
                      // (integrated board: board ID isn't rev A)
    ClockFallback = 5, // VOS0 didn't engage: running at 400 MHz instead of 480
    CrystalFailed = 6, // integrated board: the 16 MHz crystal didn't start,
                       // running on the internal HSI (pitch within about 1.5%)
};
// Drive the LED (call often from the main loop): Ok = heartbeat; an error =
// that many short flashes, then a pause, repeated.
void LedService(uint32_t now_ms, Status status, void (*set_led)(bool));

// Stack (DTCM, top 0x2001FFE0) and heap (DTCM, fixed size), in bytes
size_t StackSize();
size_t StackPeak();     // deepest use since start (painted stack)
size_t HeapSize();
size_t HeapUsed();

} // namespace core_board
} // namespace synthux
