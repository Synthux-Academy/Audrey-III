# Audrey integrated board (`make BOARD=integrated`)

The Audrey main board with the processor on it instead of a Daisy: STM32H743VIT6, PCM1808 ADC,
PCM5102A DAC, no SDRAM, no QSPI flash. The sound code (`src/core`, `src/ui`) is the same as the
Daisy build; this folder holds the pins and the board class.

## Build and flash

```sh
make BOARD=integrated              # release: no log, USB MIDI on -> build-integrated-nodebug/
make BOARD=integrated DEBUG=1      # log on USB, no USB MIDI      -> build-integrated/
make BOARD=integrated SLEEP_TEST=1 # test build: rest after 20 s  -> build-integrated-nodebug-sleeptest/
make -C tests                      # host tests of the auto-sleep logic (no board needed)
```

Each option set builds in its own folder (since 16 Nov 2026; before that everything shared
`build/`, so switching options could link stale objects). Never ship a `SLEEP_TEST=1` build.

The program goes to internal flash at 0x08020000 through the Audrey bootloader, which holds
0x08000000 (source: DaisyBootloader `audrey/`, built binary: `bootloader-integrated.bin`). DFU hosts
see that region at 0x90040000, where a Daisy keeps its app, so https://flash.daisy.audio/ works too:

```sh
make BOARD=integrated program-dfu  # dfu-util -a 0 -s 0x90040000:leave ...
```

- **Update mode:** hold SW2 (Tap) while switching on and let go within 5 s, or hold SW1 for 3 s
  while Audrey runs and then release it. (Keep holding Tap 5 s and Audrey starts with auto-sleep
  flipped instead, see below. This needs the bootloader from DaisyBootloader `auto-sleep`, as of
  16 Nov 2026 round 2; the first `auto-sleep` bootloader had it the other way round, 3 s, and Vlad's
  original enters update mode on any Tap hold.) The six plate LEDs glow, then show progress from plate 6 to plate 1 while uploading.
  The bootloader stays until an upload finishes or the power goes. Always use `:leave`: it's what
  completes the upload, and an image that hasn't been completed doesn't start.
- `dfu-util` ends with "Error during download get_status" after "File downloaded successfully".
  That's normal with `:leave`: the chip restarts before it answers.
- **ST's ROM DFU (recovery, and the first flash of the bootloader):** hold SW1 (the side button next
  to USB-C) while switching on. That always works, whatever is in flash:
  `make BOARD=integrated program-boot`. A board with the app still at 0x08000000 needs this once,
  then `program-dfu`.

### With an ST-Link (recommended for development)

J12 is a 14-pin STDC14 debug connector (SWD, SWO on PB3, reset), fitted on the pilot boards only.
The STLINK-V3MINI (the usual Daisy debugger) plugs in with its 14-pin cable, red stripe on pin 1
(marked "1"). No button needed, whatever state the firmware is in, blank chip included:

```sh
make BOARD=integrated program      # libDaisy's OpenOCD recipe: flash the ELF, verify, reset (the app only)
```

The bootloader itself: `make program` in DaisyBootloader `audrey/`. It also gives breakpoints and stepping (e.g. VS Code Cortex-Debug), the crash location after a
fault, a log over SWO that never stalls the program (unlike the USB log, see below), and the DWT
cycle counter for timing. **Not yet tried on these boards** (26-27 Oct every flash went through
USB DFU); if J12 misbehaves, the DFU route above still works.

Without SW1 or an ST-Link a board has no way in once its firmware is broken: as far as we know
(ST AN2606) the H743 doesn't fall back to its ROM loader on blank flash, so BOOT0 (SW1, or TP22
bridged to 3.3 V at power-on) or SWD is needed.

## Auto-sleep (rest mode)

Added 16 Nov 2026 on branch `auto-sleep`, integrated build only. Spec and release tests:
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
- **Tap split at power-on** (needs the new bootloader): hold Tap while switching on, let go before
  5 s: update mode; keep holding 5 s: the app starts at that moment, Tap still held, and flips
  auto-sleep. The bootloader times the hold and leaves the word `0x7A9F11B5` at `0x2001FFF4` (next to
  the boot request word); `rest::TakeTapAtPowerOn()` reads and clears it, and the UI then ignores Tap
  until it has been let go (no tap tempo, no Tap functions from that hold). The start-up heartbeat is
  red with auto-sleep on, blue with it off, shown while the finger is still down. Manual: "On stage,
  switch auto-sleep off: hold Tap while you switch Audrey on, and keep holding until the start-up
  beat turns blue (about 5 seconds)."
- **Setting storage:** internal flash bank 2, sector 0 (`0x08100000`, 128 KB), by register
  (`rest_setting.cpp`), never from the audio callback. 32-byte records (magic, version byte, value
  and its complement, CRC-32) appended in order; the sector is erased only when all 4096 are used
  (that start-up then takes 1-2 s longer). The last record decides; blank or unreadable means on.
  Uploads through the bootloader or ST's ROM DFU don't touch bank 2, so the setting survives them;
  a full-chip erase (ST-Link mass erase) resets it to on.
- Power in rest is not measured yet. Estimate: about 1 W at the USB input, above the 0.8 W target,
  because the processor stays at 480 MHz (see `specs/auto-sleep.md` for the reasoning).

## What differs from the Daisy build

- `integrated_pins.h`: every pin, with the net it must reach (checked against the board netlist).
- `IntegratedSeed`: clocks (falls back to the internal oscillator if the 16 MHz crystal fails),
  board ID, LED power (LED_EN), DAC mute (XSMT) and headphone-amp enable (AMP_EN) sequencing, update
  mode.
- `src/hw/core/`: flash linker script (at 0x08020000), start-up, stack/heap/USB-clock support. The audio code runs
  from ITCM.
- `src/hw/mem_sections.h`: `MEM_ITCM` buffers go to AXI SRAM on this board, because ITCM holds the
  audio code here.
- No QSPI flash, so `Settings` stores nothing. The auto-sleep setting has its own store in bank 2.
- Auto-sleep (above).

## Known issues (pilot board 1, 26-27 Oct 2026)

- **Debug builds freeze the controls once the log stops being read.** libDaisy's logger turns
  blocking after its first two packets reach the host (`Logger::TransmitSync`, a `while` loop). If
  the computer then stops reading the USB port, the next log line hangs the main loop: knobs, plates,
  LEDs and SW1 stop, while the audio interrupt keeps playing with the last settings. Use the release
  build unless a terminal stays open. The Daisy's debug builds behave the same way.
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
  only the caps changed. The Daisy build keeps its 20 %/80 % (`hardware.cpp`), with the same gamma
  effect.

## The Daisy build (for Vlad)

Not changed here: the integrated work leaves the Daisy build byte-identical to `dev`'s (8e7b76e8… with
the Mac's ARM GCC 10.3-2021.10 for `dev` d9088b0, as of 18 Nov 2026; 963b10f3… for 1bfaa5b; the hash depends
on the compiler and changes with every DSP commit). It has the same priorities, so it
loses ticks too whenever its audio callback runs longer than 1 ms (about 37 % CPU at 128 samples).
To check: turn PUMP up and tap SW2 along with a 120 BPM metronome; if the pumping runs ahead, ticks
are lost. Or compare `System::GetNow()` with a stopwatch over a minute. The same four lines right
after `seed.Init(true)` in `Hardware::Init` (`src/hw/hardware.cpp`) fix it:

```cpp
HAL_NVIC_SetPriority(DMA1_Stream0_IRQn, 1, 0); // SAI1 block A
HAL_NVIC_SetPriority(DMA1_Stream1_IRQn, 1, 0); // SAI1 block B
HAL_NVIC_SetPriority(SysTick_IRQn, 0, 0);
uwTickPrio = 0; // HAL_InitTick re-applies this after a clock change
```

## Diagnostics

`make BOARD=integrated DEBUG=1 METER=1 KNOB_DIAG=1` logs, every 500 ms, the 13 knob values (x1000,
`AnalogControlId` order), the CPU load, and the main-loop and audio-block rates. Keep a terminal
reading the port (see the first known issue).
