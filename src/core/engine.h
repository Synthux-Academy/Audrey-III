#pragma once

#include <memory>
#include <daisysp.h>
#include "biquad.h"
#include "reverbsc.h"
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
        static constexpr uint8_t kMinPitch = 16;
        static constexpr uint8_t kMaxPitch = 72;

        Engine() = default;
        ~Engine() = default;

        void init(const float sample_rate);

        void set_gate_open(const bool);
        void set_decay_sec(const float);

        void set_pitch_key(const float);
        void set_frequency_norm(const float);
        void set_feedback_norm(const float);
        void set_body_norm(const float norm);
        void set_stereo_bias(const bool bias);

        void set_lpf_norm(const float);
        void set_hpf_norm(const float);

        void set_reverb_send_norm(const float);
        void set_reverb_decay_norm(const float);

        float envelope() const { return on_mult_; }

        void process(const float inL, const float inR, float &outL, float &outR);
        
    private:
        NOCOPY(Engine)
        void _apply_frequency();
        void _apply_lpf();
        void _apply_hpf();
        void _apply_decay();

        // long enough for 250ms at 48kHz
        static constexpr size_t kMaxFeedbackDelaySamp = 12000;

        float sample_rate_;
        float fb_gain_      = 0.f;
        float verb_mix_     = 0.f;

        float fb_delay_smooth_coef_;
        float fb_delay_samp_        = 1000.f;
        float fb_delay_samp_target_ = 64.f;
        float fb_norm_;

        float freq_norm_;
        float pitch_;
        float base_freq_hz_     = 0.f;

        bool  stereo_bias_      = false;

        float lpf_norm_         = 1.f;
        float hpf_norm_         = 0.f;
        float on_mult_tg_       = 0.f;
        float on_mult_          = 0.f;
        float decay_sec_        = .5f;

        // Target of the on/off gate; smoothed per-sample by _on_smoother with a
        // fast (~10ms) attack and a knob-controlled decay.
        static constexpr float kOnAttackTime = 0.010f;
        synthux::OnePoleSmoother _on_smoother;

        infrasonic::KarplusString strings_[2];
        daisysp::WhiteNoise noise_;
        daisysp::Overdrive overdrive_[2];

        LPF12 fb_lpf_;
        HPF12 fb_hpf_;

        using VerbPtr = std::unique_ptr<synthux::ReverbSc>;
        VerbPtr verb_;

        // Allocated in SDRAM - two of these per Engine is too much for SRAM
        using FbDelayLine = daisysp::DelayLine<float, kMaxFeedbackDelaySamp>;
        using FbDelayLinePtr = std::unique_ptr<FbDelayLine>;
        FbDelayLinePtr fb_delayline_[2];
};

}
}
