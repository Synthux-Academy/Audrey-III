#include "animate.h"
#include "daisysp.h"
#include <cmath>

using namespace spotykach;

void Animate::Init(float sample_rate)
{
    samplerate_ = sample_rate;
    phase_ = 0.f;
    phase_inc_ = 0.f;

    correlation_ = 1.f;
    slew_factor_ = 1.f;

    master_random_ = 0.f;
    for(int i=0;i<kNumOuts;i++)
    {
        target_[i] = 0.f;
        output_[i] = 0.f;
    }
}

void Animate::SetRate(float rate)
{
    phase_inc_ = rate / samplerate_;
    float step_time = 1.f / fmaxf(rate, 0.001f);

    float percent = 1.f;
    slew_factor_ = 1.f - expf(-1.f / (step_time * percent * samplerate_));
}

void Animate::SetCorrelation(float norm)
{
    correlation_ = std::clamp(norm, 0.f, 1.f);
}

void Animate::Process()
{
    phase_ += phase_inc_;
    if(phase_ >= 1.f)
    {
        phase_ -= 1.f;
        GenerateNewTargets();
    }

    for(int i=0;i<kNumOuts;i++)
    {
        output_[i] += slew_factor_ * (target_[i] - output_[i]);
    }
}

void Animate::GenerateNewTargets()
{
    master_random_ = daisy::Random::GetFloat(-1.f,1.f);

    for(int i=0;i<kNumOuts;i++)
    {
        float independent = daisy::Random::GetFloat(-1.f,1.f);
        target_[i] = master_random_ * correlation_ + independent * (1.f - correlation_);
    }
}
