#pragma once
#ifndef IFS_FEEDBACK_SYNTH_ENGINE_H
#define IFS_FEEDBACK_SYNTH_ENGINE_H

#include <memory>
#include <daisysp.h>
#include "biquad.h"
#include "KarplusString.h"
#include "mparam.h"
#include "modulator.h"

namespace spotykach
{
  class Core;
}

#ifdef __arm__
#include <dev/sdram.h>
#endif

using namespace spotykach;

// TODO change namespace
namespace infrasonic
{
  namespace FeedbackSynth
  {

    class Engine
    {
    public:
      Engine() : _freq_mult{1.0f} {}
      ~Engine() {}

      void init(const float sample_rate, ParameterManager *params, spotykach::Core *core);

      void set_frequency(const float norm);

      void set_feedback(const float norm);

      void set_body(const float norm);
      void set_lpf(const float norm);
      void set_hpf(const float norm);

      void SetEchoDelayTime(const float echo_time);
      void SetEchoDelayFeedback(const float echo_fb);
      void SetEchoDelaySendAmount(const float echo_send);

      void set_reverb_mix(const float mix);
      void set_reverb_decay(const float time);
      void set_reverb_send(const float send);

      void SetOutputLevel(const float level);
      void Set_Input_Level(const float level);
      void SetWetLevel(const float level);

      void set_dj_filter(const float norm);

      void SetEnvelope(spotykach::ADEnvelope *env) { _env = env; }
      void DroneMode();
      void SetDroneMode(bool val);

      // from strings
      void set_brightness(const float value);

      void set_structure(const float value);

      void set_damping(const float value);

      void NoteOn(float freq, float amp)
      {
        _osc.SetFreq(freq * _freq_mult);
        _osc.Trig();
      }
      void NoteOff(uint8_t note)
      {
        // _release_note(note);∫
      }

      void set_mult(const float value);

      void Process(float in, float &outL, float &outR);

    private:
      float _freq_mult;
      daisysp::StringVoice _osc;
      ParameterManager *params_ = nullptr;
      spotykach::Core *core_ = nullptr;
      spotykach::ADEnvelope *_env = nullptr;
      float _calc_modulated_params(auto &param);
    };

  }
}

#endif
