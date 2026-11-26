# Audrey firmware on the Audrey IV board

Branch `audrey-iv-dev`: `dev` (d072fb4, 28 Sep 2026) plus the commits listed in
[Changes against dev](#changes-against-dev). Written 7 Oct 2026, after running it on the first
Audrey IV prototype (main board JLC order Y120 with the touch faceplate). Not pushed.

Contents: [Build and flash](#build-and-flash) · [Hardware map](#hardware-map) ·
[How the instrument behaves](#how-the-instrument-behaves) · [Changes against dev](#changes-against-dev) ·
[Findings and gotchas](#findings-and-gotchas) · [Tuning constants](#tuning-constants) ·
[Status and open items](#status-and-open-items)

## Build and flash

The Daisy build described here was removed in Nov 2026. The firmware now targets only the
integrated board (STM32H743, program in internal flash); build, flash and log as in
[src/hw/integrated/README.md](src/hw/integrated/README.md). The Daisy pin names in the hardware
map below are from this first prototype.

**Submodules.** `lib/libDaisy` is the Infrasonic fork pinned by `dev` (dcd20e1). `lib/DaisySP` needs
its own `DaisySP-LGPL` submodule, because the Makefile sets `USE_DAISYSP_LGPL = 1`. `lib/usb-transfer`
is the USB settings transport ([specs/settings.md](specs/settings.md)).

```sh
git submodule update --init lib/libDaisy lib/DaisySP lib/usb-transfer
git -C lib/libDaisy submodule update --init --depth 1 \
    Drivers/CMSIS-DSP Drivers/CMSIS-Device/ST/STM32H7xx Drivers/CMSIS_5 \
    Drivers/STM32H7xx_HAL_Driver Middlewares/ST/STM32_USB_Device_Library   # googletest not needed
git -C lib/DaisySP submodule update --init --depth 1 DaisySP-LGPL
make -C lib/libDaisy && make -C lib/DaisySP && make
```

**Toolchain.** Built with the Daisy Toolchain 0.1.3 (GCC 10.3, binutils 2.36). The Makefile now
passes `--no-warn-rwx-segments` only to linkers that know it (binutils 2.39 and later).

**Flash.** The app is `BOOT_SRAM` (Daisy bootloader, app at 0x90040000). The Daisy already has the
bootloader; don't reflash it.

1. Hold **SW1** (BOOT, top edge) for 3 s. The board shows up as DFU device `0483:df11`.
2. `make program-dfu`

**Serial log.** `DEBUG=1` (the Makefile default) logs over the board's USB-C (J3, the Daisy's
external USB) at 115200 baud. A `DEBUG` build has no USB MIDI. Lines printed in the first second
after boot are lost, because no host is attached yet. Don't log from `Hardware::Init()`: the log
starts later, in `AppImpl::init()`.

**Power.** On this prototype SW3 is reversed: lever down = on.

## Hardware map

Only what the firmware uses; the full bring-up record is `BOARD-REVIEW-2026-09.md` in the board
project folder.

**LEDs.** Data on D17 (TIM3 CH4), 40 LEDs in one chain:

| Index | Ref | Where | Firmware use |
|---|---|---|---|
| 0, 1 | D5, D8 | under plates 1, 2 | plate LEDs |
| 2 | D9 | behind the logo, centre of the board | heartbeat |
| 3–6 | D10, D11, D13, D14 | under plates 3–6 | plate LEDs |
| 7 | D16 | slot between plates 7 and 8 | octave |
| 8–39 | ring | the 32-LED ring | fire ring |

- `LED_EN` on **D7** switches the U7 load switch that feeds the LEDs (VLED, from USB 5 V). R125
  holds it off, so without driving D7 high every LED stays dark.
- USB-C **CC1 on A9 (D24)** and **CC2 on A11 (D28)** are read at boot to set the brightness cap.

**Knobs.** Mux on A10 (D25), address D8/D9/D10. Mux X0 and X7 are tied to GND.

| Knob | ADC source | Control | Function |
|---|---|---|---|
| RV1 | mux X4 | `CTRL_FREQ` | tune |
| RV2 | A5 (D20) | `CTRL_PUMP` | pump (with Tap held: pump length) |
| RV6 | mux X2 | `CTRL_VERB_SEND` | reverb (with Tap held: reverb decay) |
| RV7 | mux X1 | `CTRL_FDBACK` | feedback amount |
| RV9 | mux X5 | `CTRL_BODY` | body (with Tap held: body tracking, left half off, right half on) |
| RV11 | mux X6 | `CTRL_HIGH_PASS` | HPF |
| RV12 | mux X3 | `CTRL_INPUT` | input feed (with Tap held: input ducking, left half off, right half on) |
| RV14 | A12 (D31) | `CTRL_LOW_PASS` | LPF |
| RV15 | A8 (D23) | `CTRL_OUTPUT` | output volume |
| RV16 | A3 (D18) | `CTRL_DLY_SEND` | delay send |
| RV18 | A4 (D19) | `CTRL_DLY_SPEED` | delay speed |
| RV19 | A6 (D21) | `CTRL_DLY_REPS` | delay repeats |
| RV20 (fader) | A7 (D22) | `CTRL_FADER` | note decay after release, 0.01–6 s |

There is no reverb decay knob, so `CTRL_VERB_DECAY` is gone (see [Changes](#changes-against-dev)).
Reverb decay and pump length share their knob with Tap: each value picks up once the knob passes
it, so nothing jumps when Tap is pressed or let go. Body and input level pick up the same way
after Tap; with Tap held those two knobs switch body tracking and input ducking, shown on the plate
LEDs while the knob moves (left three plates off, right three on).

**Touch.** An MPR121 sits on the faceplate at 0x5A, on I2C1 (SCL D11, SDA D12, 400 kHz), connected
through J4.
- **Plate N = electrode ELE(N-1).** Plates 1–6 sit under the LED windows, right to left. Plate 7 is
  lower left, plate 8 upper left. ELE8–11 aren't connected.
- Checked against both KiCad projects: MPR121 pin → 100 Ω → plate pad → LED above it.

**Buttons and jacks.**
- **SW1 (D2):** BOOT; held 3 s it restarts into the bootloader.
- **SW2 (D32):** Tap.
- **D26/D27:** not connected on Audrey IV. On `dev` they were the drone switch, so that code is gone.
- **Unchanged from `dev`:** MIDI on USART1 (TX D13, RX D14), sync out D15, sync in D3 (low = pulse),
  and the codec settings.

## How the instrument behaves

**Plates.**
- **Plates 6 → 1 (left to right)** play the scale low to high, from C1:
  one of up to three scales from the settings; factory C minor pentatonic (power-up), C kumoi and
  C dominant pentatonic ([specs/settings.md](specs/settings.md)). Tap + plate 3 picks the next scale.
- **Pressure** on a note plate raises the feedback of that plate's voice. A touch alone reads
  about 0.2 and leaves the knob's value; pressing beyond that raises it smoothly from the knob,
  by up to the depth at a full press (capped at full feedback). The depth is 0.3, 0.75 or 1.2 (Tap + plate 5). With the knob below about 9 o'clock it rises over about 1.5 s and, on let-go, falls
  over the note's fade time (fader up: about 6 s; never under 0.5 s), for a swell; above, it follows the pressure at once. MIDI aftertouch still goes up to full.
- **The fader** sets how long a note takes to die out after its plate is let go: 0.01–6 s,
  linear. Below 0.25 feedback the time is stretched, up to 4× at zero, but never past 6 s. The
  drone note is never let go, so the fader only shapes notes played with drone off (or a note
  released while another plate is still held).
- **Plate 7 / plate 8** shift the octave down / up, ±2 octaves. A note outside the synth's range
  (MIDI 16–72) folds back an octave at a time, so every plate still sounds. At ±2 some plates fold
  onto the same pitch. A release always ends the note its own touch started, even if the octave
  changed in between.

**Tap (SW2) held + plate:**

| Plate | Action |
|---|---|
| 2 (ELE1) | drone mode on/off |
| 4 (ELE3) | auto pump on/off |
| 5 (ELE4) | next pressure depth: low 0.3 → mid 0.6 → high 0.9; mid at power-up |
| 3 (ELE2) | next scale of the mode |
| 6 (ELE5) | next mode (1–3, set up on the web page, [specs/settings.md](specs/settings.md)); Audrey starts in the last one used |

- A plate touched while Tap is held plays no note and adds no pressure until the finger lifts,
  even if Tap is let go first. The octave plates do nothing while Tap is held.
- While Tap is held, plate 2's LED is white when drone is on and off when it's off, plate 5's
  LED shows the pressure depth (red low, yellow mid, green high), and plate 6's LED the mode
  (red 1, green 2, blue 3).
- Swap pump has no combo for now (`Core::swap_pump()` is still there).

**Drone** is on at power-up and starts on the lowest note. In drone mode the last released note
keeps sounding (the dispatcher "stashes" its voice), so its plate LED stays lit for as long as it
sounds. Turning drone on with Tap starts no note: the next note played and released becomes the
drone. Turning it off releases every voice over 0.3 s (`Engine::kQuickReleaseSec`), whatever
the fader and feedback are set to; the strings and the reverb tail then ring out on their own.
Before, it released over the fader's decay, so with feedback high enough to sustain itself the
drone could go on for many seconds after "off".

**Reverb decay** is the reverb's feedback, 0.5–0.9 over the reverb knob's travel while Tap is
held. It starts at 0.87 at power-up, the old decay knob's maximum.

**Fixed settings.**
- **Input noise gate** on the input, before the input gain. It opens above −54 dBFS and closes 100 ms
  after the signal falls below −60 dBFS, with 2 ms / 80 ms fades. With nothing plugged in, the input
  feed knob doesn't bring up hiss. The bring-up measured the input noise floor at about −81 dBFS RMS.

**LEDs.**
- **Ring:** the audio-reactive fire ring from `dev` (`FireRingSim`, `kUseFireRingSim = true`),
  unchanged. It now starts at chain index 8.
- **Plate LEDs (ring colour):** all six take the ring's overall colour (the average of its 32 LEDs,
  filter tints included), at full strength. They always glow, from 0.15 at no feedback to 0.6 at full
  feedback (knob plus pressure). On top of that, each follows the voice that plays its note. The
  note brightness is the lower of two readings, both in dB:
  - the voice's output level (a per-voice peak follower, mapped −48 to −3 dB like the fire ring)
  - its envelope (dark at −40 dB)

  So the LED fades with the sound back down to the glow.
- **Octave LED (D16):** red −2, orange −1, white 0, yellow +1, green +2.
- **Heartbeat (D9, behind the logo):** a soft lub-dub: two sin² swells over a resting glow that
  never goes off.
  - The feedback in use (knob plus pad pressure / aftertouch) sets the rate, 50 to 160 BPM, and the
    swell depth, from 15% of the full swell at zero feedback to all of it at full feedback.
  - At power-up it beats twice at 60 BPM, at full depth, before the audio starts.
- **Brightness cap:** 80% when the USB source offers 1.5 A or more (about 0.5 A for 40 white LEDs),
  else 20% (about 0.14 A). It's read once at boot. At 80% with all 40 LEDs on, the bring-up measured
  no audible LED noise: the loop noise floor was −81 dBFS with the LEDs on or off.

**Touch robustness.**
- **Recovery:** about once a second the firmware reads ECR. After a chip reset (static shock,
  brown-out), it releases the held pads, so no note hangs, sets the chip up again and logs it.
- **No faceplate:** if the faceplate doesn't answer at boot, the instrument runs without touch and
  retries every second.
- **Settling:** after a (re)start, touches count only after 200 ms, without blocking the main loop.
- **Logging:** every reported touch and release goes to the log with all 8 electrode deltas.

## Changes against dev

| Commit | What and why |
|---|---|
| e489acf | Makefile: `--no-warn-rwx-segments` only when the linker supports it. `dev` didn't link with the Daisy toolchain. |
| 8783ef0 | Hardware: LED_EN, 40 LEDs with the ring at index 8, USB-dependent brightness cap. MPR121 read with a repeated start, 8 electrodes (ECR 0x88), thresholds 12/6, every setup step checked, reset recovery and retry, non-blocking settle. |
| 6825d48 | Plates: 6-note scale left to right, octave plates with fold-back, plate LEDs, Tap combos (drone / auto pump / sensitivity), drone on at power-up, D26/D27 switch code removed. Adds `Dispatcher::note()` and `Core::note_envelope()`. |
| f88f2d2 | Heartbeat LED and the 2-beat startup before `StartAudio()`. Adds `Core::feedback_norm()` and the sensitivity colour under plate 5. |
| af11109 | Plate LEDs follow the voice's output (`Core::note_level()`), softer heartbeat, pad event log. |
| 0f2d022 | Knob map (RV6 reverb, RV12 input feed), `CTRL_VERB_DECAY` removed and reverb decay fixed, input noise gate, calmer heartbeat (30% resting glow, depth follows feedback). |
| 0ead2ab | Plates touched while Tap is held only do their Tap function (no note, no pressure). Drone on with Tap starts no note. Drone state under plate 2 while Tap is held. |
| 410b243 | Fader 0.01–3 s without the feedback stretch (put back to `dev`'s mapping in the next commit). Gentle pressure swell below 9 o'clock feedback. Tap + reverb knob sets the reverb feedback (0.5–0.92). Knob start values taken after the audio starts. `MValue` null-pointer fix. |
| 70cd634 | Fader back to `dev`'s mapping (0.01–20 s, up to 4× at low feedback). Reverb decay range 0.5–0.9. |
| a3350cd | Drone off releases every voice over 0.3 s instead of the fader's decay. |
| 6e5e49d | Fader 0.01–6 s, low-feedback stretch capped at 6 s. Plate pressure adds at most 0.3 feedback. |
| 947e441 | Below 9 o'clock feedback, the pressure swell falls back over the fader's fade time on let-go (was 0.5 s). |
| 72b4587 | Plate LEDs take the ring's overall colour and keep a glow that grows with feedback. |

## Findings and gotchas

- **The MPR121 needs a repeated start on reads.** If the register address and the data read are
  separated by a STOP, the chip doesn't return the register that was asked for. `dev`'s
  `_Mpr121ReadBurst` did exactly that and only worked because it always starts at 0x00. libDaisy's
  `Mpr121` driver has the same problem: its `WriteRegister()` reads ECR this way and writes the
  wrong value back. Use `I2CHandle::ReadDataAtAddress`.
- **libDaisy pins differ in I2C address handling.** At dcd20e1 (this branch) `ReadDataAtAddress` /
  `WriteDataAtAddress` shift the 7-bit address themselves, so pass `0x5A`. At 72b727d (`main`'s pin)
  they don't, and need `0x5A << 1`.
- **The envelope isn't the sound.** `Engine::envelope()` (`_fb_env`) only scales the excitation into
  the strings. With feedback the sound can outlast it, or die long before it ends. That's why the
  plate LEDs read the voice's output level too.
- **The LED driver applies gamma 2.6 after dithering, on 8-bit values.** Anything below roughly
  25/255 × cap renders as off. `Hardware::GetLedVisibleFloor()` gives that level, so an LED that must
  never go dark (the heartbeat) stays visible under the 20% cap as well.
- **DAC and two knobs share pins.** `Hardware::Init()` configures the DAC on both channels, which
  share pins with RV15 (A8 / PA4) and RV20 (A7 / PA5). It stays harmless because the outputs only
  start on the first `seed.dac.WriteValue()`. **Never call `WriteValue()` on this board**, or those
  two knobs will read wrong.
- **The fader can seem to do nothing.** It's linear over 0.01–20 s and stretched up to 4× at low
  feedback, so nearly all its travel means "many seconds". And in drone mode (on at power-up) the
  last released note is stashed, not released, so there is no release for the fader to shape.
  `main` had no note envelope at all; it came in on `dev` (d8cedb3).
- **Knob start values need the audio running.** The knobs are read in the audio callback, and the
  startup heartbeat runs before `StartAudio()`. Values read at startup (pump amount, reverb send)
  are taken 100 ms after the heartbeat ends, or they read 0 and the pickup never catches.
- **`MValue::process` wrote through its optional `id` pointer** even when none was passed (null).
  On the H7, address 0 is ITCM RAM, so it didn't crash. It's guarded now.
- **Touch log (7 Oct, about 100 touches).** Deltas at a reported touch ran 6–440. Idle electrodes
  read 0. No non-adjacent electrode ever reacted. The only multi-plate events were a hand covering
  neighbouring plates.
- **Debug print noise.** The engine prints `P3` (reverb mix) and `P4` (reverb feedback) through
  `FP3`/`FP4` whenever they're set. That's `dev`'s debug output.

## Tuning constants

| What | Where | Value |
|---|---|---|
| Touch / release thresholds | `src/hw/hardware.h` `kPadTouchThreshold`, `kPadReleaseThreshold` | 12 / 6 (`dev` had 6 / 3) |
| Pressure scale (plate delta for 0 and full) | `src/hw/hardware.h` `kPadPressureStart`, `kPadPressureFull` | 8 / 130, linear |
| Pad settle, check interval | `src/hw/hardware.h` `kPadSettleMs`, `kPadCheckIntervalMs` | 200 ms, 1000 ms |
| Brightness caps | `src/hw/hardware.cpp` `kLedLimitUsbPort`, `kLedLimitCharger` | 0.2, 0.8 |
| Scales | `src/settings.h` `kFactoryScales`, `CoreUI::_scales`, `_scale` | 1–3 from the settings; factory pentatonic from 24, slot 0 at power-up |
| Octave range | `src/ui/core.ui.h` `kMaxOctaveShift` | 2 |
| Drone at power-up | `src/ui/core.ui.h` `kDroneAtStart` | true |
| Reverb decay (feedback) | `src/ui/core.ui.h` `kReverbFeedbackMin`, `kReverbFeedbackMax`, `kReverbFeedbackStart` | 0.5–0.9, 0.87 at power-up |
| Fader decay | `src/core/engine.h` `kMaxDecaySec`; stretch in `Engine::_apply_decay` | 0.01–6 s, linear; up to 4× below 0.25 feedback, capped at 6 s |
| Pressure → feedback | `src/ui/core.ui.h` `kPadTouchPressure`, `kPressureFeedbackDepth`, `kGentleFeedbackBelow`, `kGentleRiseSec`, `kGentleFallSec` | nothing up to 0.2, then + (pressure − 0.2) / 0.8 × 0.3 / 0.75 / 1.2; slow below 0.17 (about 9 o'clock): 1.5 s rise, fall = note fade time (min 0.5 s) |
| Plate LED glow, note dark level | `src/ui/core.ui.h` `kPadGlowMin`, `kPadGlowMax`, `kPadLedFloorDb` | 0.15 → 0.6 with feedback, −40 dB |
| Level mapping (ring and plates) | `src/ui/core.ui.leds.cpp` `kLevelFloorDb`, `kLevelTopDb` | −48 / −3 dB |
| Octave / scale / sensitivity colours | `src/ui/core.ui.h` `kOctaveColors`, `kScaleColors`, `kSensitivityColors`, `kStatusLedBrightness` | see file; 0.5 |
| Heartbeat | `src/ui/core.ui.h` `kHeart*`, `kStartup*` | red, 50–160 BPM, glow 0.3, peak 0.6, idle depth 0.15; startup 2 beats at 60 BPM |
| Per-voice level follower | `src/core/core.h` `kVoiceLevelAttackTime`, `kVoiceLevelDecayTime` | 10 ms / 150 ms |
| Input gate | `src/core/core.h` `kGate*` | open −54 dBFS, close −60 dBFS, hold 100 ms, fades 2 / 80 ms |

## Status and open items

**Confirmed by Roey on the prototype (7 Oct 2026):**
- notes, octave, Tap combos and drone work
- each plate lights only its own LED
- plate LEDs fade out with the sound
- the softer heartbeat is "much better"

**Flashed but not yet checked** (0f2d022): the knob map, the reverb tail at the fixed decay, the
input gate, and the brighter, calmer heartbeat.

**Not exercised with this firmware on Audrey IV:**
- MIDI in/out, and sync in (pump) / sync out (note gate)
- tap tempo and auto pump
- the 20% brightness cap on a plain USB port
- touch recovery after a static shock, and booting without the faceplate
- the other four faceplates

**Decisions open for Roey:**
- the fader curve (linear 0.01–6 s now, or logarithmic)
- how slow and how strong the gentle swell should be
- touch thresholds and the pressure scale for this faceplate
- the colours and the heartbeat's speed range
- whether holding Tap should also show the auto-pump state under plate 4

**Board issues, not firmware:**
- Daisy VIN (TP8) measures 6.67–6.69 V, against a 6.5 V minimum. It's fixed on the next board
  (R123 → 13 kΩ). If audio glitches or resets appear under heavy DSP, check TP8 before the code.
- SW3 is reversed on this prototype (down = on).

**Older branch.** `audrey-iv-board` holds the first attempt on `main`: a build fix, the LED fixes and
an MPR121 class. This branch supersedes it. `main` itself doesn't build at 93fa476 (a leftover
`_midi_in_note_on`), and its `_process_midi()` never pops MIDI events, so the first incoming
message hangs the UI. `dev` has neither problem.
