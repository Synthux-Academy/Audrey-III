#include "core.h"

#include <functional>
#include <daisysp.h>

#include "hw/sdram_alloc.h"
#include "infrasonic.utils.h"

using namespace infrasonic;
using namespace synthux::audrey;
using namespace daisysp;

Core::Core():
_divider { Divider(kPPQN) }
{};
 
void Core::init(const float sample_rate, const float callback_buffer_size)
{
    _fb_engine.init(sample_rate);
    _fx_engine.init(sample_rate);

    using ED = EchoDelay<kMaxEchoDelaySamp>;
    for (auto i = 0; i < 2; i++) {
        echo_delay_[i] = EchoDelayPtr(SDRAM::allocate<ED>());
        echo_delay_[i]->Init(sample_rate);
        echo_delay_[i]->SetDelayTime(5.0f, true);
        echo_delay_[i]->SetFeedback(0.5f);
        echo_delay_[i]->SetLagTime(0.5f);
    }

    verb_ = VerbPtr(SDRAM::allocate<ReverbSc>());
    verb_->Init(sample_rate);
    verb_->SetFeedback(0.85f);
    verb_->SetLpFreq(12000.0f);

    _clock.init(2000, kPPQN);

    using namespace std::placeholders;
    auto on_clock = std::bind(&Core::_on_clock_tick, this, _1);
    _clock.set_tempo(_tempo.bpm());
    _clock.set_on_tick(on_clock);
    _clock.run();
};

void Core::toggle_external_sync() 
{ 
    _clock.set_external_clock(!_clock.external_clock());
}

void Core::tick(const bool external_tick) 
{ 
    _clock.tick(external_tick);
    _tempo.process();
    _clock.set_tempo(_tempo.bpm());
}
void Core::_on_clock_tick(const bool external_tick) 
{ 

};

void Core::set_reverb_send_norm(const float norm)
{
    verb_mix_ = fclamp(norm, 0.0f, 1.0f);
}
void Core::set_reverb_decay_norm(const float norm)
{
    auto time = fmap(norm, 0.2f, 1.0f);
    verb_->SetFeedback(time);
}

void Core::set_echo_send_norm(const float norm)
{
    echo_send_ = norm;
}
void Core::set_echo_speed_norm(const float norm)
{
    echo_delay_[0]->SetDelayTime(norm * kMaxEchoDelaySec);
    echo_delay_[1]->SetDelayTime(norm * kMaxEchoDelaySec);
}
void Core::set_echo_fb_norm(const float norm)
{
    echo_delay_[0]->SetFeedback(norm);
    echo_delay_[1]->SetFeedback(norm);
}

void Core::set_output_level_norm(const float norm)
{
    output_level_ = fmap(norm, 0.0f, 1.0f, daisysp::Mapping::EXP);
}

void Core::set_mix_norm(const float norm)
{
    _xfade.set_stage(norm);
}

void Core::process(const float* const* in, float** out, size_t size)
{
    float in_a[2] = { 0, 0 };
    float bus0 = 0, bus1 = 0, echo0 = 0, echo1 = 0, verb0 = 0, verb1 = 0;
    float fb0 = 0, fb1 = 0, fx0 = 0, fx1 = 0;

    for (size_t i = 0; i < size; i++) {
        in_a[0] = in[0][i];
        in_a[1] = in[1][i];

        // ---> Engines
        _fb_engine.process(in_a[0], in_a[1], fb0, fb1);
        _fx_engine.process(in_a[0], in_a[1], fx0, fx1);

        _xfade.process(fb0 * .5f, fb1 * .5f, fx0, fx1, bus0, bus1);

        // ---> Reverb
        verb_->Process(bus0, bus1, &verb0, &verb1);
        bus0 -= (bus0 - verb0) * verb_mix_;
        bus1 -= (bus1 - verb1) * verb_mix_;

        // ---> Delay
        echo0 = echo_delay_[0]->Process(bus0 * echo_send_);
        echo1 = echo_delay_[1]->Process(bus1 * echo_send_);
        bus0 = .5f * (bus0 + echo0);
        bus1 = .5f * (bus1 + echo1);

        out[0][i] = SoftLimit(bus0 * output_level_);
        out[1][i] = SoftLimit(bus1 * output_level_);
    }
};
