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
| `CTRL_BODY` | `set_body_norm`, with Tap held too | 1 s |
| `CTRL_FDBACK` | `set_feedback_norm` | 0.05 s |
| `CTRL_HIGH_PASS`, `CTRL_LOW_PASS` | `set_hpf_norm`, `set_lpf_norm` | 0.05 s |
| `CTRL_DLY_SEND`, `CTRL_DLY_REPS` | `set_echo_send_norm`, `set_echo_fb_norm` | 0.05 s |
| `CTRL_DLY_SPEED` | `set_echo_speed_norm`; clock divisions with Tap held (below) | 0.1 s |
| `CTRL_FADER` | `set_decay_norm` | 0.05 s |
| `CTRL_INPUT` | `set_input_level_norm`; input ducking with Tap held (below) | 0.05 s |
| `CTRL_OUTPUT` | `set_output_level_norm` | 0.05 s |
| `CTRL_VERB_SEND` | see Tap-shifted knobs | |
| `CTRL_PUMP` | see Tap-shifted knobs | |

The engine and Core apply their own mappings and smoothing on top; see the core specs.

### Tap-shifted knobs

Three knobs do a second job while Tap is held. Each job is an `MValue` with **pick-up**: after
switching, a value only follows the knob once the knob comes within 0.02 of it, so switching
doesn't jump the other parameter.

| Knob | Tap up | Tap held |
|---|---|---|
| `CTRL_PUMP` | pump amount → `Core::set_pump_amnt_norm` | pump length → `Core::set_pump_duration_norm` |
| `CTRL_VERB_SEND` | reverb send → the `CTRL_VERB_SEND` `SmoothValue` → `Core::set_reverb_send_norm` | reverb decay: feedback `0.85 + 0.06 * value` (`kReverbFeedbackMin`..`kReverbFeedbackMax`) → `Core::set_reverb_feedback` |
| `CTRL_INPUT` | input level (`_input_level`) → the `CTRL_INPUT` `SmoothValue` → `Core::set_input_level_norm` | input ducking: off / on by the knob's half (below) |

**Off / on by the knob's half** (`_knob_choice_moved`). Input ducking is a switch, so with Tap
held a move of the input knob picks off in the lower half and on in the upper
half, at once, without pick-up. Around the middle there's `kKnobChoiceHysteresis` (0.03): it goes
on above 0.53 and off below 0.47, and in between stays as it was, so a knob resting at the middle
doesn't flicker. While the knob moves, and for `kKnobChoiceShowMs` (0.5 s) after its last move,
the plate LEDs show the state: the left three plates (6–4) lit for off, the right three (1–3) for
on ([leds.md](leds.md#status-leds)). The input level picks up again once
the knob passes its value, as for the pump and reverb knobs (whose values show on the ring while
they move, see [leds.md](leds.md#knob-values-on-the-ring)); its start value (and the body knob's, which has no Tap job) is read
100 ms after `init()`. Power-up states come from the settings (input ducking factory off, [../settings.md](../settings.md)).

**Tune snapping.** The tune knob has no second job, no `MValue`: with Tap held, each knob move sets
the tune to the nearest white note (`_snap_tune_norm`, `kTuneWhiteNotes`): -12 -10 -8 -7 -5 -3 -1
0 2 4 5 7 9 11 12 semitones, tune 0 being C, so C D E F G A H C up and H A G F E D C down. Zones
are by nearest semitone, so each is 1.5 to 2 semitones of knob travel. The step skips the 0.2 s
`SmoothValue` glide (`reset()` then `set()`); the engine's 20 ms tune smoothing keeps it from
clicking. Letting go of Tap changes nothing until the knob moves; then it follows the knob
continuously again from wherever the snapped note was.

**Echo divisions.** With Tap held, a speed knob move picks a clock division for the echo time
from the knob's zone (sixths of its travel, low to high): 1/16, 1/8, dotted 1/8, 1/4, dotted
1/4, 1/2 (`kEchoDivisions`, in bars of 4 quarters). Time = division × 4 × 60 / `Core::tempo_bpm()`,
held within the echo's range (`Core::kMinEchoDelaySec` 0.05 s .. `kMaxEchoDelaySec` 1 s). The top
two fit only from 90 BPM (dotted 1/4) and 120 BPM (1/2); below that they're held at 1 s. 1/16
never reaches the bottom (it would take 300 BPM; the tempo tops out at 250).

The division crossfades in: the move turns on `Core::set_echo_speed_jumps(true)`, and
`_apply_echo_division` writes the inverse of `set_echo_speed_norm` into the speed knob's
`SmoothValue` with `reset()` then `set()`, skipping its 0.1 s glide, so Core gets the new time in
one step and the echo crossfades to it over 30 ms instead of gliding
([../core/core.md](../core/core.md#signal-path)). A glide swept the read head across the buffer, a
pitch-shifted squeal the feedback then repeated. The division stays after Tap is let go and
follows the tempo: the main loop re-applies it whenever the tempo changes (`_echo_division_bpm`),
also crossfading. The next knob move without Tap ends it (`kNoEchoDivision`), turns jumps off, and
the knob sets the time directly again, gliding over 0.5 s from the division's time to its position
(no pick-up). The plate LEDs show the division
from the first knob move with Tap held until Tap is let go ([leds.md](leds.md#status-leds)).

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

- **Scale** `_scales[_scale]`, low to high from plate 6 to plate 1 (left to right).
  `_pad_note_index(pad) = 5 - pad`. The 1–3 scales (`_scale_count`) and the power-up one come from
  the settings ([../settings.md](../settings.md)); factory (`Settings::kFactoryScales`):

  | Slot | Scale | Notes |
  |---|---|---|
  | 0 | C minor pentatonic (power-up) | 24, 27, 29, 31, 34, 36 |
  | 1 | C kumoi | 24, 26, 27, 31, 33, 36 |
  | 2 | C dominant pentatonic | 24, 26, 28, 31, 34, 36 |

  Tap + plate 3 picks the next defined one (nothing with one scale). Notes already sounding
  aren't changed; a plate's release still ends the note it started. Saved settings apply at once
  (`apply_settings`, [../settings.md](../settings.md#how-settings-apply)).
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
     cut and the decay fader still shapes the tail. On release nothing is sent, so the note keeps
     what it had. An earlier version sent the peak on release, and the feedback jumped up as the
     finger lifted.
   - **Drone mode**: Core ignores pressure for the drone voice. The last note let go fades from
     its scale to the knob over 3 s, and the next plate played takes that voice at the knob;
     only notes held on top of it respond to pressure (see
     [../core/core.md#drone-mode](../core/core.md#drone-mode)).
   - Only changes are sent, as `Core::set_note_feedback_scale(_pad_notes[pad], value)`.

### Pressure sensitivity

The plates' sensitivity is fixed; the level sets how much pressure moves the feedback:
`kPressureSensitivity = { 0.6, 1, 2 }` (low, mid, high), index `_pad_sensitivity`, at power-up
the settings' default (factory mid), cycled with Tap + plate 5. A full press gives 0.6 / 1 / 2 times the knob, capped at the
knob: on low a full press reaches 60% of the knob, on mid exactly the knob, on high the knob
from half press. `_set_pad_sensitivity()` also passes the level to
`Core::set_aftertouch_sensitivity`, so MIDI aftertouch (channel and poly) is scaled the same way:
its lift is `min(value² × sensitivity, 1)`, so on low a full press lifts the feedback 60% of the way
to full, and on high all the way from about 71% pressure. It applies at once, to notes already
lifted too.

## Tap button (SW2)

- **Press**: `Core::tap()` (tap tempo, on the press edge), every press, short or held. On the
  internal clock it also restarts the clock, so the press is a downbeat: the blink and auto pump
  follow the taps ([../core/core.md](../core/core.md#pump-and-clock)).
- **Taps in a row**: from the 3rd (`kTapsToBlink`), the heart LED blinks the clock, as with Tap
  held ([leds.md](leds.md#heartbeat-behind-the-logo)), until no tap comes for 3 s. A press counts
  in the row when it's shorter than `kShiftHoldMs` and comes less than
  `Tempo::kMaxTapIntervalMs` (3 s, one beat at the lowest tempo, 20 BPM) after the one before; a
  hold starts the count over. `_is_tapping()`.
- **Held** for `kShiftHoldMs` (0.5 s) it's **shift** (`_is_tap_pushed`); before that, knobs and
  plates do their usual jobs, so a plate touched within 0.5 s of pressing Tap plays its note.
  Shift shifts the pump and reverb knobs, switches input ducking with the input knob, sets the echo speed in clock divisions, snaps the tune knob to white notes
  (above), and turns plates into functions:

| Tap + plate | Pad | Action |
|---|---|---|
| 1 (highest note) | `kTapPadBodyTracking` (0) | body tracking on/off (`Core::set_body_tracking`) |
| 2 | `kTapPadDrone` (1) | drone mode on/off |
| 3 | `kTapPadScale` (2) | next scale slot, of the defined ones |
| 4 | `kTapPadAutoPump` (3) | auto pump on/off (`Core::toggle_auto_pump`) |
| 5 | `kTapPadSensitivity` (4) | next pressure sensitivity (low → mid → high) |
| 6 (lowest note) | `kTapPadMode` (5) | next mode, back to the first after the last (`_next_mode`); nothing with one mode. Loads the mode's scales, scale, sensitivity, body tracking and ducking ([../settings.md](../settings.md)) |

A plate touched while Tap is held is marked in `_pads_tap_touch` until it's lifted: it plays no
note and adds no pressure, even if Tap is let go first. The octave plates do nothing
with Tap held. The LEDs show body tracking, drone, scale, auto pump, pressure sensitivity and
mode while Tap is held ([leds.md](leds.md)).

**Plate 1 at power-on** (auto-sleep flip, 18 Nov 2026): a finger already on plate 1 when Audrey
starts is calibrated into the touch chip, so it plays nothing. Letting go flips auto-sleep
(`AppImpl::servicePlateCheck`, `rest::PlateCheck`), and the chip is calibrated again
(`Hardware::RecalibratePads`), so plate 1 plays at once. If plate 1 is pressed harder at the end of
the start-up beats than at switch-on, the chip is calibrated again then, before the audio starts,
so that press plays no note either. Tap at power-on is the bootloader's (update mode); the app
never starts with a held Tap.

## Drone mode

`_set_drone_mode(on)` calls `Core::set_droning(on)`; for "on" it then calls `Core::note_on()` and
`Core::note_off()` directly with the lowest note at the current octave (`_octave_note(_scales[_scale][0])`),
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
builds (a `DEBUG` build uses USB for the log) and outside USB transfer mode.
Nothing is sent on the MIDI OUT jack, and its pin is left undriven (why: the known issues in
[the integrated board's README](../../src/hw/integrated/README.md)).

**Channel**: from the settings, 0 (all, factory) or 1–16. Channel messages on another channel are
dropped; real-time and system common messages always pass (`_is_processable`).

| Message | Action |
|---|---|
| Note on | `_trigger_note(note)`: Core note-on (clamped to 16..72, not folded, no octave), gate out high. Velocity is ignored. |
| Note off | `_release_note(note)` |
| Poly aftertouch | `Core::set_note_aftertouch(note, value²)`, scaled by the pressure sensitivity in Core: as channel pressure, for the voice playing the note only (note clamped to 16..72 as note-ons are, so it matches); the voice takes the larger of the two. 0 until the first message for the note, and back to 0 when the voice takes another note |
| Pitch bend | `Core::set_pitch_bend_semi(amount × range)`, all voices, on top of the tune. Amount is the wheel's -8192..8191 over 8192 down and 8191 up, so both ends are exactly the range; the range is the settings' pitch bend range (0–12, factory 2; 0 ignores the wheel). The wheel's last value is kept (`_pitch_bend`), so a save that changes the range re-applies it. With tune and bend the pitch can move up to ±24 semitones; the engine holds it within 16..72 |
| Channel pressure | `Core::set_aftertouch(value²)`, all voices: feedback = base + min(value² × sensitivity, 1) × (1 − base) ([pressure sensitivity](#pressure-sensitivity)), base = knob × pad pressure scale. 0 (no change) until the first message, so the 0 a keyboard sends as a key eases off leaves the notes at the knob |
| Control change | see [Control changes](#control-changes) |
| Timing clock | with clock sync on (settings, factory on): Core follows it (`set_external_clock(true)`), back to the internal clock 150 ms after the last one ([../settings.md](../settings.md#how-settings-apply)). Off: ignored |
| SysEx, USB only | the enter request of USB transfer mode ([../settings.md](../settings.md#usb-transfer)); everything else goes to the manual link, below |

### Control changes

`CoreMIDI` passes CCs to `CoreUI::_on_midi_cc` with the raw value (0..127), in `tick()`.
libDaisy parses CC 120–127 as `ChannelMode` events; `CoreMIDI` passes those on as CCs too, by the
number in `data[0]`. Not by `cm_type`: libDaisy keeps `ChannelMode` as the running status, so a
CC sent with running status after CC 120 or 123 arrives as `ChannelMode` with a stale `cm_type`
(and a CC 120–127 sent with running status after another CC arrives as `ControlChange`). CC 3
(pump) and channel pressure act there at once; every other CC goes into a single-producer,
single-consumer queue (`_midi_ccs`, 64 entries, a CC finding it full is dropped) that
`_process_midi_ccs()` empties in the main loop, where the knobs, plates and settings are handled.
The numbers are `CoreMIDI::CC`.

Kinds of value:

- **Knob**: 0..127 → 0..1, into the same place a knob move goes. Plain knobs: their `SmoothValue`,
  so the CC glides like the knob; whichever moved last wins. Knobs with an `MValue` (body, input
  level, pump amount and length, reverb send and decay): `MValue::set()`, so the knob then picks
  up from the CC's value instead of jumping.
- **Switch**: 0..63 off, 64..127 on. It sets the state, so a repeated message changes nothing
  (the Tap + plate combos toggle).
- **Choice**: N equal zones, `min(value × N / 128, N − 1)`: for 3, 0–42, 43–85, 86–127.
- **Trigger**: any value.

Nothing is saved; like the Tap combos, a mode switch or a save from the web page brings back the
mode's values (a page save only for values it changed, as in [../settings.md](../settings.md#how-settings-apply)).

| CC | Function | Kind | Does |
|---|---|---|---|
| 3 | Pump | trigger | `Core::pump()`, in `tick()` |
| 7 | Output level | knob | `CTRL_OUTPUT` |
| 12 | Echo repeats | knob | `CTRL_DLY_REPS` |
| 13 | Echo speed | knob | as the knob without Tap: ends a division, jumps off, glides |
| 14 | Echo division | choice of 6 | as Tap + speed knob: 1/16, 1/8, 1/8·, 1/4, 1/4·, 1/2, crossfades, follows the tempo; no plate LEDs |
| 20 | Tune | knob | `CTRL_FREQ`, ±12 semitones |
| 21 | Tune in semitones | | `round((value − 64) × 12 / 63)`, clamped to ±12, so 64 is 0 and each semitone about 5 values; chromatic (the Tap snap is white notes only); a step at once, as the snapped knob |
| 22 | Input level | knob | `_input_level` |
| 23 | Input ducking | switch | `Core::set_input_ducking` |
| 24 | Pump amount | knob | `_pump_amnt` |
| 25 | Pump length | knob | `_pump_length` (Tap + pump knob) |
| 26 | Pump interval | choice of 3 | 1/4, 1/2, 1 bar, low to high (the reverse of the settings' pump size index): the mode's pump size, live (`_set_pump_interval`) |
| 70 | Body | knob | `_body` |
| 71 | Feedback | knob | `CTRL_FDBACK`, the top that pressure and aftertouch scale under |
| 72 | Decay | knob | `CTRL_FADER` |
| 74 | Low pass | knob | `CTRL_LOW_PASS` |
| 81 | High pass | knob | `CTRL_HIGH_PASS` |
| 85 | Body tracking | switch | `Core::set_body_tracking` |
| 86 | Drone | switch | `_set_drone_mode` when it differs |
| 87 | Auto pump | switch | `Core::toggle_auto_pump` when it differs |
| 88 | Mode | choice of 3 | `_set_mode`, as Tap + plate 6; a mode that isn't defined picks the last one |
| 90 | Reverb decay | knob | `_verb_decay` (Tap + reverb knob), feedback 0.85..0.91 |
| 91 | Reverb send | knob | `_verb_send` |
| 92 | Echo send | knob | `CTRL_DLY_SEND` |
| 120 | All Sound Off | trigger | drone off (`Core::reset()`: every voice over the 0.3 s quick release), gate out low. The echo tail fades on its own |
| 123 | All Notes Off | trigger | `Core::all_notes_off()`: held notes release with the decay; in drone mode the drone keeps sounding ([../core/core.md](../core/core.md#gotchas)). Gate out low |

120 and 123 also clear `_pads_holding`: a plate still touched gets no more pressure and releases
nothing when lifted. Sensitivity, scale slot, octave and tap tempo have no CC; the MIDI channel and
clock sync stay on the web page.

### Manual link

The interactive manual (synthux.academy/audrey/manual, Chrome or Edge) talks to Audrey over USB
MIDI with SysEx: it shows the firmware version, follows the knobs, plates and settings on its
drawing, and can ask for update mode. `ManualLink` (`src/ui/manual.link.h`), at tick rate.
It shares USB SysEx with USB transfer mode: `CoreMIDI` keeps transfer's enter request and hands
every other SysEx to the link, which answers only its own messages and the identity request.
Outgoing SysEx needs the libDaisy fix that keeps F7 in the last USB packet (the patch sent on
20 Nov 2026); without it the replies end one packet early on some hosts.

- **Framing**: `F0 7D 'S' 'X' 01 <command> <data> F7`. 0x7D is MIDI's non-commercial ID, a
  placeholder until Synthux registers one (change `kMfr` here and in the manual together); 01 is
  Audrey III. Protocol 1.
- **Identity**: MIDI's standard identity request `F0 7E <any> 06 01 F7` gets
  `F0 7E 7F 06 02 7D 01 00 03 00 <major> <minor> <patch> 00 F7` (family 1 Synthux instruments,
  member 3 Audrey III), from `kVersion` in `src/config.h` (as numbers, `src/version.h`). Firmware without the link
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
| 32 | Tap down (the button itself; the manual shows ⇧ after `kShiftHoldMs`) | 0 or 1 |
| 33 | back button held | 0 or 1 |
| 40 | scale slot | 0..2 (`_scale`: whichever scale the settings put in that slot) |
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

**Setting:** on as delivered. To flip it, hold plate 1 (the right-most plate) while switching on and
let go after the two start-up beats: the logo then beats twice in the new colour (see "Plate 1 at
power-on" above). Only a let-go within 10 s of switching on counts, from a finger that was there
when the chip calibrated; a touch while playing comes back to where it started and never flips it.
The start-up heartbeat shows the setting at every power-up: red = on, blue = off
([leds.md](leds.md#heartbeat-behind-the-logo)). Stored in flash bank 2 (`rest_setting.cpp`).

**Debug log** (`DEBUG=1`): `auto-sleep: on|off ...` at start-up, `rest: falling asleep (idle N s,
last activity: ...)`, `rest: enter (idle N s, last activity: ...)` and `rest: wake (source)`, with
", was falling asleep" when it hadn't reached rest yet. The plate check prints plate 1's rise every
100 ms for its first 10 s (`plate check N ms: plate 1 X, others' median Y`, counts of the chip's
0-1023 reading) and then one result line (the start levels, a recalibration if any, then FLIPPED or
no flip). Lines from before a terminal reads the port can be dropped.

## Gotchas

- **Gate out follows the last event**, not the number of held notes: releasing one of two held
  plates sets it low.
- **`_is_tap_pushed` and `_val_init` aren't initialised** in the constructor; they're false only
  because `CoreUI` lives in a static `AppImpl`.
- The MIDI note handlers are marked "placeholder" in the code: MIDI notes bypass the scale and octave.
- MIDI notes act in `tick()` while the plates, CC 120 and CC 123 act in the main loop; both call
  `Core::note_on/off` with no locking, as the threads table says.
- **`MValue::value()` clears `apply()`.** Anything that only reads a Tap pick-up value (the manual
  link) must use `peek()`, or the change it read never reaches the core.
