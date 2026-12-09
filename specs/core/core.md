# Core (voices, mix and effects)

`synthux::audrey::Core` in [src/core/core.h](../../src/core/core.h) and
[src/core/core.cpp](../../src/core/core.cpp). Core owns the three voices ([engine.md](engine.md)),
decides which voice plays which note, and runs everything between the audio input and the output.
It knows nothing about knobs, plates or LEDs: the UI calls its setters and reads its taps (see
[../ui/](../ui/)).

## Rates and threads

| Entry point | Called from | Rate |
|---|---|---|
| `process(in, out, size)` | audio callback (`AppImpl::ProcessAudio`) | 128-sample blocks at 48 kHz |
| `tick()` | TIM5 interrupt via `CoreUI::tick()` | the clock's 2 ms update interval |
| `note_on/off`, `set_*`, `pump()`, `tap()`, `reset()` | main loop (UI, MIDI), or the audio callback for smoothed knobs and pad pressure | any time |

As in the engine, setters write plain values without locks. The dispatcher's state is changed
from the main loop and read from the audio callback; keep its operations short.

Before each block, `process()` calls `apply_params()` on every engine; then it runs the
per-sample path below. `_output_brightness` is computed once per block, after the loop.

## Signal path

```
in L/R --> mono to R --> noise gate --> x input level --+--> voice 0 --+
                                                        +--> voice 1 --+--> sum (unity) --+--> output_level() tap
                                                        +--> voice 2 --+                   |
                                                                                           v
                                                                                         x 1/3
                                                                                           |
                                                         echo (send = knob^2, wet/dry 50/50)
                                                                                           |
                                                                               SoftClip(x 1.33)
                                                                                           |
                                                                pump (duck) x output level --> out L/R
```

Per sample, in `Core::process()`:

1. **Input noise gate.** A peak follower on `max(|L|, |R|)` (attack 1 ms, release 50 ms). Opens
   at -54 dBFS (`kGateOpenLevel` 0.002), closes after a 100 ms hold below -60 dBFS
   (`kGateCloseLevel` 0.001). The gain fades in over 2 ms and out over 80 ms. It exists so the
   codec's hiss (about -81 dBFS) doesn't feed the voices when nothing is plugged in.
   **Mono input.** Peak followers on L and R alone (same 1 ms / 50 ms). Once L is at or above
   the open level while R stays below the close level for 250 ms (`kMonoHoldTime`), the input
   counts as mono and R takes L's signal; as soon as R reaches the open level it's stereo again.
   With nothing on either side the state is kept, so pauses don't flip it. R crossfades between
   its own signal and L over 20 ms (`kMonoFade`). Only L to R: a cable in R alone stays on R. A
   stereo source that leaves R silent for 250 ms (hard-panned) also goes mono until R plays.
2. **Input level.** `fmap(norm, 0, 4, EXP)`, so the knob goes from silence to +12 dB.
3. **Voices.** Each engine gets the same stereo input. Outputs are summed at unity for the taps,
   then scaled by `kVoiceGain` (1/3) for the bus, so three voices don't overrun it. A per-voice
   peak follower (10 ms up, 150 ms down) feeds `note_level()`.
4. **Taps.** `output_level()` follows the unity sum (before the 1/3) before echo, pump and output level (80 ms up, 350 ms
   down). Brightness is measured on the summed `post_distortion()` of the voices: a one-pole split
   at 1 kHz, `hf_env / total_env`, 0 below 0.004. See [Taps](#taps).
5. **Echo.** Stereo `EchoDelay` (tape-style, band-passed at 800 Hz, its input and its feedback
   both soft-clipped), up to 1 s (`kMaxEchoDelaySec`), 16-bit in internal RAM. A new delay time
   either glides (one-pole, 0.5 s), sweeping the read head like tape, or with
   `set_echo_speed_jumps` on, jumps: `EchoDelay::JumpDelayTime` reads the old and new positions at
   once and crossfades linearly over 30 ms, before the band-pass, so the wet out and the feedback
   both get the crossfade and there's no sweep. A jump asked for during a crossfade waits for it
   to end; only the latest counts. On the host (500 Hz tone, feedback 0.7, 0.25 → 0.375 s), the
   residual a 500 Hz fit can't explain was −21 dB with a jump, −21.4 dB with no change, and
   −6.8 dB with a 20 ms glide. Send = `norm²`. Its output is full-wet and blended
   `0.5 * (dry + wet)`, so the dry signal is always at half level, echo or not.
6. **Pump** (`Duck`), multiplied in after the echo. See [Pump](#pump-and-clock).
7. **Output.** `SoftClip(mix * kMixGain) * pump * output_level`, with `kMixGain` 1.33 and output
   level = `norm²`. `SoftClip` is close to linear up to about ±1 and holds at ±1 from ±3, so the
   output never passes full scale. Measured on the host at full output level: one voice dry peaks
   about -10.7 dBFS, three voices dry about -2 dBFS. With the reverb send up, the soft clip on the
   reverb's wet inside each voice keeps its peaks down: three voices at send 0.82 / feedback 0.91
   spend about 1% of samples in the output clip zone (20% without it).

`_swap_pump` would move the pump before the echo, so the echoes aren't ducked. Nothing calls
`swap_pump()` at the moment.

## Voice allocation

`Dispatcher<3>` in [src/core/dispatcher.h](../../src/core/dispatcher.h) maps notes to voice
indices; Core maps index *i* to engine *i*.

**Choosing a voice for `note_on(note)`**, first match wins:

1. Drone mode with a stashed voice (see below): that voice.
2. A voice whose last note is the same note, sounding or not.
3. A free (not active) voice, oldest first.
4. Otherwise the oldest voice is **stolen** (the dispatcher passes `steal = true`; Core ignores it).

The chosen voice moves to the back of the queue. `note_count()` counts sounding voices, not
note-ons. `note(i)` keeps a voice's last note after its release, until the voice is reused; Core
uses it to find "the voice(s) that last played this note" for pressure and the LED taps.

**`note_off(note)`** releases the first active voice with that note, and calls the engine's gate
off, except in drone mode when it was the last note (below).

**On a note-on Core's callback** ([core.cpp](../../src/core/core.cpp), `set_on_note_on`):

1. `set_glide_sec(kGlideSec)` if the voice is still sounding (gate open, as for a stolen voice or
   the drone voice, or released and still in its envelope release), else `set_glide_sec(0)` for
   the quick defaults. `kGlideSec` is 1 s. A voice is never
   silenced on a note change; it glides pitch, feedback and body (see
   [engine.md#glide](engine.md#glide)).
2. `set_pitch_key(note)`.
3. If the voice's previous note was different, its per-voice scale is reset to 1 (the knob),
   except for the drone voice (below), which keeps its scale (1, or still fading there).
4. Gate on.

A stolen voice that was the drone voice stops being it. A note-off on the drone voice (its plate
let go while other notes are held) also ends it: the voice releases as usual.

## Drone mode

`set_droning(on)` sets the dispatcher's stashing, switches diverse timbre with it, and on
"off" calls `reset()`. `is_droning()` reads it back.

- When the last held note is released in drone mode, its voice is **stashed** instead of released:
  no gate off, it keeps sounding.
- The next note-on takes the stashed voice first. Its gate is open, so it glides to the new note.
- **The drone voice and feedback**: the stash fires the dispatcher's `on_stash` callback, and Core
  remembers the voice as `_drone_vox`. From then on its pressure scale moves linearly to 1 (the
  knob) over `kDroneFadeSec` (3 s), one step per audio callback (`_fade_drone_to_knob()`), whether
  the knob moves or not. `set_note_feedback_scale()` skips it, so plate pressure doesn't reach it,
  and it stays the drone voice while it plays the next notes (it takes the stash), at the knob.
  Notes held on top of it get other voices and respond to pressure as usual; the last of them let
  go becomes the drone voice and fades from its pressure to the knob. Without this, the drone kept
  the scale of the last plate let go, often near 0 after a light touch or a slow lift, and as
  feedback is knob × scale the drone died out and the knob couldn't bring it back.
- `reset()` releases all notes, clears the drone voice and closes every gate with the engine's
  fixed 0.3 s quick release.
- The UI starts the drone at power-up by playing and releasing the lowest scale note (see
  [../ui/controls.md](../ui/controls.md)).

## Diverse timbre

On with drone mode, so the three voices differ:

| Voice | Body | Feedback |
|---|---|---|
| 0 | `body` | `fb` |
| 1 | `wrap01(body + 0.25)` | `max(fb - 0.0625, min(fb, 0.25))` |
| 2 | `wrap01(body + 0.5)` | `max(fb - 0.125, min(fb, 0.25))` |

Body here is already squared (`set_body_norm` stores `norm²`). Because body belongs to the voice,
the drone sounds different depending on which voice ends up carrying it.

The feedback shift stops at `kDiverseFeedbackFloor` (0.25), or at the voice's own feedback if that
is lower: the loop only sustains from about 0.2. Without the floor, at a knob of 0.2 voice 2 got
0.075 and its notes stayed silent, then came back once the knob passed about 0.35. Below 0.25 the
three voices share one feedback; the spread starts above it.

## Feedback per voice

```
base_i = clamp(knob * scale of voice i, 0, 1)
at_i   = min(max(channel aftertouch, poly aftertouch of voice i) * sensitivity, 1)
fb_i   = base_i + at_i * (1 - base_i)    then minus the diverse-timbre shift
```

Without aftertouch the knob is the most feedback a voice gets; the voice's scale (1 at start) takes it
down from there. Aftertouch (0 at start) lifts the voice from there towards 1: channel aftertouch
every voice, poly aftertouch only the voice playing its note, and each voice takes the larger.
Each voice's release curve is set from its own `fb_i` (after the shift), not the knob. Set from the
knob, a note released at a low pressed feedback got the knob's steep curve without the loop gain
to ring through it. Measured on the host (voice feedback 0.3, decay 6 s, pitch 40, 3 s hold), it
fell 40 dB in 0.6 s with the knob's curve; with its own feedback and the convex low end
([engine.md](engine.md#envelope)) it takes 6.4 s.

- `set_feedback_norm(knob)`: the knob, all voices.
- `set_aftertouch(a)`: MIDI channel pressure, all voices, added on top as above; 0 is no change.
  It was a global multiplier before: the keyboard's last pressure, 0 once a key eased off, stayed
  and silenced every note (MIDI, plates, drone) until the next message.
- `set_aftertouch_sensitivity(s)`: the plates' pressure sensitivity (0.6, 1, 2), set by the UI with
  the level; 1 at start. The aftertouch values are stored as received and the sensitivity is
  applied when the feedback is worked out, so a new level applies at once, to notes already
  lifted too.
- `set_note_aftertouch(note, a)`: MIDI poly aftertouch, the voice(s) whose last note is `note`,
  the drone voice too (as channel aftertouch). Only changes are applied. A voice's poly
  aftertouch goes back to 0 when it takes another note; a released note keeps it.
- `set_note_feedback_scale(note, s)`: pad pressure, applied to the voice(s) whose last note is
  `note`. Only changes are applied.
- A voice's scale goes back to 1 (the knob) when it takes another note. A released note, the
  stashed drone voice too, keeps the scale it had.
- `feedback_norm()` returns the largest `fb_i` (before the shift); the LEDs use it.

## Other parameters

| Setter | Effect |
|---|---|
| `set_decay_norm(n)` | release time `0.01 .. 6 s` (linear), all voices |
| `set_tune_norm(n)` | ±12 semitones, all voices |
| `set_pitch_bend_semi(s)` | MIDI pitch bend in semitones, all voices, on top of the tune (the UI applies the range) |
| `set_body_norm(n)` | `norm²`, then per voice as above |
| `set_hpf_norm`, `set_lpf_norm` | passed to all voices |
| `set_reverb_send_norm`, `set_reverb_feedback` | passed to all voices (reverb is inside each voice's loop) |
| `set_input_ducking(on)`, `is_input_ducking()` | input ducking of the feedback gain, all voices alike, on at start ([engine.md](engine.md#input-ducking)) |
| `set_body_tracking(on)`, `is_body_tracking()` | body follows each voice's note period, all voices alike, on at start ([engine.md](engine.md#body-tracking)) |
| `set_echo_send_norm(n)` | send `n²` |
| `set_echo_fb_norm(n)` | echo feedback `n * kMaxEchoFeedback` (0.95, so old repeats fade instead of piling up at the clip); not smoothed in the echo |
| `set_echo_speed_norm(n)` | delay time `0.05 .. 1 s` (`kMinEchoDelaySec` .. `kMaxEchoDelaySec`) over `n²`; the echo glides with a 0.5 s lag (`kEchoSpeedLagSec`) |
| `set_echo_speed_jumps(on)` | on: a new speed crossfades to its time over 30 ms (`kEchoJumpFadeSec`) instead of gliding; the UI turns it on for clock divisions |
| `set_input_level_norm`, `set_output_level_norm` | see the signal path |
| `set_pump_amnt_norm`, `set_pump_duration_norm`, `set_pump_quarters`, `toggle_auto_pump()` | see below |
| `set_pitch_key(key)` | sets every voice's pitch directly; not used by the UI |

## Pump and clock

**Duck** ([src/core/duck.h](../../src/core/duck.h)): on `trigger()` the gain falls along a parabola
over 10 ms, then rises along a parabola over the rest of the pump time; the result is smoothed over
3 ms. Output is `1 - (1 - shape) * amount`. Amount maps the knob logarithmically to -50..0 dB.
Retriggering during the rise starts the fall from the current level.

**Clock.** `SynClock` (48 ppqn out, 24 ppqn MIDI clock in) is advanced by `tick(pulses)`, which
`CoreUI::tick` calls from the 2 ms TIM5 interrupt with the number of MIDI clock pulses since the
last call: each pulse is a `tick(true)`, then one `tick(false)` for the interval. The clock is only
touched from that interrupt (`SynClock` isn't thread-safe). With clock sync on, the first pulse
switches to the external clock and 150 ms without one switches back. Each switch restarts the
clock and the divider: the first tick (internal) or pulse (external) is the downbeat, so the
quarters line up with it. While the external clock is followed, a MIDI Start (FA) restarts them too (`handle_start()`), so
the pulse after it, the master's first beat, is the downbeat and the pump lands on the master's
beats. A Start before the first pulse needs nothing: the switch to external restarts the clock.
Pulses before a Start in the same 2 ms are dropped. Stop and Continue are ignored: the pump follows
the pulses. `Divider(48, Every::_4th)` fires every quarter note; with auto pump on
(the default) every `set_pump_quarters()` quarters (4, 2 or 1: the mode's pump size, 1 bar by
default) triggers the duck, counted from the downbeat (`_pump_count`, reset with the divider), and
the pump time is capped at that many quarters of the clock's tempo (tracked from the pulses when
external). Tempo
comes from `Tempo` (default 120 BPM, 20..250): `tap()` averages the last up to four intervals and
starts over after a gap longer than 3 s (`Tempo::kMaxTapIntervalMs`). On the internal clock each
`tap()` is also a downbeat: it sets `_restart_on_tick`, and the next `tick()` (the clock is the
interrupt's) restarts the clock and the divider, so the quarters and auto pump land on the taps.
While a MIDI clock is followed, taps don't restart it.

**Pump time** = `map(duration_norm, 0.02..0.98 → 0.1..5 s)`, capped at the pump interval (1, 2 or 4
quarters) while auto pump is on. `pump()` triggers the duck by hand; the UI calls it on a rising gate input and on MIDI.
`pump_gain()` returns the current duck gain.

## Taps

What the UI reads, all lock-free:

| Tap | Meaning |
|---|---|
| `envelope()` | largest engine envelope |
| `note_envelope(note)`, `note_level(note)` | envelope / output level of the voice(s) that last played the note |
| `output_level()` | how hard the loops are driving, before echo, pump and output level |
| `output_brightness()` | share of energy above 1 kHz, post-overdrive and pre-filter; separates "harsh" from "loud" |
| `feedback_norm()` | feedback in use, knob scaled by pressure |
| `pump_gain()` | current duck gain |
| `tempo_bpm()` | clock tempo; the UI's echo divisions follow it |
| `quarters()`, `external_clock()` | quarter notes the clock has played (wraps, counted in the TIM5 interrupt), and whether a MIDI clock is followed |
| `active_notes_count()`, `is_droning()` | dispatcher state |

## Memory

Nothing uses SDRAM. All delay storage is in static buffers in internal RAM, declared at the top of
`core.cpp` and passed to the engines and the echo in `init()`. The reverbs and the voices' feedback
lines are float; the echo is 16-bit.

| Region | Holds | Used of available (bytes) |
|---|---|---|
| AXI SRAM (plain `.bss`, cached) | echo L + R (48,000 samples each), the voices' feedback lines, the rest of `.bss` | 494,224 of 524,288 |
| D2 SRAM (`MEM_D2`, cached) | the voices' reverbs | 246,528 of 262,144 |

`MEM_D2` is in [src/hw/mem_sections.h](../../src/hw/mem_sections.h); that section isn't cleared at
start-up, while `.bss` is. Both regions are close to full, so a bigger buffer fails to link. DTCM
holds only `.data`, the 8K heap and the stack, and ITCM holds the audio code.

The echo's 16-bit lines ([src/core/delayline16.h](../../src/core/delayline16.h), `S16<2>`)
saturate at ±2 and round to nearest; one step is about −84 dB below 1.0. They hold the
soft-clipped input plus the soft-clipped output times a feedback of at most 0.95, so they stay
within ±1.95 and never saturate; a feedback of 1 or more would. (Before the input was clipped,
the range was ±4 and the bus with hot voices and reverb overflowed it on up to 19% of samples.)

The echo length is what fits: 1 s, down from 5 s when it was in SDRAM. `kMaxEchoDelaySec` sets
both the buffer and the top of the speed knob.

## Gotchas

- **The dry signal is always halved by the echo blend**, even with the echo send at 0.
- **`_swap_pump` isn't initialised in the constructor.** It's false only because `Core` lives in a
  static `AppImpl`. Initialise it if `Core` is ever constructed elsewhere.
- **The dispatcher's `_is_stashing` isn't initialised either**; the UI sets drone mode at start-up.
- `set_pitch_key()` on Core is unused.
- `all_notes_off()` (MIDI CC 123) releases every held note with the decay. In drone mode the stash
  stays, as when the notes are let go one by one: the last voice released, or the one already
  stashed, keeps droning and the next note takes it. `reset()` silences everything; it's only
  called by `set_droning(false)`, which drops the stash first.
