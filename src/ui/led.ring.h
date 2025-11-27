#pragma once

#include <array>
#include "color.h"
#include "../hw/hardware.h"

namespace spotykach
{
    class LEDRing
    {
    public:
        LEDRing();
        ~LEDRing() = default;

        void set_hex_color(const uint32_t);
        void set_brightness(const float);
        void fill_brightness(const float brightness);

        void set_segment(float norm_start, float norm_size, const bool sharp = false);

        void set_point_hex_color(const uint32_t);
        void set_point_rgb_color(uint8_t r, uint8_t g, uint8_t b);

        void add_point(float norm_position, const float brightness, const bool sharp = false);
        void add_cluster(float norm_position, const float brightness, const int size = 3);

        void apply(Hardware&, const Hardware::LedId);

        void clear();

    private:
        void _set(const int8_t idx, const infrasonic::Color color, const float brightness, const bool overlay = false);

        static constexpr uint8_t kCount = 32;
        static constexpr uint8_t kUpperBound = kCount - 1;

        std::array<infrasonic::Color, kCount> _colors;
        std::array<float, kCount> _brights;

        infrasonic::Color _segment_color;
        infrasonic::Color _point_color;
        float _segment_brightness;
    };
}
