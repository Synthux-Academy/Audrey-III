#pragma once

#include <memory>
#include <daisysp.h>
#include "biquad.h"
#include "feedback.string.h"
#include "softswitch.h"
#include "nocopy.h"

#ifdef __arm__
#include <dev/sdram.h>
#endif

namespace synthux {
namespace audrey {

class FeedbackVox {
    public:
        static constexpr size_t kMaxFeedbackDelaySamp = 12000; // long enough for 250ms @48kHz        

        int ref;

        FeedbackVox() = default;
        ~FeedbackVox() = default;

        void init(const float sample_rate);

        void set_freq_mult(const float);
        void set_base_freq_hz(const float);

        void set_lpf_hz(const float);
        void set_hpf_hz(const float);

        void set_fb_norm(const float);
        void set_fb_delay_samp(const float norm);

        bool is_active() const { return !_switch.is_idle(); };
        void set_active(const bool);
        
        void set_fb_smooth(const bool on) { fb_gain_smmooth_ = on; }

        void process(const float in0, const float in1, float &outL, float &outR);

    private:
        NOCOPY(FeedbackVox)

        void _apply_freq();

        float sample_rate_;

        float fb_gain_ = 0.0f;
        float fb_gain_smooth_coef_;
        float fb_gain_target_ = .5f;
        bool fb_gain_smmooth_ = false;

        float fb_delay_smooth_coef_;
        float fb_delay_samp_ = 1000.f;
        float fb_delay_samp_target_ = 64.f;

        float _freq_mult = 1.f;
        float _base_freq_hz = 440.f; 

        infrasonic::FeedbackString strings_[2];
        daisysp::WhiteNoise noise_;
        daisysp::Overdrive overdrive_[2];
        infrasonic::LPF12 fb_lpf_;
        infrasonic::HPF12 fb_hpf_;

        
        using FBDelayPtr = std::unique_ptr<daisysp::DelayLine<float, kMaxFeedbackDelaySamp>>;
        FBDelayPtr fb_delayline_[2];

        SoftSwitch _switch;
};

}
}
