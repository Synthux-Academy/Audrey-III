#include "fire.ring.sim.h"
#include <algorithm>
#include <cmath>
#include "daisy_seed.h"
#include "Utility/dsp.h"

using namespace synthux::audrey;
using namespace infrasonic;

namespace {
    inline float rand_range(float lo, float hi) { return daisy::Random::GetFloat(lo, hi); }

    // Rec.601 luma. Used to re-scale the HPF tint to whatever the LED's
    // current brightness is, so tinting changes hue without also lighting
    // up a nearly-dead ember.
    inline float luma(float r, float g, float b) { return 0.299f * r + 0.587f * g + 0.114f * b; }

    // heat -> {r,g,b} stops, straight out of fire-ring.html's PALETTE table.
    struct PaletteStop { float heat; uint8_t r, g, b; };
    constexpr PaletteStop kPalette[] = {
        {0.00f,  16,   8,   6},
        {0.10f,  46,  10,   6},
        {0.25f, 110,  18,   8},
        {0.42f, 186,  38,  10},
        {0.60f, 224,  72,  14},
        {0.78f, 247, 116,  26},
        {0.95f, 255, 163,  52},
        {1.15f, 255, 202, 110},
        {1.40f, 255, 232, 178},
        {1.65f, 255, 248, 224},
    };
    constexpr size_t kPaletteSize = sizeof(kPalette) / sizeof(kPalette[0]);

    // What HPF pulls the fire toward. Capped below 1 so the heat structure
    // still reads through at full tint instead of flattening to one color.
    constexpr Color kTintHpf     { uint8_t(220), uint8_t(90), uint8_t(220) };
    constexpr float kMaxHpfTint  = 0.85f;

    // How far a fully-closed LPF scales heat down. Well above zero: it should
    // smother the fire back to red, not put it out.
    constexpr float kLpfHeatFloor = 0.3f;

    // Mild, since the dB mapping upstream already spreads the quiet end out.
    constexpr float kLevelCurveExponent = 1.2f;

    // Harshness is held back so overtone content only counts for much once
    // the distortion is genuinely screaming.
    constexpr float kHarshCurveExponent = 4.f;

    // Spawn interval is derived as life / max_clusters, so the ring always
    // sustains roughly its full population and clusters are always turning
    // over - fire is never frozen. This trims it slightly so the count
    // breathes just under saturation instead of pinning there.
    constexpr float kSpawnHeadroom = 1.15f;

    // The baseline's slow wave, in radians per second. The clock wraps at its
    // period: a float that keeps growing stops taking the 2 ms frame step after
    // about 18 hours and the wave would stand still.
    constexpr float kBaselineWaveRate  = 0.6f;
    constexpr float kBaselineWavePeriod = TWOPI_F / kBaselineWaveRate;
}

FireRingSim::FireRingSim():
_clusters    {},
_heat        {},
_spawn_timer { 0.3f },
_t_seconds   { 0.f }
{}

FireRingSim::Params FireRingSim::_params_for(float level, float violence)
{
    Params p;

    // How much fire there is - volume's side. Cluster count and width stay
    // short of saturating the ring: fully covered, there are no gaps left for
    // a death to show up in.
    p.max_clusters = static_cast<uint8_t>(std::lround(lerp(3.f, kMaxClusters, level)));
    p.sigma        = lerp(1.0f, 1.15f, level);
    // Floor raised from fire-ring.html's original so idle reads as a visible
    // red glow; the ceiling is kept low so LEDs between clusters still fall
    // back and white stays down to peak heat rather than the resting level.
    p.baseline     = lerp(0.16f, 0.34f, level);
    p.baseline_amp = lerp(0.05f, 0.11f, level);

    // How hot and violent it is. These are real seconds - no global time
    // warp on top - so a soft fire genuinely cycles every ~3s and a harsh
    // one flares and dies in half a second.
    p.peak         = lerp(0.42f, 0.85f, violence);
    p.life_s       = lerp(3.0f, 0.5f, violence);
    p.drift        = lerp(0.05f, 1.5f, violence);
    p.jitter       = lerp(0.008f, 0.06f, violence);
    // Lifetimes stay near-uniform when soft, and scatter widely when harsh
    // so clusters stop flaring in lockstep and the ring reads as jittery.
    p.life_spread  = lerp(0.15f, 0.55f, violence);

    // Keeps the population turning over at every setting.
    p.spawn_s      = p.life_s / std::max<float>(p.max_clusters, 1) * kSpawnHeadroom;

    return p;
}

infrasonic::Color FireRingSim::_palette_color(float heat)
{
    heat = std::max(0.f, heat);
    if (heat <= kPalette[0].heat) return Color(kPalette[0].r, kPalette[0].g, kPalette[0].b);

    for (size_t k = 0; k < kPaletteSize - 1; k++) {
        const auto& s0 = kPalette[k];
        const auto& s1 = kPalette[k + 1];
        if (heat <= s1.heat) {
            const auto t = (heat - s0.heat) / (s1.heat - s0.heat);
            return Color(
                static_cast<uint8_t>(std::lround(lerp(s0.r, s1.r, t))),
                static_cast<uint8_t>(std::lround(lerp(s0.g, s1.g, t))),
                static_cast<uint8_t>(std::lround(lerp(s0.b, s1.b, t)))
            );
        }
    }
    const auto& last = kPalette[kPaletteSize - 1];
    return Color(last.r, last.g, last.b);
}

void FireRingSim::_spawn_cluster(const Params& p)
{
    for (auto& c : _clusters) {
        if (c.active) continue;
        c.active    = true;
        c.center    = rand_range(0.f, static_cast<float>(kNumLeds));
        c.drift_vel = rand_range(-p.drift, p.drift);
        c.age       = 0.f;
        c.life      = p.life_s * rand_range(1.f - p.life_spread, 1.f + p.life_spread);
        c.peak      = p.peak * rand_range(0.8f, 1.2f);
        c.env       = 0.f;
        return;
    }
}

void FireRingSim::update(float dt_s, float level, float harshness)
{
    const auto lvl   = std::clamp(level, 0.f, 1.f);
    const auto harsh = std::clamp(harshness, 0.f, 1.f);

    const auto shaped_level = std::pow(lvl, kLevelCurveExponent);
    const auto shaped_harsh = std::pow(harsh, kHarshCurveExponent);
    const auto violence     = shaped_level * shaped_harsh;
    const auto p            = _params_for(shaped_level, violence);

    const auto dt = dt_s;
    _t_seconds += dt;
    if (_t_seconds >= kBaselineWavePeriod) _t_seconds -= kBaselineWavePeriod;

    uint8_t active_count = 0;
    for (auto& c : _clusters) if (c.active) active_count++;

    _spawn_timer -= dt;
    if (_spawn_timer <= 0.f && active_count < p.max_clusters) {
        _spawn_cluster(p);
        _spawn_timer = p.spawn_s * rand_range(0.6f, 1.4f);
    }

    for (auto& c : _clusters) {
        if (!c.active) continue;
        c.age += dt;
        if (c.age >= c.life) {
            c.active = false;
            continue;
        }
        c.center = std::fmod(c.center + c.drift_vel * dt + kNumLeds, static_cast<float>(kNumLeds));
        c.env    = std::sin(PI_F * std::min(c.age / c.life, 1.f));
    }

    // Clusters combine by max rather than summing (as fire-ring.html did, and
    // as LEDRing::add_glow already does here). Summing let sheer density drive
    // heat: a dozen overlapping clusters reached white no matter how clean the
    // sound was, and the wash hid every birth and death. Taking the strongest
    // bounds heat at baseline + peak, so color answers to harshness alone.
    _heat.fill(0.f);
    const auto sigma2 = 2.f * p.sigma * p.sigma;
    for (auto& c : _clusters) {
        if (!c.active) continue;
        const auto b = c.env * c.peak;
        if (b <= 0.001f) continue;
        for (uint8_t li = 0; li < kNumLeds; li++) {
            const auto raw  = std::abs(static_cast<float>(li) - c.center);
            const auto dist = std::min(raw, static_cast<float>(kNumLeds) - raw);
            const auto w    = std::exp(-(dist * dist) / sigma2);
            _heat[li] = std::max(_heat[li], w * b);
        }
    }

    for (uint8_t i = 0; i < kNumLeds; i++) {
        auto base = p.baseline + p.baseline_amp * std::sin(_t_seconds * kBaselineWaveRate + i * 0.9f);
        base += rand_range(-0.5f, 0.5f) * p.jitter;
        _heat[i] = std::max(0.f, _heat[i] + base);
    }
}

void FireRingSim::render(LEDRing& ring, float hpf, float lpf) const
{
    for (uint8_t i = 0; i < kNumLeds; i++) ring.set_pixel(i, _led_color(i, hpf, lpf), 1.f);
}

infrasonic::Color FireRingSim::mean_color(float hpf, float lpf) const
{
    auto r = 0.f, g = 0.f, b = 0.f;
    for (uint8_t i = 0; i < kNumLeds; i++) {
        const auto color = _led_color(i, hpf, lpf);
        r += color.Red();
        g += color.Green();
        b += color.Blue();
    }
    return Color(r / kNumLeds, g / kNumLeds, b / kNumLeds);
}

infrasonic::Color FireRingSim::_led_color(uint8_t i, float hpf, float lpf) const
{
    hpf = std::clamp(hpf, 0.f, 1.f);
    lpf = std::clamp(lpf, 0.f, 1.f);

    const auto heat_scale = lerp(1.f, kLpfHeatFloor, lpf);
    const auto tint_amt   = hpf * kMaxHpfTint;
    const auto tint_luma  = luma(kTintHpf.Red(), kTintHpf.Green(), kTintHpf.Blue());

    auto color = _palette_color(_heat[i] * heat_scale);

    if (tint_amt > 0.001f) {
        // Match the tint to this LED's own brightness before blending,
        // so HPF only rotates hue. Blending toward the raw tint color
        // would light up the dim end of the fire as a side effect.
        const auto scale = luma(color.Red(), color.Green(), color.Blue()) / tint_luma;
        // Blend in raw float space, not through Color's arithmetic
        // operators - those clamp each intermediate result to a valid
        // color, which would floor a downward channel delta to zero
        // before it's applied instead of lerping smoothly toward it.
        const auto r = color.Red()   + (kTintHpf.Red()   * scale - color.Red())   * tint_amt;
        const auto g = color.Green() + (kTintHpf.Green() * scale - color.Green()) * tint_amt;
        const auto b = color.Blue()  + (kTintHpf.Blue()  * scale - color.Blue())  * tint_amt;
        color = Color(r, g, b);
    }
    return color;
}
