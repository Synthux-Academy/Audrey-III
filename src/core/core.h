#pragma once

#include <array>
#include <memory>
#include <random>

#include <daisysp.h>

#include "nocopy.h"
#include "config.h"
#include "driver.h"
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
  Core() = default;
  ~Core() = default;
  
  void init(const float sample_rate, const float buffer_size);
  void process(const float* const* in, float** out, size_t size);

  void set_reverb_send_norm(const float);
  void set_reverb_decay_norm(const float);

  void set_echo_speed_norm(const float);
  void set_echo_fb_norm(const float);
  void set_echo_send_norm(const float);

  void set_output_level_norm(const float);

  void set_mix_norm(const float);

  FeedbackEngine& fb_engine() { return _fb_engine; }
  FxEngine& fx_engine() { return _fx_engine; }
  Driver& driver() { return _driver; }
  ParameterManager& params() { return _params; }

private:
  NOCOPY(Core)

  void _toggle_clock();
  void _trigger_pump();

  static constexpr float kPumpAttackTime = 0.005f; // fast attack, 5ms
  static constexpr float kPumpDecayTimeMin = 0.2f;
  static constexpr float kPumpDecayTimeMax = 1.0f;

  FeedbackEngine    _fb_engine;
  FxEngine          _fx_engine;
  Driver            _driver;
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

  daisysp::Adsr _pump_env;
  bool          _pump_gate_ = false;
};

};
};
