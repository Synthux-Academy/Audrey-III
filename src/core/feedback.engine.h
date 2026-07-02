#pragma once

#include <memory>
#include <daisysp.h>
#include "biquad.h"
#include "echo.h"
#include "nocopy.h"
#include "feedback.vox.h"

#ifdef __arm__
#include <dev/sdram.h>
#endif

/*
* Derived from infrasonic::FeedbackSynth::FeedbackEngine
* - added multiple voices
* - reverb moved out of the feedback chain
* - namespace changed to synthux::audrey
*/
namespace synthux {
namespace audrey {

class FeedbackEngine {
    public:
        FeedbackEngine() = default;
        ~FeedbackEngine() = default;

        void init(const float sample_rate);

        void set_frequency_norm(const float);
        void set_feedback_norm(const float);
        void set_body_norm(const float norm);

        void set_lpf_norm(const float);
        void set_hpf_norm(const float);

        void set_echo_speed_norm(const float);
        void set_echo_fb_norm(const float);
        void set_echo_send_norm(const float);

        void set_reverb_send_norm(const float);
        void set_reverb_decay_norm(const float);

        void set_output_level_norm(const float);
        void set_input_level_norm(const float);

        void set_active_voxs(const float* values, const uint16_t count);

        void process(float in0, float in1, float &outL, float &outR);

    private:
        NOCOPY(FeedbackEngine)

        std::array<FeedbackVox, 3>  _vox;

        using VerbPtr = std::unique_ptr<daisysp::ReverbSc>;
        VerbPtr verb_;
        float verb_mix_     = 0.0f;

        static constexpr size_t kMaxEchoDelaySec = 5;
        static constexpr size_t kMaxEchoDelaySamp = 48000 * kMaxEchoDelaySec; // long enough for 5s at 48kHz
        using EchoDelayPtr = std::unique_ptr<infrasonic::EchoDelay<kMaxEchoDelaySamp>>;
        EchoDelayPtr echo_delay_[2];
        float echo_send_    = 0.0f;

        float sample_rate_;
        float output_level_ = 0.5f;
        float input_level_  = 0.f;
};

};
};
