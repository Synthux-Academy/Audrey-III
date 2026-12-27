# Audrey integrated board

The Audrey main board with the processor on it instead of a Daisy: STM32H743VIT6, PCM1808 ADC,
PCM5102A DAC, no SDRAM, no QSPI flash. It's the only target: the Daisy build was removed in Nov
2026. This folder holds the pins and the board class.

## Build and flash

```sh
make                # release: no log, USB MIDI on -> build/
make DEBUG=1        # log on USB, no USB MIDI      -> build-debug/
make SLEEP_TEST=1   # test build: rest after 20 s  -> build-sleeptest/
make -C tests       # host tests of the auto-sleep logic (no board needed)
```

Each option set builds in its own folder, so switching options never links stale objects
(options and folders: the top of the `Makefile`). Never ship a `SLEEP_TEST=1` build.

The program goes to internal flash at 0x08020000 through the Audrey bootloader, which holds
0x08000000 (source: DaisyBootloader `audrey/`, built binary: `bootloader.bin`). DFU hosts
see that region at 0x90040000, where a Daisy keeps its app, so https://flash.daisy.audio/ works too.
User settings live in flash bank 2 (0x08100000, [specs/settings.md](../../../specs/settings.md)):
flashing the app or the bootloader leaves them alone, a full chip erase resets them to factory.

```sh
make program-dfu  # dfu-util -a 0 -s 0x90040000:leave ...
```

- **Update mode:** hold SW2 (Tap) while switching on, or hold SW1 for 3 s while Audrey runs and
  then release it. That is all Tap does at power-on (Vlad's bootloader, DaisyBootloader
  `audrey-iii`; the 16 Nov `auto-sleep` bootloader with a timed Tap hold is no longer used, as of
  18 Nov 2026: auto-sleep is flipped with plate 1, see below). The six plate LEDs glow, then show
  progress from plate 6 to plate 1 while uploading.
  The bootloader stays until an upload finishes or the power goes. Always use `:leave`: it's what
  completes the upload, and an image that hasn't been completed doesn't start.
- `dfu-util` ends with "Error during download get_status" after "File downloaded successfully".
  That's normal with `:leave`: the chip restarts before it answers.
- **ST's ROM DFU (recovery, and the first flash of the bootloader):** hold SW1 (the side button next
  to USB-C) while switching on. That always works, whatever is in flash:
  `make program-boot`. A board with the app still at 0x08000000 needs this once,
  then `program-dfu`.

### With an ST-Link (recommended for development)

J12 is a 14-pin STDC14 debug connector (SWD, SWO on PB3, reset), fitted on the pilot boards only.
The STLINK-V3MINI (the usual Daisy debugger) plugs in with its 14-pin cable, red stripe on pin 1
(marked "1"). No button needed, whatever state the firmware is in, blank chip included:

```sh
make program      # libDaisy's OpenOCD recipe: flash the ELF, verify, reset (the app only)
```

The bootloader itself: `make program` in DaisyBootloader `audrey/`. It also gives breakpoints and stepping (e.g. VS Code Cortex-Debug), the crash location after a
fault, a log over SWO that never stalls the program (unlike the USB log, see below), and the DWT
cycle counter for timing. **Not yet tried on these boards** (26-27 Oct every flash went through
USB DFU); if J12 misbehaves, the DFU route above still works.

Without SW1 or an ST-Link a board has no way in once its firmware is broken: as far as we know
(ST AN2606) the H743 doesn't fall back to its ROM loader on blank flash, so BOOT0 (SW1, or TP22
bridged to 3.3 V at power-on) or SWD is needed.

## Auto-sleep (rest mode)

Added 16 Nov 2026 on branch `auto-sleep`. Spec and release tests:
[specs/auto-sleep.md](../../../specs/auto-sleep.md); behaviour in
[specs/ui/controls.md](../../../specs/ui/controls.md#rest-mode-integrated-board-only) and
[specs/ui/leds.md](../../../specs/ui/leds.md#rest-mode-integrated-board-only).

- After 20 min with no sound out, no sound in, no touch, knob, button, MIDI or sync, Audrey rests:
  output faded and DAC soft-muted (XSMT), DSP off, CPU idling with `__WFI()`, every LED off except
  a slow blue heartbeat behind the logo (floor 0.25, peak 0.8 since 16 Nov: the first 0.05/0.3 was
  almost invisible). Any of those events wakes it at once, and the waking note plays. USB stays
  enumerated.
- **Falling asleep** (16 Nov round 2): the 30 s before rest (from 19:30; 10 s in the test build)
  every LED crossfades to blue and breathes slowly, slower and dimmer, until only the rest beat is
  left. LEDs only: the sound is untouched, and any activity brings back the normal picture at once.
  Tuning constants at the top of `src/ui/core.ui.leds.cpp`.
- **USB in rest:** `IntegratedSeed::Init` clears the OTG FS ULPI clock's sleep enable (RCC
  AHB1LPENR, on at reset). With the internal FS PHY, OTG stalls in Sleep while it is on; board 1
  dropped USB about 15 s into rest before this (16 Nov). Not yet re-tested with the fix.
- **The headphone amp stays on in rest** (AMP_EN pops; the LM4809 draws about 1.4 mA typ, 3 mA max,
  when on: 7 to 15 mW). XSMT alone mutes it.
- **Auto-sleep on or off: plate 1 held while switching on** (Roey, 18 Nov 2026; it was a 5 s Tap
  hold before). Hold the right-most plate, switch on, let go after the two start-up beats: the logo
  beats twice in the new colour, red = on, blue = off. The touch chip calibrates with the finger
  on, so the let-go shows as plate 1 reading 60+ counts above its first reading (`rest::PlateCheck`,
  `rest_logic.h`, host-tested). If plate 1 is pressed harder at the end of the beats than at
  switch-on, the chip is calibrated again first: a light touch at switch-on otherwise rose only
  20-25 when let go. Only within 10 s of start, never from playing (a release comes back to the
  reference). Tap at power-on is update mode only: Vlad's bootloader from `dev`
  (`bootloader.bin`, ecb1c311...), no custom bootloader needed. Manual: "To switch
  auto-sleep off, hold the right-most plate while you switch Audrey on, and let go after the two
  beats. The logo beats blue. Do it again to switch it back on (red)."
- **Setting storage:** internal flash bank 2, sector 2 (`0x08140000`, 128 KB), by register
  (`rest_setting.cpp`), never from the audio callback. 32-byte records (magic, version byte, value
  and its complement, CRC-32) appended in order; the sector is erased only when all 4096 are used
  (that start-up then takes 1-2 s longer). The last record decides; blank or unreadable means on.
  Uploads through the bootloader or ST's ROM DFU don't touch bank 2, so the setting survives them;
  a full-chip erase (ST-Link mass erase) resets it to on.
- Power in rest is not measured yet. Estimate: about 1 W at the USB input, above the 0.8 W target,
  because the processor stays at 480 MHz (see `specs/auto-sleep.md` for the reasoning).

## Board support

- `integrated_pins.h`: every pin, with the net it must reach (checked against the board netlist).
- `IntegratedSeed`: clocks (falls back to the internal oscillator if the 16 MHz crystal fails),
  board ID, LED power (LED_EN), DAC mute (XSMT) and headphone-amp enable (AMP_EN) sequencing, update
  mode.
- `src/hw/core/`: flash linker script (at 0x08020000), start-up, stack/heap/USB-clock support. The audio code runs
  from ITCM.
- Delay lines: plain `.bss` in AXI SRAM, plus the reverbs in D2 SRAM through
  `src/hw/mem_sections.h` (layout in `specs/core/core.md`, Memory).
- No QSPI flash: `Settings` (sectors 0 and 1) and the auto-sleep setting (sector 2) live in flash bank 2.
- Auto-sleep (above).

## Known issues (pilot board 1, 26-27 Oct 2026)

- **Debug builds freeze the controls once the log stops being read.** libDaisy's logger turns
  blocking after its first two packets reach the host (`Logger::TransmitSync`, a `while` loop). If
  the computer then stops reading the USB port, the next log line hangs the main loop: knobs, plates,
  LEDs and SW1 stop, while the audio interrupt keeps playing with the last settings. Use the release
  build unless a terminal stays open.
- **Fixed (27 Oct): the millisecond clock (`System::GetNow`) ran about 12.5 % slow under Audrey's
  load.** libDaisy puts every DMA stream at NVIC priority 0 and SysTick at 0x0E. The audio callback
  (128 samples, about 48 % CPU) runs for about 1.3 ms inside SAI1's DMA interrupt, so when two
  SysTicks fell due inside one callback, one was lost. Audio timing was unaffected (it counts
  samples), but everything timed in milliseconds ran long, and tap tempo came out about 14 % fast:
  `Tempo::tap` measures taps with `GetNow`, while `SynClock` runs on TIM5 ticks.
  `IntegratedSeed::Init` now sets SAI1's DMA streams (DMA1_Stream0/1) to priority 1 and SysTick to
  0, so the tick preempts the callback for a few cycles. USB, UART, I2C and the other DMA streams stay
  at 0 and may now preempt the callback briefly. Measured on board 1 with the KNOB_DIAG build against
  the computer's clock: 572 ms per 500 ms before, 500.5 ms after (the rest is the log line's own
  timing); audio blocks 375/s; CPU load unchanged (48 %).
- **Changed (27 Oct): LED cap 80 % on every USB source.** `Ws2812` applies its gamma (2.6) after
  the brightness cap, so the real LED current is cap^2.6: the old 20 % default-USB cap gave about
  1.5 % of full current, and the LEDs looked very dim on a plain USB port or a USB-A charger. 80 % is
  about 56 %. Measured on board 1 at 80 %, ring pink-white, all pad LEDs on, audio at 100 %: 0.394 A
  for the whole board, under the 0.5 A of a USB 2 port. The CC reading stays (`UsbOfferFromCc`);
  only the caps changed.
- **Changed (18 Nov): LED start-up with the data line quiet around LED power.** Roey saw plates 1
  and 2, the first two LEDs on the chain, flash a random colour (green, purple) for a moment at
  switch-on and right after an install. Black still goes out before LED power (for a quick off-on,
  when the LEDs remember their colours); then the line rests low 2 ms, LED power comes on, 10 ms
  more, then 30 ms of black (`Hardware::Init`). **Not yet looked at on a unit** (release test 1.20
  in `specs/auto-sleep.md`). If the flash stays, it is
  the LEDs' own power-up, and the next board revision should look at the LED data line.
- **Changed (27 Dec): MIDI OUT (J1) is left undriven.** PB6 reaches the jack through R1 (10R) only,
  and an idle UART TX pin is high, so headphones or a mono plug in MIDI OUT loaded it with about 50
  to 95 mA, against its 20 mA maximum (calculated from the schematic, not measured). Audrey sends
  nothing there, so `Hardware::Init` gives the UART no TX pin and PB6 stays in its reset state
  (analog, high impedance). MIDI out on this board needs an open-drain pin (`GPIO_MODE_AF_OD`),
  which only sinks while bits are sent. Voltage fed into the jack from outside, such as a modular
  signal above about 7 V, is still not allowed. **Not yet checked on a unit.**

## Diagnostics

`make DEBUG=1 METER=1 KNOB_DIAG=1` logs, every 500 ms, the 13 knob values (x1000,
`AnalogControlId` order), the CPU load, and the main-loop and audio-block rates. Keep a terminal
reading the port (see the first known issue).
