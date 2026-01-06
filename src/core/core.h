// SYNTHUX ACADEMY /////////////////////////////////////////
// SPOTYKACH ///////////////////////////////////////////////
#pragma once

#include <array>
#include <random>

#include "nocopy.h"
#include "config.h"
#include "synclock.h"
#include "modulator.h"
#include "tempo.h"
#include "divider.h"

#include "FeedbackSynthEngine.h"
#include "mparam.h"

using infrasonic::FeedbackSynth::Engine;

namespace spotykach {

enum class ModType: uint8_t {
  Follow,
  LFO
};

class Core {
public:
  Core();
  ~Core() {};

  // TODO is this the right place?
  Engine          _engine;
  ParameterManager params;
  //ADEnvelope      _env;
  
  void init(const float sample_rate, const float buffer_size);

  //Modulator& mod() { return _mod; }

  // float mix() const { return _xfade.Stage(); }
  void set_mix(const float value) { _mix = value; }
  void mix_mod_in(const float value) { 
    if (value < 0.01) _mix_mod = 0.f;
    else _mix_mod = value; 
  }

  void set_click_mix(const float value) { _click_mix = value; }

  float tempo() { return _clock.Tempo(); }
  void tap() { _tempo.tap(); }
  void toggle_external_sync();
  bool is_external_sync() const { return _clock.ExternalClock(); };
  void prepare();
  void process(const float* const* in, float** out, size_t size);
  void set_on_tick(std::function<void()> on_tick) { _on_tick = on_tick; }
  void tick(const bool external_tick) { 
    if (external_tick) _clock.Process(true);
    else _clock.Tick(); 
    _tempo.process();
    _clock.SetTempo(_tempo.bpm());
  }

private:
  NOCOPY(Core)

  void _on_clock_tick(const bool external_tick);
  void _toggle_clock();
  

  static constexpr uint8_t kNotesCount = 7;
  static constexpr uint8_t kVoxCount = 4;

  //Modulator     _mod;
  SynClock      _clock;
  Tempo         _tempo; 
  Divider     _divider;

  std::default_random_engine _rand_engine;
  std::uniform_int_distribution<uint8_t> _dice;

  std::array<float, 2> _reverb_in;
  std::array<float, 2> _reverb_out;
  std::array<float, 2> _bus;

  float _click_mix;
  float _mix;
  float _mix_mod;

  std::function<void()> _on_tick;

  int8_t _reset_count;
  int8_t _tick_count;
  bool _tap;
};

};
