# Engine (one voice)

`infrasonic::FeedbackSynth::Engine` in [src/core/engine.h](../../src/core/engine.h) and
[src/core/engine.cpp](../../src/core/engine.cpp). One Engine is one voice. `Core` owns three of them
and does the voice allocation, the mix and the effects after it; see [core.md](core.md).

The voice is a **feedback loop around a Karplus-Strong string**: a string resonator is excited by
its own processed output (plus a tiny noise floor and the audio input), so with enough loop gain
it self-oscillates. Pitch comes from the string, the loop's character from a separate feedback
delay ("body"), overdrive, filters and a reverb inside the loop.

## Rates and threads

| What | Rate | Who calls it |
|---|---|---|
| `process()` | per sample, 48 kHz | `Core::process()`, audio callback |
| `apply_params()` | once per audio block (128 samples, 375 Hz) | `Core::process()`, before the sample loop |
| setters (`set_*`, `release_quickly()`) | any time | main loop (UI, MIDI) or audio callback (smoothed knob values, pad pressure) |

Setters only store targets; anything that could click is smoothed in `apply_params()` (block rate)
or in the envelope (sample rate). There is no locking: setters write plain floats that the audio
callback reads. Keep it that way (single-core M7, word-sized writes), and don't do heavy work in
setters.

## Signal path (per sample, per channel)

```
            +-------------------------------------------------------------+
            |                                                             |
            v                                                             |
  fb delay read (body) ----+                                              |
  white noise (-90 dB) ----+--> x env --> KS string --+                   |
  audio input ------------+                           |                   |
                           |                          v                   |
                           +------------------> XFade(input, string)      |
                                                      |                   |
                                                 overdrive  --> post_distortion() tap
                                                      |                   |
                                                LPF12 -> HPF12            |
                                                      |                   |
                                         reverb (wet/dry, inside loop)    |
                                                      |                   |
                                                      +--> x fb_gain -----+  (written to fb delay)
                                                      |
                                                      v
                                                    out
```

Step by step, as in `Engine::process()`:

1. **Envelope.** `env = _fb_env.process(gate_)`. It gates only the string's excitation, not the
   output (see [Envelope](#envelope)).
2. **Excitation.** `src = fb_delay.Read(body) + noise + input`. The noise (white, -90 dBFS) is the
   seed that lets the loop start on its own with no input.
3. **Stereo bias.** Each channel has its own delay line. With `stereo_bias_` one channel reads
   4 samples shorter (`fb_delay_samp_ - 4`); which one depends on the flag. `Core` sets it per voice
   (`i % 2`), so neighbouring voices lean opposite ways.
4. **String.** `strings_[ch].Process(src * env)`, a Karplus-Strong resonator at the note's pitch.
5. **Input crossfade.** `_in_mix` (square-law `XFade`) blends the raw audio input (`lhs`) with the
   string (`rhs`). The stage follows the feedback in use: `stage = 4 * feedback` up to feedback
   0.25, then 1, where feedback is read back from the smoothed gain `fb_gain_` once per block, and
   the stage then goes through a 5 ms one-pole per sample (`smooth_in_stage_`). So it ramps and
   glides with the gain. At feedback 0 the voice passes the audio input through, and from 0.25 up it
   is all string.
6. **Overdrive**, DaisySP `Overdrive`, drive fixed at 0.4. `post_distortion()` is the mono average
   taken here, before the filters (see [Taps](#taps-for-ui-and-analysis)).
7. **Filters in the loop**: `LPF12` then `HPF12` (biquads, Q 0.9).
8. **Reverb in the loop.** `ReverbSc`; `samp -= (samp - verb) * verb_mix_`, a wet/dry crossfade,
   so the reverb tail is fed back too. It's a local fork of DaisySP's (`src/core/reverbsc.*`): 6
   lines with linear interpolation instead of 8 with cubic, junction scaling 2/6 so the network
   stays lossless (RT60 about 2.3 s at feedback 0.85, 7 s at 0.95, LP 12 kHz). No gain after the
   crossfade inside the loop: the wet signal already runs hotter than the dry (resonance peaks
   about 12 dB over its RMS), so the old `1 + verb_mix_ * 0.5` make-up gain was dropped (the
   output trim, step 10, makes up for the level instead, outside the loop). The wet is soft-clipped before
   the crossfade, `kVerbClip * SoftClip(wet / kVerbClip)` with `kVerbClip` 2: on the host, a held
   note at send 0.82 / feedback 0.91 peaked +14.5 dB without it and +6 dB with it, RMS 2.5 dB lower,
   tail length unchanged.
9. **Feedback write.** `fb_delay.Write(samp * gain)`, where `gain = fb_gain_ * duck` (with input
   ducking on, the input ducks the loop gain, see [Input ducking](#input-ducking)) through a per-sample one-pole
   (`smooth_loop_gain_`, 5 ms). That smooths the block-rate steps of `fb_gain_` and jumps in the
   ducking depth.
10. **Output** is the same `samp` (after reverb), before the feedback gain, times `out_gain_`: a
    trim of `kOutTrimDb` (−3 dB) at no reverb, eased linearly in dB to 0 dB at the top of the send
    (`kMaxVerbMix`, 0.82): `kOutTrimDb * (1 - verb_mix_ / kMaxVerbMix)`. It evens out the level the
    crossfade loses as the reverb goes up, without feeding more back into the loop. Set in
    `set_reverb_send_norm()`.

## Parameters

All `_norm` inputs are 0..1.

| Setter | Maps to | Smoothing |
|---|---|---|
| `set_pitch_key(key)` | MIDI note `pitch_`; per block `mtof(clamp(pitch + tune, 16, 72))`, both smoothed | `EaseInSmoother` in **semitones**, follows the glide time |
| `set_tune_norm(n)` | `tune_`, ±12 semitones (`kTuneRangeSemi`) added to the key | `OnePoleSmoother`, 20 ms, its own path: never glides |
| `set_bend_semi(s)` | `bend_`, MIDI pitch bend in semitones, added to the tune | with the tune: the smoother follows `tune_ + bend_` |
| `set_feedback_norm(n)` | loop gain `-28 dB .. +12 dB` (`fmap`, linear in dB); stretches the decay; the input crossfade stage follows the gain in use | gain: `EaseInSmoother` (in linear gain, not dB) per block, then a 5 ms one-pole per sample together with the ducking; crossfade stage: from the smoothed gain, then a 5 ms one-pole per sample |
| `set_body_norm(n)` | feedback delay `1 ms .. 100 ms`, exponential; the 4864-sample line holds all of it. With body tracking on, the knob's zone picks a share of the note's period instead (see [Body tracking](#body-tracking)) | one-pole in samples, per block (80 ms; the UI already glides the knob over 1 s) |
| `set_lpf_norm(n)` | LPF cutoff `100 Hz .. 18 kHz`, log | none (smoothed upstream by the UI) |
| `set_hpf_norm(n)` | HPF cutoff `10 Hz .. 4 kHz`, log | none (smoothed upstream) |
| `set_reverb_send_norm(n)` | wet/dry `verb_mix_`, capped at 0.82 (`kMaxVerbMix`); the output trim `out_gain_` | none |
| `set_reverb_feedback(f)` | `ReverbSc` feedback, raw (UI uses 0.85..0.91; at 1 the tail never decays and a held note runs away) | none |
| `set_decay_sec(s)` | release time, see [Envelope](#envelope) | `OnePoleSmoother`, 20 ms |
| `set_stereo_bias(b)` | which channel reads the shorter tap | — |
| `set_input_ducking(b)` | input ducking on/off (off at start) | the loop gain's 5 ms one-pole |
| `set_body_tracking(b)` | body tracking on/off (on at start), see [Body tracking](#body-tracking) | 0.92 s one-pole between free and tracked delay |
| `set_gate_open(b)` | note on/off | envelope |
| `release_quickly()` | gate off with a fixed 0.3 s release until the next gate on | envelope |
| `set_glide_sec(s)` | how long pitch, feedback and body changes take from now on | see [Glide](#glide) |

Fixed at init: string brightness 0.98 and damping 0.4 (both effectively unused, see
[Gotchas](#gotchas)), overdrive drive 0.4, reverb feedback 0.85 and LP 12 kHz until set, LPF
18 kHz, HPF 60 Hz until set, noise -90 dBFS.

## Envelope

`synthux::audrey::FeedbackEnvelope` ([src/core/fb.env.h](../../src/core/fb.env.h)): idle → attack →
hold → release → idle.

- **Attack**: a `OnePoleSmoother` to 1 that settles in `kAttackSec` (10 ms).
- **Release**: a hyperbolic curve `(1 - x) / (1 + k x)` with `x` going 0 → 1 over the release
  time; ends (idle) at `x > 0.998`. `set_release_curve_norm(n)` sets `k = -0.95 + 50.85 t²`,
  `t = (n - 0.25) / 0.75` clamped 0..1 (`kCurveFrom`, `kCurveMin`, `kCurveMax`): -0.95 (holds,
  then falls late) up to n = 0.25, about 1 at n = 0.4, 4.7 at 0.5, 49.9 at n = 1 (85% down in
  the first tenth, then a long tail). The square keeps low and mid feedbacks convex; it was
  linear from -0.9 before, which steepened too early and faded low-feedback notes fast. k must
  stay above -1: at -1 the curve never falls. Core passes each voice's own feedback, so the curve is steep
  only when the loop has the gain to keep ringing through it (see [core.md](core.md#feedback-per-voice)). Gate on during release goes back to attack from the current level.
  Once idle, the level snaps to 0 below `kIdleSnap` (0.005): the smoother stops within 0.002 of
  its target and would otherwise sit just above 0, keeping `is_sounding()` true for good.
- **Release start**: a gate off doesn't start `x` at 0 but at `1 - level`, where `level` is how
  far the loop has built up: the RMS of `post_distortion_` (one-pole on its square, time constant
  `kLoopLevelSec` 0.1 s) over the RMS of a full-scale sine (`kLoopLevelFullRms` 0.707), clamped
  0..1, then square-rooted so low levels count more (0.25 → 0.5, 0.1 → 0.32). A loop oscillating at full level releases over the whole release time; a note let go
  before the loop built up (a short tap, low feedback) skips its release and only the string rings
  out. The level is taken at the moment of the gate off, so on settings where the loop swells and
  fades (measured on the host: pitch 40, feedback 1, level cycling 0.2 to 1 over about 2 s) the
  release length depends on when the plate is let go. The 10 ms smoother takes the level down to
  the new start, so the jump doesn't click.
- **Release time** (`decay_`) = `decay_sec_ / max(0.25, feedback)`, capped at `kMaxDecaySec` (6 s).
  Low feedback stretches the release up to 4x. `release_sec()` returns it.
- The envelope is the only fade of a released note: the UI doesn't fade the pad pressure's
  feedback after let-go (see [../ui/controls.md](../ui/controls.md#pressure)).
- The envelope multiplies only the string's input. When it closes, the loop is cut at the string,
  and what you hear fading is the string ringing out plus the reverb tail inside the loop.

## Body tracking

The problem it fixes: with a short body (below about 0.5) the loop oscillates at whichever string
harmonic lies nearest a peak of the body delay's comb. The scale's notes are low (harmonics 33 to
87 Hz apart), so a short body always finds one near its own resonance: every note sounds about the
same pitch, set by the body. Measured on the host at body 0.25, notes collapsed to one or two
partials around 1 to 1.5 kHz (h38, h39, h31...).

With `set_body_tracking(true)` the feedback delay is a share of the string's period, so every peak
of the body comb lands on a harmonic of the note and the loop rings as one resonator tuned to it:

- **Ratio**: the body knob in `kBodyPeriods.size()` equal zones picks `kBodyPeriods` = 1/3, 1/2, 1, 2
  periods. Below 1 the loop reinforces only every 3rd or 2nd harmonic, so the voice sounds the
  note's 3rd or 2nd harmonic (the whole scale shifts alike). The zone changes only once the knob is
  `kBodyPeriodsHysteresis` (0.02) past its edge. 1/4 was tried and dropped: too few harmonics left.
- **Delay** = `ratio * fs / freq - kBodyLoopLatencySamp` per block, from the gliding pitch (tune
  included), so it stays locked through note glides. `kBodyLoopLatencySamp` (2) is the rest of the
  loop's delay (filters, string, delay read), found on the host by maximizing the harmonics kept.
- **Smoothing**: the ratio glides in `smooth_body_periods_` (`EaseInSmoother`, the body's glide
  time). Switching tracking on or off crossfades the delay between the free and tracked values
  (`smooth_body_tracking_`, one-pole, 0.92 s), so it glides like a body knob move.
- **Measured** (host, feedback 0.5, LPF 0.75, scale notes played in turn): 13 to 68 harmonics of
  the note within 20 dB of the strongest at 1 or 2 periods, against 1 to 15 for the free body at
  0.25. The loop still has a bright region near 1 to 1.5 kHz where the strongest partial sits, like
  a fixed formant; the dense harmonic series under it is what carries the note's pitch.
- **Limits**: a dark LPF (about 0.4 and below) leaves too few harmonics, and one partial wins
  either way. The stereo bias tap (4 samples shorter) is a little off the lock on that channel.

## Input ducking

With `set_input_ducking(true)` the audio input's level pushes the feedback gain down, so a loud
input doesn't pile up in the loop. Off (the default) the loop gain is just `fb_gain_`, as before
ducking existed.

- **Follower**: `in_follower_`, a `OnePoleSmoother` at sample rate on `max(|inL|, |inR|)`, attack
  `kInFollowAttackSec` (1 ms), decay `kInFollowDecaySec` (20 ms). Runs per sample in `process()`.
  It runs whether ducking is on or not.
- **Amount**: `duck = min(4 * level, 1)`, whatever the feedback (0 with ducking off). The loop
  closes at input level 0.25 and stays closed above it; it never flips polarity.
- **Gain written to the loop**: `fb_gain_ * (1 - duck)`, then the 5 ms `smooth_loop_gain_` (which
  also softens switching ducking on and off). Only the feedback write is ducked; the input
  crossfade and the output aren't.

## Glide

`set_glide_sec(sec)` sets four smoothers at once, and they stay set until it's called again:

| | `sec > 0` | `sec = 0` (defaults) |
|---|---|---|
| Pitch, the note only (`EaseInSmoother`, semitones) | ease-in ramp over `sec` | 20 ms ramp (`kPitchSmoothSec`) |
| Feedback gain (`EaseInSmoother`) | ease-in ramp over `sec` | 20 ms ramp (`kFeedbackSmoothSec`) |
| Body delay (`OnePoleSmoother`, samples) | one-pole settling in `sec` | settles in 80 ms (`kBodyFreeSmoothSec`) |
| Tracked body ratio (`EaseInSmoother`, periods) | ease-in ramp over `sec` | 0.92 s ramp (`kBodySmoothSec`) |

`Core` calls it on every note-on, before `set_pitch_key()`: `kGlideSec` (1 s) if the voice is still
sounding (`is_sounding()`: gate open, as for a stolen voice or the drone, or released with the
envelope not yet idle), else 0. The voice is never silenced on a note
change; it glides. Since the setting persists, feedback, body and pressure changes on that voice
are also slow until its next note. The tune knob isn't: it has its own 20 ms one-pole and is added
to the gliding note every block, so tuning stays quick even mid-glide.

`EaseInSmoother` (in [src/core/smooth.h](../../src/core/smooth.h)) ramps on a `t²` curve: slow at
first, fastest at the end. A target that changes mid-ramp doesn't restart it: the ramp keeps its
clock and each step covers the curve's share of the distance left to the newest target. So a moving
knob or pad pressure keeps the value moving, and every ramp ends on time. The catch: a new target
near the end of a ramp is covered in the few steps left, so it moves fast (a new note 0.95 s into a
1 s glide gets there in about 50 ms). Once a ramp has ended, the next target starts a new one from
rest.

## Taps for UI and analysis

- `envelope()`: the envelope level, 0..1. `Core` uses it per note (`note_envelope()`) for the plate
  LEDs.
- `post_distortion()`: mono sample right after the overdrive, before the LPF/HPF. Analysis of how
  hard the voice is distorting must read here: after the filters, opening the HPF strips lows and
  looks the same as added harmonics.
- `release_sec()`: current release time, see above. It is the full release; a note released before
  its loop built up fades in less (see [Envelope](#envelope)).

## Memory

The two feedback delay lines (`DeLine<float, 4864>`) and the reverb's delay storage live in float
buffers the owner passes to `init()` as `Engine::Buffers`: Core places them in internal RAM
([core.md](core.md#memory)). `init()` clears them. The `ReverbSc` object itself and the string's
own delay line are members.

Every delay is sized to what the code can reach, so the sizes can't cut a sound short:
- Feedback lines: 4864 samples. The body knob reaches 0.1 s (4800 samples; `set_body_norm` clamps
  through `fmap`).
- String: 4096 samples. The lowest note, `kMinPitch` 16 (20.6 Hz), needs 2330.
- Reverb: 20,544 floats (`kReverbScBufSamples`) for its six lines, which need 20,494 at 48 kHz.
  `init()` stops at a breakpoint if they don't fit.

## Gotchas

- **String damping and brightness do nothing.** `KarplusString` has its damping code commented
  out; the loop filter inside it is a fixed 8 kHz `Tone` and a fixed 0.8 gain per pass.
  `SetDamping()` / `SetBrightness()` only store values. The string is limited to `fs / 4` (12 kHz).
- **The input crossfade stage comes from the smoothed gain, not the target.** Set from the target
  (as it was), it stepped while the gain glided: below 0.25 feedback every pad change (the voice's
  pressure resets) and every press clicked, a level step of about 1 dB down or 3.7 dB up measured
  on the host. Keep it on the gain in use.
- **LPF/HPF cutoffs aren't smoothed here.** They rely on the UI's `SmoothValue`. A caller that sets
  them in steps will click.
- **Feedback gain reaches +12 dB.** The overdrive, the filters and the string's ±20 clamp keep the
  loop bounded; don't remove them without another limiter.
- `FP3` / `FP4` in the reverb setters write debug values to `Expose` (see
  [src/expose.h](../../src/expose.h)); they aren't part of the sound.
- The comment in `init()` about decay "stretched up to 1.5s via set_on_decay_norm" is stale; the
  fader range is 0.01..6 s (`Core::set_decay_norm`).

## How Core uses the voices

Covered in [core.md](core.md); in short:

- Three voices, `Dispatcher<3>` allocation with stealing; drone mode keeps the last voice sounding.
- **Diverse timbre** (on with drone mode): voice `i` gets body `wrap01(body + 0.25 i)` and feedback
  `feedback - 0.0625 i`, but not below `min(feedback, 0.25)` (see [core.md](core.md#diverse-timbre)).
  With body tracking on, a 0.25 offset is one `kBodyPeriods` zone, so the three voices sit on
  neighbouring ratios (for example 1/2, 1 and 2 periods).
- Feedback per voice = knob × per-voice pad pressure scale, lifted towards 1 by MIDI aftertouch; the
  release curve follows it.
- Decay, tune, filters and reverb go to all voices alike.
