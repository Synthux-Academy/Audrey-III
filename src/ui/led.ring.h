#pragma once

#include <array>
#include "color.h"
#include "hw/hardware.h"

namespace synthux {
namespace audrey {

class LEDRing {
public:
    LEDRing();
    ~LEDRing() = default;

    void set_color(const infrasonic::Color);
    void set_hex_color(const uint32_t);
    void set_brightness(const float);
    void fill_brightness(const float brightness);

    void set_segment(float norm_start, float norm_size, const bool sharp = false);

    void set_point_hex_color(const uint32_t);
    void set_point_rgb_color(uint8_t r, uint8_t g, uint8_t b);

    void add_point(float norm_position, const float brightness, const bool sharp = false);

    // Additively blends a soft multi-LED glow onto the ring, colored as a gradient
    // from `edge_color` (at the glow's outer falloff) to `core_color` (at its center).
    // `width` is in LED-step units (1 => the LEDs immediately adjacent to the center
    // get ~60% weight, two steps out ~20%); wider glows overlap/merge with neighbors,
    // which is how reverb-driven "smearing" is achieved. Multiple calls blend
    // additively so overlapping glows brighten/merge rather than replace one another.
    void add_glow(float norm_position, const float intensity, const float width, const infrasonic::Color& core_color, const infrasonic::Color& edge_color);

    // Sets one physical LED directly by index (0..kCount-1, wrapped), bypassing
    // the segment/point/glow blending above. For effects that compute every
    // LED's final color themselves (e.g. a full custom animation) rather than
    // composing it from the ring's segment/point/glow primitives.
    void set_pixel(uint8_t idx, const infrasonic::Color& color, const float brightness = 1.f);

    void apply(Hardware&);

    void clear();

private:
    void _set(const int8_t idx, const infrasonic::Color color, const float brightness, const bool overlay = false);
    int8_t _wrap(int32_t idx) const;

    static constexpr uint8_t kCount = 32;
    static constexpr uint8_t kUpperBound = kCount - 1;

    std::array<infrasonic::Color, kCount> _colors;
    std::array<float, kCount> _brights;

    infrasonic::Color _segment_color;
    infrasonic::Color _point_color;
    float _segment_brightness;
};

};
};