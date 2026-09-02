#include "core.h"

#include <functional>
#include <daisysp.h>

#include "infrasonic.utils.h"

using namespace synthux::audrey;
using namespace daisysp;

Core::Core():
_divider { Divider(kPPQN, Every::_4th) }
{};

void Core::init(const float sample_rate, const float callback_buffer_size) {
    _engine.init(sample_rate);
    _engine2.init(sample_rate);

    _engine.set_stereo_bias(false);
    _engine2.set_stereo_bias(true);

    // Route the voice-stealing Driver onto the two engines. Each voice index
    // owns one engine: a note-on sets that engine's pitch and gates it on,
    // a note-off (or a steal releasing the previous note) gates it off.
    _driver.SetOnNoteOn([this](uint8_t vox, uint8_t note, bool /*steal*/) {
        auto& engine = _voice(vox);
        engine.set_pitch_key(static_cast<float>(note));
        engine.set_on(true);
    });
    _driver.SetOnNoteOff([this](uint8_t vox) {
        _voice(vox).set_on(false);
    });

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
    _engine.set_pump_decay_sec(quarter_sec);
    _engine2.set_pump_decay_sec(quarter_sec);

    if (_divider.tick()) {
        _engine.pump();
        _engine2.pump();
    }
};

void Core::process(const float* const* in, float** out, size_t size)
{
    float in_a[2] = { 0, 0 };
    float out_a[2] = { 0, 0 };
    float out_b[2] = { 0, 0 };

    for (size_t i = 0; i < size; i++) {
        in_a[0] = in[0][i];
        in_a[1] = in[1][i];

        _engine.process(in_a[1], out_a[0], out_a[1]);
        _engine2.process(in_a[1], out_b[0], out_b[1]);

        float mix_l = out_a[0] + out_b[0] * _engine2_gain;
        float mix_r = out_a[1] + out_b[1] * _engine2_gain;

        out[0][i] = SoftLimit(mix_l * kMixGain);
        out[1][i] = SoftLimit(mix_r * kMixGain);
    }
};

float Core::_wrap01(const float v)
{
    auto w = v - floorf(v);
    return w;
}

void Core::set_on(const bool on)
{
    _engine.set_on(on);
    _engine2.set_on(on);
}
void Core::set_on_decay_norm(const float norm)
{
    _engine.set_on_decay_norm(norm);
    _engine2.set_on_decay_norm(norm);
}

void Core::set_pitch_key(const float key)
{
    _engine.set_pitch_key(key);
    _engine2.set_pitch_key(key);
}

void Core::set_frequency_norm(const float norm)
{
    _engine.set_frequency_norm(norm);
    _engine2.set_frequency_norm(norm);
}
void Core::set_body_norm(const float norm)
{
    auto exp_norm = norm * norm;
    _engine.set_body_norm(exp_norm);
    _engine2.set_body_norm(_wrap01(exp_norm + kBodyShift));
}
void Core::set_feedback_norm(const float norm)
{
    _engine.set_feedback_norm(norm);
    _engine2.set_feedback_norm(std::max(norm - kFeedbackShift, 0.f));
}
void Core::set_hpf_norm(const float norm)
{
    _engine.set_hpf_norm(norm);
    _engine2.set_hpf_norm(norm);
}
void Core::set_lpf_norm(const float norm)
{
    _engine.set_lpf_norm(norm);
    _engine2.set_lpf_norm(norm);
}
void Core::set_reverb_send_norm(const float norm)
{
    _engine.set_reverb_send_norm(norm);
    _engine2.set_reverb_send_norm(norm);
}
void Core::set_reverb_decay_norm(const float norm)
{
    _engine.set_reverb_decay_norm(norm);
    _engine2.set_reverb_decay_norm(norm);
}
void Core::set_echo_fb_norm(const float norm)
{
    _engine.set_echo_fb_norm(norm);
    _engine2.set_echo_fb_norm(norm);
}
void Core::set_echo_send_norm(const float norm)
{
    auto exp_norm = norm * norm;
    _engine.set_echo_send_norm(exp_norm);
    _engine2.set_echo_send_norm(exp_norm);
}
void Core::set_echo_speed_norm(const float norm)
{
    auto exp_norm = norm * norm;
    _engine.set_echo_speed_norm(exp_norm);
    _engine2.set_echo_speed_norm(exp_norm);
}
void Core::set_input_level_norm(const float norm)
{
    _engine.set_input_level_norm(norm);
    _engine2.set_input_level_norm(norm);
}

void Core::set_output_level_norm(const float norm)
{
    auto exp_norm = norm * norm;
    _engine.set_output_level_norm(exp_norm);
    _engine2.set_output_level_norm(exp_norm);
}
void Core::set_engine2_amount_norm(const float norm)
{
    auto exp_norm = norm * norm;
    _engine2_gain = exp_norm;

    // Past the halfway point, start splitting the LP/HP cutoffs apart for L/R,
    // growing linearly up to kMaxFilterStereoShiftHz. Same shift on both engines.
    auto shift_hz = fmaxf(0.f, (exp_norm - 0.5f) * 2.f) * kMaxFilterStereoShiftHz;
    _engine.set_filter_stereo_shift_hz(shift_hz);
    _engine2.set_filter_stereo_shift_hz(shift_hz);
}
void Core::set_pump_amnt_norm(const float norm)
{
    auto exp_norm = norm * norm;
    _engine.set_pump_amnt_norm(exp_norm);
    _engine2.set_pump_amnt_norm(exp_norm);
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
    return index == 0 ? _engine : _engine2;
}
