#pragma once

#include <array>
#include <memory>
#include <daisysp.h>
#include "biquad.h"
#include "karplus.h"
#include "nocopy.h"
#include "smooth.h"
#include "fb.env.h"
#include "xfade.h"
#include "deline.h"

namespace infrasonic {
namespace FeedbackSynth {

class Engine {
    public:
        static constexpr uint8_t kMinPitch = 16;
        static constexpr uint8_t kMaxPitch = 72;
        // The tune knob moves the pitch this many semitones either way
        static constexpr float kTuneRangeSemi = 12.f;
        // Longest note release (fader at the top), also the cap on the low-feedback stretch
        static constexpr float kMaxDecaySec = 10.f;

        // The body knob reaches 0.1 s (set_body_norm), 4800 samples at 48kHz
        static constexpr size_t kMaxFeedbackDelaySamp = 4864;

        // Delay storage the owner provides, so it can be placed in a chosen
        // RAM region: two feedback lines of kMaxFeedbackDelaySamp floats and
        // the reverb's synthux::kReverbScBufSamples floats
        struct Buffers {
            float* feedback[2];
            float* reverb;
        };

        Engine() = default;
        ~Engine() = default;

        void init(const float sample_rate, const float callback_rate, const Buffers& buffers);

        void set_gate_open(const bool);
        // Close the gate with a short release, whatever the decay, until the next note
        void release_quickly();
        void set_decay_sec(const float);
        // How long a released note takes to fade: the fader time, stretched at low feedback
        float release_sec() const { return decay_; }

        void set_release_curve_norm(const float);

        bool is_gate_open() const { return gate_; }
        // Gate open, or released but the envelope hasn't finished
        bool is_sounding() const { return gate_ || _fb_env.is_active(); }
        // How long pitch, feedback and body changes take from now on: a voice that's
        // still on glides to its next note. 0 for the quick defaults.
        void set_glide_sec(const float);

        void set_pitch_key(const float);
        void set_tune_norm(const float);
        // Pitch bend in semitones, added to the tune (and smoothed with it)
        void set_bend_semi(const float semi) { bend_ = semi; }
        void set_feedback_norm(const float);
        void set_body_norm(const float norm);
        void set_stereo_bias(const bool bias);
        // The input level ducks the feedback gain (off: no ducking)
        void set_input_ducking(const bool on) { input_ducking_ = on; }
        bool is_input_ducking() const { return input_ducking_; }
        // The body follows the note: the feedback delay is a share of the string's
        // period (kBodyPeriods, picked by the body knob), so the loop reinforces the
        // note's harmonics and the scale stays audible at short body settings.
        // Off: the body knob sets the delay in time, as before.
        void set_body_tracking(const bool on) { body_tracking_ = on; }
        bool is_body_tracking() const { return body_tracking_; }

        void set_lpf_norm(const float);
        void set_hpf_norm(const float);

        void set_reverb_send_norm(const float);
        void set_reverb_feedback(const float);

        float envelope() const { return _fb_env.out(); }

        // Last mono sample taken straight after the overdrive, before the
        // loop's LPF/HPF and reverb. Analysis of how distorted this voice is
        // has to read from here: downstream of the filters, simply opening
        // the HPF strips lows and looks identical to added harmonics.
        float post_distortion() const { return post_distortion_; }

        // Advances the smoothed control params. Call once per audio callback.
        void apply_params();

        void process(const float inL, const float inR, float &outL, float &outR);
        
    private:
        NOCOPY(Engine)
        void _apply_lpf();
        void _apply_hpf();
        void _apply_decay();

        static constexpr auto kHPLowest     = 50.f;
        static constexpr auto kHPHighest    = 4000.f;
        static constexpr auto kLPLowest     = 100.f;
        static constexpr auto kLPHighest    = 18000.f;

        static constexpr float kParamSmoothSec = .02f;
        // Default smoothing (no glide): pitch, feedback and body ramp times
        static constexpr float kPitchSmoothSec    = .02f;
        static constexpr float kFeedbackSmoothSec = .02f;
        static constexpr float kBodySmoothSec     = .92f; // tracked ratio, tracking on/off
        // Free body (the knob's time): a one-pole, settling in this time. Short, as the
        // UI already glides the knob over 1 s; an ease-in ramp here stalled at the start
        // of each ramp while the knob turned, so the body moved in ~1 s steps.
        static constexpr float kBodyFreeSmoothSec = .08f;
        // Ceiling of the reverb wet's soft clip (kVerbClip * SoftClip(wet / kVerbClip)):
        // close to linear up to about kVerbClip / 3 above the dry level, holds at kVerbClip.
        // Measured on the host: 2 cuts a held note's reverb peaks from +14.5 to +6 dB with
        // the RMS 2.5 dB down and the tail unchanged; 1 took 4-5 dB off the RMS.
        static constexpr float kVerbClip       = 2.f;
        // The reverb send's top: the wet/dry crossfade inside the loop never goes fully wet
        static constexpr float kMaxVerbMix     = .82f;
        // The output (not the loop) is trimmed by this at no reverb, less as the reverb
        // goes up, to 0 dB at kMaxVerbMix: the crossfade drops the level as the reverb
        // goes up, and the trim evens that out without feeding more back into the loop
        static constexpr float kMinOutTrimDb      = -.5f;
        static constexpr float kMaxOutTrimDb      = -2.5f;
        static constexpr float kAttackSec      = .01f;
        static constexpr float kQuickReleaseSec = .3f;
        // RMS follower on post_distortion_ (time constant): how far the loop has built
        // up, which sets where the release starts
        static constexpr float kLoopLevelSec = .1f;
        // RMS of a full-scale sine: the loop level at which the release starts from 0
        static constexpr float kLoopLevelFullRms = .7071f;
        // Input envelope follower that ducks the feedback gain
        static constexpr float kInFollowAttackSec = .001f;
        static constexpr float kInFollowDecaySec  = .02f;
        // Per-sample smoothing of the gain written to the loop (block steps, ducking depth)
        static constexpr float kLoopGainSmoothSec = .005f;
        // Feedback norm 0..1 maps to this gain range
        static constexpr float kFeedbackMinDb = -28.f;
        static constexpr float kFeedbackMaxDb = 12.f;
        // Body tracking: the feedback delay in string periods, one per equal zone of
        // the body knob. Below 1 the loop reinforces only every 3rd or 2nd harmonic,
        // so the voice sounds that harmonic of the note (1/4 was tried: too few
        // harmonics left to hear the note). 2 periods of the lowest pitch (kMinPitch)
        // still fit in kMaxFeedbackDelaySamp.
        static constexpr std::array<float, 4> kBodyPeriods = { 1.f / 3.f, 1.f / 2.f, 1.f, 2.f };
        // How far past a zone's edge the body knob moves before the next ratio is picked
        static constexpr float kBodyPeriodsHysteresis = .02f;
        // The rest of the loop (filters, string, delay read) adds about this much delay,
        // measured on the host: taken off the feedback delay so the loop is a whole period
        static constexpr float kBodyLoopLatencySamp = 2.f;

        float sample_rate_;
        float fb_gain_      = 0.f;
        float fb_gain_tg_   = 0.f;
        float in_stage_tg_  = 0.f; // input / resonator crossfade, from fb_gain_
        float verb_mix_     = 0.f;
        float out_gain_     = 1.f; // kOutTrimDb eased by the reverb send, output only

        float callback_rate_;
        float fb_delay_samp_        = 1000.f;
        float fb_delay_samp_target_ = 64.f;
        float fb_norm_;
        bool  input_ducking_ = false;
        bool  body_tracking_ = true;
        size_t body_periods_index_ = 2; // in kBodyPeriods

        float pitch_            = 40.f; // note number, tune not included
        float tune_             = 0.f;  // semitones
        float bend_             = 0.f;  // semitones, pitch bend

        bool  stereo_bias_      = false;

        float lpf_norm_         = 1.f;
        float hpf_norm_         = 0.f;
        float post_distortion_  = 0.f;

        float decay_sec_ = .5f;
        float decay_     = .5f;
        bool gate_;
        bool quick_release_ = false;

        synthux::audrey::FeedbackEnvelope _fb_env;
        synthux::EaseInSmoother  smooth_note_; // in semitones, so glides ease in evenly in pitch
        synthux::OnePoleSmoother smooth_tune_; // in semitones
        synthux::EaseInSmoother  smooth_fb_gain_;
        synthux::OnePoleSmoother smooth_body_; // in samples
        synthux::EaseInSmoother  smooth_body_periods_; // tracked body, in string periods
        synthux::OnePoleSmoother smooth_body_tracking_; // 0 free body, 1 tracked
        synthux::OnePoleSmoother smooth_decay_;
        synthux::OnePoleSmoother in_follower_; // input level, per sample
        synthux::OnePoleSmoother loop_level_ms_; // mean square of post_distortion_, per sample
        synthux::OnePoleSmoother smooth_loop_gain_; // ducked feedback gain, per sample
        synthux::OnePoleSmoother smooth_in_stage_;  // input / resonator crossfade, per sample

        synthux::XFade _in_mix;

        infrasonic::KarplusString strings_[2];
        daisysp::WhiteNoise noise_;
        daisysp::Overdrive overdrive_[2];

        LPF12 fb_lpf_;
        HPF12 fb_hpf_;

        daisysp::ReverbScLoFi verb_;

        using FbDelayLine = DeLine<float, kMaxFeedbackDelaySamp>;
        FbDelayLine fb_delayline_[2];
};

}
}
