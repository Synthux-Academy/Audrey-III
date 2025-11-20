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

        void SetStringPitch(const float norm);

        void set_lfo(const float lfoL, const float lfoR) { 
            // temp hard patch

            float cutoff_hz = daisysp::fmap(lfoL, 100.0f, 18000.0f, daisysp::Mapping::LOG);
            fb_lpf_.SetCutoff(cutoff_hz);

            const float nn = daisysp::fmap(lfoR, 16.0f, 88.0f, daisysp::Mapping::LINEAR);
            const auto freq = daisysp::mtof(nn);
            strings_[0].SetFreq(freq);
        };

        void SetFeedbackGain(const float norm);

        void SetFeedbackDelay(const float norm);
        void SetFeedbackLPFCutoff(const float norm);
        void SetFeedbackHPFCutoff(const float norm);

        void SetEchoDelayTime(const float echo_time);
        void SetEchoDelayFeedback(const float echo_fb);
        void SetEchoDelaySendAmount(const float echo_send);

        // Both range 0-1
        void SetReverbMix(const float mix);
        void SetReverbFeedback(const float time);

        void SetOutputLevel(const float level);
        void SetInputLevel(const float level);
        void SetWetLevel(const float level);

        void NoteOn();
        void NoteOff();
        void SetShape(const float shape);
        void DroneMode(bool mode);

        void Process(float in, float &outL, float &outR);

        float feedback_gain() const { return fb_gain_; };

    private:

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
