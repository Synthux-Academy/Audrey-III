#pragma once

#include <array>
#include <random>

#include <daisysp.h>

#include "nocopy.h"
#include "config.h"
#include "synclock.h"
#include "tempo.h"
#include "divider.h"

#include "feedback.engine.h"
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

  void prepare();
  void process(const float* const* in, float** out, size_t size);

  synthux::audrey::FeedbackEngine& engine() { return _engine; }
  ParameterManager& params() { return _params; }

  void set_brightness(const float norm)
  {
    _string.SetBrightness(norm);
  }

  void set_nonlinearity(const float norm)
  {
    _string.SetNonLinearity(norm);
  }

  void set_damping(const float norm)
  {
    _string.SetDamping(norm);
  }

  void set_input(const float norm)
  {
    _input = norm * norm;
  }

  void set_freq(const float norm)
  {
    _string.SetFreq(infrasonic::map(norm, 0.f, 1.f, 20.f, 1000.f));
  }

private:
  NOCOPY(Core)

  void _on_clock_tick(const bool external_tick);
  void _toggle_clock();

  daisysp::String   _string; 

  FeedbackEngine    _engine;
  ParameterManager  _params;

  bleeptools::SynClock  _clock;
  Divider               _divider;
  Tempo                 _tempo;

  float _input = 1.f;
};

};
};
