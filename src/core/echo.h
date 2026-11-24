#pragma once
#ifndef INFS_ECHODELAY_H
#define INFS_ECHODELAY_H
#include "delayline16.h"
#include <daisysp.h>

#include "biquad.h"
#include "infrasonic.utils.h"

namespace infrasonic {

/**
 * @brief
 * Tape-ish echo delay.
 *   - Feedback is unbounded, but signal is soft-clipped
 *   - Output is full-wet, should be mixed with dry signal externally
 *   - 16-bit delay storage in a buffer the owner provides
 *
 * @tparam MaxLength Max length of delay in samples
 */
template<size_t MaxLength>
class EchoDelay {

    public:

        EchoDelay() {}
        ~EchoDelay() {}

        /** buf holds MaxLength samples of delay storage; Init() clears it. */
        void Init(float sample_rate, int16_t *buf)
        {
            sample_rate_ = sample_rate;
            delayLine_.Init(buf);
            bpf_.Init(sample_rate);
            bpf_.SetParams(800.0f, 0.f);
            SetJumpFadeTime(0.03f);
        }

        /**
         * @brief How long JumpDelayTime() crossfades from the old time to the new, in seconds
         */
        void SetJumpFadeTime(const float time_s)
        {
            jump_fade_step_ = 1.f / (time_s * sample_rate_);
        }

        /**
         * @brief Set the approximate lag time (smoothing) for delay time changes, in seconds
         */
        void SetLagTime(const float time_s)
        {
            delay_smooth_coef_ = onepole_coef(time_s, sample_rate_);
        }

        /**
         * @brief Set the Delay Time in seconds
         *
         * @param time_s Delay time in seconds. Will be truncated to MaxLength.
         * @param immediately If true, sets delay time immediately with no smoothing.
         */
        void SetDelayTime(const float time_s, bool immediately = false)
        {
            delay_time_target_ = time_s;
            if (immediately) delay_time_current_ = time_s;
            jump_pending_ = false;
        }

        /**
         * @brief 
         * Move to a new delay time by crossfading from the old read position to
         * the new one, instead of gliding there. A glide sweeps the read head across the
         * buffer, a pitch-shifted squeal that the feedback then repeats; the crossfade
         * has no sweep. A jump asked for during a crossfade starts once it ends, and
         * only the latest one counts.
         */
        void JumpDelayTime(const float time_s)
        {
            jump_time_    = time_s;
            jump_pending_ = time_s != delay_time_target_;
        }

        /**
         * @brief
         * Set the feedback amount (linear multiplier).
         * This can be >1 in magnitude for saturated swells, or negative.
         *
         * NOTE: This is not internally smoothed. Use external smoothing if desired.
         *
         * @param feedback
         */
        void SetFeedback(const float feedback)
        {
            feedback_ = feedback;
        }

        inline float Process(const float in)
        {
            float out;
            if (jump_pending_ && jump_fade_ >= 1.f) {
                jump_pending_       = false;
                jump_from_          = delay_time_current_;
                delay_time_current_ = jump_time_;
                delay_time_target_  = jump_time_;
                jump_fade_          = 0.f;
            }
            daisysp::fonepole(delay_time_current_, delay_time_target_, delay_smooth_coef_);
            delayLine_.SetDelay(delay_time_current_ * sample_rate_);
            out = delayLine_.Read();
            if (jump_fade_ < 1.f) {
                // Before the filter and the clip, so they see one continuous signal,
                // and the feedback gets the crossfade too
                const float from_samp = fminf(jump_from_ * sample_rate_, static_cast<float>(MaxLength - 1));
                const float from      = delayLine_.Read(from_samp);
                out = from + (out - from) * jump_fade_;
                jump_fade_ += jump_fade_step_;
            }
            out = bpf_.Process(out);
            out = daisysp::SoftClip(out);
            // The input is soft-clipped too: the bus can peak well above 1 (hot
            // voices with reverb), which overflowed the 16-bit line's range and
            // clipped it hard
            delayLine_.Write(out * feedback_ + daisysp::SoftClip(in));
            return out;
        }

    private:

        EchoDelay(const EchoDelay &other) = delete;
        EchoDelay(EchoDelay &&other) = delete;
        EchoDelay& operator=(const EchoDelay &other) = delete;
        EchoDelay& operator=(EchoDelay &&other) = delete;

        float sample_rate_;
        float delay_time_current_;
        float delay_time_target_;
        float delay_smooth_coef_;

        float feedback_;

        // Crossfade of JumpDelayTime(): 0 -> 1 from the old read position (jump_from_)
        // to the new one; 1 when none is running
        float jump_time_      = 0.f;
        float jump_from_      = 0.f;
        float jump_fade_      = 1.f;
        float jump_fade_step_ = 1.f;
        bool  jump_pending_   = false;

        // Holds the soft-clipped input (<= 1) plus the soft-clipped output
        // (<= 1) times the feedback (<= 0.95 from Core; keep it below 1), so
        // it stays within +-1.95 and +-2 never saturates. One step is about
        // -84 dB below 1.0.
        DelayLine16<MaxLength, 2> delayLine_;
        BPF12 bpf_;
};

}

#endif
