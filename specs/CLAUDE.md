# Specs

How the Audrey firmware works, written for agents and developers picking up the code. Each spec
describes the current code, so update it when you change the behaviour it covers.

Build, flashing, the hardware map and bring-up notes are in [AUDREY-IV.md](../AUDREY-IV.md).

| Spec | Covers |
|---|---|
| [core/engine.md](core/engine.md) | One voice (`src/core/engine.*`): the feedback loop, its parameters, envelope and glide |
| [core/core.md](core/core.md) | `src/core/core.*`: signal path, voice allocation, drone mode, per-voice feedback, echo, pump and clock, taps |
| [ui/controls.md](ui/controls.md) | `src/ui/core.ui.cpp`, `core.midi.*`: knobs, plates, notes and octave, pressure, Tap combos, drone start, gate jacks, MIDI |
| [ui/leds.md](ui/leds.md) | `src/ui/core.ui.leds.cpp`, `fire.ring.sim.*`: the LED chain, fire ring, plate LEDs, status LEDs, heartbeat |
| [web.md](web.md) | `web/`: Audrey Manager, the settings page (scales editor, pentatonic templates), styled like Spotykach Manager |
| [settings.md](settings.md) | `src/settings.*`, `src/hw/settings.flash.*`, `src/transfer/`: user settings (scales, default pressure, MIDI channel, clock sync, pitch bend range) in flash bank 2, edited from a web page over USB; host tests in `tests/` |

## Layers

```
hardware (src/hw)  -->  UI (src/ui)  -->  Core (src/core/core.*)  -->  3 x Engine (src/core/engine.*)
 knobs, plates,          maps controls       voices, mix, effects        one feedback voice each
 LEDs, gate, MIDI        to Core, draws
                         LEDs from taps
```

The UI only calls Core setters and reads Core taps; Core never calls the UI.

## Threads

| Context | Entry | Does |
|---|---|---|
| Audio callback, 128 samples at 48 kHz | `AppImpl::ProcessAudio` | reads ADCs, `CoreUI::process_audio_cb_rate()` (knob smoothing, pad pressure), `Core::process()` |
| TIM5 interrupt | `AppImpl::tick` → `CoreUI::tick()` | gate input, MIDI, `Core::tick()` (clock) |
| Main loop | `AppImpl::loop` → `CoreUI::process_loop_rate()`, `Settings::process()`, `USBTransfer::process()` | pads, buttons, knob events, notes, LEDs; settings flash erase; USB transfer mode |

There's no locking between them; shared values are plain word-sized writes.

## From a touch to sound

1. The main loop reads the plates; a touch calls `CoreUI::_on_pad_touch()`, which picks the
   plate's note (scale, octave) and calls `Core::note_on()`.
2. The dispatcher picks a voice; Core sets its glide, pitch and gate.
3. In the audio callback, the UI turns the plate's pressure into that voice's feedback mod
   (`Core::set_note_feedback_scale()`), and the knob values glide to their targets.
4. `Core::process()` runs the voices and the effects.
5. The LEDs read Core's taps (envelopes, levels, feedback, brightness) in the main loop.

## Start-up

`AppImpl::init()`: hardware, `Core::init()`, settings read from flash, `CoreUI::init()` (takes its
defaults from them), tick timer, startup heartbeat on the
LEDs, audio start. 100 ms after `CoreUI::init()`, the main loop reads the pump and reverb knobs
(their values are picked up, not tracked from 0) and turns drone mode on, which plays and releases
the lowest scale note so the drone sounds.
