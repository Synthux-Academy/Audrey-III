#pragma once
#ifndef IFS_FEEDBACK_SYNTH_ENGINE_H
#define IFS_FEEDBACK_SYNTH_ENGINE_H

#include <memory>
#include <daisysp.h>
#include "biquad.h"
#include "KarplusString.h"
#include "mparam.h"
#include "modulator.h"

namespace spotykach { class Core; }

#ifdef __arm__
#include <dev/sdram.h>
#endif

using namespace spotykach;

// TODO change namespace
namespace infrasonic {
namespace FeedbackSynth {

class Engine {

    public:
        Engine() = default;
        ~Engine() = default;

        void Init(const float sample_rate, ParameterManager* params, spotykach::Core* core);

        void set_frequency(const float norm);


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
        void set_reverb_send(const float send);

        void SetOutputLevel(const float level);
        void Set_Input_Level(const float level);
        void SetWetLevel(const float level);

        void set_dj_filter(const float norm);

        // void NoteOn();
        // void NoteOff();
        // void SetShape(const float shape);
        void SetEnvelope(spotykach::ADEnvelope* env) { _env = env; }
        void DroneMode();
        void SetDroneMode(bool val);

        void Process(float in, float &outL, float &outR);

        float feedback_gain() const { return fb_gain_; };

        void SetBodyModulationAmount(const float norm);
        
    private:
        ParameterManager* params_ = nullptr;
        spotykach::Core* core_ = nullptr;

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
        float reverb_send_ = 0.f;
        float cutoff_hz_lp = 18000.0f;
        float cutoff_hz_hp = 10.0f;
        bool drone = true;

        float fb_delay_smooth_coef_;
        float fb_delay_samp_ = 1000.f;
        float fb_delay_samp_target_ = 64.f;

        infrasonic::KarplusString strings_[2];
        daisysp::WhiteNoise noise_;
        daisysp::DelayLine<float, kMaxFeedbackDelaySamp>* fb_delayline_[2];
        daisysp::Overdrive overdrive_[2];
        spotykach::ADEnvelope* _env = nullptr;

        LPF12 fb_lpf_;
        HPF12 fb_hpf_;

        LPF12 in_lpf_;
        HPF12 in_hpf_;

        using VerbPtr = std::unique_ptr<daisysp::ReverbSc>;
        VerbPtr verb_;

        Engine(const Engine &other) = delete;
        Engine(Engine &&other) = delete;
        Engine& operator=(const Engine &other) = delete;
        Engine& operator=(Engine &&other) = delete;

        float _calc_modulated_params(auto& param);
};

}
}

#endif
