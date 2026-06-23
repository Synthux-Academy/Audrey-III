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

  void set_mix(const float value) { _mix = value; }
  void set_click_mix(const float value) { _click_mix = value; }

  float tempo() { return _clock.Tempo(); }
  void tap() { _tempo.tap(); }
  void tick(const bool external_tick);
  void toggle_external_sync();
  bool is_external_sync() const { return _clock.ExternalClock(); };

  void prepare();
  void process(const float* const* in, float** out, size_t size);

  infrasonic::FeedbackSynth::Engine& engine() { return _engine; }
  ParameterManager& params() { return _params; }

private:
  NOCOPY(Core)

  void _on_clock_tick(const bool external_tick);
  void _toggle_clock();  

  static constexpr uint8_t kNotesCount = 7;
  static constexpr uint8_t kVoxCount = 4;

  infrasonic::FeedbackSynth::Engine _engine;
  ParameterManager                  _params;

  bleeptools::SynClock  _clock;
  synthux::Divider      _divider;
  Tempo                 _tempo; 
  
  std::default_random_engine _rand_engine;
  std::uniform_int_distribution<uint8_t> _dice;

  std::array<float, 2> _reverb_in;
  std::array<float, 2> _reverb_out;
  std::array<float, 2> _bus;

  float _click_mix;
  float _mix;
  float _mix_mod;

  int8_t _reset_count;
  int8_t _tick_count;
  bool _tap;
};

};
};
