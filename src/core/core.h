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

  void set_verb_in_loop(const bool on) { _engine.verb_in_loop = on; }
  
  void prepare();
  void process(const float* const* in, float** out, size_t size);

  infrasonic::FeedbackSynth::Engine& engine() { return _engine; }
  ParameterManager& params() { return _params; }

private:
  NOCOPY(Core)

  void _on_clock_tick(const bool external_tick);
  void _toggle_clock();

  infrasonic::FeedbackSynth::Engine _engine;
  ParameterManager                  _params;

  bleeptools::SynClock  _clock;
  synthux::Divider      _divider;
  Tempo                 _tempo;
};

};
};
