// SYNTHUX ACADEMY /////////////////////////////////////////
// AUDREY III //////////////////////////////////////////////
#pragma once

#include <array>
#include <memory>
#include <random>

#include "nocopy.h"
#include "synclock.h"
#include "tempo.h"
#include "divider.h"
#include "dispatcher.h"
#include "echo.h"
#include "duck.h"
#include "engine.h"

namespace synthux {
namespace audrey {

class Core {
public:
  Core();
  ~Core() {};
  
  void init(const float sample_rate);
  void process(const float* const* in, float** out, size_t size);
  void reset();

  void tap() { _tempo.tap(); }
  void tick();

  void set_decay_norm(const float norm);

  void set_pitch_key(const float);
  void set_frequency_norm(const float norm);
  
  void set_body_norm(const float);
  void set_feedback_norm(const float);
  void set_feedback_mod_norm(const float);
  void set_diverse_timbre(const bool);
  
  void set_hpf_norm(const float);
  void set_lpf_norm(const float);
  
  void set_reverb_send_norm(const float);
  void set_reverb_decay_norm(const float);
  
  void set_echo_fb_norm(const float);
  void set_echo_send_norm(const float);
  void set_echo_speed_norm(const float);
  
  void set_input_level_norm(const float);
  void set_output_level_norm(const float);
  
  void set_pump_amnt_norm(const float);
  void set_pump_duration_norm(const float);
  void toggle_auto_pump();
  float pump_gain() const;
  float envelope() const;
  void swap_pump() { _swap_pump = !_swap_pump; };
  void pump();

  void note_on(const uint8_t note);
  void note_off(const uint8_t note);
  void all_notes_off();

  uint8_t active_notes_count() const { return _dispatcher.note_count(); }
  void set_droning(const bool on) { _dispatcher.set_stashing(on); }  

private:
  NOCOPY(Core)

  void _on_clock_tick(const bool external_tick);

  void _apply_feedback();
  void _apply_body();
  void _apply_pump_duration();

  // Maps a Driver voice index onto the matching engine.
  infrasonic::FeedbackSynth::Engine& _voice(const uint8_t index);

  static constexpr uint8_t kVoiceCount = 3;

  static constexpr float kMixGain       = 0.5f; // -6dB
  static constexpr float kBodyShift     = 0.25f;
  static constexpr float kFeedbackShift = 0.0625f;
  static constexpr float kMaxFilterStereoShiftHz = 30.0f;

  // Sidechain-style "pump" on the mixed output. Retriggered on musical
  // divisions in _on_clock_tick: the fixed ~15ms attack ducks the mix, then
  // the decay (stretched per-tick, spans a 1/4 note) slowly restores it.
  // Applied inversed: gain = 1 - _pump_amnt * env.
  static constexpr float kPumpAttackTime = 0.015f;

  std::array<infrasonic::FeedbackSynth::Engine, kVoiceCount> _engines;

  // Stereo tape echo on the summed mix (end of the chain). Was previously a
  // per-engine effect; now a single instance processes the mixed output.
  // long enough for 5s at 48kHz
  static constexpr size_t kMaxEchoDelaySamp = 48000 * 5;
  using EchoDelay = infrasonic::EchoDelay<kMaxEchoDelaySamp>;
  // Allocated in SDRAM - the delay line is too large for SRAM
  using EchoDelayPtr = std::unique_ptr<EchoDelay>;
  EchoDelayPtr _echo_delay[2];
  float        _echo_send = 0.f;

  bleeptools::SynClock    _clock;
  Tempo                   _tempo;
  Divider                 _divider;
  Dispatcher<kVoiceCount> _dispatcher;
  Duck                    _duck;

  float _fb_norm;
  float _fb_mod_norm;
  float _body_norm;
  float _in_level;
  float _out_level_norm;
  float _pump_mult;
  float _max_pump_sec;
  float _pump_duration_norm;

  bool _diverse_timbre;
  bool _swap_pump;
  bool _auto_pump;
};
};
};
