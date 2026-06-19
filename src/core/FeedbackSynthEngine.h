#pragma once

#include <memory>
#include <daisysp.h>
#include "biquad.h"
#include "KarplusString.h"
#include "mparam.h"
#include "adenv.h"
#include "animate.h"
#include "scale.h"
#include "divider.h"
#include "synclock.h"
#include "echo.h"
#include "nocopy.h"

#ifdef __arm__
#include <dev/sdram.h>
#endif

namespace audrey {

class Core;

class Engine {
public:
  Engine();
  ~Engine() {}

  void init(const float sample_rate, ParameterManager *params, audrey::Core *core, const float buffer_size);

  void set_frequency(const float norm);

  void set_feedback(const float norm);

  void set_body(const float norm);
  void set_lpf(const float norm);
  void set_hpf(const float norm);

  void set_delay_speed(const float echo_time);
  void set_delay_reps(const float echo_fb);
  void set_delay_send(const float echo_send);

  void set_reverb_decay(const float time);
  void set_reverb_send(const float send);

  void set_output_level(const float level);
  void set_input_level(const float level);
  void set_wet_level(const float level);

  void set_dj_filter(const float norm);

  void set_pump_depth(const float depth);
  void set_pump_decay(const float speed);
  void trigger_envelope() { _envelope.trigger(); }
  void set_trigger_source(const bool external);

  void set_animate(const float value);

  void reset();
  void process_clock_in(const bool state);

  void Process(float in, float &outL, float &outR);
  
  void set_divider(const float value) ;
  void tick();

private:
  // long enough for 250ms at 48kHz
  static constexpr size_t kMaxFeedbackDelaySamp = 12000;
  // long enough for 5s at 48kHz
  static constexpr size_t kMaxEchoDelaySamp = 48000 * 5;

  float sample_rate_;
  float fb_gain_ = 0.0f;
  float echo_send_ = 0.0f;
  float verb_mix_ = 0.0f;
  float pump_depth_ = 0.0f;
  float output_level_ = 1.0f;
  float output_level_target_ = 1.0f;
  float wet_level = 1.0f;
  float input_level_ = 1.0f;
  float reverb_send_ = 0.f;
  float cutoff_hz_lp = 18000.0f;
  float cutoff_hz_hp = 10.0f;
  bool drone = true;
  bool ext_trigger = false;
  float delay_s = 0.05f;
  float LP_cutoff_hz = 18000.0f;
  float HP_cutoff_hz = 250.0f;
  float animator_LP_depth_ = 0.0f;
  float animator_HP_depth_ = 0.0f;
  float animator_body_depth_ = 0.0f;

  float fb_delay_smooth_coef_;
  float fb_delay_samp_ = 1000.f;
  float fb_delay_samp_target_ = 64.f;
  float _freq_mult;
  int _div = 4;
  int count = 0;
  infrasonic::KarplusString strings_[2];
  daisysp::WhiteNoise noise_;
  daisysp::DelayLine<float, kMaxFeedbackDelaySamp>* fb_delayline_[2];
  daisysp::Overdrive overdrive_[2];

  using EchoDelayPtr = std::unique_ptr<infrasonic::EchoDelay<kMaxEchoDelaySamp>>;
  EchoDelayPtr echo_delay_[2];

  infrasonic::LPF12 fb_lpf_;
  infrasonic::HPF12 fb_hpf_;

  infrasonic::LPF12 in_lpf_;
  infrasonic::HPF12 in_hpf_;

  using VerbPtr = std::unique_ptr<daisysp::ReverbSc>;
  VerbPtr verb_;

  Engine(const Engine &other) = delete;
  Engine(Engine &&other) = delete;
  Engine& operator=(const Engine &other) = delete;
  Engine& operator=(Engine &&other) = delete;
  
  daisysp::StringVoice _osc;

  std::array<float, 2> _bus;
  std::array<bool, 128> _hold;

  float _volume;
  float  _tempo = 100.f;
  
  float brightness;
  float structure;
  float damping;
  uint8_t human_string_chance;
  uint8_t human_note_chance;
  uint8_t _note_on_count;
  bool _is_latched;
  bool _is_arp_on;
};
};
