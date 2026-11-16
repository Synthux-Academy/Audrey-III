#include "core.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <daisysp.h>

#include "infrasonic.utils.h"
#include "hw/mem_sections.h"

#include "expose.h"

using namespace synthux::audrey;
using namespace daisysp;
using infrasonic::FeedbackSynth::Engine;

// Delay storage, all in internal RAM: the reverbs and feedback lines are float,
// the echo 16-bit. The reverbs fill D2 SRAM (hw/mem_sections.h), everything
// else is plain .bss in AXI SRAM:
//   AXI SRAM  echo L + R and the voices' feedback lines (308,736 bytes); with
//             the rest of .bss 494,224 of 524,288
//   D2 SRAM   the voices' reverbs                       246,528 of 262,144
namespace {
    constexpr size_t kFeedbackSamples = Engine::kMaxFeedbackDelaySamp;
    constexpr size_t kReverbSamples   = daisysp::kReverbScLoFiBufSamples;
    constexpr size_t kEchoSamples     = Core::kMaxEchoDelaySamp;
    constexpr size_t kVoices          = 3; // Core::kVoiceCount, checked in init()

           int16_t echo_mem[2][kEchoSamples];
           float   voice_feedback[kVoices][2][kFeedbackSamples];
    MEM_D2 float   voice_reverb[kVoices][kReverbSamples];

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
_max_pump_sec       { 2.f },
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
    _voice_fb_scale.fill(1.f);
    _voice_fb_scale_note.fill(0xff);
    _voice_aftertouch.fill(0.f);
    _voice_aftertouch_note.fill(0xff);
    _drone_fade_step = 1.f / (kDroneFadeSec * callback_rate);
    static_assert(kVoices == kVoiceCount, "one set of delay buffers per voice");
    for (size_t i = 0; i < kVoiceCount; i++) {
        const Engine::Buffers buffers { { voice_feedback[i][0], voice_feedback[i][1] }, voice_reverb[i] };
        _engines[i].init(sample_rate, callback_rate, buffers);
        _engines[i].set_stereo_bias(i % 2);
    }

    // Stereo echo on the mixed output
    for (size_t ch = 0; ch < 2; ch++) {
        auto& echo = _echo_delay[ch];
        echo.Init(sample_rate, echo_mem[ch]);
        echo.SetDelayTime(kMaxEchoDelaySec, true);
        echo.SetFeedback(0.5f);
        echo.SetLagTime(kEchoSpeedLagSec);
        echo.SetJumpFadeTime(kEchoJumpFadeSec);
    }

    // Route the voice-stealing Driver onto the engines. Each voice index owns
    // one engine: a note-on sets that engine's pitch and gates it on, a
    // note-off gates it off. A voice still sounding glides to its new note.
    _dispatcher.set_on_note_on([this](uint8_t vox, uint8_t note, bool steal) {
        auto& engine = _voice(vox);
        // A voice still sounding (stolen, the drone, or released and fading)
        // glides to the new note
        engine.set_glide_sec(engine.is_sounding() ? kGlideSec : 0.f);
        engine.set_pitch_key(static_cast<float>(note));
        // Stolen from under a held plate: an ordinary note from now on
        if (steal && vox == _drone_vox) _drone_vox = kNoVoice;
        if (vox == _drone_vox) {
            // The drone voice takes the note at the knob (or keeps fading there)
            _voice_fb_scale_note[vox] = note;
        }
        else if (_voice_fb_scale_note[vox] != note) {
            // Another note's pressure doesn't carry over to this one
            _voice_fb_scale_note[vox] = note;
            _voice_fb_scale[vox] = 1.f;
            _apply_voice_feedback(vox);
        }
        if (_voice_aftertouch_note[vox] != note) {
            // Nor another key's poly aftertouch
            _voice_aftertouch_note[vox] = note;
            if (_voice_aftertouch[vox] != 0.f) {
                _voice_aftertouch[vox] = 0.f;
                _apply_voice_feedback(vox);
            }
        }
        engine.set_gate_open(true);
    });
    _dispatcher.set_on_note_off([this](uint8_t vox) {
        if (vox == _drone_vox) _drone_vox = kNoVoice;
        _voice(vox).set_gate_open(false);
    });
    // The last note let go keeps droning: from now on it fades to the knob
    // (process()) and plate pressure no longer reaches it
    _dispatcher.set_on_stash([this](uint8_t vox) {
        _drone_vox = vox;
    });

    _duck.init(sample_rate);
    _level_follower.init(sample_rate, kLevelAttackTime, kLevelDecayTime);

    _hf_split_kof      = std::clamp(TWOPI_F * kBrightSplitHz / sample_rate, 0.f, 1.f);
    _bright_attack_kof = 1.f / (kBrightAttackTime * sample_rate);
    _bright_decay_kof  = 1.f / (kBrightDecayTime * sample_rate);
    _voice_attack_kof  = 1.f / (kVoiceLevelAttackTime * sample_rate);
    _voice_decay_kof   = 1.f / (kVoiceLevelDecayTime * sample_rate);

    _gate_hold_samples       = static_cast<uint32_t>(kGateHoldTime * sample_rate);
    _gate_detect_attack_kof  = 1.f / (kGateDetectAttack * sample_rate);
    _gate_detect_release_kof = 1.f / (kGateDetectRelease * sample_rate);
    _gate_fade_in_kof        = 1.f / (kGateFadeIn * sample_rate);
    _gate_fade_out_kof       = 1.f / (kGateFadeOut * sample_rate);
    _mono_hold_samples       = static_cast<uint32_t>(kMonoHoldTime * sample_rate);
    _mono_fade_kof           = 1.f / (kMonoFade * sample_rate);

    // 2 ms timer (TIM5, CoreUI::tick), 48 ppqn out, 24 ppqn MIDI clock in
    _clock.set_tempo(_tempo.bpm());
    _clock.init(2000, 48);
    _clock.set_ppqn_in(24);
    _clock.set_on_tick([](void* context, bool aligned) {
        static_cast<Core*>(context)->_on_clock_tick(aligned);
    }, this);
    _restart_clock();
};
void Core::process(const float* const* in, float** out, size_t size)
{
    float inL, inR;

    _fade_drone_to_knob();
    for (auto& e : _engines) e.apply_params();
    float block_peak = 0.f;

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

        // Mono input: L only, R silent, copy L to R (see kMonoHoldTime)
        follow(_mono_detect_l, std::fabs(in[0][i]), _gate_detect_attack_kof, _gate_detect_release_kof);
        follow(_mono_detect_r, std::fabs(in[1][i]), _gate_detect_attack_kof, _gate_detect_release_kof);
        if (_mono_detect_r >= kGateOpenLevel) {
            _mono = false;
            _mono_hold = 0;
        } 
        else if (!_mono && _mono_detect_l >= kGateOpenLevel && _mono_detect_r < kGateCloseLevel) {
            if (++_mono_hold >= _mono_hold_samples) _mono = true;
        } 
        else {
            _mono_hold = 0;
        }
        const auto mono_target = _mono ? 1.f : 0.f;
        _mono_mix += _mono_fade_kof * (mono_target - _mono_mix);
        const auto in_r = in[1][i] + _mono_mix * (in[0][i] - in[1][i]);

        inL = in[0][i] * _in_level * _gate_gain;
        inR = in_r * _in_level * _gate_gain;

        float mix_l = 0.f;
        float mix_r = 0.f;
        float post_distortion = 0.f;
        for (size_t e = 0; e < kVoiceCount; e++) {
            float el = 0.f, er = 0.f;
            _engines[e].process(inL, inR, el, er);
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

        // The taps above read the unity sum (LED scaling); the bus takes 1/3
        mix_l *= kVoiceGain;
        mix_r *= kVoiceGain;

        _pump_mult = _duck.process();
        // ---> Echo delay on the mixed signal (end of the chain).
        // EchoDelay is full-wet; blend it 50/50 with the dry mix.
        const float echo_l = _echo_delay[0].Process(mix_l * _echo_send);
        const float echo_r = _echo_delay[1].Process(mix_r * _echo_send);
        mix_l = 0.5f * (mix_l + echo_l);
        mix_r = 0.5f * (mix_r + echo_r);

        // Inversed pump: unity at rest, mix ducked toward (1 - _pump_amnt) on
        // the attack, slowly restored over the decay.
        // SoftClip holds at +-1, so the output never passes full scale
        // (SoftLimit alone grows again above +-3)
        auto mult = _pump_mult * _out_level_norm;

        // The auto-sleep silence check (specs/auto-sleep.md 3.1) reads the output
        // before the Output knob: after echo, reverb, pump and the SoftClip
        const auto clipped_l = SoftClip(mix_l * kMixGain);
        const auto clipped_r = SoftClip(mix_r * kMixGain);
        block_peak = std::max({ block_peak, std::fabs(clipped_l * _pump_mult), std::fabs(clipped_r * _pump_mult) });
        out[0][i] = clipped_l * mult;
        out[1][i] = clipped_r * mult;
    }
    _block_peak = block_peak;

    // Once per block - the envelopes are far slower than a block, and this
    // keeps the divide out of the per-sample path.
    _output_brightness = _total_env > kBrightFloor
                       ? std::clamp(_hf_env / _total_env, 0.f, 1.f)
                       : 0.f;
};

void Core::reset()
{
    _drone_vox = kNoVoice;
    _dispatcher.all_off();
    for (auto& e : _engines) e.release_quickly();
}

void Core::pump()
{
    _duck.trigger();
}

void Core::set_external_clock(const bool on)
{
    if (on == _clock.external_clock()) return;
    _clock.set_external_clock(on);
    _restart_clock();
}
void Core::_restart_clock()
{
    // run() starts with a downbeat: on the next tick (internal) or the next
    // pulse (external). The divider counts it as its first tick, so the
    // quarters line up with it.
    _divider.reset();
    _pump_count = 0;
    _clock.run();
}
void Core::tick(const uint32_t pulses)
{
    // Only stored while an external clock is followed
    _clock.set_tempo(_tempo.bpm());
    if (_restart_on_tick) {
        _restart_on_tick = false;
        // A followed MIDI clock keeps the master's beats
        if (!_clock.external_clock()) _restart_clock();
    }
    // Every pulse that arrived since the last call, then the timer tick:
    // SynClock measures the time between pulses by counting tick(false)
    for (uint32_t i = 0; i < pulses; i++) _clock.tick(true);
    _clock.tick(false);
}
void Core::_on_clock_tick(const bool external_tick)
{
    const float quarter_sec = 60.0f / _clock.tempo();
    _quarter_sec = quarter_sec;
    const auto pump_quarters = _pump_quarters;
    _max_pump_sec = quarter_sec * pump_quarters;

    if (!_divider.tick()) return;
    _quarters = _quarters + 1;
    const auto on_pump = _pump_count % pump_quarters == 0;
    _pump_count = _pump_count + 1;
    if (_auto_pump && on_pump) {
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
void Core::set_pitch_bend_semi(const float semi)
{
    for (auto& engine : _engines) engine.set_bend_semi(semi);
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
void Core::set_aftertouch(const float aftertouch)
{
    _aftertouch = aftertouch;
    _apply_feedback();
}
void Core::set_aftertouch_sensitivity(const float sensitivity)
{
    if (sensitivity == _aftertouch_sensitivity) return;
    _aftertouch_sensitivity = sensitivity;
    _apply_feedback();
}
void Core::set_note_aftertouch(const uint8_t note, const float aftertouch)
{
    for (uint8_t i = 0; i < kVoiceCount; i++) {
        // The drone voice too, as with channel aftertouch
        if (_dispatcher.note(i) != note || _voice_aftertouch[i] == aftertouch) continue;
        _voice_aftertouch_note[i] = note;
        _voice_aftertouch[i] = aftertouch;
        _apply_voice_feedback(i);
    }
}
void Core::set_note_feedback_scale(const uint8_t note, const float scale)
{
    for (uint8_t i = 0; i < kVoiceCount; i++) {
        // The drone voice stays at the knob
        if (i == _drone_vox) continue;
        if (_dispatcher.note(i) != note || _voice_fb_scale[i] == scale) continue;
        _voice_fb_scale_note[i] = note;
        _voice_fb_scale[i] = scale;
        _apply_voice_feedback(i);
    }
}
// Once per callback: the drone voice's scale moves to 1 (the knob) over kDroneFadeSec
void Core::_fade_drone_to_knob()
{
    const auto vox = _drone_vox;
    if (vox >= kVoiceCount || _voice_fb_scale[vox] == 1.f) return;
    const auto scale = _voice_fb_scale[vox];
    _voice_fb_scale[vox] = scale < 1.f ? std::min(scale + _drone_fade_step, 1.f)
                                       : std::max(scale - _drone_fade_step, 1.f);
    _apply_voice_feedback(vox);
}
float Core::_voice_feedback_norm(const uint8_t index) const
{
    const auto base = std::clamp(_fb_norm * _voice_fb_scale[index], 0.f, 1.f);
    const auto aftertouch = std::max(_aftertouch, _voice_aftertouch[index]);
    const auto lift = std::min(aftertouch * _aftertouch_sensitivity, 1.f);
    return base + lift * (1.f - base);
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
    // Each secondary voice pulls a further kFeedbackShift below the primary,
    // but not under kDiverseFeedbackFloor: lower, its note would stay silent
    if (_diverse_timbre) fb = std::max(fb - kFeedbackShift * index, std::min(fb, kDiverseFeedbackFloor));
    _engines[index].set_feedback_norm(fb);
    // The curve follows the voice's own feedback, not the knob: steep only with the
    // loop gain to carry it, so a note released at a low pressed feedback still rings
    _engines[index].set_release_curve_norm(fb);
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
    for (auto& echo : _echo_delay) echo.SetFeedback(norm * kMaxEchoFeedback);
}
void Core::set_echo_send_norm(const float norm)
{
    _echo_send = norm * norm;
}
void Core::set_echo_speed_norm(const float norm)
{
    auto exp_norm = infrasonic::map(norm * norm, 0.f, 1.f, kMinEchoDelaySec, kMaxEchoDelaySec);
    for (auto& echo : _echo_delay) {
        if (_echo_speed_jumps) echo.JumpDelayTime(exp_norm);
        else echo.SetDelayTime(exp_norm);
    }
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
void Core::set_pump_quarters(const uint8_t quarters)
{
    _pump_quarters = quarters < 1 ? 1 : quarters;
    _max_pump_sec = _quarter_sec * _pump_quarters; // the clock is the interrupt's
    _apply_pump_duration();
}
void Core::toggle_auto_pump()
{
    _auto_pump = !_auto_pump;
    if (!_auto_pump) _apply_pump_duration();
}

void Core::set_input_ducking(const bool on)
{
    for (auto& e : _engines) e.set_input_ducking(on);
}

void Core::set_body_tracking(const bool on)
{
    for (auto& e : _engines) e.set_body_tracking(on);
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
