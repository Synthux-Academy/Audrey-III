#include "led.ring.h"
#include "expose.h"
#include <algorithm>
#include <cmath>

using namespace synthux::audrey;
using namespace infrasonic;

// Ease the linear fraction with a smoothstep curve (zero slope at both ends) so
// brightness ramps in/out of a LED without the slope-discontinuity "kink" a plain
// linear crossfade has where the neighbor picks up. Still blends only p1/p2 - the
// smoothing footprint stays exactly two LEDs.
inline float smooth_frac(const float frac)
{
    return frac * frac * (3.f - 2.f * frac);
}

inline void extrapolate(const float p, const float b, int32_t& p1, int32_t& p2, float& b1, float& b2)
{
    p1 = static_cast<int32_t>(p);
    p2 = p1 + 1;
    auto frac = smooth_frac(p - p1);
    b1 = (1.f - frac) * b;
    b2 = frac * b;
}

LEDRing::LEDRing():
_segment_color      { Color(0xff0000) },
_point_color        { Color(0xffffff) },
_segment_brightness { 1.f }
{}

void LEDRing::set_color(const Color color)
{
    _segment_color = color;
}
void LEDRing::set_hex_color(const uint32_t hex)
{
    _segment_color = Color(hex);
}

void LEDRing::set_brightness(const float norm)
{
    _segment_brightness = norm;
}

void LEDRing::fill_brightness(const float brightness)
{
    _brights.fill(brightness);
}

void LEDRing::set_point_hex_color(const uint32_t hex)
{
    _point_color = Color(hex);
}

void LEDRing::set_point_rgb_color(uint8_t r, uint8_t g, uint8_t b)
{
    _point_color = Color(r, g, b);
}

void LEDRing::set_segment(float norm_start, float norm_end, const bool sharp)
{
    int32_t sp1, sp2;
    float sb1, sb2;
    norm_start = std::max(norm_start, 0.f);
    if (sharp) {
        sp1 = sp2 = std::round(norm_start * kCount);
        sb1 = sb2 = _segment_brightness;
    }
    else {
        extrapolate(norm_start * kUpperBound, _segment_brightness, sp1, sp2, sb1, sb2);
    }

    int32_t ep1, ep2;
    float eb1, eb2;
    norm_end = std::max(norm_end, 0.f);
    if (sharp) {
        ep1 = ep2 = std::round(norm_end * kCount);
        eb1 = eb2 = _segment_brightness;
    }
    else {
        extrapolate(norm_end * kUpperBound, _segment_brightness, ep1, ep2, eb1, eb2);
    }

    if (sp1 == ep1) {
        _set(sp1, _segment_color, sb1);
    }
    else {
        // sp2 sits strictly past norm_start for the whole [0,1) frac range, so it's
        // always fully inside the segment - only sp1 (the edge LED) fades. Mirrors
        // how the end edge below always keeps ep1 full and only fades ep2.
        _set(sp1, _segment_color, sb1);
        _set(sp2, _segment_color, _segment_brightness);

        for (auto idx = sp2 + 1; idx < ep1; idx ++) {
            _set(idx, _segment_color, _segment_brightness);
        }

        _set(ep1, _segment_color, _segment_brightness);
        _set(ep2, _segment_color, sharp ? _segment_brightness : eb2);
    }
}

void LEDRing::add_point(float norm_position, const float brightness, const bool sharp)
{
    int32_t p1, p2;
    float b1, b2;       
    norm_position = std::max(norm_position, 0.f);
    if (sharp) {
        _set(std::round(norm_position * kCount), _point_color, brightness, true);
    } 
    else {
        extrapolate(norm_position * kUpperBound, brightness, p1, p2, b1, b2);
        _set(p1, _point_color, b1, true);
        _set(p2, _point_color, b2, true);
    }

}

int8_t LEDRing::_wrap(int32_t idx) const
{
    while (idx < 0) idx += kCount;
    while (idx >= kCount) idx -= kCount;
    return static_cast<int8_t>(idx);
}

void LEDRing::_set(int8_t idx, const infrasonic::Color color, const float brightness, const bool overlay)
{
    idx = _wrap(idx);
    if (overlay) {
        _colors[idx] += color * (0.85 * brightness + 0.15);
    }
    else {
        _colors[idx] = color;
    }

    _brights[idx] = overlay ? _segment_brightness : brightness;
}

void LEDRing::add_glow(float norm_position, const float intensity, const float width, const infrasonic::Color& core_color, const infrasonic::Color& edge_color)
{
   
    if (intensity <= 0.f) return;

    // A cyclic position (unlike add_point/set_segment's knob-style 0..1 range,
    // 0 and 1 here are the same point on the ring), so it's scaled by the full
    // LED count rather than kUpperBound.
    norm_position -= std::floor(norm_position);
    const float center = norm_position * kCount;
    const float safe_width = std::max(width, 0.1f);

    // Linear falloff: weight is 1 at the center, 0.6 one LED-step out, 0.2 two
    // steps out, reaching zero at 2.5 steps - matching the 100/60/20% cluster
    // profile. `width` stretches the step size so glows can widen/merge.
    const auto radius = static_cast<int32_t>(std::ceil(2.5f * safe_width));
    const auto base   = static_cast<int32_t>(std::floor(center));

    for (auto offset = -radius; offset <= radius; offset++) {
        const auto idx    = base + offset;
        const auto dist    = std::abs(idx - center);
        const auto weight = std::clamp(1.f - 0.4f * dist / safe_width, 0.f, 1.f);
        if (weight <= 0.001f) continue;

        const auto wrapped = _wrap(idx);

        // How hard this glow asserts itself over the ring's resting light: 0 at
        // a faded cluster's fringe, 1 at a hot cluster's core.
        const auto amount = std::clamp(weight * intensity, 0.f, 1.f);

        // Brightness rides from the ring's baseline glow (_segment_brightness,
        // already filled across the whole ring by set_segment) up to full at
        // the hot center - so a cluster fading out lands back exactly on the
        // baseline instead of going dark. Hue tracks it from edge to core.
        const auto bright = _segment_brightness + (1.f - _segment_brightness) * amount;

        // Brightest contributor wins the LED outright rather than per-channel
        // max blending: an overlapping cluster's weaker tail can't muddy a hot
        // red center toward orange, and the winning glow's hue stays clean.
        if (bright > _brights[wrapped]) {
            _colors[wrapped]  = edge_color + (core_color - edge_color) * amount;
            _brights[wrapped] = bright;
        }
    }
}

void LEDRing::set_pixel(uint8_t idx, const infrasonic::Color& color, const float brightness)
{
    _set(static_cast<int8_t>(idx), color, brightness, false);
}

void set_led(synthux::Hardware& hw, const uint16_t ring, const uint16_t idx, const int color, const float brightness)
{
    uint16_t ledidx = ring;
    static const auto kHalf = 16;
    if(idx <= kHalf)
    {
        ledidx += kHalf - idx;
    }
    else
    {
        ledidx += synthux::Hardware::kNumLedsPerRing - 1;
        ledidx -= idx - kHalf - 1;
    }

    hw.leds.Set(ledidx, color, brightness);
}
void LEDRing::apply(Hardware& hw)
{
    for (uint8_t i = 0; i < _brights.size(); i++) {
        set_led(hw, Hardware::LED_RING_A, i, _colors[i].Hex(), _brights[i]);
    }
}

void LEDRing::clear()
{
    infrasonic::Color color;
    _colors.fill(color);
    _brights.fill(0);
}
