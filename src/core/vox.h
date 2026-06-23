#pragma once

#include <memory>
#include <daisysp.h>
#include "biquad.h"
#include "KarplusString.h"
#include "softswitch.h"
#include "nocopy.h"

#ifdef __arm__
#include <dev/sdram.h>
#endif

namespace synthux {
namespace audrey {

class Vox {
    public:
        Vox() = default;
        ~Vox() = default;

        void init(const float sample_rate);

        void set_freq_mult(const float);
        void set_freq_norm(const float);
        void set_feedback_norm(const float);
        void set_body_norm(const float norm);

        void set_lpf_norm(const float);
        void set_hpf_norm(const float);

        bool is_active() const { return !_on_switch.is_idle(); };
        void set_active(const bool);
        
        void process(const float in0, const float in1, float &outL, float &outR);

    private:
        NOCOPY(Vox)

        // long enough for 250ms at 48kHz
        static constexpr size_t kMaxFeedbackDelaySamp = 12000;

        float sample_rate_;
        float fb_gain_      = 0.0f;

        float fb_delay_smooth_coef_;
        float fb_delay_samp_        = 1000.f;
        float fb_delay_samp_target_ = 64.f;

        float _freq_mult = 1.f;

        infrasonic::KarplusString strings_[2];
        daisysp::WhiteNoise noise_;
        daisysp::DelayLine<float, kMaxFeedbackDelaySamp> fb_delayline_[2];
        daisysp::Overdrive overdrive_[2];

        infrasonic::LPF12 fb_lpf_;
        infrasonic::HPF12 fb_hpf_;

        SoftSwitch _on_switch;
};

}
}
