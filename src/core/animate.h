#pragma once
#include "daisy_seed.h"

namespace spotykach {
class Animate
{
public:
    void Init(float sample_rate);

    void SetRate(float rate);
    void SetCorrelation(float corr);
    void GenerateNewTargets();

    void Process();

    float GetOut(int index) {
        return output_[index];
    }

private:

    static constexpr int kNumOuts = 3;

    float samplerate_;
    float phase_;
    float phase_inc_;

    float slew_factor_;
    float correlation_;

    float target_[kNumOuts];
    float output_[kNumOuts];
    float master_random_;
};
}
