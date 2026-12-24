# Audrey III: auto-sleep (rest mode)

Copied on 16 Nov 2026 from Roey's Audrey docs (`FIRMWARE-AUTO-SLEEP.md` and section 1 of
`FIRMWARE-RELEASE-TESTS.md`), so the work on branch `auto-sleep` has its spec in the repo.
Sections 1-3 and 5 are Roey's spec as written on 21 Oct (the few later changes are marked and
explained in section 6). Section 4 is updated to this repo. Sections 6-9 were added on 16 Nov:
Roey's later decisions and facts measured on pilot board 1.

Written 21 Oct 2026 by Claude (Opus 5.5) for the agent that adds this to the Audrey firmware.
Owner: Roey. Status (20 Nov 2026): **implemented on branch `auto-sleep`, merged with `dev` up to
480cb21. Run on boards: rest (pilot board 1, 16 Nov); the plate 1 flip, falling asleep, the rest
beat, USB through rest and Tap update mode (a production board, 18 Nov). Not yet on a board: the
build merged on 20 Nov, the LED start-up change, the power reading** (section 10). Tests: `Audrey/Docs/FIRMWARE-RELEASE-TESTS.md` section 1. Paths are relative to `Audrey/`.

## 1. Why

EU Regulation (EU) 2023/826 (standby and off mode, applies since 9 May 2025) lists musical
instruments. Unless inappropriate for the intended use, the unit must go to a low-power mode on
its own within **20 minutes** of not providing its main function. Audrey's main function is making
sound, so a unit that sounds, or is being played or clocked, must never sleep. That keeps it safe
on stage. Background: Notion "Audrey technical file", chapter 7.

## 2. Roey's design (decided 21 Oct 2026; don't change without asking)

- **Rest:** after 20 minutes idle, Audrey rests. All LEDs are off except the **centre LED (behind
  the logo), which beats slowly in blue**.
- **Wake:** any touch, knob or button, any sound coming in, a MIDI note and similar input bring it
  straight back. The centre LED returns to its normal **red** heartbeat and everything else
  resumes as before.

## 3. Behaviour (Roey's choices of 21 Oct are marked R; the rest are Claude's defaults, marked *)

### 3.1 Idle = all of these for 20 minutes without a break

- Output silent (R, confirmed 21 Oct): the peak of the stereo mix **after echo, reverb and pump
  but before the Output knob** stays below **−60 dBFS** (0.001) for the whole 20 minutes. Any
  2 ms block above it restarts the timer. A drone, a long reverb or an echo tail counts as sound,
  so drone mode never sleeps, and a drone with the Output knob turned down doesn't either.
  −60 dBFS is the input gate's close level (`kGateCloseLevel`), so input and output use one
  definition of silence. With nothing plugged in, the gate keeps the codec hiss (about −81 dBFS)
  out, so an idle unit sits far below the line. Measure in the firmware, not through the codec.
- No plate touch (any MPR121 touch bit).
- No knob or fader move beyond the noise band (use the existing knob-change detection, not raw
  ADC noise).
- No Tap press and no side-button press.
- No MIDI message on DIN or USB, **including MIDI clock and active sensing**, so a clocked rig
  never sleeps. USB SysEx doesn't count: the interactive manual says hello every 2 s, and an open
  tab mustn't keep Audrey awake.
- No sync-in pulse.
- No audio at the input above the noise gate's open level (−54 dBFS, `kGateOpenLevel`): the
  gate opening is the wake and reset event.

Any one of them resets the timer. The timeout is exactly 20 min in release builds; never longer
(the regulation's maximum).

### 3.2 In rest

- Centre LED: the existing lub-dub shape (`_heartbeat_brightness`) in **blue**, **one beat every
  2 s (30 BPM)** (R), low brightness (floor about 0.05, peak about 0.3)*. All other LEDs off.
  (16 Nov: floor 0.25, peak 0.8, and a 30 s "falling asleep" before rest; see section 6.)
- Audio muted without a click: fade the output to 0, set the DAC mute (XSMT) low, then shut the
  headphone amp down (AMP_EN). Use the same order and timing as the silent power-off sequence.
- Save power wherever wake stays instant (see 3.4): no DSP work, lower the LED frame rate, idle the
  CPU between interrupts. Keep USB enumerated so USB MIDI still wakes it and the computer keeps the
  port.
- Keep the patch, the drone state and the knob pick-up state. No reboot.

### 3.3 Wake

- Any idle-breaking event from 3.1 wakes it.
- Order: amp on, DAC unmute, fade in, centre LED back to red heartbeat, other LEDs resume.
- **The waking touch or MIDI note plays** (don't swallow it), with no audible delay (< 20 ms
  target)*.
- A knob moved during rest takes its new value the normal way, without a jump or zipper.
- Update mode (side button held 3 s) still works from rest.

### 3.4 Power targets (measured at the USB input)

| State | Limit | Note |
|---|---|---|
| Rest with the blue centre LED | **≤ 0.80 W** (160 mA at 5 V) | Limit for standby with a status display. Goal ≤ 0.5 W |
| Switch off | ≤ 0.30 W | The mechanical switch should give about 0 W |

The centre LED needs LED power (LED_EN) on, so all 40 LEDs' idle current and the LED supply's own
losses count. Measure early. **If rest can't reach 0.8 W with instant wake, stop and report to
Roey** with the numbers; a deeper sleep with a slower wake is his call.

### 3.5 Setting: auto-sleep on or off

- **On as delivered** (the regulation requires this).
- Toggle (R, changed 18 Nov 2026): **hold the right-most plate (plate 1) while switching on, and let
  go after the two start-up beats.** Tap at power-on is for update mode only, and so is the side
  button. (16 Nov to 18 Nov it was a 5 s Tap hold. Section 6.)
- Confirmation (R, confirmed 21 Oct): the **start-up heartbeat** (2 beats behind the logo before
  the audio starts) shows the setting at every power-up: **red = auto-sleep on** (as delivered,
  so a new unit starts exactly as today), **blue = auto-sleep off**. Letting go of plate 1 flips the
  setting, and the logo then beats twice more in the new colour. After the start-up the heartbeat is
  red as always.
- Saved in flash; survives power-off and firmware updates where possible. Keep a version byte so a
  firmware change can't misread the setting.
- Manual line (updated 18 Nov): "To switch auto-sleep off, for example on stage, hold the right-most
  plate while you switch Audrey on, and let go after the two beats. The logo beats blue. Do the same
  again to switch it back on (red)."

### 3.6 Test build

A build flag `SLEEP_TEST=1` sets the timeout to 20 s, for testing only. Release builds must not
contain it. Print the state changes in the debug build (`rest: enter (reason)`,
`rest: wake (source)`).

## 4. Where it goes in the code

This repo, branch `auto-sleep` (from `dev` 1bfaa5b). Board layer: `src/hw/integrated/` (AMP_EN,
LED_EN, XSMT, `IntegratedSeed`). UI and LED behaviour follow `specs/ui/leds.md` (heartbeat) and
`specs/ui/controls.md` (events). When it's done, add a "Rest mode" section to both. The bootloader
is Vlad's, unchanged (DaisyBootloader `audrey-iii` fbceadf; the binary is `bootloader.bin`
from `dev`, ecb1c311). DaisyBootloader branch `auto-sleep` (the 16 Nov timed Tap hold) is no longer
used, as of 18 Nov 2026.

## 5. Open (ask Roey)

- The items still marked *: the rest heartbeat's brightness and the wake-latency target. Use the
  defaults unless Roey changes them.

## 6. Decisions since the spec (Roey, 16 Nov 2026)

- **Integrated build only.** Until 18 Nov the Daisy build had to stay byte-identical; Vlad removed
  the Daisy build that day (`dev` 16efe3c). The check since the 20 Nov merge: with debug info
  stripped, every object file the auto-sleep work doesn't touch is identical to `dev`'s.
- **Plate 1 at power-on flips it; Tap is update mode only (Roey, 18 Nov 2026).** He found both on
  one button a bad idea: Tap should only be for firmware installs. So the bootloader is Vlad's again
  (any Tap hold at power-on: update mode), and the flip moved to the right-most plate:
  - Hold plate 1 while switching on, let go after the two start-up beats: the setting flips and the
    logo beats twice in the new colour. The flip comes at the let-go, not during the hold: the touch
    chip calibrates each plate as it starts, so a finger that is already there reads as nothing.
    Letting go raises plate 1 well above its first reading, which nothing else can do.
  - On the board a light touch at switch-on, pressed harder later, rose only 20-25 counts when let
    go (2 of 6 tries missed). So at the end of the beats a plate 1 pressed harder than at switch-on
    gets the chip calibrated again; after that 5 of 5 tries flipped.
  - Normal starts and playing never flipped it (a 3 s hold of plate 1 in the first 10 s came back to
    exactly its start level).
  - Details: section 10, "Plate flip".
- **Until 18 Nov: Tap at power-on was split by hold time (replaced, see above).** Vlad's bootloader (5-6 Nov) enters update mode when
  Tap (SW2, PC3) is held at power-on, which clashed with section 3.5. Swapped later on 16 Nov, so
  the long hold is the one for the stage. Now:
  - Hold Tap while switching on and let go before 5 s: update mode (bootloader), the plate LEDs glow.
  - Keep holding 5 s: the app starts at that moment, Tap still held, and flips auto-sleep. The
    start-up heartbeat shows the new setting (red = on, blue = off), as in 3.5, while the finger is
    still down. That hold, and letting go of it, is no tap-tempo press and shifts nothing: the app
    ignores Tap until it has been let go once.
  - Less than 50 ms down at the first read is a glitch: a normal start. Normal starts get no added
    delay. A boot request or no valid app means update mode whatever Tap does. SW1 held 3 s in the
    app still enters the bootloader, and SW1 held at power-on still starts ST's ROM DFU.
  - The bootloader times the hold, then passes "flip" to the app in a DTCM word next to its boot
    request word (0x2001FFF0), with its own magic. The app reads and clears it at start-up.
- **Falling asleep (16 Nov, after the first board test).** Roey: "Before it goes to sleep it should
  dim down the lights and glow slowly on all LEDs as if it's falling asleep, and after 30 sec it falls
  asleep completely and the only light is blue in the center." He chose blue. So from 19:30 idle
  (test build: 10 s) every LED crossfades to blue in about 2 s, then all of them breathe slowly in
  blue (each breath about 4 s at first, 6 s at the end), dimmer and dimmer, narrowing down to the
  blue rest beat behind the logo. Rest proper begins by 20:00 (test build: 20 s), as before. Only the
  LEDs change in those 30 s: the sound is not touched, so any activity brings back the normal picture
  at once.
- **Brighter rest beat (16 Nov).** On the board the blue beat was "almost invisible": the driver's
  0.8 cap and gamma 2.6 made the 0.3 peak about 2.4 % of full LED current. Now floor 0.25 and peak
  0.8 (about 1.5 % and 31 %), still 30 BPM and blue.
- The other items marked * in sections 3 and 5 keep their defaults.

## 7. Facts measured on pilot board 1 (26-27 Oct 2026)

- **The headphone amp pops on AMP_EN.** LM4809 shutdown, recorded from J9 into a line input:
  amp off -12.5 dBFS (as high as a full-scale peak), amp on -41.7 dBFS. Into 32 ohm headphones it
  is faint. Roey accepted it only for switch-off. Rest is entered and left often, and release test
  1.7 asks for no click, so the preferred rest path keeps AMP_EN high and silences the output with
  a fade to zero, then the PCM5102A soft mute (XSMT low). Weigh that against the LM4809's quiescent
  current (from its datasheet; check what LCSC part C5125075 really is).
- **Current at the USB input:** 32 mA with a blank processor; 0.291 A with the hardware test
  running audio, amp on, one LED; 0.394 A for Audrey with every LED at the 80 % cap. The running
  processor (480 MHz, VOS0) and the analog side dominate. The centre LED needs LED_EN, so the idle
  current of all 40 WS2812s counts in rest.
- **The 1 ms tick:** `IntegratedSeed::Init` puts SAI1's DMA streams at NVIC priority 1 and SysTick at
  0 (commit 006415f). Keep it so when the main loop starts using `__WFI()`.
- **LED current is cap^2.6** (the driver's gamma comes after the brightness cap).

## 8. Implementation notes

- **Where the setting lives.** No QSPI on this board ("Settings stores nothing"). Use internal flash
  bank 2, sector 2 (0x08140000; the user settings have sectors 0 and 1, [settings.md](settings.md)): app and bootloader are in bank 1, so bank-2 erase and
  program don't stall code fetches. One 128 KB sector, 32-byte flash-word records with a version
  byte, appended in order, erased only when full. `libdaisy.a` is built for STM32H750, whose HAL
  flash calls reject these addresses, so drive the bank-2 registers directly (KEYR2, CR2, SR2,
  CCR2), as `audrey/dfu_flash.cpp` does for bank 1. Never from the audio callback. A blank or
  unreadable record means ON.
- **Power in rest** (target 0.8 W at the USB input, goal 0.5 W): no DSP work, `__WFI()` in the
  main loop, a slower LED frame rate. Keep the PCM1808 input, SAI, USB, MPR121 polling, knob
  scanning, DIN MIDI and sync input running, since each can wake it. Lower the CPU clock in rest
  only if SAI (PLL3), USB (HSI48 + CRS) and the tick priorities are clearly unaffected. The real
  draw is measured on hardware afterwards.

## 9. Release tests (from `FIRMWARE-RELEASE-TESTS.md` section 1)

Spec: `Audrey/Docs/FIRMWARE-AUTO-SLEEP.md`. Use the **test build** (20 s timeout) for 1.2 to 1.9,
and the **release build** for 1.1, 1.10 and 1.11. Before each test, check that auto-sleep is on.

| # | Test | Good result |
|---|---|---|
| 1.1 | Release build. Stop every sound (drone off, wait for tails), touch nothing, start a timer | At 19:30 every LED turns blue and breathes slowly, dimmer and dimmer (falling asleep). By 20:00 it rests: all LEDs off, centre LED beats slowly in blue. Never later than 20 min |
| 1.2 | Wake it with each of these in turn: a plate touch, a knob, the fader, Tap, a MIDI note on the DIN jack, a USB MIDI note, a sync-in pulse, sound into the audio input | Every one wakes it at once. Centre LED back to red heartbeat, other LEDs back |
| 1.3 | Wake it with a plate touch, listen | That touch plays its note, with no audible delay |
| 1.4 | Drone mode on, touch nothing for 2 min (test build) | Never rests while the drone sounds |
| 1.5 | Long reverb or echo tail, hands off | Doesn't rest until the tail is gone |
| 1.6 | MIDI clock running from the sequencer, no notes, hands off | Never rests |
| 1.7 | Headphones at high volume and a line into an interface. Enter rest and wake 5 times | No click, thump or pop going in or out |
| 1.8 | Turn a knob a long way while it rests, then wake it | Value follows the knob without a jump or zipper noise |
| 1.9 | USB to a computer: let it rest, then send a note from the DAW | The MIDI port stays in the DAW's list, and the note wakes it |
| 1.10 | USB power meter (release build): note the reading awake and idle, in rest, and with the switch off | Rest ≤ 0.80 W (goal ≤ 0.5 W); off ≤ 0.30 W. Write all three numbers down: they go into the technical file and the manual |
| 1.11 | Switch on normally. Then switch on while holding the right-most plate, and let go after the two beats | Normal start of a new unit: the start-up heartbeat is red (auto-sleep on). After the let-go: two blue beats (auto-sleep off). Power-cycle without touching: still blue. Wait 25 min with no sound: never falls asleep or rests. Do the plate hold again: red, and it stays red after a power cycle |
| 1.12 | From rest, hold the side button 3 s | Update mode starts as usual (purple flash) |
| 1.13 | Switch on normally | Start-up exactly as before on a new unit (red): two beats, then play, and the heartbeat is red while playing. In rest the blue beat is slow (one every 2 s) and the rest of the panel is dark, so it can't be mistaken for the start-up |
| 1.14 | Turn the Output knob fully down while a drone plays, wait 25 min (test build: 2 min) | Never rests: the drone still counts as sound |

**Send back:** the three power readings, and the number of any test that failed with what you saw
or heard.

Added for falling asleep (16 Nov) and the plate flip (18 Nov, which replaced the 16 Nov Tap split).
Vlad's bootloader (`bootloader.bin` from `dev`).

| # | Test | Good result |
|---|---|---|
| 1.15 | Hold Tap while switching on, let go after about 1 s (then again after about 5 s) | Update mode both times: the six plate LEDs glow. Setting unchanged |
| 1.16 | Touch the right-most plate lightly while switching on, press it harder during the two beats, let go after them. Then play that plate | Two beats in the other colour after the let-go, no note while it was held, and the plate plays at once afterwards |
| 1.17 | Switch on without touching anything, ten times. Then switch on and play the right-most plate in the first 10 s (taps and 1 s holds) | Starts with no delay; the setting never changes |
| 1.18 | Test build: wait for the blue breath (from 10 s idle), then touch a plate; next time turn a knob; next time send a MIDI note | Each one brings the normal picture back at once and plays as usual (no fade-in needed: the sound was never muted). It falls asleep again 10 s after the last activity |
| 1.19 | Test build, in a dark room: watch the whole way from 10 s to 20 s idle | One movement: the panel turns blue and dims, breathes slowly, fades out, and the blue beat behind the logo is left. No jump or flash when rest begins at 20 s. The rest beat is clearly visible |
| 1.20 | Switch on and off five times, a few seconds apart, watching the two right-most plates. Then install a firmware with Tap | No coloured flash on plates 1 and 2 at switch-on or after the install (the LED start-up change of 18 Nov; not yet checked on a unit) |

## 10. Implementation status (branch `auto-sleep`)

**18-20 Nov 2026.** On 18 Nov a production board (USB serial 3374344C3533, not board 1) ran the
plate flip: 4 of 6 holds flipped, the 2 misses were light touches at switch-on (rose 20-25 counts);
after the end-of-beats recalibration 5 of 5 flipped. No flip in any start without a finger or in
normal play. Tap at power-on entered update mode with Vlad's bootloader, falling asleep came at 10 s
and rest at 20 s (test build), and the debug log's USB stayed up through 106 s of rest (the ULPI
fix). Roey then saw plates 1 and 2 (the first LEDs on the chain) flash a random colour for a moment
at switch-on and after an install; the LED start-up change for it (black, the line quiet for 2 ms,
LED power on, 10 ms, black) has not been on a unit yet: once written by a waiting script into the
update mode the test station had opened, it was replaced by the station's install the same day. On 20 Nov `dev` up
to 480cb21 was merged in (Vlad's "integrated only" cleanup removed the board switches, so the
auto-sleep code lost its `#ifdef`s; soft clips in echo and reverb): builds and host tests pass, not
yet run on a board.

**16 Nov 2026.**

First built and host-tested in a cloud session. As of 16 Nov 2026, run on pilot board 1: rest works,
but the blue beat was almost invisible, and USB dropped off the Mac about 15 s into rest (seen twice).
Round 2 (same day, built with the Mac's ARM GCC 10.3-2021.10 and host-tested, **not yet run on a
board**): falling asleep, the brighter rest beat, the 5 s Tap hold, and a fix for the USB drop.

**Where it is.** `src/hw/integrated/rest_logic.h` (idle timer, silence rule, rest state machine,
fade, setting records, the plate check; host tests in `tests/`, `make -C tests`), `rest_mode.{h,cpp}`
(state shared between contexts), `rest_setting.{h,cpp}` (bank 2 flash), `app.cpp` (`initAutoSleep`,
`servicePlateCheck`, `processAudioRest`, `serviceRest`), hooks in `core.cpp` (`block_peak`),
`core.midi.cpp`, `core.ui.cpp`, `core.ui.leds.cpp` (falling asleep, rest beat), `ws2812.{h,cpp}`
(`Get`, to blend from the normal picture), `integrated_seed.cpp` (`SetDacSoftMute`, USB sleep clock).
Since the 20 Nov merge there are no board switches (Vlad removed the Daisy build on 18 Nov), so the
code outside `src/hw/integrated/` is plain. Behaviour: [ui/controls.md](ui/controls.md#rest-mode-integrated-board-only),
[ui/leds.md](ui/leds.md#rest-mode-integrated-board-only).

**Choices made in the code.**
- **Amp stays on in rest** (AMP_EN high): fade to 0 over 20 ms, then XSMT low. Waking: XSMT high, 5 ms
  fade-in. This differs from 3.2's "same order as the power-off sequence" on purpose (section 7: the
  amp pops). Cost: the LM4809 draws 1.4 mA typical, 3 mA max, when on (TI datasheet SNAS126F, about
  7 to 15 mW at 5 V), 0.4 uA in shutdown. What LCSC C5125075 really is could not be checked from
  here (lcsc.com is outside this session's network); check the part marking or the LCSC page.
- **Timing.** The timer is exactly 20 min (`kIdleTimeoutMs` = 1,200,000 ms; host-tested). Falling
  asleep starts `kFallAsleepMs` (30 s; test build 10 s, half the 20 s timeout) before it, at 19:30
  (`rest::State::FallingAsleep`, LEDs only). The fade starts 25 ms before the timeout, so rest has
  begun by 20:00. On the internal clock (crystal failed, shown on PC7) the millisecond clock is
  accurate to about 1 %.
- **Falling asleep** is drawn from the clock by `_draw_falling_asleep_leds` with the normal 2 ms
  frames; every number is a named constant at the top of `core.ui.leds.cpp`, to tune after Roey sees
  it. Defaults: 2 s crossfade from the normal picture (blended LED by LED, so it starts exactly from
  what was shown), breaths from peak 0.4 with troughs at 40 % of the peak, lengthening from 4 to 6 s
  (about 6 breaths), the glow decaying as 1 - p^2, so the plates and ring are last lit about 24.5 s
  in (test build: 6.3 s). The logo LED blends into the rest beat between p = 0.5 and 0.9 and then is
  the rest beat, which rest draws with the same function: no jump at 20:00 (checked numerically,
  not yet seen on a board). Any activity, including during the 25 ms fade, puts the normal picture
  back at once.
- **2 ms blocks.** The audio block is 128 samples (2.7 ms). The check is a peak, so it gives the same
  answer as 2 ms windows: one sample at or above -60 dBFS counts.
- **Input** wakes at -54 dBFS on the raw input peak, in rest and awake (the gate's detector is part of
  the DSP, which is off in rest).
- **Held** plates, Tap and SW1 count for as long as they are held, not just when pressed.
- **Rest heartbeat** floor 0.25, peak 0.8 (was 0.05 and 0.3 until the board test), both above the
  LED's visible floor (about 0.13). Frames every 10 ms in rest.
- **Setting:** bank 2 sector 2 (`0x08140000`; sector 0 until the rebase onto `dev` of
  21 Dec 2026, when the user settings took sectors 0 and 1), 32-byte records (magic, version 1, value and its
  complement, CRC-32), last record wins, blank or unreadable = on. A read that fails its ECC check is
  caught (FAULTMASK + BFHFNMIGN) and counts as unreadable. Written only at a flip, in the first 10 s:
  during the start-up beats, or from the main loop with the audio running (bank 2 doesn't stall the
  code in bank 1). A flip first waits for a settings sector erase still running in the background.
- **Plate flip** (`rest::PlateCheck` in `rest_logic.h`, host-tested; `AppImpl::servicePlateCheck`):
  every 10 ms for 10 s from start it reads all 8 plates' filtered data (`Hardware::ReadPadLevels`,
  0-1023). The first reading, once the chip has settled (200 ms), is the reference. A flip is plate 1
  60 counts or more above its reference for 3 readings in a row while the other plates' median is
  less than 30 above theirs (a shift of the whole faceplate isn't a let-go). Once the start-up beats
  are over, a plate 1 that is 12 or more below its reference gets the chip calibrated again
  (`RecalibratePads`, before the audio starts) and new references. After a flip the chip is
  calibrated again, so plate 1 plays at once. A chip set-up after a reset (static shock) ends the
  check (`GetPadSetupStamp`). Measured on the production board: no-finger starts read exactly 0
  change, a firm let-go +120 to +223, a light one +20 to +25 (hence the recalibration).
- **USB in rest:** with the internal FS PHY, OTG FS stalls in Sleep (rest's `__WFI()`) while its
  ULPI clock stays enabled in Sleep, a known STM32H7 trap; RCC AHB1LPENR has it enabled at reset and
  nothing cleared it. `IntegratedSeed::Init` now clears it (`__HAL_RCC_USB2_OTG_FS_ULPI_CLK_SLEEP_DISABLE`)
  and keeps OTG FS's own clock on in Sleep. Re-tested 18 Nov on a production board: the debug log's
  USB stayed up through 106 s of rest.

**Power estimate (not measured).** About 1 W at the USB input in rest, so above the 0.8 W limit.
Reasoning: the hardware test drew 0.291 A (1.46 W) with audio, amp and one LED on. Rest stops the
DSP and idles the CPU with `__WFI()`, but it stays at 480 MHz (VOS0) with every clock, PLL and
peripheral running, and the 40 WS2812s keep their idle current. ST's figures at VOS3/200 MHz put Sleep
at about a third of Run; if the same holds at 480 MHz, that saves very roughly 60 to 100 mA at the USB
input, leaving about 0.19 to 0.23 A (0.95 to 1.15 W). Only the USB meter (test 1.10) can tell.
**If it is over 0.8 W, the simpler next step** that keeps wake instant is a lower CPU clock in rest
(VOS3, PLL1 down), which means re-timing TIM5, the UART, I2C and the SysTick for the slower buses
while PLL3 (SAI) and HSI48 (USB) stay. Anything deeper (Stop mode) wakes slower: Roey's call (3.4).

**Conflicts found between the spec, docs and code.**
- The Makefile comment promised one build folder per option set, but everything built into `build/`,
  so switching DEBUG (or SLEEP_TEST) could link stale objects. Fixed: `build/` for the release,
  `build-debug/` for `DEBUG=1`, with `-meter`, `-knobdiag`, `-sleeptest` added.
- 3.2 asks for the power-off order (amp off first); section 7 prefers the amp on. Code follows 7.
- In `DEBUG=1` builds USB MIDI is off, so the USB MIDI wake (1.2, 1.9) can only be tested in release
  or `SLEEP_TEST=1` builds without the log.

**Known limits.**
- If the 480 MHz start fails and the app restarts at 400 MHz (`boost_failed`, rare), the plate check
  starts again with that restart: a finger still on plate 1 is calibrated in again and its let-go
  still flips; a let-go during the failed start is lost. Not seen on a board.
- A full sector (4096 flips) is erased at the next flip: that start-up takes 1 to 2 s longer.
- Round 1 was built with GCC 13.2.1 (Ubuntu); round 2 binaries are from the Mac's ARM GCC 10.3-2021.10.
