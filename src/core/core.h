// SYNTHUX ACADEMY /////////////////////////////////////////
// SPOTYKACH ///////////////////////////////////////////////
#pragma once

#include <array>
#include <random>

#include "nocopy.h"
#include "config.h"
#include "synclock.h"
#include "tempo.h"
#include "divider.h"

#include "FeedbackSynthEngine.h"
#include "mparam.h"

namespace synthux {
namespace audrey {

enum class ModType: uint8_t {
  Follow,
  LFO
};

class Core {
public:
  Core();
  ~Core() {};
  
  void init(const float sample_rate, const float buffer_size);

  float tempo() { return _clock.Tempo(); }
  void tap() { _tempo.tap(); }
  void tick(const bool external_tick);
  void toggle_external_sync();
  bool is_external_sync() const { return _clock.ExternalClock(); };

  void set_verb_in_loop(const bool on) {
    _engine.verb_in_loop = on;
    _engine2.verb_in_loop = on;
  }

  void set_frequency_norm(const float norm);
  void set_body_norm(const float norm);
  void set_feedback_norm(const float norm);
  void set_hpf_norm(const float norm);
  void set_lpf_norm(const float norm);
  void set_reverb_send_norm(const float norm);
  void set_reverb_decay_norm(const float norm);
  void set_echo_fb_norm(const float norm);
  void set_echo_send_norm(const float norm);
  void set_echo_speed_norm(const float norm);
  void set_output_level_norm(const float norm);

  // CTRL_ANIMATE: volume of the second engine. Past the halfway point it also
  // splits the LP/HP filter cutoffs apart for L/R (same shift on both engines),
  // growing linearly to kMaxFilterStereoShiftHz at full turn.
  void set_animate_norm(const float norm);
  // CTRL_PUMP: frequency shift of the second engine, 0..1 octave
  void set_pump_norm(const float norm);

  // 0/1 setting - the two engines always get opposite values
  void set_stereo_bias(const bool bias);

  void prepare();
  void process(const float* const* in, float** out, size_t size);

  ParameterManager& params() { return _params; }

private:
  NOCOPY(Core)

  void _on_clock_tick(const bool external_tick);
  void _toggle_clock();

  static float _wrap01(const float v);

  // -3dB pair mix coefficient (1/sqrt(2))
  static constexpr float kMixGain      = 0.7072f;
  static constexpr float kBodyShift    = 0.25f;
  static constexpr float kFeedbackShift = 0.0625f;
  static constexpr float kMaxFilterStereoShiftHz = 30.0f;

  infrasonic::FeedbackSynth::Engine _engine;
  infrasonic::FeedbackSynth::Engine _engine2;
  float                              _engine2_gain = 1.0f;

  ParameterManager                  _params;

  bleeptools::SynClock  _clock;
  synthux::Divider      _divider;
  Tempo                 _tempo;
};

};
};
