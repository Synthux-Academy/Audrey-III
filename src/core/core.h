// SYNTHUX ACADEMY /////////////////////////////////////////
// AUDREY III //////////////////////////////////////////////
#pragma once

#include <array>
#include <memory>
#include <random>

#include "nocopy.h"
#include "config.h"
#include "synclock.h"
#include "tempo.h"
#include "divider.h"
#include "driver.h"
#include "echo.h"

#include "engine.h"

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

  void set_on(const bool);
  void set_on_decay_norm(const float norm);

  void set_pitch_key(const float);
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
  void set_input_level_norm(const float norm);
  void set_output_level_norm(const float norm);
  void set_engine2_amount_norm(const float norm);
  void set_pump_amnt_norm(const float norm);

  // Polyphonic note control. The voice-stealing Driver owns the mapping of
  // held notes onto the engines.
  void note_on(const uint8_t note);
  void note_off(const uint8_t note);
  void all_notes_off();

  void prepare();
  void process(const float* const* in, float** out, size_t size);

private:
  NOCOPY(Core)

  void _on_clock_tick(const bool external_tick);
  void _toggle_clock();

  static float _wrap01(const float v);

  // Maps a Driver voice index onto the matching engine.
  infrasonic::FeedbackSynth::Engine& _voice(const uint8_t index);

  static constexpr uint8_t kVoiceCount = 2;

  // -3dB pair mix coefficient (1/sqrt(2))
  static constexpr float kMixGain      = 0.7072f;
  static constexpr float kBodyShift    = 0.25f;
  static constexpr float kFeedbackShift = 0.0625f;
  static constexpr float kMaxFilterStereoShiftHz = 30.0f;

  // Sidechain-style "pump" on the mixed output. Retriggered on musical
  // divisions in _on_clock_tick: the fixed ~15ms attack ducks the mix, then
  // the decay (stretched per-tick, spans a 1/4 note) slowly restores it.
  // Applied inversed: gain = 1 - _pump_amnt * env.
  static constexpr float kPumpAttackTime = 0.015f;

  // Voice 0 is the primary engine (always at unity in the mix); the rest are
  // secondary and blended in via _engine2_gain.
  std::array<infrasonic::FeedbackSynth::Engine, kVoiceCount> _engines;
  float                             _engine2_gain = 1.0f;

  // Stereo tape echo on the summed mix (end of the chain). Was previously a
  // per-engine effect; now a single instance processes the mixed output.
  // long enough for 5s at 48kHz
  static constexpr size_t kMaxEchoDelaySamp = 48000 * 5;
  using EchoDelay = infrasonic::EchoDelay<kMaxEchoDelaySamp>;
  // Allocated in SDRAM - the delay line is too large for SRAM
  using EchoDelayPtr = std::unique_ptr<EchoDelay>;
  EchoDelayPtr _echo_delay[2];
  float        _echo_send = 0.f;

  daisysp::Adsr _pump_env;
  float         _pump_amnt = 0.f;

  synthux::Driver<kVoiceCount>      _driver;

  bleeptools::SynClock  _clock;
  synthux::Divider      _divider;
  Tempo                 _tempo;
};
};
};
