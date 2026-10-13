#include "core.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <daisysp.h>

#include "infrasonic.utils.h"
#include "hw/sdram_alloc.h"

using namespace synthux::audrey;
using namespace daisysp;

namespace {
    // Peak follower: rises at the attack rate, falls at the decay rate. Kept
    // separate from OnePoleSmoother, whose snap-to-target deadzone is meant
    // for control values and would let a quiet waveform drag the envelope
    // down to the instantaneous sample.
    inline float follow(float& env, const float x, const float attack_kof, const float decay_kof)
    {
        env += (x > env ? attack_kof : decay_kof) * (x - env);
        return env;
    }
}

Core::Core():
_divider            { Divider(48, Every::_4th) },
_in_level           { 1.f},
_out_level_norm     { .5f },
_max_pump_sec       { .5f },
_pump_duration_norm { .5f },
_output_level       { 0.f },
_output_brightness  { 0.f },
_hf_split_state     { 0.f },
_total_env          { 0.f },
_hf_env             { 0.f },
_diverse_timbre     { true },
_auto_pump          { true }
{};

void Core::init(const float sample_rate, const float callback_rate) {
    _voice_fb_mod_note.fill(0xff);
    for (size_t i = 0; i < kVoiceCount; i++) {
        _engines[i].init(sample_rate, callback_rate);
        _engines[i].set_stereo_bias(i % 2);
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
    _dispatcher.set_on_note_on([this](uint8_t vox, uint8_t note, bool steal) {
        auto& engine = _voice(vox);
        using E = infrasonic::FeedbackSynth::Engine;
        // The droning voice, the only one on, glides to the new note: its pitch, feedback and body
        const auto is_drone_glide = !steal && _dispatcher.is_stashing() && _dispatcher.note_count() == 1;
        
        const auto glide = is_drone_glide ? kDroneGlideSec : E::kPitchSmoothSec;
        engine.set_feedback_smooth_sec(is_drone_glide ? kDroneGlideSec : E::kFeedbackSmoothSec);
        engine.set_body_smooth_sec(is_drone_glide ? kDroneGlideSec : E::kBodySmoothSec);
        // A stolen voice drops out before taking the new note
        if (steal) engine.steal(static_cast<float>(note));
        else engine.set_pitch_key(static_cast<float>(note), glide);
        // Another note's pressure doesn't carry over to this one. A stolen voice
        // drops it at once (it's dropping out anyway), a ringing free one fades it.
        if (_voice_fb_mod_note[vox] != note) {
            _voice_fb_mod_note[vox] = note;
            _voice_fb_mod_tg[vox] = 0.f;
            if (steal) {
                _voice_fb_mod[vox] = 0.f;
                _voice_fb_mod_fading[vox] = false;
                _apply_voice_feedback(vox);
            }
            else if (_voice_fb_mod[vox] > 0.f) _voice_fb_mod_fading[vox] = true;
        }
        engine.set_gate_open(true);
    });
    _dispatcher.set_on_note_off([this](uint8_t vox) {
        _voice(vox).set_gate_open(false);
    });

    _duck.init(sample_rate);
    _level_follower.init(sample_rate, kLevelAttackTime, kLevelDecayTime);

    _hf_split_kof      = std::clamp(TWOPI_F * kBrightSplitHz / sample_rate, 0.f, 1.f);
    _bright_attack_kof = 1.f / (kBrightAttackTime * sample_rate);
    _bright_decay_kof  = 1.f / (kBrightDecayTime * sample_rate);
    _voice_attack_kof  = 1.f / (kVoiceLevelAttackTime * sample_rate);
    _voice_decay_kof   = 1.f / (kVoiceLevelDecayTime * sample_rate);
    _voice_mod_fade_kof = 1.f / (kVoiceModFadeTime * callback_rate);

    _gate_hold_samples       = static_cast<uint32_t>(kGateHoldTime * sample_rate);
    _gate_detect_attack_kof  = 1.f / (kGateDetectAttack * sample_rate);
    _gate_detect_release_kof = 1.f / (kGateDetectRelease * sample_rate);
    _gate_fade_in_kof        = 1.f / (kGateFadeIn * sample_rate);
    _gate_fade_out_kof       = 1.f / (kGateFadeOut * sample_rate);

    _clock.Init(2000, 48);

    using namespace std::placeholders;
    auto on_clock = std::bind(&Core::_on_clock_tick, this, _1);
    _clock.SetTempo(_tempo.bpm());
    _clock.SetOnTick(on_clock);
    _clock.Run();
};
void Core::process(const float* const* in, float** out, size_t size)
{
    float inL, inR;

    for (uint8_t e = 0; e < kVoiceCount; e++) {
        if (!_voice_fb_mod_fading[e]) continue;
        auto& mod = _voice_fb_mod[e];
        mod += (_voice_fb_mod_tg[e] - mod) * _voice_mod_fade_kof;
        if (std::fabs(_voice_fb_mod_tg[e] - mod) < 1e-4f) {
            mod = _voice_fb_mod_tg[e];
            _voice_fb_mod_fading[e] = false;
        }
        _apply_voice_feedback(e);
    }
    for (auto& e : _engines) e.apply_params();

    for (size_t i = 0; i < size; i++) {
        // Input noise gate: open above the open level, close after the hold once
        // below the close level, fade so it doesn't click
        follow(_gate_detect, std::max(std::fabs(in[0][i]), std::fabs(in[1][i])),
               _gate_detect_attack_kof, _gate_detect_release_kof);
        if (_gate_detect >= kGateOpenLevel) _gate_open = true;
        if (_gate_open) {
            if (_gate_detect >= kGateCloseLevel) _gate_hold = _gate_hold_samples;
            else if (_gate_hold > 0) _gate_hold--;
            else _gate_open = false;
        }
        follow(_gate_gain, _gate_open ? 1.f : 0.f, _gate_fade_in_kof, _gate_fade_out_kof);

        inL = in[0][i] * _in_level * _gate_gain;
        inR = in[1][i] * _in_level * _gate_gain;

        float mix_l = 0.f;
        float mix_r = 0.f;
        float post_distortion = 0.f;
        for (size_t e = 0; e < kVoiceCount; e++) {
            float el = 0.f, er = 0.f;
            _engines[e].process(inL, inR, el, er);
            // Voice 0 sits at unity; the secondary voices fold in via the gain.
            mix_l += el;
            mix_r += er;
            follow(_voice_level[e], std::max(std::fabs(el), std::fabs(er)), _voice_attack_kof, _voice_decay_kof);
            post_distortion += _engines[e].post_distortion();
        }

        // Metered pre-echo/pump/output-level, so it reflects the engines'
        // own feedback+distortion buildup and not unrelated controls
        // (OUTPUT level, echo send, the rhythmic pump duck).
        const auto sample_peak = std::max(std::fabs(mix_l), std::fabs(mix_r));
        _output_level = _level_follower.process(sample_peak);

        // Brightness reads the pre-filter, post-overdrive signal instead of
        // the mix: measured downstream, opening the HPF would strip lows out
        // of the denominator and read as distortion that isn't there.
        _hf_split_state += _hf_split_kof * (post_distortion - _hf_split_state);
        follow(_total_env, std::fabs(post_distortion), _bright_attack_kof, _bright_decay_kof);
        follow(_hf_env, std::fabs(post_distortion - _hf_split_state), _bright_attack_kof, _bright_decay_kof);

        _pump_mult = _duck.process();
        if (_swap_pump) {
            // Inversed pump: unity at rest, mix ducked toward (1 - _pump_amnt) on
            // the attack, slowly restored over the decay.
            
            mix_l *= _pump_mult;
            mix_r *= _pump_mult;

            // ---> Echo delay on the mixed signal (end of the chain).
            // EchoDelay is full-wet; blend it 50/50 with the dry mix.
            const float echo_l = _echo_delay[0]->Process(mix_l * _echo_send);
            const float echo_r = _echo_delay[1]->Process(mix_r * _echo_send);
            mix_l = 0.5f * (mix_l + echo_l);
            mix_r = 0.5f * (mix_r + echo_r);
            auto mult = kMixGain * _out_level_norm;

            out[0][i] = SoftLimit(mix_l) * mult;
            out[1][i] = SoftLimit(mix_r) * mult;
        }
        else {
            // ---> Echo delay on the mixed signal (end of the chain).
            // EchoDelay is full-wet; blend it 50/50 with the dry mix.
            const float echo_l = _echo_delay[0]->Process(mix_l * _echo_send);
            const float echo_r = _echo_delay[1]->Process(mix_r * _echo_send);
            mix_l = 0.5f * (mix_l + echo_l);
            mix_r = 0.5f * (mix_r + echo_r);

            // Inversed pump: unity at rest, mix ducked toward (1 - _pump_amnt) on
            // the attack, slowly restored over the decay.
            auto mult = kMixGain * _pump_mult * _out_level_norm;

            out[0][i] = SoftLimit(mix_l) * mult;
            out[1][i] = SoftLimit(mix_r) * mult;
        }
    }

    // Once per block - the envelopes are far slower than a block, and this
    // keeps the divide out of the per-sample path.
    _output_brightness = _total_env > kBrightFloor
                       ? std::clamp(_hf_env / _total_env, 0.f, 1.f)
                       : 0.f;
};

void Core::reset()
{
    _dispatcher.all_off();
    for (auto& e : _engines) e.release_quickly();
}

void Core::pump()
{
    _duck.trigger();
}

void Core::tick() 
{ 
    _clock.Tick(false);
    _clock.SetTempo(_tempo.bpm());
}

void Core::_on_clock_tick(const bool external_tick)
{
    const float quarter_sec = 60.0f / _clock.Tempo();
    _max_pump_sec = quarter_sec;

    if (_divider.tick() && _auto_pump) {
        _apply_pump_duration();
        pump();
    }
};
void Core::set_decay_norm(const float norm)
{
    // How long a note takes to die out after its plate is let go
    auto sec = fmap(norm, 0.01f, infrasonic::FeedbackSynth::Engine::kMaxDecaySec);
    for (auto& e : _engines) e.set_decay_sec(sec);
}

void Core::set_pitch_key(const float key)
{
    for (auto& engine : _engines) engine.set_pitch_key(key);
}
void Core::set_tune_norm(const float norm)
{
    for (auto& engine : _engines) engine.set_tune_norm(norm);
}

static float wrap01(const float v)
{
    auto w = v - floorf(v);
    return w;
}
void Core::set_body_norm(const float norm)
{
    _body_norm = norm * norm;
    _apply_body();
}
void Core::_apply_body()
{
    if (_diverse_timbre) {
        _engines[0].set_body_norm(_body_norm);
        for (size_t i = 1; i < kVoiceCount; i++) {
            _engines[i].set_body_norm(wrap01(_body_norm + kBodyShift * i));
        }
    }
    else {
        for (auto& e: _engines) e.set_body_norm(_body_norm);
    }
}
void Core::set_feedback_norm(const float norm)
{
    _fb_norm = norm;
    _apply_feedback();
}
void Core::set_feedback_mod_norm(const float norm)
{
    _fb_mod_norm = norm;
    _apply_feedback();
}
void Core::set_note_feedback_mod_norm(const uint8_t note, const float norm)
{
    for (uint8_t i = 0; i < kVoiceCount; i++) {
        if (_dispatcher.note(i) != note || _voice_fb_mod_tg[i] == norm) continue;
        _voice_fb_mod_note[i] = note;
        _voice_fb_mod_tg[i] = norm;
        // A fading voice picks the new pressure up on the way, in process()
        if (_voice_fb_mod_fading[i]) continue;
        _voice_fb_mod[i] = norm;
        _apply_voice_feedback(i);
    }
}
float Core::_voice_feedback_norm(const uint8_t index) const
{
    const auto mod = std::max(_fb_mod_norm, _voice_fb_mod[index]);
    return std::clamp(_fb_norm + (1.f - _fb_norm) * mod, 0.f, 1.f);
}
float Core::feedback_norm() const
{
    auto max_fb = 0.f;
    for (uint8_t i = 0; i < kVoiceCount; i++) max_fb = std::max(max_fb, _voice_feedback_norm(i));
    return max_fb;
}
void Core::_apply_feedback()
{
    for (uint8_t i = 0; i < kVoiceCount; i++) _apply_voice_feedback(i);
}
void Core::_apply_voice_feedback(const uint8_t index)
{
    auto fb = _voice_feedback_norm(index);
    // Each secondary voice pulls a further kFeedbackShift below the primary.
    if (_diverse_timbre) fb = std::max(fb - kFeedbackShift * index, 0.f);
    _engines[index].set_feedback_norm(fb);
}
void Core::set_diverse_timbre(const bool diverse)
{
    _diverse_timbre = diverse;
    _apply_body();
    _apply_feedback();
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
void Core::set_reverb_feedback(const float feedback)
{
    for (auto& e : _engines) e.set_reverb_feedback(feedback);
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
    auto exp_norm = infrasonic::map(norm * norm, 0.f, 1.f, .05f, 5.f);
    for (auto& echo : _echo_delay) echo->SetDelayTime(exp_norm);
}

void Core::set_input_level_norm(const float norm)
{
    _in_level = fmap(norm, 0.0f, 4.0f, daisysp::Mapping::EXP);
}
void Core::set_output_level_norm(const float norm)
{
    _out_level_norm = norm * norm;
}
void Core::set_pump_amnt_norm(const float norm)
{
    _duck.set_amnt_norm(norm);
}
void Core::set_pump_duration_norm(const float norm)
{
    _pump_duration_norm = norm;
    _apply_pump_duration();
}
void Core::_apply_pump_duration()
{
    auto sec = infrasonic::map(_pump_duration_norm, .02f, .98f, .1f, 5.f);
    if (_auto_pump && sec > _max_pump_sec) sec = _max_pump_sec;
    _duck.set_time_sec(sec);
}
void Core::toggle_auto_pump()
{
    _auto_pump = !_auto_pump;
    _apply_pump_duration();
}

void Core::note_on(const uint8_t note)
{
    _dispatcher.note_on(note);
}
void Core::note_off(const uint8_t note)
{
    _dispatcher.note_off(note);
}
void Core::all_notes_off()
{
    _dispatcher.all_off();
}

float Core::envelope() const
{
    auto max_envelope = 0.f;
    for (auto& e: _engines) max_envelope = std::max(max_envelope, e.envelope());
    return max_envelope;
}

float Core::note_envelope(const uint8_t note) const
{
    auto max_envelope = 0.f;
    for (uint8_t i = 0; i < kVoiceCount; i++) {
        if (_dispatcher.note(i) == note) max_envelope = std::max(max_envelope, _engines[i].envelope());
    }
    return max_envelope;
}

float Core::note_level(const uint8_t note) const
{
    auto max_level = 0.f;
    for (uint8_t i = 0; i < kVoiceCount; i++) {
        if (_dispatcher.note(i) == note) max_level = std::max(max_level, _voice_level[i]);
    }
    return max_level;
}

float Core::pump_gain() const
{
    return _pump_mult;
}

infrasonic::FeedbackSynth::Engine& Core::_voice(const uint8_t index)
{
    return _engines[index];
}
