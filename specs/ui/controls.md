# UI: controls

`synthux::audrey::CoreUI` in [src/ui/core.ui.h](../../src/ui/core.ui.h) and
[src/ui/core.ui.cpp](../../src/ui/core.ui.cpp), plus `CoreMIDI` in
[src/ui/core.midi.cpp](../../src/ui/core.midi.cpp). The UI turns knobs, plates, the Tap button,
the gate input and MIDI into calls on `Core` ([../core/core.md](../core/core.md)). LED drawing is in
[leds.md](leds.md). Physical layout, pins and the knob-to-ADC map are in
[AUDREY-IV.md](../../AUDREY-IV.md#hardware-map).

## Where things run

| Method | Context | Does |
|---|---|---|
| `init(audio_cb_rate)` | start-up | binds knobs to Core setters, pad callbacks, MIDI callbacks |
| `process_loop_rate()` | main loop | start-up step, buttons, plates (I2C scan), plate pressure read, knob events, LEDs every 2 ms |
| `process_audio_cb_rate()` | audio callback, before `Core::process()` | advances every knob's `SmoothValue`, applies plate pressure |
| `tick()` | TIM5 interrupt | gate input, MIDI, `Core::tick()` |

## Knobs

`daisy::PotMonitor` (idle timeout 500 ms, dead band 0.01 idle / 0.005 moving) posts `potMoved`
events; `_process_ui_queue()` routes them. Plain knobs go into a `SmoothValue` (one-pole at the
audio callback rate, 375 Hz) whose handler calls the Core setter every callback.

| Knob (`Hardware::`) | Core setter | Smoothing time constant |
|---|---|---|
| `CTRL_FREQ` (tune) | `set_tune_norm`; snaps with Tap held (below) | 0.2 s, none while snapping |
| `CTRL_BODY` | `set_body_norm` | 1 s |
| `CTRL_FDBACK` | `set_feedback_norm` | 0.05 s |
| `CTRL_HIGH_PASS`, `CTRL_LOW_PASS` | `set_hpf_norm`, `set_lpf_norm` | 0.05 s |
| `CTRL_DLY_SEND`, `CTRL_DLY_REPS` | `set_echo_send_norm`, `set_echo_fb_norm` | 0.05 s |
| `CTRL_DLY_SPEED` | `set_echo_speed_norm` | 0.1 s |
| `CTRL_FADER` | `set_decay_norm` | 0.05 s |
| `CTRL_INPUT`, `CTRL_OUTPUT` | `set_input_level_norm`, `set_output_level_norm` | 0.05 s |
| `CTRL_VERB_SEND` | see Tap-shifted knobs | |
| `CTRL_PUMP` | see Tap-shifted knobs | |

The engine and Core apply their own mappings and smoothing on top; see the core specs.

### Tap-shifted knobs

Two knobs do a second job while Tap is held. Each job is an `MValue` with **pick-up**: after
switching, a value only follows the knob once the knob comes within 0.02 of it, so switching
doesn't jump the other parameter.

| Knob | Tap up | Tap held |
|---|---|---|
| `CTRL_PUMP` | pump amount → `Core::set_pump_amnt_norm` | pump length → `Core::set_pump_duration_norm` |
| `CTRL_VERB_SEND` | reverb send → the `CTRL_VERB_SEND` `SmoothValue` → `Core::set_reverb_send_norm` | reverb decay: feedback `0.85 + 0.06 * value` (`kReverbFeedbackMin`..`kReverbFeedbackMax`) → `Core::set_reverb_feedback` |

**Tune snapping.** The tune knob has no second job, no `MValue`: with Tap held, each knob move sets
the tune to the nearest white note (`_snap_tune_norm`, `kTuneWhiteNotes`): -12 -10 -8 -7 -5 -3 -1
0 2 4 5 7 9 11 12 semitones, tune 0 being C, so C D E F G A H C up and H A G F E D C down. Zones
are by nearest semitone, so each is 1.5 to 2 semitones of knob travel. The step skips the 0.2 s
`SmoothValue` glide (`reset()` then `set()`); the engine's 20 ms tune smoothing keeps it from
clicking. Letting go of Tap changes nothing until the knob moves; then it follows the knob
continuously again from wherever the snapped note was.

`MValue`s are applied in the main loop (`apply()` / `value()`), not at the audio rate. Power-up
values: pump amount from the knob, pump length 0.5, reverb send from the knob (both read 100 ms
after `init()`), reverb feedback 0.85 (`kReverbFeedbackStart`, the bottom of its range, so Tap +
reverb picks it up with the knob fully down). The top is 0.91: the reverb is lossless
and sits in each voice's loop, so above about 0.92 a held note with the send up builds up without
bound.

## Plates

An MPR121 with 8 electrodes; plate N is pad N-1. `Hardware::ProcessPads()` scans every 4 ms and
calls `_on_pad_touch(pad)` / `_on_pad_release(pad)`. Touches count only 200 ms after a (re)start;
the hardware also recovers from chip resets (see AUDREY-IV.md, "Touch robustness").

| Plate | Pad | Role |
|---|---|---|
| 1–6 (under the LED windows, right to left) | 0–5 | notes; plate 6 (pad 5) is the lowest |
| 7 (lower left) | 6 | octave down |
| 8 (upper left) | 7 | octave up |

### Notes

- **Scale** `kScales[_scale]`, low to high from plate 6 to plate 1 (left to right).
  `_pad_note_index(pad) = 5 - pad`. Each scale is its mode's degrees 1-3-5-7-9-11 from C1 (MIDI
  24), so the 3rd and 7th tell the modes apart:

  | Index | Scale | Notes |
  |---|---|---|
  | 0 | C major | 24, 28, 31, 35, 38, 41 |
  | 1 | C dorian (power-up) | 24, 27, 31, 34, 38, 41 |
  | 2 | C mixolydian | 24, 28, 31, 34, 38, 41 |

  Tap + plate 3 picks the next one. Notes already sounding aren't changed; a plate's release
  still ends the note it started.
- **Octave** `_octave` is -2..+2, ±12 semitones each. `_octave_note()` folds a note outside the
  engine's range (16..72) back an octave at a time, so every plate sounds; at the extremes two
  plates can land on the same pitch.
- **Touch** (`_on_pad_touch`), Tap up: an octave plate changes the octave and plays nothing. A note
  plate computes its note, remembers it in `_pad_notes[pad]`, sets its `_pads_holding` bit and
  calls `_trigger_note()` → `Core::note_on()` and gate out high, then sets the note's feedback
  scale to 0: the press starts from nothing, whatever the voice had.
- **Release** (`_on_pad_release`): only a touch that played a note releases one, and it releases
  the note in `_pad_notes[pad]`, so a release always ends its own note even if the octave changed
  in between. `_release_note()` → `Core::note_off()` and gate out low. Nothing is sent for the
  feedback: the note keeps the scale it last got (below).
- `_pad_notes[pad]` keeps the note after release: the plate's LED still follows that note's
  voice.

### Pressure

Pressure on a note plate sets the feedback of the voice playing that plate's note, with the
feedback knob as its top.

1. **Hardware** (`_ScanPads`, `_PadPressure`): pressure = `(delta - 8) / (130 - 8)`, clamped
   (`kPadPressureStart`, `kPadPressureFull`), smoothed by 0.4 per scan, only while the plate is
   touched; 0 on release. Bring-up deltas: idle 0, a whole finger 96–155, touch from 12
   (`kPadTouchThreshold`). Velocity (`_PadStrikeVelocity`, not used by the UI yet) maps the strike
   peak the same way.
2. **Read** (`_process_pads_pressure`, main loop): per note plate, the press beyond a touch:
   `max((pressure - 0.2) / 0.8, 0)`, where 0.2 (`kPadTouchPressure`) is what a touch alone reads.
   So a touch gives 0 and a full press 1. 0 for a plate touched with Tap held.
3. **Apply** (`_apply_pads_pressure`, audio callback), per plate:
   - Only plates held with a note. Scale = `min(press * sensitivity, 1)`, `sensitivity` from the
     level (below); Core multiplies the knob by it, so feedback = `knob * scale`. A touch alone
     gives 0 feedback (only the string's pluck sounds), and the knob is reached at full scale.
     The loop sustains only from about 0.2 feedback, so with the knob below that no press makes
     a note sustain.
   - **Peak hold**: what's sent is `_pads_pressure_peak`, which follows the scale up at once and
     back down with a 0.2 s time constant (`kLetGoPeakSec`). The press drops over a few scans as
     the finger lifts, before the release fires; the hold smooths that drop so the feedback isn't
     cut and the decay fader still shapes the tail. On release nothing is sent, so the note (the
     drone too) keeps what it had. An earlier version sent the peak on release, and the feedback
     jumped up as the finger lifted.
   - Only changes are sent, as `Core::set_note_feedback_scale(_pad_notes[pad], value)`.

### Pressure sensitivity

The plates' sensitivity is fixed; the level sets how much pressure moves the feedback:
`kPressureSensitivity = { 0.6, 1, 2 }` (low, mid, high), index `_pad_sensitivity`, mid at
power-up, cycled with Tap + plate 5. A full press gives 0.6 / 1 / 2 times the knob, capped at the
knob: on low a full press reaches 60% of the knob, on mid exactly the knob, on high the knob
from half press.

## Tap button (SW2)

- **Press**: `Core::tap()` (tap tempo, on the press edge).
- **Held**: shifts the pump and reverb knobs, snaps the tune knob to white notes (above), and
  turns plates into functions:

| Tap + plate | Pad | Action |
|---|---|---|
| 1 ("mode") | `kTapPadBodyTrack` (0) | body tracking on/off (`Core::toggle_body_tracking`) |
| 2 | `kTapPadDrone` (1) | drone mode on/off |
| 3 | `kTapPadScale` (2) | next scale (major → dorian → mixolydian) |
| 4 | `kTapPadAutoPump` (3) | auto pump on/off (`Core::toggle_auto_pump`) |
| 5 | `kTapPadSensitivity` (4) | next pressure sensitivity (low → mid → high) |
| 6 (lowest note) | `kTapPadDucking` (5) | input ducking on/off (`Core::toggle_input_ducking`) |

A plate touched while Tap is held is marked in `_pads_tap_touch` until it's lifted: it plays no
note and adds no pressure, even if Tap is let go first. Octave plates and other plates do nothing
with Tap held. The LEDs show body tracking, drone, scale, pressure sensitivity and ducking state while Tap is held ([leds.md](leds.md)).

**After a flip at power-on** (integrated board): holding Tap 5 s while switching on flips auto-sleep,
and the bootloader starts the app with Tap still held. `AppImpl::initAutoSleep` then calls
`ignore_tap_until_released()`, and `_process_switches()` treats Tap as up (no `Core::tap()`, no
shift, `_is_tap_pushed` stays false) until it has read up for 50 ms in a row
(`kTapIgnoreReleaseMs`). That time counts from the first main-loop pass, because the switch is only
debounced from there and needs 8 ms of passes to see a held Tap. The held Tap still counts as
activity for the rest timer.

## Drone mode

`_set_drone_mode(on)` calls `Core::set_droning(on)`; for "on" it then calls `Core::note_on()` and
`Core::note_off()` directly with the lowest note at the current octave (`_octave_note(kScales[_scale][0])`),
and stores it in `_pad_notes[5]`, so plate 6's LED follows the drone. The release
stashes the voice, so the drone sounds, both at power-up (`kDroneAtStart`, 100 ms after `init`) and
on Tap + plate 2.

It bypasses the plate handlers: the gate out doesn't pulse, and no `_pads_holding` bit is set.
Turning drone mode off makes Core release every voice over 0.3 s.

Drone behaviour itself (stashing, glide) is in [../core/core.md](../core/core.md#drone-mode).

## Gate jacks

- **Gate in** (sync in): a rising edge calls `Core::pump()`, checked in `tick()`.
- **Gate out** (sync out): high on every note-on, low on every note-off, from plates and MIDI.

## MIDI

`CoreMIDI::process()` runs in `tick()`. It reads UART MIDI always, and USB MIDI only in non-`DEBUG`
builds (a `DEBUG` build uses USB for the log).

| Message | Action |
|---|---|
| Note on | `_trigger_note(note)`: Core note-on (clamped to 16..72, not folded, no octave), gate out high. Velocity is ignored. |
| Note off | `_release_note(note)` |
| Channel pressure | `Core::set_aftertouch(value²)`, all voices: feedback = base + value² × (1 − base), base = knob × pad pressure scale. 0 (no change) until the first message, so the 0 a keyboard sends as a key eases off leaves the notes at the knob |
| CC 3 | `Core::pump()` on every message, whatever the value |
| Timing clock | detected (`process()` returns true) but not used; the clock is internal only |
| SysEx (USB only) | the manual link, below; SysEx from the MIDI jack is ignored |

Audrey sends no MIDI of its own, except the manual link's replies on USB. On USB it is named
"Audrey III" (`USBD_PRODUCT_STRING_FS` in `main.cpp`) once libDaisy lets the app name its
internal port; until then it keeps libDaisy's "Daisy Seed Built In". That libDaisy change, and
outgoing SysEx keeping its F7 in the last USB packet, are one small patch to bleeptools/libDaisy
(sent to Vlad on 20 Nov 2026).

### Manual link

The interactive manual (synthux.academy/audrey/manual, Chrome or Edge) talks to Audrey over USB
MIDI with SysEx: it shows the firmware version, follows the knobs, plates and settings on its
drawing, and can ask for update mode. `ManualLink` (`src/ui/manual.link.h`), at tick rate.

- **Framing**: `F0 7D 'S' 'X' 01 <command> <data> F7`. 0x7D is MIDI's non-commercial ID, a
  placeholder until Synthux registers one (change `kMfr` here and in the manual together); 01 is
  Audrey III. Protocol 1.
- **Identity**: MIDI's standard identity request `F0 7E <any> 06 01 F7` gets
  `F0 7E 7F 06 02 7D 01 00 03 00 <major> <minor> <patch> 00 F7` (family 1 Synthux instruments,
  member 3 Audrey III), from `kFirmwareVersion` in `src/version.h`. Firmware without the link
  doesn't answer: the manual reads that as "older than 1.0".
- **Page to Audrey**: `01` hello, which the page repeats every 2 s; `02` goodbye; `10 'U' 'P' 'D'`
  update mode, which does what the 3 s back-button hold does (`app.cpp`).
- **Audrey to page**: every hello gets `20 <protocol> <major> <minor> <patch>`, then the value of
  every control in `21` messages: `(id, value >> 7, value & 0x7F)` triples, at most 32 a message.
  After that, what changes, every 33 ms at most: knobs and pressures once they move 24 of 16383
  (the multiplexed knobs wander about 12) or reach either end; everything else on any change.
- **Off**: nothing is sent before a hello. The reports stop on goodbye, or 5 s after the last
  hello (the tab closed, the cable pulled), so music software never gets them. USB only.

| Id | Control | Value |
|---|---|---|
| 0-12 | knobs and fader, `Hardware::AnalogControlId` order: Feed, Feedback, Body, High pass, Abyss, Tune, Pump, Low pass, Volume, Speed, Send, Repeats, Decay | position 0..16383 (raw, not the Tap pick-up value) |
| 16-23 | plate 1-8 touched | 0 or 1 |
| 24-31 | plate 1-8 pressure | 0..16383 (`Hardware::GetPadPressure`) |
| 32 | Tap held | 0 or 1 |
| 33 | back button held | 0 or 1 |
| 40 | scale | 0 minor, 1 dorian, 2 mixolydian |
| 41 | octave | 0..4 for -2..+2 |
| 42-46 | drone, auto pump, pressure sensitivity (0 low, 1 mid, 2 high), input ducking, body tracking | 0 or 1, or the index |
| 47 | reverb time (Tap + Abyss) | 0..16383 over feedback 0.85..0.91 |
| 48 | pump length (Tap + Pump) | 0..16383 |
| 49 | tempo | BPM × 10 |

Ids 13-15, 34-39 and 50 up are free; auto-sleep (on its branch) would take 50 (setting) and 51
(asleep). Add new ids at the end, never renumber: the manual in the field reads these.

## Rest mode (integrated board only)

Added 16 Nov 2026 (branch `auto-sleep`). Spec: [../auto-sleep.md](../auto-sleep.md). Logic in
`src/hw/integrated/rest_logic.h` (host tests: `make -C tests`), wiring in `app.cpp`
(`serviceRest`, `processAudioRest`).

**Idle** means none of these for 20 minutes (`rest::kIdleTimeoutMs`; 20 s with `SLEEP_TEST=1`).
Each one restarts the timer, ends falling asleep and wakes Audrey from rest:

| Event | Where it is counted | Context |
|---|---|---|
| Sound out: peak after echo, reverb and pump, before the Output knob, at or above -60 dBFS | `Core::block_peak()` in `processAudioRest` | audio callback |
| Sound in: input peak at or above -54 dBFS (the gate's open level) | `processAudioRest` | audio callback |
| Any plate touched (any MPR121 touch bit, for as long as it is held) | `serviceRest` | main loop |
| Knob or fader move (`PotMonitor`'s `potMoved` event, not raw ADC noise) | `_process_ui_queue` | main loop |
| Tap held, side button (SW1) held | `serviceRest` | main loop |
| Any MIDI message on DIN or USB, clock and active sensing included | `CoreMIDI::process` | TIM5 tick |
| Sync-in rising edge | `CoreUI::tick` | TIM5 tick |

Each source has its own counter written by one context only (`rest::Activity`), so nothing is lost
between contexts. The main loop compares them once per pass.

**States** (`rest::Machine`): Awake, FallingAsleep, FadingOut, Resting. The main loop runs it once
per pass and carries out the actions it returns (`kLedsFallAsleep`, `kStartFadeOut`, `kDacMute`,
`kLedsRest`, `kDacUnmute`, `kStartFadeIn`, `kLedsNormal`, log bits).

**Falling asleep:** 30 s before the timeout (`rest::kFallAsleepMs`, so at 19:30; 10 s in a
`SLEEP_TEST=1` build) the LEDs start the falling-asleep display ([leds.md](leds.md#rest-mode-integrated-board-only)).
Only the LEDs change: the DSP runs and nothing is faded or muted, so any event above returns to
Awake and the normal picture at once. Auto-sleep off never enters it.

**Entering rest:** the output fades to 0 over 20 ms (started 25 ms before the timeout, so rest has
begun by 20:00; the LEDs stay on the falling-asleep display meanwhile, and an event during the fade
turns it round and puts the normal picture back), then the audio callback stops the DSP and reports
`muted`; the main loop sets XSMT low (the PCM5102A's soft mute) and switches the LEDs to the rest
display. **The headphone amp stays
on** (AMP_EN pops, see [../auto-sleep.md](../auto-sleep.md) section 7). In rest the knobs, their
smoothing, plates, MIDI, sync, USB and the input check keep running; the main loop idles with
`__WFI()` between interrupts.

**Waking:** XSMT high, the DSP runs again from the next audio block with a 5 ms fade-in, then the
LEDs. The waking touch or MIDI note isn't swallowed: it reaches the core in the same main-loop pass
and plays. A knob moved during rest is picked up by `PotMonitor` and smoothed by `SmoothValue` as
usual. SW1 held 3 s still enters update mode from rest (pressing it wakes Audrey first).

**Setting:** on as delivered. Hold Tap while switching on and keep holding for 5 s to flip it: the
app starts at that moment, with Tap still held (see "After a flip at power-on" above). Letting go
sooner is update mode instead, see [../../src/hw/integrated/README.md](../../src/hw/integrated/README.md).
The start-up heartbeat shows it: red = on, blue = off ([leds.md](leds.md#heartbeat-behind-the-logo)).
Stored in flash bank 2 (`rest_setting.cpp`).

**Debug log** (`DEBUG=1`): `auto-sleep: on|off ...` at start-up, `rest: falling asleep (idle N s,
last activity: ...)`, `rest: enter (idle N s, last activity: ...)` and `rest: wake (source)`, with
", was falling asleep" when it hadn't reached rest yet.

## Gotchas

- **Gate out follows the last event**, not the number of held notes: releasing one of two held
  plates sets it low.
- **`_is_tap_pushed` and `_val_init` aren't initialised** in the constructor; they're false only
  because `CoreUI` lives in a static `AppImpl`.
- `Settings` is passed in and read in `AppImpl::init()`, but the UI doesn't use it yet.
- The MIDI handlers are marked "placeholder" in the code: MIDI notes bypass the scale and octave.
- **`MValue::value()` clears `apply()`.** Anything that only reads a Tap pick-up value (the manual
  link) must use `peek()`, or the change it read never reaches the core.
