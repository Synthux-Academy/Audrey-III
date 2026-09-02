#pragma once

#include <memory>
#include <daisysp.h>
#include "biquad.h"
#include "echo.h"
#include "KarplusString.h"
#include "nocopy.h"
#include "smooth.h"

#ifdef __arm__
#include <dev/sdram.h>
#endif

namespace infrasonic {
namespace FeedbackSynth {

class Engine {
    public:
        static constexpr uint8_t kMinPitch = 72;
        static constexpr uint8_t kMaxPitch = 72;

        Engine() = default;
        ~Engine() = default;

        void init(const float sample_rate);

        void set_on(const bool);
        // Fall time of the on/off gate ramp: norm 0..1 -> 10ms..1.5s (exp).
        void set_on_decay_norm(const float);

        void set_pitch_key(const float);
        void set_frequency_norm(const float);
        void set_feedback_norm(const float);
        void set_body_norm(const float norm);
        void set_freq_shift_norm(const float norm);
        void set_stereo_bias(const bool bias);

        void set_lpf_norm(const float);
        void set_hpf_norm(const float);
        // Hz: shifts the LPF/HPF cutoffs apart between L and R (L up, R down)
        void set_filter_stereo_shift_hz(const float hz);

        void set_echo_speed_norm(const float);
        void set_echo_fb_norm(const float);
        void set_echo_send_norm(const float);

        void set_reverb_send_norm(const float);
        void set_reverb_decay_norm(const float);

        void set_output_level_norm(const float);
        void set_input_level_norm(const float);

        void set_pump_amnt_norm(const float);
        void set_pump_decay_sec(const float);
        void pump();

        void process(float in, float &outL, float &outR);

    private:
        NOCOPY(Engine)
        void _apply_frequency();
        void _apply_lpf();
        void _apply_hpf();

        // long enough for 250ms at 48kHz
        static constexpr size_t kMaxFeedbackDelaySamp = 12000;
        // long enough for 5s at 48kHz
        static constexpr size_t kMaxEchoDelaySamp = 48000 * 5;

        float sample_rate_;
        float fb_gain_      = 0.f;
        float echo_send_    = 0.f;
        float verb_mix_     = 0.f;
        float output_level_ = .5f;
        float input_level_  = 0.f;

        float fb_delay_smooth_coef_;
        float fb_delay_samp_        = 1000.f;
        float fb_delay_samp_target_ = 64.f;

        float freq_norm_;
        float pitch_;
        float base_freq_hz_     = 0.f;
        float freq_shift_mult_  = 1.f;

        bool  stereo_bias_      = false;

        float lpf_norm_         = 1.f;
        float hpf_norm_         = 0.f;
        float filter_shift_hz_  = 0.f;

        // Target of the on/off gate; smoothed per-sample by _on_smoother with a
        // fast (~10ms) attack and a knob-controlled decay.
        static constexpr float kOnAttackTime = 0.010f;
        float _on_mult          = 0.f;
        synthux::OnePoleSmoother _on_smoother;

        // Sidechain-style "pump" envelope. Retriggered by pump() on musical
        // divisions: the fixed ~15ms attack ducks the output, then the decay
        // (stretched per-tick via set_pump_decay_sec) slowly restores it.
        // Applied inversed: gain = 1 - pump_amnt_ * env.
        static constexpr float kPumpAttackTime = 0.015f;
        float pump_amnt_        = 0.f;
        daisysp::Adsr pump_env_;

        infrasonic::KarplusString strings_[2];
        daisysp::WhiteNoise noise_;
        daisysp::Overdrive overdrive_[2];

        LPF12 fb_lpf_;
        HPF12 fb_hpf_;

        using VerbPtr = std::unique_ptr<daisysp::ReverbSc>;
        VerbPtr verb_;

        using EchoDelayPtr = std::unique_ptr<EchoDelay<kMaxEchoDelaySamp>>;
        EchoDelayPtr echo_delay_[2];

        // Allocated in SDRAM - two of these per Engine is too much for SRAM
        using FbDelayLine = daisysp::DelayLine<float, kMaxFeedbackDelaySamp>;
        using FbDelayLinePtr = std::unique_ptr<FbDelayLine>;
        FbDelayLinePtr fb_delayline_[2];
};

}
}
