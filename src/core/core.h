#pragma once

#include <array>
#include <memory>
#include <random>

#include <daisysp.h>

#include "nocopy.h"
#include "config.h"
#include "synclock.h"
#include "tempo.h"
#include "divider.h"
#include "echo.h"
#include "xfade.h"

#include "feedback.engine.h"
#include "fx.engine.h"
#include "mparam.h"

#include "mode.h"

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

  float tempo() { return _clock.tempo(); }
  void tap() { _tempo.tap(); }
  void tick(const bool external_tick);
  void toggle_external_sync();
  bool is_external_sync() const { return _clock.external_clock(); };

  void prepare();
  void process(const float* const* in, float** out, size_t size);

  synthux::audrey::FeedbackEngine& fb_engine() { return _fb_engine; }
  synthux::audrey::FxEngine& fx_engine() { return _fx_engine; }
  ParameterManager& params() { return _params; }

  void set_reverb_send_norm(const float);
  void set_reverb_decay_norm(const float);

  void set_echo_speed_norm(const float);
  void set_echo_fb_norm(const float);
  void set_echo_send_norm(const float);

  void set_output_level_norm(const float);

  void set_mix_norm(const float);

private:
  NOCOPY(Core)

  void _on_clock_tick(const bool external_tick);
  void _toggle_clock();

  FeedbackEngine    _fb_engine;
  FxEngine          _fx_engine;
  XFade             _xfade;
  ParameterManager  _params;

  using VerbPtr = std::unique_ptr<daisysp::ReverbSc>;
  VerbPtr verb_;
  float verb_mix_     = 0.0f;

  static constexpr size_t kMaxEchoDelaySec = 5;
  static constexpr size_t kMaxEchoDelaySamp = 48000 * kMaxEchoDelaySec; // long enough for 5s at 48kHz
  using EchoDelayPtr = std::unique_ptr<infrasonic::EchoDelay<kMaxEchoDelaySamp>>;
  EchoDelayPtr echo_delay_[2];
  float echo_send_    = 0.0f;

  float output_level_ = 0.5f;

  bleeptools::SynClock  _clock;
  Divider               _divider;
  Tempo                 _tempo;
};

};
};
