#pragma once

#include <memory>
#include <daisysp.h>
#include "biquad.h"
#include "reverbsc.h"
#include "KarplusString.h"
#include "nocopy.h"
#include "smooth.h"
#include "fb.env.h"
#include "xfade.h"

#ifdef __arm__
#include <dev/sdram.h>
#endif

namespace infrasonic {
namespace FeedbackSynth {

class Engine {
    public:
        static constexpr uint8_t kMinPitch = 16;
        static constexpr uint8_t kMaxPitch = 72;
        // Longest note release (fader at the top), also the cap on the low-feedback stretch
        static constexpr float kMaxDecaySec = 6.f;
        // Default pitch glide to a new note
        static constexpr float kPitchSmoothSec = .02f;
        // Default smoothing of feedback changes
        static constexpr float kFeedbackSmoothSec = .02f;
        // Default time body (feedback delay) changes take to settle (0.2s time constant)
        static constexpr float kBodySmoothSec = .92f;

        Engine() = default;
        ~Engine() = default;

        void init(const float sample_rate, const float callback_rate);

        void set_gate_open(const bool);
        // Close the gate with a short release, whatever the decay, until the next note
        void release_quickly();
        void set_decay_sec(const float);
        // How long a released note takes to fade: the fader time, stretched at low feedback
        float release_sec() const { return decay_; }

        void set_pitch_key(const float key, const float glide_sec = kPitchSmoothSec);
        // Moves a sounding voice to another note: it first drops out over kStealFadeSec,
        // then starts the new note from silence and fades back in
        void steal(const float key);
        void set_tune_norm(const float);
        void set_feedback_norm(const float);
        // How long feedback changes take, from now on
        void set_feedback_smooth_sec(const float);
        void set_body_norm(const float norm);
        // How long body changes take to settle, from now on
        void set_body_smooth_sec(const float);
        void set_stereo_bias(const bool bias);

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
        void _apply_frequency();
        void _apply_lpf();
        void _apply_hpf();
        void _apply_decay();
        void _finish_steal();

        // long enough for 250ms at 48kHz
        static constexpr size_t kMaxFeedbackDelaySamp = 12000;
        static constexpr float kParamSmoothSec = .02f;
        static constexpr float kAttackSec      = .01f;
        static constexpr float kStealFadeSec   = .02f;
        static constexpr float kQuickReleaseSec = .3f;

        float sample_rate_;
        float fb_gain_      = 0.f;
        float fb_gain_tg_   = 0.f;
        float verb_mix_     = 0.f;

        float callback_rate_;
        float fb_delay_smooth_coef_;
        float fb_delay_samp_        = 1000.f;
        float fb_delay_samp_target_ = 64.f;
        float fb_norm_;

        float tune_norm_;
        float pitch_;
        float base_note_        = 40.f; // note number, tune included

        bool  stereo_bias_      = false;

        float lpf_norm_         = 1.f;
        float hpf_norm_         = 0.f;
        float post_distortion_  = 0.f;

        float decay_sec_ = .5f;
        float decay_     = .5f;
        bool gate_;
        bool quick_release_ = false;

        // Stealing: the voice's gain ramps to 0, the new note goes in, it ramps back to 1
        bool  stealing_    = false;
        float steal_gain_  = 1.f;
        float steal_kof_   = 1.f;
        float steal_pitch_ = 0.f;

        synthux::audrey::FeedbackEnvelope _fb_env;
        synthux::LinearSmoother  smooth_note_; // in semitones, so glides are even in pitch
        synthux::OnePoleSmoother smooth_fb_gain_;
        synthux::OnePoleSmoother smooth_decay_;

        synthux::XFade _in_mix;

        infrasonic::KarplusString strings_[2];
        daisysp::WhiteNoise noise_;
        daisysp::Overdrive overdrive_[2];

        LPF12 fb_lpf_;
        HPF12 fb_hpf_;

        using VerbPtr = std::unique_ptr<synthux::ReverbSc>;
        VerbPtr verb_;

        // Allocated in SDRAM - two of these per Engine is too much for SRAM
        using FbDelayLine = daisysp::DelayLine<float, kMaxFeedbackDelaySamp>;
        using FbDelayLinePtr = std::unique_ptr<FbDelayLine>;
        FbDelayLinePtr fb_delayline_[2];
};

}
}
