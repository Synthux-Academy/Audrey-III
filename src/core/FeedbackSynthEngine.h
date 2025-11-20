#pragma once
#ifndef IFS_FEEDBACK_SYNTH_ENGINE_H
#define IFS_FEEDBACK_SYNTH_ENGINE_H

#include <memory>
#include <daisysp.h>
#include "biquad.h"
#include "KarplusString.h"
#include "env.h"

#ifdef __arm__
#include <dev/sdram.h>
#endif

namespace infrasonic {
namespace FeedbackSynth {

class Engine {

    public:
        Engine() = default;
        ~Engine() = default;

        void Init(const float sample_rate);

        void set_frequency(const float norm);

        void set_lfo(const float lfoL, const float lfoR) { 
            _lfo1 = lfoL;
            _lfo2 = lfoR;
            // // temp hard patch

            // float cutoff_hz = daisysp::fmap(lfoL, 100.0f, 18000.0f, daisysp::Mapping::LOG);
            // fb_lpf_.SetCutoff(cutoff_hz);

            // const float nn = daisysp::fmap(lfoR, 16.0f, 88.0f, daisysp::Mapping::LINEAR);
            // const auto freq = daisysp::mtof(nn);
            // strings_[0].SetFreq(freq);
        };

        void set_feedback(const float norm);

        void set_body(const float norm);
        void set_lpf(const float norm);
        void set_hpf(const float norm);

        void SetEchoDelayTime(const float echo_time);
        void SetEchoDelayFeedback(const float echo_fb);
        void SetEchoDelaySendAmount(const float echo_send);

        // Both range 0-1
        void set_reverb_mix(const float mix);
        void set_reverb_decay(const float time);

        void SetOutputLevel(const float level);
        void SetInputLevel(const float level);
        void SetWetLevel(const float level);

        void NoteOn();
        void NoteOff();
        void SetShape(const float shape);
        void DroneMode(bool mode);

        void Process(float in, float &outL, float &outR);

        float feedback_gain() const { return fb_gain_; };

        void SetBodyModulationAmount(const float norm);

        float frequency() const { return _p_frequency; };
        float feedback() const { return _p_feedback; };
        float body() const { return _p_body; };
        float lpf() const { return _p_lpf; };
        float hpf() const { return _p_hpf; };
        float reverb() const { return _p_reverb_mix; };
        float reverb_decay() const { return _p_reverb_decay; };

        float frequency_mod() const { return _p_frequency_mod; };
        float feedback_mod() const { return _p_feedback_mod; };
        float body_mod() const { return _p_body_mod; };
        float lpf_mod() const { return _p_lpf_mod; };
        float hpf_mod() const { return _p_hpf_mod; };
        float reverb_mod() const { return _p_reverb_mod; };
        float reverb_decay_mod() const { return _p_reverb_decay_mod; };

        void set_frequency_mod(const float val) { _p_frequency_mod = val; };
        void set_feedback_mod(const float val) { _p_feedback_mod = val; };
        void set_body_mod(const float val) { _p_body_mod = val; };
        void set_lpf_mod(const float val) { _p_lpf_mod = val; };
        void set_hpf_mod(const float val) { _p_hpf_mod = val; };
        void set_reverb_mod(const float val) { _p_reverb_mod = val; };
        void set_reverb_decay_mod(const float val) { _p_reverb_decay_mod = val; };
        
    private:
        // should be stored somewhere else
        float _lfo1 = 0.0f;
        float _lfo2 = 0.0f;

        // parameters in floats
        float _p_frequency;
        float _p_frequency_mod;
        float _p_feedback;
        float _p_feedback_mod;
        float _p_body;
        float _p_body_mod;
        float _p_lpf;
        float _p_lpf_mod;
        float _p_hpf;
        float _p_hpf_mod;
        float _p_reverb_mix;
        float _p_reverb_mod;
        float _p_reverb_decay;
        float _p_reverb_decay_mod;

        // long enough for 250ms at 48kHz
        static constexpr size_t kMaxFeedbackDelaySamp = 12000;
        // long enough for 5s at 48kHz
        static constexpr size_t kMaxEchoDelaySamp = 48000 * 5;

        float sample_rate_;
        float fb_gain_ = 0.0f;
        float echo_send_ = 0.0f;
        float verb_mix_ = 0.0f;
        float output_level_ = 1.0f;
        float wet_level = 1.0f;
        float input_level_ = 1.0f;
        bool drone = true;

        float fb_delay_smooth_coef_;
        float fb_delay_samp_ = 1000.f;
        float fb_delay_samp_target_ = 64.f;

        infrasonic::KarplusString strings_[2];
        daisysp::WhiteNoise noise_;
        daisysp::DelayLine<float, kMaxFeedbackDelaySamp>* fb_delayline_[2];
        daisysp::Overdrive overdrive_[2];
        synthux::Envelope _env;

        LPF12 fb_lpf_;
        HPF12 fb_hpf_;

        using VerbPtr = std::unique_ptr<daisysp::ReverbSc>;
        VerbPtr verb_;

        Engine(const Engine &other) = delete;
        Engine(Engine &&other) = delete;
        Engine& operator=(const Engine &other) = delete;
        Engine& operator=(Engine &&other) = delete;
};

}
}

#endif
