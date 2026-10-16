#pragma once
#ifndef INFS_DELAYLINE16_H
#define INFS_DELAYLINE16_H

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace infrasonic {

/**
 * @brief
 * 16-bit fixed-point storage for delay lines.
 *
 * Range is the largest magnitude stored: values outside +-Range saturate,
 * and one step is Range / 32768. A bigger range is more headroom and a
 * higher noise floor (+-8: about -72 dB below 1.0). Stores round to nearest,
 * which keeps signals down to half a step, so a quiet seed in a feedback
 * loop isn't truncated away.
 */
template<int Range>
struct S16 {
    static constexpr float kToS16   = 32768.f / Range;
    static constexpr float kToFloat = Range / 32768.f;

    static inline int16_t from_float(const float x)
    {
        // Compiles to vmaxnm/vminnm/vcvta on the M7
        const float s = fminf(fmaxf(x * kToS16, -32767.f), 32767.f);
        return static_cast<int16_t>(lroundf(s));
    }

    static inline float to_float(const int16_t v)
    {
        return static_cast<float>(v) * kToFloat;
    }
};

/**
 * @brief
 * Delay line with 16-bit storage in a buffer the owner provides, so the
 * buffer can be placed in a chosen RAM region.
 *
 * Same interface and behaviour as daisysp::DelayLine (write pointer moves
 * backwards, linear interpolation), apart from the storage format.
 *
 * @tparam MaxSize Buffer length in samples
 * @tparam Range   Largest magnitude stored, see S16
 */
template<size_t MaxSize, int Range>
class DelayLine16 {
    public:
        using Format = S16<Range>;
        static constexpr size_t kMaxSize = MaxSize;

        DelayLine16() {}
        ~DelayLine16() {}

        /** buf must hold MaxSize samples. Clears it. */
        void Init(int16_t* buf)
        {
            line_ = buf;
            Reset();
        }

        void Reset()
        {
            for(size_t i = 0; i < MaxSize; i++) line_[i] = 0;
            write_ptr_ = 0;
            delay_     = 1;
            frac_      = 0.f;
        }

        inline void SetDelay(size_t delay)
        {
            frac_  = 0.f;
            delay_ = delay < MaxSize ? delay : MaxSize - 1;
        }

        inline void SetDelay(float delay)
        {
            int32_t int_delay = static_cast<int32_t>(delay);
            frac_             = delay - static_cast<float>(int_delay);
            delay_ = static_cast<size_t>(int_delay) < MaxSize ? int_delay
                                                              : MaxSize - 1;
        }

        inline void Write(const float sample)
        {
            line_[write_ptr_] = Format::from_float(sample);
            write_ptr_        = (write_ptr_ - 1 + MaxSize) % MaxSize;
        }

        inline float Read() const
        {
            const float a = Format::to_float(line_[(write_ptr_ + delay_) % MaxSize]);
            const float b = Format::to_float(line_[(write_ptr_ + delay_ + 1) % MaxSize]);
            return a + (b - a) * frac_;
        }

        inline float Read(float delay) const
        {
            int32_t delay_integral   = static_cast<int32_t>(delay);
            float   delay_fractional = delay - static_cast<float>(delay_integral);
            const float a = Format::to_float(line_[(write_ptr_ + delay_integral) % MaxSize]);
            const float b = Format::to_float(line_[(write_ptr_ + delay_integral + 1) % MaxSize]);
            return a + (b - a) * delay_fractional;
        }

    private:
        DelayLine16(const DelayLine16 &other) = delete;
        DelayLine16& operator=(const DelayLine16 &other) = delete;

        float    frac_      = 0.f;
        size_t   write_ptr_ = 0;
        size_t   delay_     = 1;
        int16_t* line_      = nullptr;
};

}

#endif
