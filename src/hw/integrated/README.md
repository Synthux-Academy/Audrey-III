# Audrey integrated board (`make BOARD=integrated`)

The Audrey main board with the processor on it instead of a Daisy: STM32H743VIT6, PCM1808 ADC,
PCM5102A DAC, no SDRAM, no QSPI flash. The sound code (`src/core`, `src/ui`) is the same as the
Daisy build; this folder holds the pins and the board class.

## Build and flash

```sh
make BOARD=integrated              # release: no log, USB MIDI on -> build-integrated-nodebug/
make BOARD=integrated DEBUG=1      # log on USB, no USB MIDI      -> build-integrated/
```

The program goes to internal flash at 0x08000000 through ST's ROM bootloader (no Daisy bootloader):

```sh
dfu-util -a 0 -s 0x08000000:leave -D build-integrated-nodebug/Audrey-Integrated.bin -d ,0483:df11
```

- **Update mode:** hold SW1 (the side button next to USB-C) while switching on. That always works,
  whatever is in flash. Holding SW1 for 3 s while Audrey runs does the same through the firmware.
- `dfu-util` ends with "Error during download get_status" after "File downloaded successfully".
  That's normal with `:leave`: the chip jumps to the program before it answers.

## What differs from the Daisy build

- `integrated_pins.h`: every pin, with the net it must reach (checked against the board netlist).
- `IntegratedSeed`: clocks (falls back to the internal oscillator if the 16 MHz crystal fails),
  board ID, LED power (LED_EN), DAC mute (XSMT) and headphone-amp enable (AMP_EN) sequencing, ROM
  update mode.
- `src/hw/core/`: flash linker script, start-up, stack/heap/USB-clock support. The audio code runs
  from ITCM.
- `src/hw/mem_sections.h`: `MEM_ITCM` buffers go to AXI SRAM on this board, because ITCM holds the
  audio code here.
- No QSPI flash, so `Settings` stores nothing.

## Known issues (pilot board 1, 26 Oct 2026)

- **Debug builds freeze the controls once the log stops being read.** libDaisy's logger turns
  blocking after its first two packets reach the host (`Logger::TransmitSync`, a `while` loop). If
  the computer then stops reading the USB port, the next log line hangs the main loop: knobs, plates,
  LEDs and SW1 stop, while the audio interrupt keeps playing with the last settings. Use the release
  build unless a terminal stays open. The Daisy's debug builds behave the same way.
- **The millisecond clock (`System::GetNow`) runs about 12.5 % slow under Audrey's load.** Measured
  against the computer's clock: 572 ms per 500 ms. SysTick has the lowest interrupt priority, and the
  audio callback (128 samples, about 48 % CPU) runs for about 1.3 ms inside the audio DMA interrupt,
  so a SysTick that falls inside it while one is already pending is lost. Audio timing is
  unaffected, since it counts samples; anything timed in milliseconds runs long. Not fixed yet.

## Diagnostics

`make BOARD=integrated DEBUG=1 METER=1 KNOB_DIAG=1` logs, every 500 ms, the 13 knob values (x1000,
`AnalogControlId` order), the CPU load, and the main-loop and audio-block rates. Keep a terminal
reading the port (see the first known issue).
