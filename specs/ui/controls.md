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
| `CTRL_FREQ` (tune) | `set_tune_norm` | 0.2 s |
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
| `CTRL_VERB_SEND` | reverb send → the `CTRL_VERB_SEND` `SmoothValue` → `Core::set_reverb_send_norm` | reverb decay: feedback `0.5 + 0.4 * value` → `Core::set_reverb_feedback` |

`MValue`s are applied in the main loop (`apply()` / `value()`), not at the audio rate. Power-up
values: pump amount from the knob, pump length 0.5, reverb send from the knob, reverb feedback
0.87 (`kReverbFeedbackStart`).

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

- **Scale** `kScale = { 24, 37, 46, 54, 63, 70 }`, low to high from plate 6 to plate 1 (left to
  right). `_pad_note_index(pad) = 5 - pad`.
- **Octave** `_octave` is -2..+2, ±12 semitones each. `_octave_note()` folds a note outside the
  engine's range (16..72) back an octave at a time, so every plate sounds; at the extremes two
  plates can land on the same pitch.
- **Touch** (`_on_pad_touch`), Tap up: an octave plate changes the octave and plays nothing. A note
  plate computes its note, remembers it in `_pad_notes[pad]`, sets its `_pads_holding` bit and
  calls `_trigger_note()` → `Core::note_on()` and gate out high. If the plate's previous note was
  different (octave changed), that note's pressure is zeroed first so its voice doesn't keep it.
- **Release** (`_on_pad_release`): only a touch that played a note releases one, and it releases
  the note in `_pad_notes[pad]`, so a release always ends its own note even if the octave changed
  in between. `_release_note()` → `Core::note_off()` and gate out low.
- `_pad_notes[pad]` keeps the note after release: the plate's LED and pressure fade still follow
  that note's voice.

### Pressure

Pressure on a note plate raises the feedback of the voice playing that plate's note.

1. **Hardware** (`_ScanPads`, `_PadPressure`): pressure = `((delta - start) / (full - start))^curve`,
   clamped, smoothed by 0.4 per scan. `start`, `full`, `curve` and `hover` come from the
   sensitivity level (below). Without hover, pressure is only read while the plate is touched and
   drops to 0 on release; with hover it follows the delta touched or not, so it rises as the finger
   comes down and fades as it lifts.
2. **Read** (`_process_pads_pressure`, main loop): per note plate, `pressure * kPadPressureScale`
   (1); 0 for a plate touched with Tap held, and, while Tap is held, for every plate not playing a
   note (so hovering on the way to a Tap combo adds nothing).
3. **Apply** (`_apply_pads_pressure`, audio callback), per plate:
   - `target = pressure * depth`, with `depth = 0.3 / max(1 - knob, 0.3)`, so pressure adds at most
     `kPressureFeedbackDepth` (0.3) to the feedback knob's value (Core takes the mod as a share of
     the way from the knob to full).
   - **Gentle mode**, feedback knob below `kGentleFeedbackBelow` (0.17, about 9 o'clock): the value
     rises with a 1.5 s time constant (`kGentleRiseSec`) and falls over the note's release time
     (`Core::release_sec()`, at least `kGentleFallSec` 0.5 s), for a swell. Above it, it follows
     the target at once.
   - Only changes are sent, as `Core::set_note_feedback_mod_norm(_pad_notes[pad], value)`, so an
     idle plate doesn't override MIDI aftertouch.

### Sensitivity

`kPadSensitivity` holds one `Hardware::PadResponse { start, full, curve, hover }` per level,
set at `init` (mid) and cycled with Tap + plate 5 via `Hardware::SetPadsResponse()`. Bring-up
deltas for reference: idle 0, a whole finger 96–155, touch from 12 (`kPadTouchThreshold`).

| Level | start | full | curve | hover | Feel |
|---|---|---|---|---|---|
| low | 12 | 110 | 1.5 | no | starts at the touch, needs a firm press for full |
| mid | 8 | 80 | 1 | no | linear, full with a normal finger |
| high | 4 | 45 | 0.6 | yes | rises with the finger still above the plate, full at a light touch |

Velocity (`_PadStrikeVelocity`, not used by the UI yet) uses the same `start` and `full`.

The MPR121 falling-baseline filter (NCLF 32, FDLF 8) is about 4× slower than before, so a slowly
approaching or hovering finger isn't absorbed into the baseline before hover can use it.

## Tap button (SW2)

- **Press**: `Core::tap()` (tap tempo, on the press edge).
- **Held**: shifts the pump and reverb knobs (above), and turns plates into functions:

| Tap + plate | Pad | Action |
|---|---|---|
| 2 | `kTapPadDrone` (1) | drone mode on/off |
| 4 | `kTapPadAutoPump` (3) | auto pump on/off (`Core::toggle_auto_pump`) |
| 5 | `kTapPadSensitivity` (4) | next pad sensitivity |
| 6 (lowest note) | `kTapPadDucking` (5) | input ducking on/off (`Core::toggle_input_ducking`) |

A plate touched while Tap is held is marked in `_pads_tap_touch` until it's lifted: it plays no
note and adds no pressure, even if Tap is let go first. Octave plates and other plates do nothing
with Tap held. The LEDs show drone, sensitivity and ducking state while Tap is held ([leds.md](leds.md)).

## Drone mode

`_set_drone_mode(on)` calls `Core::set_droning(on)`; for "on" it then calls `Core::note_on()` and
`Core::note_off()` directly with the lowest note at the current octave (`_octave_note(kScale[0])`),
and stores it in `_pad_notes[5]`, so plate 6's LED and pressure fade follow the drone. The release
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
| Channel pressure | global feedback mod: `Core::set_feedback_mod_norm(value²)`, all voices, up to full feedback |
| CC 3 | `Core::pump()` on every message, whatever the value |
| Timing clock | detected (`process()` returns true) but not used; the clock is internal only |

## Gotchas

- **Gate out follows the last event**, not the number of held notes: releasing one of two held
  plates sets it low.
- **`_is_tap_pushed` and `_val_init` aren't initialised** in the constructor; they're false only
  because `CoreUI` lives in a static `AppImpl`.
- `Settings` is passed in and read in `AppImpl::init()`, but the UI doesn't use it yet.
- The MIDI handlers are marked "placeholder" in the code: MIDI notes bypass the scale and octave.
