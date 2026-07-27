#include "led.ring.h"
#include "expose.h"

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

void LEDRing::_set(int8_t idx, const infrasonic::Color color, const float brightness, const bool overlay)
{
    while (idx < 0) idx += kCount;
    while (idx >= kCount) idx -= kCount;
    if (overlay) {
        _colors[idx] += color * (0.85 * brightness + 0.15);
    }
    else {
        _colors[idx] = color;
    }
    
    _brights[idx] = overlay ? _segment_brightness : brightness;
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
