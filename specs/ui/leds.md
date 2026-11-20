# UI: LEDs

LED drawing is part of `CoreUI`, in [src/ui/core.ui.leds.cpp](../../src/ui/core.ui.leds.cpp), with
the ring effect in `FireRingSim` ([src/ui/fire.ring.sim.cpp](../../src/ui/fire.ring.sim.cpp)) and
the ring buffer in `LEDRing` ([src/ui/led.ring.cpp](../../src/ui/led.ring.cpp)). The LEDs only
read Core's taps ([../core/core.md#taps](../core/core.md#taps)) and the UI's own state; they never
change the sound. Controls are in [controls.md](controls.md); the LED chain wiring, the power
switch and the USB brightness cap are in [AUDREY-IV.md](../../AUDREY-IV.md#hardware-map).

## The chain

One WS2812 chain of 40 LEDs on D17 (`Hardware::leds`, a `Ws2812`):

| Chain index | `Hardware::` | Where | Shows |
|---|---|---|---|
| 0, 1, 3, 4, 5, 6 | `LED_BOARD + kPadLed[pad]` | under plates 1–6 | plate LEDs |
| 2 | `LED_BOARD + kHeartLed` | behind the logo | heartbeat; the clock while Tap is held (shift) or tapped |
| 7 | `LED_BOARD + kOctaveLed` | between plates 7 and 8 | octave |
| 8–39 | `LED_RING_A ..` | the 32-LED ring | fire ring |

**Driver rules.** Always pass full-strength colours and set the level with the `brightness`
argument: the driver applies gamma, temporal dithering and the brightness cap (20% on a plain USB
port, 80% on a 1.5 A source, read once at boot). Under the cap, the 8-bit gamma turns very low
levels off; `Hardware::GetLedVisibleFloor()` returns the lowest brightness that still shows, and
the always-on glows are kept above it.

**Transfers.** `Show()` starts a new frame only once the previous DMA transfer has completed, and
skips the frame otherwise. If no completion arrives within 20 ms (`kTransferTimeoutMs`, a DMA error
ends a transfer without one), it aborts that transfer and starts the frame anyway, so the LEDs
can't stay stuck on the last frame.

## Frame loop

`process_loop_rate()` redraws every 2 ms (`_led_timer`): `leds.Clear()`, `_draw_leds()`,
`leds.Show()`. Animations advance by a fixed `_t_step` (0.002 s) per frame, not by measured time.

`_draw_leds()` has two paths, chosen by `kUseFireRingSim`:

- **`true` (current):** `FireRingSim` draws the ring; the plate LEDs take its mean colour.
- **`false`:** the older cluster/glow effect, still in the file below the early return. It reads
  knob positions (feedback, filters, reverb, body) rather than the sound. Not maintained.

Both end with `_draw_board_leds(ring_colour)`. Before the ring goes out, `_show_changing_value()`
may draw a knob value over it (below).

## Knob values on the ring

While the pump or reverb knob moves, and `kValueShowMs` (1 s) after, the ring shows the value it
sets instead of the fire, after Spotykach's `_show_value`: a segment from the start of the ring to
the value, at `kValueBrightness` (0.6), in white (`kValueColor`): pump amount (pump), pump length
(attack, Tap + pump), reverb send (reverb), reverb feedback (Tap + reverb).

While the knob hasn't picked the value up yet (`MValue::is_tracking()` false), a red segment
breathing (period `kValueBreatheSec`, 1.5 s) runs from the value to the knob, with a point at the
knob. Which value shows is `_changing_value_id`, set by `MValue::process()` for the active one of
the knob's two values; pressing or letting go of Tap clears it, as does the start-up read of the
knobs. The plate LEDs keep the fire's colour meanwhile.

## Fire ring (`FireRingSim`)

Driven by what's heard, not by knob angles:

| Input | From | Meaning |
|---|---|---|
| `level` 0..1 | `Core::output_level()` in dB, -48 dB → 0, -3 dB → 1 (`kLevelFloorDb`, `kLevelTopDb`) | how much fire: cluster count, width, baseline glow |
| `harshness` 0..1 | `Core::output_brightness() * 1.5` (`kHarshnessGain`) | combined with level into `violence = level^1.2 * harshness^4`: how hot and fast it burns |
| `hpf` 0..1 | HPF knob's smoothed value | tints the whole fire toward pink/purple |
| `lpf` 0..1 | `1 - LPF knob` (how much it cuts) | scales heat down to 0.3x, so white falls back to red |

**`update(dt, level, harshness)`:**
- Up to 7 clusters. Each spawns at a random LED, drifts, and lives `life_s` (3 s soft → 0.5 s harsh,
  randomised more when harsh) with a `sin(π · age/life)` envelope.
- Parameters scale with level (max clusters 3..7, width, baseline 0.16..0.34) and violence (peak
  heat, life, drift, jitter). Spawn interval = life / max clusters, so the fire always turns over.
- Heat per LED = the **max** of the clusters' gaussians (not the sum, so density alone can't
  reach white) plus a slowly waving, jittered baseline. The wave's clock (`_t_seconds`) wraps at
  its period (`kBaselineWavePeriod`, about 10.5 s): a float clock left to grow stopped taking the
  2 ms step after about 18 hours, and the wave stood still.

**`render(ring, hpf, lpf)`:** each LED's heat, times the LPF heat scale, goes through a
10-stop palette (dark red → orange → white). The HPF tint is luma-matched to the LED, so it changes
hue without lighting up dim LEDs. Pixels are written with `LEDRing::set_pixel()`.

**`mean_color(hpf, lpf)`:** the average of the 32 rendered colours, used for the plate LEDs.

The design: a quiet clean swell stays small and red, a loud clean sound fills the ring with orange,
and only loud *and* distorted goes white and frantic.

## Plate LEDs (plates 1–6)

`_draw_board_leds(ring_colour)`, per note plate:

1. **Colour**: the ring's mean colour normalised to full strength (largest channel = 1); the
   brightness does the dimming.
2. **Glow** (always on): `kPadGlowMin` 0.15 → `kPadGlowMax` 0.6 with `Core::feedback_norm()`
   (knob scaled by pressure), never below the visible floor.
3. **Note**: if the plate has played a note (`_pad_notes[pad]`), the LED follows the voice that last
   played it. Two readings in dB, and the **lower** wins:
   - envelope: `1 - env_dB / -40` (`kPadLedFloorDb`), dark at -40 dB;
   - output level: `Core::note_level()` mapped -48..-3 dB like the ring.

   Brightness = `max(glow, that)`. The envelope only gates the string's input, so the sound can
   die out before the envelope does; taking the lower makes the LED fade with what's heard.

In drone mode the drone's plate stays lit as long as the drone sounds.

## Status LEDs

| LED | Shows | Colours |
|---|---|---|
| Octave (index 7) | `_octave` | -2 red, -1 orange, 0 white, +1 yellow, +2 green (`kOctaveColors`) |
| Plate 1, Tap held | body tracking | white on, red off (`kBodyTrackColors`) |
| Plate 2, Tap held | drone mode | white off, red on (`kDroneColors`) |
| Plate 3, Tap held | scale slot | white 0, red 1, yellow 2, whatever scale is in it (`kScaleColors`, also the web page's slot colours); factory C minor pentatonic, C kumoi, C dominant pentatonic |
| Plate 4, Tap held | auto pump | white on (pumps on the clock, the power-up default), red off (only gate in and MIDI CC 3 pump, as they always do) (`kPumpingColors`) |
| Plate 5, Tap held | pressure sensitivity | white mid, red high, yellow low (`kSensitivityColors`) |
| Plate 6, Tap held | mode | white 1, red 2, yellow 3 (`kModeColors`, also the web page's tab colours) |

The plate options follow one scheme: the factory default white (`kOptionDefault`), the second
option red (`kOptionSecond`), a third yellow `0xffc000` (`kOptionThird`). Status LEDs use
`kStatusLedBrightness` (0.5). While Tap is held (shift, after 0.5 s), plates 1–6 show status
instead of their note glow.

**Input ducking.** While the input knob moves with Tap held, and for 0.5 s
(`kKnobChoiceShowMs`) after its last move, the six plate LEDs show the state instead: the left
three (plates 6–4) lit for off, the right three (plates 1–3) for on, white off, red on
(`kDuckingColors`). A move of the echo
speed knob takes over from it; letting go of Tap ends it
([controls.md](controls.md#tap-shifted-knobs)).

**Echo division.** Once the speed knob moves with Tap held (`_show_echo_division`, cleared when Tap
is let go), the six plate LEDs show the echo division instead of the status above: only the
selected one is lit, 1/16 on the leftmost plate (plate 6) up to 1/2 on plate 1. White
(`kEchoDivisionColor`), or red (`kEchoDivisionCappedColor`) when that division at the current
tempo falls outside the echo's 0.05..1 s and is held at its end
([controls.md](controls.md#tap-shifted-knobs)).

## Heartbeat (behind the logo)

A soft lub-dub in red (`kHeartColor`), `_heartbeat_brightness(phase, depth)`:

- Two `sin²` swells per beat: "lub" 0.4 beat wide at 0, "dub" 0.45 wide at 0.22 at 60% level,
  summed and capped at 1.
- Brightness = `floor + (peak - floor) · shape · depth`, floor 0.3 (`kHeartFloor`, never off),
  peak 0.6 (`kHeartPeak`); both raised on a low brightness cap so it stays visible.
- **Rate** 50 → 160 BPM and **depth** 15% → 100% with `Core::feedback_norm()`.

**While Tap is held** (shift, after 0.5 s) **or tapped** (from the 3rd tap in a row until the taps
stop, see [controls.md](controls.md#tap-button-sw2)) it blinks the clock instead, as Spotykach's clock LED does: on each quarter
(a change of `Core::quarters()`) it lights for 88 ms (`kClockBlinkMs`) at `kStatusLedBrightness`,
in `kClockColors`: white on the internal clock, turquoise (Spotykach's MIDI clock colour) as soon
as `Core::external_clock()` is true, and off in between. The quarter count is followed with Tap up too, so
pressing Tap doesn't blink for an old quarter.

**At power-up** (`play_startup_heartbeat()`, blocking, called from `AppImpl::init()` before the
audio starts): two beats at 60 BPM at full depth, all other LEDs off. It then restarts the start-up
timer so the knob values are taken once the audio has run (see
[controls.md](controls.md#drone-mode)).

The start-up beats show the auto-sleep setting: **red = on** (as delivered), **blue = off**
(`set_startup_heart_color`, from `AppImpl::initAutoSleep`). When plate 1 is let go during the beats
(the flip, [controls.md](controls.md#rest-mode-integrated-board-only)), they start again: two beats
in the new colour. A let-go after the beats gets the same two beats over the normal picture
(`CoreUI::show_setting_beats`). After that the heartbeat is red as always.

## Rest mode (integrated board only)

Added 16 Nov 2026 (branch `auto-sleep`), falling asleep and the brighter beat in round 2 the same
day. Spec: [../auto-sleep.md](../auto-sleep.md). The main loop picks the display with
`set_rest_display(Normal | FallingAsleep | Resting)`.

**Falling asleep**, the last 30 s before rest (`rest::kFallAsleepMs`, from 19:30 idle; 10 s from
10 s idle in a `SLEEP_TEST=1` build), drawn by `_draw_falling_asleep_leds()` every 2 ms. Its
progress p (0 to 1) and every level come from `System::GetNow()`, not from the frame count. All the
numbers are named constants at the top of `core.ui.leds.cpp`:

| Constant | Default | What it does |
|---|---|---|
| `kFallAsleepCrossfadeMs` | 2000 | Every LED (plates, octave, logo, ring) crossfades from the normal picture to blue. The normal picture keeps being drawn underneath and each LED is blended from what it showed (`Ws2812::Get`), so nothing jumps at the start |
| `kFallAsleepBreathStartMs`, `kFallAsleepBreathEndMs` | 4000, 6000 | One breath (peak, trough, peak), lengthening evenly with p: about 6 breaths in 30 s, 2 in 10 s |
| `kFallAsleepStartLevel` | 0.4 | Peak of the first breath (about 5 % LED current). The breath starts at its peak, so the crossfade dims down into the first trough |
| `kFallAsleepBreathDepth` | 0.6 | Each trough is the peak x (1 - 0.6) |
| `kFallAsleepDecayPower` | 2 | The glow decays as 1 - p^2, to 0 at p = 1: the plates and ring are last lit about 24.5 s in (6.3 s in the test build) |
| `kFallAsleepHeartFrom`, `kFallAsleepHeartTo` | 0.5, 0.9 | The logo LED blends from the breath into the rest beat over this part of p, so it is exactly the rest beat by the time rest begins: no jump at the hand-off |

Any activity puts the normal picture back on the next frame (the fire ring and the red heartbeat
carry on from where they were).

**Rest:**
- After 20 minutes idle (20 s in a `SLEEP_TEST=1` build) every LED is off except the one behind the
  logo (`kHeartLed`), which beats the same lub-dub shape in **blue** (`kRestHeartColor`), one beat
  every 2 s (30 BPM, `kRestHeartBpm`), from 0.25 (`kRestHeartFloor`, about 1.5 % LED current) to 0.8
  (`kRestHeartPeak`, about 31 %). Until 16 Nov it was 0.05 to 0.3, which was almost invisible on the
  board (0.3 is about 2.4 %: current goes with (level x 0.8)^2.6).
- Drawn by `_draw_rest_leds()` with `_rest_heart_brightness(now)`, the same function falling asleep
  blends into, timed from `System::GetNow()`, so the beat keeps its rate whatever the frame rate.
  Frames go out every 10 ms in rest (`kRestLedFrameMs`) instead of every 2 ms.
- LED power (`LED_EN`) stays on: the centre LED needs it.
- On wake the normal drawing resumes on the next frame: red heartbeat, plates, ring.
- Not yet seen on a board: falling asleep at all, and whether the 2-bit dithering flickers at its
  lowest levels.

## Gotchas

- **`fire-ring.html` and `NOTES.md` aren't in this repo**, although the code says every
  `FireRingSim` constant has a counterpart there. Treat the C++ as the source of truth.
- `FireRingSim` is a function-local `static` in `_draw_leds()`.
- Frame time is assumed to be 2 ms. If the main loop stalls, animations slow down rather than skip.
