#include "core.ui.h"
#include <algorithm>
#include <cmath>
#include "expose.h"
#include "fire.ring.sim.h"
#include "hw/integrated/rest_logic.h"

using namespace infrasonic;
using namespace synthux::audrey;

// Falling asleep (integrated board, specs/auto-sleep.md): the last
// rest::kFallAsleepMs before rest (30 s; 10 s in a SLEEP_TEST=1 build), with its
// progress p going 0 to 1, from the clock. Every LED crossfades from the normal
// picture to blue, then they all breathe slowly together, each breath longer and
// the glow dimmer, until only the LED behind the logo is left, beating the rest
// heartbeat when rest begins. Levels are LED brightness before the 0.8 cap and
// the driver's gamma 2.6 (current ~ (level x 0.8)^2.6); below about 0.13
// (Hardware::GetLedVisibleFloor) an LED is off.
constexpr uint32_t kFallAsleepColor     = 0x0000ff; // blue, as the rest heartbeat
constexpr float kFallAsleepCrossfadeMs  = 2000.f;   // normal picture -> blue breath
// One breath is peak, trough, peak. Its length grows evenly with p from the first
// to the second value: about 6 breaths in 30 s.
constexpr float kFallAsleepBreathStartMs = 4000.f;
constexpr float kFallAsleepBreathEndMs   = 6000.f;
// Peak of the first breath. The breath starts at its peak, so the crossfade dims
// down into the first trough. Each trough is the peak x (1 - depth).
constexpr float kFallAsleepStartLevel  = 0.4f;
constexpr float kFallAsleepBreathDepth = 0.6f;
// The glow (both peak and trough) decays as 1 - p^power, to 0 at p = 1. 2 keeps it
// near full early on and takes it down faster at the end; 1 is a straight line.
constexpr float kFallAsleepDecayPower = 2.f;
// The LED behind the logo blends from the breath into the rest heartbeat between
// these two values of p (smoothstep), so by p = 1 it already shows exactly the
// rest beat and the hand-off to rest has no jump
constexpr float kFallAsleepHeartFrom = 0.5f;
constexpr float kFallAsleepHeartTo   = 0.9f;
static_assert(kFallAsleepHeartFrom < kFallAsleepHeartTo && kFallAsleepHeartTo <= 1.f, "heart blend range");

// 0 to 1 with zero slope at both ends, clamped
inline float fall_asleep_ease(const float x)
{
    const auto t = std::clamp(x, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

inline Color lerp_color(const Color& a, const Color& b, float t)
{
    auto factor = std::clamp(t, 0.f, 1.f);
    return Color(
                unitclamp(a.Red() + (b.Red() - a.Red()) * factor),
                unitclamp(a.Green() + (b.Green() - a.Green()) * factor),
                unitclamp(a.Blue() + (b.Blue() - a.Blue()) * factor)
                );
}

inline Color lerp3_color(const Color& a, const Color& b, const Color& c, float t)
{
    return t < 0.5f ? lerp_color(a, b, t * 2.f) : lerp_color(b, c, (t - 0.5f) * 2.f);
}

// Fire gradient: soft white at rest, through yellow/orange, to a hot red core -
// edges stay capped at yellow/orange even at max feedback (they never go red).
constexpr Color kEmberWhite  { 1.f,   0.957f, 0.9f  };
constexpr Color kEmberOrange { 1.f,   0.55f,  0.08f };
constexpr Color kEmberRed    { 1.f,   0.f,   0.f };
constexpr Color kEmberYellow { 1.f,   0.8f,   0.16f };

// Filter-engaged tints: cutting highs (lpf closing) skews velvet, cutting
// lows (hpf opening up) skews green.
constexpr infrasonic::Color kVelvetTint { 0.5f,  0.12f, 0.65f };
constexpr infrasonic::Color kGreenTint  { 0.16f, 0.78f, 0.27f };
constexpr float kMaxTintAmount = 0.9f;

// Cluster lifecycle timing (seconds).
constexpr float kGrowTime        = 0.35f;
constexpr float kShrinkTimeMin   = 0.35f;
constexpr float kShrinkTimeMax   = 1.f;
constexpr float kHoldTimeMin     = 0.4f;
constexpr float kHoldTimeMax     = 1.4f;
constexpr float kSpawnRatePerSec = 2.5f;
constexpr uint8_t kMinActiveClusters = 1;

// The ring is never fully dark: it always holds a dim edge-colored glow at
// this brightness. Clusters bloom up from it and settle back down onto it, so
// their lowest brightness is this pale resting light rather than black.
constexpr float kRingBaseGlow = 0.3f;

// Fire "aliveness" flicker: brightness gently dips by a random 10-30% depth,
// wandering on a ~1s time scale.
constexpr float kFlickerTau      = 0.35f;
constexpr float kFlickerDepthMin = 0.10f;
constexpr float kFlickerDepthMax = 0.30f;

// Reverb smear: base glow width in LED-steps, widened up to kMaxSmearWidth
// extra steps as body opens up - body is the dominant control over cluster
// size, so its span is wide.
constexpr float kBaseWidth     = .1f;
constexpr float kMaxSmearWidth = 7.0f;

// Hardware preview of fire-ring.html (see NOTES.md), kept as an isolated,
// toggleable alternate path so it never touches the cluster/glow effect
// below. Driven by what's actually being heard rather than knob positions:
// Core::output_level() sets how much fire there is and
// Core::output_brightness() (overtone content) sets how hot and violent it
// gets. HIGH_PASS/LOW_PASS additionally recolor it, same knobs the audio
// engine uses. Flip this to false to go back to the effect below unmodified.
constexpr bool kUseFireRingSim = true;

// Core::output_level() is a linear amplitude, where most of the range sits
// in the top few dB - mapping it directly makes a swell crawl and then snap.
// Read in dB instead so the fire grows at the rate the swell is actually
// heard to grow. Lower the floor to react to quieter tails, raise it to keep
// the ring calmer until things are properly loud.
constexpr float kLevelFloorDb = -48.f;
constexpr float kLevelTopDb   = -3.f;

// Scales Core::output_brightness() (the share of output energy above ~1kHz)
// into the 0..1 harshness driver - how hot and violent the fire gets. A
// clean string rarely exceeds ~0.3 of that ratio and heavy overdrive lands
// well under 1.0, so this expands the useful part of the range. Kept modest
// so it doesn't pin to 1.0 the moment any distortion appears - the fire only
// turns violent where this and the volume above are high together.
constexpr float kHarshnessGain = 1.5f;

// Each note plate's LED glows in the ring's colour, brighter with more feedback, and
// lights up with the note it played, fading with the decay set on the fader. The LED between plates 7 and 8 shows the octave,
// the one behind the logo beats like a heart.
void CoreUI::_draw_board_leds(const Color& ring_color)
{
    using H = Hardware;
    // Feedback in use (knob plus pad pressure)
    const auto feedback = _core.feedback_norm();

    // The plates carry on the ring's fire: its hue at full strength (the LED brightness
    // does the dimming), over a glow that never goes out and grows with the feedback
    const auto peak = std::max({ ring_color.Red(), ring_color.Green(), ring_color.Blue(), 1e-3f });
    const auto pad_color = Color(ring_color.Red() / peak, ring_color.Green() / peak, ring_color.Blue() / peak).Hex();
    const auto glow_min = std::max(kPadGlowMin, _hw.GetLedVisibleFloor());
    const auto glow = glow_min + (std::max(kPadGlowMax, glow_min) - glow_min) * feedback;

    for (uint16_t pad = 0; pad < kNumNotePads; pad++) {
        const auto note = _pad_notes[pad];
        auto level = glow;
        if (note != kNoPadNote) {
            // The envelope only shapes the excitation into the strings, so the sound can
            // die out long before it ends. Read both the envelope and the voice's output
            // in dB (as heard) and take the lower: the LED fades with the sound and goes
            // dark once either is gone.
            const auto env_db   = 20.f * std::log10(std::max(_core.note_envelope(note), 1e-5f));
            const auto level_db = 20.f * std::log10(std::max(_core.note_level(note), 1e-5f));
            const auto by_env   = 1.f - env_db / kPadLedFloorDb;
            const auto by_level = (level_db - kLevelFloorDb) / (kLevelTopDb - kLevelFloorDb);
            level = std::max(glow, std::clamp(std::min(by_env, by_level), 0.f, 1.f));
        }
        _hw.leds.Set(H::LED_BOARD + kPadLed[pad], pad_color, level);
    }
    if (_is_tap_pushed && _knob_choice != KnobChoice::none && !_knob_choice_timer.HasPassedMs(kKnobChoiceShowMs)) {
        // Tap + input knob: the left three plates (6-4) for off, the right three (1-3)
        // for on, in the setting's colour
        const auto on = _knob_choice_on(_knob_choice);
        const auto color = kDuckingColors[on];
        for (uint16_t pad = 0; pad < kNumNotePads; pad++) {
            const auto lit = on ? pad < kNumNotePads / 2 : pad >= kNumNotePads / 2;
            _hw.leds.Set(H::LED_BOARD + kPadLed[pad], color, lit ? kStatusLedBrightness : 0.f);
        }
    }
    else if (_is_tap_pushed && _show_echo_division) {
        // Only the selected division, 1/16 on the leftmost plate
        const auto sec = _echo_division_sec();
        const auto capped = sec < Core::kMinEchoDelaySec || sec > Core::kMaxEchoDelaySec;
        const auto lit = kNumNotePads - 1 - _echo_division;
        for (uint16_t pad = 0; pad < kNumNotePads; pad++) {
            _hw.leds.Set(H::LED_BOARD + kPadLed[pad],
                         capped ? kEchoDivisionCappedColor : kEchoDivisionColor,
                         pad == lit ? kStatusLedBrightness : 0.f);
        }
    }
    else if (_is_tap_pushed) {
        _hw.leds.Set(H::LED_BOARD + kPadLed[kTapPadBodyTracking],
                     kBodyTrackColors[_core.is_body_tracking()], kStatusLedBrightness);
        _hw.leds.Set(H::LED_BOARD + kPadLed[kTapPadDrone],
                     kDroneColors[_core.is_droning()], kStatusLedBrightness);
        _hw.leds.Set(H::LED_BOARD + kPadLed[kTapPadScale],
                     kScaleColors[_scale], kStatusLedBrightness);
        _hw.leds.Set(H::LED_BOARD + kPadLed[kTapPadSensitivity],
                     kSensitivityColors[_pad_sensitivity], kStatusLedBrightness);
        _hw.leds.Set(H::LED_BOARD + kPadLed[kTapPadMode],
                     kModeColors[_settings.data().current_mode], kStatusLedBrightness);
        _hw.leds.Set(H::LED_BOARD + kPadLed[kTapPadAutoPump],
                     kPumpingColors[_core.is_auto_pumping()], kStatusLedBrightness);
    }
    _hw.leds.Set(H::LED_BOARD + kOctaveLed, kOctaveColors[_octave + kMaxOctaveShift], kStatusLedBrightness);

    // show_setting_beats: two beats in the start-up colour, then the usual beat
    if (_setting_beats) {
        const auto beats = (daisy::System::GetNow() - _setting_beats_since) * 0.001f * kStartupBpm / 60.f;
        if (beats < kStartupBeats) {
            _hw.leds.Set(H::LED_BOARD + kHeartLed, _startup_heart_color, _heartbeat_brightness(beats - std::floor(beats), 1.f));
            return;
        }
        _setting_beats = false;
        _heart_phase   = 0.f; // the usual beat follows on
    }

    // Feedback sets the heart rate and how deep it beats: at rest it barely moves
    const auto bpm      = kHeartBpmMin + (kHeartBpmMax - kHeartBpmMin) * feedback;
    const auto depth    = kHeartIdleDepth + (1.f - kHeartIdleDepth) * feedback;
    _heart_phase += _t_step * bpm / 60.f;
    if (_heart_phase >= 1.f) _heart_phase -= 1.f;

    // Followed with Tap up too, so pressing it doesn't blink at once for an old quarter
    const auto quarters = _core.quarters();
    if (quarters != _clock_quarters) {
        _clock_quarters = quarters;
        _clock_blink_timer.Restart();
    }
    if (_is_tap_pushed || _is_tapping()) {
        // The clock's quarters, in its source's colour
        const auto on = !_clock_blink_timer.HasPassedMs(kClockBlinkMs);
        _hw.leds.Set(H::LED_BOARD + kHeartLed, kClockColors[_core.external_clock()],
                     on ? kStatusLedBrightness : 0.f);
    }
    else {
        _hw.leds.Set(H::LED_BOARD + kHeartLed, kHeartColor, _heartbeat_brightness(_heart_phase, depth));
    }
}

// Lub-dub within one beat (phase 0..1): two soft swells over a glow that never goes off.
// depth 0..1 scales the swells.
float CoreUI::_heartbeat_brightness(const float phase, const float depth) const
{
    auto swell = [](const float t, const float width) {
        if (t <= 0.f || t >= width) return 0.f;
        const auto s = std::sin(PI_F * t / width);
        return s * s;
    };
    const auto shape = std::min(swell(phase, kHeartLubWidth)
                                + kHeartDubLevel * swell(phase - kHeartDubAt, kHeartDubWidth), 1.f);
    // On a weak USB source the brightness cap is low; keep the floor visible there too
    const auto floor = std::max(kHeartFloor, _hw.GetLedVisibleFloor());
    const auto peak  = std::min(std::max(kHeartPeak, floor + 0.2f), 1.f);
    return floor + (peak - floor) * shape * depth;
}

void CoreUI::play_startup_heartbeat(const std::function<bool()>& flipped)
{
    using namespace daisy;
    using H = Hardware;
    auto start = System::GetNow();
    auto beats = 0.f;
    while (beats < kStartupBeats) {
        // Auto-sleep just flipped (plate 1 let go): two beats again, in the new colour
        if (flipped()) start = System::GetNow();
        beats = (System::GetNow() - start) * 0.001f * kStartupBpm / 60.f;
        _hw.leds.Clear();
        // Full depth: the two startup beats should read clearly
        // Red = auto-sleep on, blue = off (set_startup_heart_color)
        _hw.leds.Set(H::LED_BOARD + kHeartLed, _startup_heart_color, _heartbeat_brightness(beats - std::floor(beats), 1.f));
        _hw.leds.Show();
        System::Delay(2);
    }
    _hw.leds.Clear();
    _hw.leds.Show();
    _heart_phase = 0.f; // the next beat follows on as the audio starts
    // The knobs are read in the audio callback: take their start values once it has run
    _val_init_timer.Restart();
}

void CoreUI::show_setting_beats()
{
    _setting_beats       = true;
    _setting_beats_since = daisy::System::GetNow();
}

// The rest heartbeat at now_ms: the lub-dub, once every 2 s, between kRestHeartFloor
// and kRestHeartPeak. Timed from the clock, so the slower rest frame rate doesn't
// change the beat, and falling asleep can blend into exactly what rest then shows.
float CoreUI::_rest_heart_brightness(const uint32_t now_ms) const
{
    constexpr uint32_t kBeatMs = static_cast<uint32_t>(60000.f / kRestHeartBpm);
    const auto phase = (now_ms % kBeatMs) / static_cast<float>(kBeatMs);
    auto swell = [](const float t, const float width) {
        if (t <= 0.f || t >= width) return 0.f;
        const auto s = std::sin(PI_F * t / width);
        return s * s;
    };
    const auto shape = std::min(swell(phase, kHeartLubWidth)
                                + kHeartDubLevel * swell(phase - kHeartDubAt, kHeartDubWidth), 1.f);
    return kRestHeartFloor + (kRestHeartPeak - kRestHeartFloor) * shape;
}

// Rest: everything dark but the LED behind the logo, beating the rest heartbeat in blue
void CoreUI::_draw_rest_leds()
{
    _hw.leds.Set(Hardware::LED_BOARD + kHeartLed, kRestHeartColor,
                 _rest_heart_brightness(daisy::System::GetNow()));
}

// Falling asleep (constants at the top of this file), every 2 ms frame like the
// normal picture
void CoreUI::_draw_falling_asleep_leds()
{
    using H = Hardware;
    const uint32_t now  = daisy::System::GetNow();
    const float    p    = rest::FallAsleepProgress(_fall_asleep_since, now);
    const float    t_ms = p * static_cast<float>(rest::kFallAsleepMs);

    // Breaths so far: the integral of 1 / length over time, the length changing
    // evenly from kFallAsleepBreathStartMs, so the breath slows without a jump
    constexpr float kGrowth = (kFallAsleepBreathEndMs - kFallAsleepBreathStartMs)
                              / static_cast<float>(rest::kFallAsleepMs);
    static_assert(kFallAsleepBreathStartMs > 0.f && kFallAsleepBreathEndMs > 0.f, "breath lengths");
    const float breaths = kGrowth != 0.f
                              ? std::log(1.f + kGrowth * t_ms / kFallAsleepBreathStartMs) / kGrowth
                              : t_ms / kFallAsleepBreathStartMs;
    const float shape  = 0.5f + 0.5f * std::cos(TWOPI_F * breaths); // 1 at a peak, 0 at a trough
    const float glow   = kFallAsleepStartLevel * (1.f - std::pow(p, kFallAsleepDecayPower));
    const float breath = glow * (1.f - kFallAsleepBreathDepth * (1.f - shape));
    const float heart_mix = fall_asleep_ease((p - kFallAsleepHeartFrom) / (kFallAsleepHeartTo - kFallAsleepHeartFrom));
    const float heart     = breath + (_rest_heart_brightness(now) - breath) * heart_mix;

    // 0 = the normal picture, 1 = all blue. Until then the normal picture is drawn
    // (and keeps moving) underneath, and each LED is blended from what it shows.
    const float fade = fall_asleep_ease(t_ms / kFallAsleepCrossfadeMs);
    if (fade < 1.f) _draw_leds();
    const Color blue(kFallAsleepColor);
    for (uint16_t i = 0; i < H::kNumLeds; i++) {
        const float level = i == H::LED_BOARD + kHeartLed ? heart : breath;
        if (fade >= 1.f) {
            _hw.leds.Set(i, kFallAsleepColor, level);
            continue;
        }
        uint32_t hex;
        float    bright;
        _hw.leds.Get(i, hex, bright);
        const Color from(hex);
        // Colour x brightness of each, blended, then split back into a full-strength
        // colour and a brightness for the driver
        const float r    = from.Red() * bright * (1.f - fade) + blue.Red() * level * fade;
        const float g    = from.Green() * bright * (1.f - fade) + blue.Green() * level * fade;
        const float b    = from.Blue() * bright * (1.f - fade) + blue.Blue() * level * fade;
        const float peak = std::max({ r, g, b });
        if (peak > 0.f) _hw.leds.Set(i, Color(r / peak, g / peak, b / peak).Hex(), peak);
        else _hw.leds.Set(i, 0, 0.f);
    }
}

void CoreUI::_draw_leds()
{
    using H = Hardware;

    if (kUseFireRingSim) {
        static FireRingSim fire_sim;
        const auto level_db  = 20.f * std::log10(std::max(_core.output_level(), 1e-5f));
        const auto level     = std::clamp((level_db - kLevelFloorDb) / (kLevelTopDb - kLevelFloorDb), 0.f, 1.f);
        const auto harshness = std::clamp(_core.output_brightness() * kHarshnessGain, 0.f, 1.f);
        const auto hpf       = _values[H::CTRL_HIGH_PASS].value();
        // Inverted like the shipped effect's lpf_cut above: raising this pot
        // raises the LPF's cutoff, which means *less* filtering, not more -
        // so "how engaged the LPF is" runs opposite the raw pot.
        const auto lpf       = 1.f - _values[H::CTRL_LOW_PASS].value();

        fire_sim.update(_t_step, level, harshness);
        _ring.clear();
        fire_sim.render(_ring, hpf, lpf);
        const auto mean_color = fire_sim.mean_color(hpf, lpf);
        _show_changing_value();
        _ring.apply(_hw);
        _draw_board_leds(mean_color);
        return;
    }

    const auto dt = _t_step;

    const auto feedback   = _values[H::CTRL_FDBACK].value();
    const auto lpf_norm   = _values[H::CTRL_LOW_PASS].value();
    const auto hpf_norm   = _values[H::CTRL_HIGH_PASS].value();
    const auto verb_send  = _values[H::CTRL_VERB_SEND].value();
    // On the old decay knob's scale (reverb feedback .01 → .87), which the fire was tuned to
    const auto verb_decay = (_verb_feedback - .01f) / (.87f - .01f);
    const auto body       = _values[H::CTRL_BODY].value();

    const auto level      = (_core.is_droning() ? 1.f : _core.envelope()) * _core.pump_gain();

    auto core_color = lerp3_color(kEmberRed, kEmberOrange, kEmberWhite, feedback);
    auto edge_color  = lerp3_color(kEmberOrange, kEmberYellow, kEmberWhite, feedback);

    // Squared so a lightly-engaged filter barely tints the fire colors at all -
    // only a filter that's substantially engaged pulls the cluster toward
    // velvet/green. A linear blend here made even a modest cut muddy the fire
    // hue (e.g. orange + a little green reads as a washed-out yellow-green).
    const auto lpf_cut = std::clamp(1.f - lpf_norm, 0.f, 1.f);
    const auto hpf_cut = std::clamp(hpf_norm, 0.f, 1.f);
    const auto lpf_tint = lpf_cut * lpf_cut * kMaxTintAmount;
    const auto hpf_tint = hpf_cut * hpf_cut * kMaxTintAmount;
    if (lpf_tint < 0.95f) {
        core_color = lerp_color(core_color, kVelvetTint, lpf_tint);
        edge_color = lerp_color(edge_color, kVelvetTint, lpf_tint);
    }
    if (hpf_tint > 0.f) {
        core_color = lerp_color(core_color, kGreenTint, hpf_tint);
        edge_color = lerp_color(edge_color, kGreenTint, hpf_tint);
    }

    // Reverb mix gates whether smearing happens at all; room size (decay)
    // scales how far the glow reaches once it does - together they decide
    // how much neighboring clusters merge into one another.
    const auto decay = std::clamp(verb_send * (0.4f + 0.6f * verb_decay), 0.f, 1.f);
    const auto max_width = 1 + std::clamp(body, 0.f, 1.f) * (kMaxSmearWidth - 1);
    const auto width = kBaseWidth + max_width;

    // Feedback drives a "ripples" feel: turning it up breaks the fire into many
    // small, fast pockets of light; turning it down leaves a few big, slow
    // ones. The fade speed is pinned so feedback 1.0 grows/shrinks 3x faster
    // than feedback 0.5 (and feedback 0.0 3x slower) - hence 3^(2*fb - 1),
    // which is exactly 1 at the 0.5 midpoint.
    const auto fb          = std::clamp(feedback, 0.f, 1.f);
    const auto ripple_speed = std::pow(3.f, 2.f * fb - 1.f);
    const auto ripple_size  = 1.f - 0.6f * fb;

    const auto grow_time   = kGrowTime / ripple_speed;
    const auto shrink_time = (kShrinkTimeMin + decay * (kShrinkTimeMax - kShrinkTimeMin))
                             / ripple_speed;

    // More feedback keeps more clusters alight at once.
    const float desired_active = kMinActiveClusters +
        feedback * (kMaxFireClusters - kMinActiveClusters);

    uint8_t active_count = 0;
    for (auto& c : _led_clusters) if (c.state != 0) active_count++;

    _ring.clear();
    _ring.set_brightness(kRingBaseGlow);
    _ring.set_color(edge_color);
    _ring.set_segment(0.f, 0.998f);

    using namespace daisy;
    for (auto& c : _led_clusters) {
        if (c.state == 0) {
            // Idle slots randomly ignite - popping up anywhere on the ring,
            // more often the more headroom feedback leaves for new clusters.
            // Spawn rate rides the same ripple speed so the faster cycles at
            // high feedback keep refilling the ring instead of thinning out.
            if (active_count < desired_active &&
                Random::GetFloat(0.f, 1.f) < dt * kSpawnRatePerSec * ripple_speed) {
                c.position      = Random::GetFloat(0.f, 1.f);
                c.state         = 1;
                c.time          = 0.f;
                c.brightness    = 0.f;
                c.hold_time     = Random::GetFloat(kHoldTimeMin, kHoldTimeMax);
                c.flicker_value = 0.f;
                c.flicker_depth = Random::GetFloat(kFlickerDepthMin, kFlickerDepthMax);
                active_count++;
            }
            continue;
        }

        c.time += dt;

        // Envelope runs the full 0..1: add_glow maps 0 onto the ring's resting
        // glow (kRingBaseGlow) and 1 onto full brightness, so a cluster grows
        // out of the pale light and shrinks back into it.
        float envelope;
        if (c.state == 1) {
            envelope = std::min(c.time / grow_time, 1.f);
            if (c.time > grow_time + c.hold_time / ripple_speed) {
                c.state = 2;
                c.time  = 0.f;
            }
        }
        else {
            envelope = std::max(1.f - c.time / shrink_time, 0.f);
            if (c.time >= shrink_time) {
                c.state      = 0;
                c.brightness = 0.f;
                continue;
            }
        }

        // Slow random walk (one-pole smoothed noise) gives each cluster its
        // own "alive" flicker, dipping by its own 10-30% depth.
        c.flicker_value += (Random::GetFloat(-1.f, 1.f) - c.flicker_value) * (dt / kFlickerTau);
        const auto flicker01   = 0.5f * (c.flicker_value + 1.f);
        const auto flicker_mult = 1.f - c.flicker_depth * flicker01;

        c.brightness = envelope * flicker_mult;
        c.size       = width * ripple_size;

        _ring.add_glow(c.position, c.brightness * level, c.size, core_color, edge_color);
    }

    _show_changing_value();
    _ring.apply(_hw);
    _draw_board_leds(edge_color);
}

// The pump / reverb value being changed, over the ring, if any (see kValueShowMs)
bool CoreUI::_show_changing_value()
{
    if (_changing_value_id == 0) return false;
    // Let go of the value once its time is up: the timer's tick counter wraps (every
    // ~18 s at 240 MHz), after which HasPassedMs reads false again for a second and
    // the value would flash back over the fire
    if (_value_show_timer.HasPassedMs(kValueShowMs)) {
        _changing_value_id = 0;
        return false;
    }
    if (_is_changing(_pump_amnt))       _show_value(_pump_amnt, kValueColor);
    else if (_is_changing(_pump_length))  _show_value(_pump_length, kValueColor);
    else if (_is_changing(_verb_send))  _show_value(_verb_send, kValueColor);
    else if (_is_changing(_verb_decay)) _show_value(_verb_decay, kValueColor);
    else return false;
    return true;
}

bool CoreUI::_is_changing(const MValue& val) const
{
    return _changing_value_id == val.id();
}

// After Spotykach's CoreUI::_show_value: the value from the start of the ring, and while
// the knob hasn't picked it up, the gap to the knob in red with a point at the knob
void CoreUI::_show_value(MValue& val, const uint32_t color)
{
    const auto value = val.value();
    _ring.clear();
    _ring.set_brightness(kValueBrightness);
    _ring.set_hex_color(color);
    _ring.set_segment(0.f, std::clamp(value, 0.f, .999f));

    if (val.is_tracking()) return;

    const auto t = daisy::System::GetNow() * 0.001f / kValueBreatheSec;
    const auto breathe = .7f + .15f * (std::sin(2.f * PI_F * t) + 1.f);
    const auto knob = std::clamp(val.in_value(), 0.f, .999f);
    _ring.set_brightness(breathe * kValueBrightness);
    _ring.set_hex_color(kValueDeviationColor);
    _ring.set_segment(std::min(value, knob), std::max(value, knob));
    _ring.set_point_hex_color(kValueDeviationColor);
    _ring.add_point(knob, .95f);
}
