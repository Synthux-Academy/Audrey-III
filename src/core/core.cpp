#include "core.h"

#include <functional>
#include <daisysp.h>

#include "infrasonic.utils.h"
#include "hw/sdram_alloc.h"

using namespace synthux::audrey;
using namespace daisysp;

Core::Core():
_divider { Divider(kPPQN, Every::_4th) }
{};

void Core::init(const float sample_rate, const float callback_buffer_size) {
    for (size_t i = 0; i < kVoiceCount; i++) {
        _engines[i].init(sample_rate);
        // Alternate which channel reads the shorter (offset) delay tap so the
        // stacked voices spread across the stereo field.
        _engines[i].set_stereo_bias((i % 2) == 1);
    }

    // Stereo echo on the mixed output, allocated in SDRAM.
    for (auto& echo : _echo_delay) {
        echo = EchoDelayPtr(infrasonic::SDRAM::allocate<EchoDelay>());
        echo->Init(sample_rate);
        echo->SetDelayTime(5.0f, true);
        echo->SetFeedback(0.5f);
        echo->SetLagTime(0.5f);
    }

    // Route the voice-stealing Driver onto the engines. Each voice index owns
    // one engine: a note-on sets that engine's pitch and gates it on, a
    // note-off (or a steal releasing the previous note) gates it off.
    _driver.SetOnNoteOn([this](uint8_t vox, uint8_t note, bool /*steal*/) {
        auto& engine = _voice(vox);
        engine.set_pitch_key(static_cast<float>(note));
        engine.set_on(true);
    });
    _driver.SetOnNoteOff([this](uint8_t vox) {
        _voice(vox).set_on(false);
    });

    // "Pump" ducking envelope on the mixed output: fixed fast attack, one-shot
    // decay to zero. The decay time is set per musical tick in _on_clock_tick.
    _pump_env.Init(sample_rate);
    _pump_env.SetAttackTime(kPumpAttackTime);
    _pump_env.SetSustainLevel(0.f);
    _pump_env.SetDecayTime(0.3f);

    _clock.Init(2000, kPPQN);

    using namespace std::placeholders;
    auto on_clock = std::bind(&Core::_on_clock_tick, this, _1);
    _clock.SetTempo(_tempo.bpm());
    _clock.SetOnTick(on_clock);
    _clock.Run();
};

void Core::toggle_external_sync() 
{ 
    _clock.SetExternalClock(!_clock.ExternalClock());
}

void Core::tick(const bool external_tick) 
{ 
    _clock.Tick(external_tick);
    _tempo.process();
    _clock.SetTempo(_tempo.bpm());
}
void Core::_on_clock_tick(const bool external_tick)
{
    // Stretch the pump decay so one duck spans a 1/4 note at the current tempo.
    const float quarter_sec = 60.0f / _clock.Tempo();
    _pump_env.SetDecayTime(quarter_sec);

    if (_divider.tick()) {
        _pump_env.Retrigger(false);
    }
};

void Core::process(const float* const* in, float** out, size_t size)
{
    float in_a[2] = { 0, 0 };

    for (size_t i = 0; i < size; i++) {
        in_a[0] = in[0][i];
        in_a[1] = in[1][i];

        float mix_l = 0.f;
        float mix_r = 0.f;
        for (size_t e = 0; e < kVoiceCount; e++) {
            float el = 0.f, er = 0.f;
            _engines[e].process(in_a[1], el, er);
            // Voice 0 sits at unity; the secondary voices fold in via the gain.
            const float gain = (e == 0) ? 1.0f : _engine2_gain;
            mix_l += el * gain;
            mix_r += er * gain;
        }

        // ---> Echo delay on the mixed signal (end of the chain).
        // EchoDelay is full-wet; blend it 50/50 with the dry mix.
        const float echo_l = _echo_delay[0]->Process(mix_l * _echo_send);
        const float echo_r = _echo_delay[1]->Process(mix_r * _echo_send);
        mix_l = 0.5f * (mix_l + echo_l);
        mix_r = 0.5f * (mix_r + echo_r);

        // Inversed pump: unity at rest, mix ducked toward (1 - _pump_amnt) on
        // the attack, slowly restored over the decay.
        const float pump_gain = 1.f - _pump_amnt * _pump_env.Process(false);

        out[0][i] = SoftLimit(mix_l * kMixGain * pump_gain);
        out[1][i] = SoftLimit(mix_r * kMixGain * pump_gain);
    }
};

float Core::_wrap01(const float v)
{
    auto w = v - floorf(v);
    return w;
}

void Core::set_on(const bool on)
{
    for (auto& engine : _engines) engine.set_on(on);
}
void Core::set_on_decay_norm(const float norm)
{
    for (auto& engine : _engines) engine.set_on_decay_norm(norm);
}

void Core::set_pitch_key(const float key)
{
    for (auto& engine : _engines) engine.set_pitch_key(key);
}

void Core::set_frequency_norm(const float norm)
{
    for (auto& engine : _engines) engine.set_frequency_norm(norm);
}
void Core::set_body_norm(const float norm)
{
    auto exp_norm = norm * norm;
    _engines[0].set_body_norm(exp_norm);
    // Each secondary voice is offset a further kBodyShift up the wrapped range.
    for (size_t i = 1; i < kVoiceCount; i++)
        _engines[i].set_body_norm(_wrap01(exp_norm + kBodyShift * i));
}
void Core::set_feedback_norm(const float norm)
{
    // Each secondary voice pulls a further kFeedbackShift below the primary.
    for (size_t i = 0; i < kVoiceCount; i++)
        _engines[i].set_feedback_norm(std::max(norm - kFeedbackShift * i, 0.f));
}
void Core::set_hpf_norm(const float norm)
{
    for (auto& engine : _engines) engine.set_hpf_norm(norm);
}
void Core::set_lpf_norm(const float norm)
{
    for (auto& engine : _engines) engine.set_lpf_norm(norm);
}
void Core::set_reverb_send_norm(const float norm)
{
    for (auto& engine : _engines) engine.set_reverb_send_norm(norm);
}
void Core::set_reverb_decay_norm(const float norm)
{
    for (auto& engine : _engines) engine.set_reverb_decay_norm(norm);
}
void Core::set_echo_fb_norm(const float norm)
{
    for (auto& echo : _echo_delay) echo->SetFeedback(norm);
}
void Core::set_echo_send_norm(const float norm)
{
    _echo_send = norm * norm;
}
void Core::set_echo_speed_norm(const float norm)
{
    auto exp_norm = norm * norm;
    for (auto& echo : _echo_delay) echo->SetDelayTime(exp_norm);
}
void Core::set_input_level_norm(const float norm)
{
    for (auto& engine : _engines) engine.set_input_level_norm(norm);
}

void Core::set_output_level_norm(const float norm)
{
    auto exp_norm = norm * norm;
    for (auto& engine : _engines) engine.set_output_level_norm(exp_norm);
}
void Core::set_engine2_amount_norm(const float norm)
{
    auto exp_norm = norm * norm;
    _engine2_gain = exp_norm;

    // Past the halfway point, start splitting the LP/HP cutoffs apart for L/R,
    // growing linearly up to kMaxFilterStereoShiftHz. Same shift on every engine.
    auto shift_hz = fmaxf(0.f, (exp_norm - 0.5f) * 2.f) * kMaxFilterStereoShiftHz;
    for (auto& engine : _engines) engine.set_filter_stereo_shift_hz(shift_hz);
}
void Core::set_pump_amnt_norm(const float norm)
{
    _pump_amnt = fclamp(norm * norm, 0.f, 1.f);
}
void Core::note_on(const uint8_t note)
{
    _driver.NoteOn(note);
}
void Core::note_off(const uint8_t note)
{
    _driver.NoteOff(note);
}
void Core::all_notes_off()
{
    _driver.AllOff();
}
infrasonic::FeedbackSynth::Engine& Core::_voice(const uint8_t index)
{
    return _engines[index];
}
