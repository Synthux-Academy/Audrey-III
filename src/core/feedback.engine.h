#pragma once

#include <daisysp.h>
#include "biquad.h"
#include "nocopy.h"
#include "feedback.vox.h"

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

        void set_input_level_norm(const float);

        void set_active_voxs(const float* values, const uint16_t count);

        void process(float in0, float in1, float &outL, float &outR);

    private:
        NOCOPY(FeedbackEngine)

        std::array<FeedbackVox, 3>  _vox;

        float sample_rate_;
        float input_level_  = 0.f;
};

};
};
