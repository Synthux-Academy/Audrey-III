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
#include "smooth.h"

namespace synthux {
namespace audrey {

class Core {
public:
  // Longest echo, set by the internal RAM its two 16-bit lines fit in (the
  // memory map is in core.cpp)
  static constexpr float  kMaxEchoDelaySec  = 1.f;
  static constexpr size_t kMaxEchoDelaySamp = 48000;
  // Shortest echo, at the bottom of the speed knob
  static constexpr float  kMinEchoDelaySec  = .05f;
  // How long the echo glides to a new delay time
  static constexpr float  kEchoSpeedLagSec  = .5f;
  // How long a jump to a new delay time crossfades (set_echo_speed_jumps)
  static constexpr float  kEchoJumpFadeSec  = .03f;

  Core();
  ~Core() {};
  
  void init(const float sample_rate, const float callback_rate);
  void process(const float* const* in, float** out, size_t size);
  // All notes off with a quick release, whatever the decay (drone off)
  void reset();

  // Tap tempo; on the internal clock the tap is also the downbeat: the clock
  // restarts in the next tick(), so the quarters (and auto pump) land on the taps
  void tap() { _tempo.tap(); _restart_on_tick = true; }
  // Clock tempo, set by tapping
  float tempo_bpm() const { return _tempo.bpm(); }
  // Call every 2 ms with the number of MIDI clock pulses received since the
  // last call, from one context only (the TIM5 interrupt)
  void tick(const uint32_t pulses);
  void set_external_clock(const bool on);
  bool external_clock() const { return _clock.external_clock(); }
  // Quarter notes the clock has played (wraps), counted in the timer
  // interrupt; the UI blinks on a change
  uint32_t quarters() const { return _quarters; }
  // MIDI Start: restart the clock, so the master's next pulse (its first
  // beat) is the downbeat and the pump's quarters line up with its beats
  void handle_start() { _restart_clock(); }

  void set_decay_norm(const float);

  void set_pitch_key(const float);
  void set_tune_norm(const float);
  // MIDI pitch bend in semitones, all voices, on top of the tune
  void set_pitch_bend_semi(const float);
  
  void set_body_norm(const float);
  void set_feedback_norm(const float);
  // MIDI aftertouch, 0..1: lifts every voice's feedback from where the knob and pad
  // pressure put it towards 1, feedback = base + lift * (1 - base), with
  // lift = min(aftertouch * sensitivity, 1). 0 (no lift) at start, so the keyboard's
  // last 0 leaves the notes at the knob
  void set_aftertouch(const float);
  // MIDI poly aftertouch, 0..1: the same lift for the voice(s) playing this note only.
  // A voice uses the larger of this and the channel's aftertouch. It goes back to 0
  // when the voice takes another note.
  void set_note_aftertouch(const uint8_t note, const float);
  // The pressure sensitivity (the plates' level), applied to both aftertouches; it
  // applies at once, to notes already lifted too. 1 at start.
  void set_aftertouch_sensitivity(const float);
  // Scales the feedback of the voice(s) that last played this note only (pad
  // pressure): feedback = knob * scale. A voice goes back to 1 (the knob) when it takes
  // another note; a let-go note keeps the scale it had. The drone voice is left out: it
  // fades to the knob once it's the last note let go, and stays there while it plays
  // the next notes.
  void set_note_feedback_scale(const uint8_t note, const float);
  void set_diverse_timbre(const bool);
  // The input level ducks each voice's feedback gain
  void set_input_ducking(const bool on);
  bool is_input_ducking() const { return _engines[0].is_input_ducking(); }
  // Each voice's body follows its note's period, so the scale stays audible at short body
  void set_body_tracking(const bool on);
  bool is_body_tracking() const { return _engines[0].is_body_tracking(); }
  
  void set_hpf_norm(const float);
  void set_lpf_norm(const float);
  
  void set_reverb_send_norm(const float);
  // The reverb's internal feedback: sets how long its tail is (0.5 short, 0.9 very long)
  void set_reverb_feedback(const float);
  
  void set_echo_fb_norm(const float);
  void set_echo_send_norm(const float);
  void set_echo_speed_norm(const float);
  // On: a new speed crossfades to its time instead of gliding (clock divisions)
  void set_echo_speed_jumps(const bool on) { _echo_speed_jumps = on; }
  
  void set_input_level_norm(const float);
  void set_output_level_norm(const float);
  
  void set_pump_amnt_norm(const float);
  void set_pump_duration_norm(const float);
  bool is_auto_pumping() const { return _auto_pump; }
  // Auto pump every this many quarter notes (1, 2 or 4), counted from the downbeat;
  // the pump time is capped at that
  void set_pump_quarters(const uint8_t quarters);
  void toggle_auto_pump();
  float pump_gain() const;
  float envelope() const;
  // Envelope of the voice(s) that last played this note, 0 if none
  float note_envelope(const uint8_t note) const;
  // Output level (peak follower, linear) of the voice(s) that last played this note
  float note_level(const uint8_t note) const;
  // Feedback amount in use: the knob plus pad pressure / aftertouch, 0..1
  // (the most any voice gets)
  float feedback_norm() const;
  void pump();

  void note_on(const uint8_t note);
  void note_off(const uint8_t note);
  void all_notes_off();

  // Envelope-followed peak of the engines' summed output, taken before the
  // echo/pump/output-level stages - i.e. how hard the feedback+distortion
  // loop is actually driving right now, independent of the FEEDBACK knob
  // position or the OUTPUT level knob. For visualizations that should track
  // audible buildup rather than a control's angle.
  float output_level() const { return _output_level; }

  // How harmonically rich the same signal is: the share of its energy sitting
  // above kBrightSplitHz, which is above every fundamental this engine can
  // produce. A cleanly decaying string reads low; overdrive folding in upper
  // harmonics pushes it up. Roughly independent of how loud the signal is, so
  // it separates "harsh" from "loud" - a quiet buzzing tail and a loud clean
  // swell are distinguishable. Reads 0 below kBrightFloor (silence).
  float output_brightness() const { return _output_brightness; }

  // Peak of the last block's stereo mix after echo, reverb and pump, before the
  // Output knob: the auto-sleep silence check (specs/auto-sleep.md 3.1)
  float block_peak() const { return _block_peak; }

  bool is_droning() const { return _dispatcher.is_stashing(); }
  void set_droning(const bool on) {  
    _dispatcher.set_stashing(on); 
    set_diverse_timbre(on);
    if (!on) reset();
  }  

private:
  NOCOPY(Core)

  void _on_clock_tick(const bool external_tick);
  void _restart_clock();

  void _apply_feedback();
  void _fade_drone_to_knob();
  void _apply_voice_feedback(const uint8_t index);
  float _voice_feedback_norm(const uint8_t index) const;
  void _apply_body();
  void _apply_pump_duration();

  // Maps a Driver voice index onto the matching engine.
  infrasonic::FeedbackSynth::Engine& _voice(const uint8_t index);

  static constexpr uint8_t kVoiceCount = 3;

  // The voices are summed at 1/3 so three of them don't overrun the bus
  static constexpr float kVoiceGain     = 1.f / kVoiceCount;
  // Into the output SoftClip (linear-ish to about +-1, holds at +-1 from +-3):
  // sets one voice's output level, the same as before the 1/3 voice gain
  static constexpr float kMixGain       = 1.33f;
  // Echo feedback at the top of the knob: below 1 so old repeats fade out
  // instead of piling up until the echo sits at its clip
  static constexpr float kMaxEchoFeedback = 0.95f;
  static constexpr float kBodyShift     = 0.25f;
  static constexpr float kFeedbackShift = 0.0625f;
  // Diverse timbre never pulls a voice's feedback below this (or below its own
  // value, if that's lower): the loop sustains only from about 0.2
  static constexpr float kDiverseFeedbackFloor = 0.25f;
  static constexpr float kMaxFilterStereoShiftHz = 30.0f;

  // Sidechain-style "pump" on the mixed output. Retriggered on musical
  // divisions in _on_clock_tick: the fixed ~15ms attack ducks the mix, then
  // the decay (stretched per-tick, spans a 1/4 note) slowly restores it.
  // Applied inversed: gain = 1 - _pump_amnt * env.
  static constexpr float kPumpAttackTime = 0.015f;

  // Envelope follower feeding output_level(). The attack is deliberately
  // slow: a feedback swell takes seconds to build, so tracking it rather
  // than every pluck transient is what makes the visual growth read as a
  // swell. The decay is slower still, so reverb tails carry.
  static constexpr float kLevelAttackTime = 0.08f;
  static constexpr float kLevelDecayTime  = 0.35f;

  // Split point for output_brightness(). Engine::kMaxPitch (72) tops out
  // around 523Hz, so everything above this is overtone content rather than
  // anyone's fundamental. Its envelopes are slower than the level follower's
  // - a ratio needs both sides settled to mean anything.
  static constexpr float kBrightSplitHz    = 1000.f;
  static constexpr float kBrightAttackTime = 0.02f;
  static constexpr float kBrightDecayTime  = 0.30f;
  static constexpr float kBrightFloor      = 0.004f;

  // Per-voice output level for note_level(): quick to rise on a touch,
  // falls with the sound
  static constexpr float kVoiceLevelAttackTime = 0.01f;
  static constexpr float kVoiceLevelDecayTime  = 0.15f;

  // A voice still on when it gets a new note (stolen, or the drone) glides there:
  // pitch, feedback and body take this long
  static constexpr float kGlideSec = .15f;
  // The last note let go in drone mode fades from its pad pressure to the knob in this time
  static constexpr float kDroneFadeSec = 3.f;
  static constexpr uint8_t kNoVoice = 0xff;

  // Input noise gate, on the input before the gain: with nothing plugged in,
  // turning up the input feed would otherwise send the codec's hiss into the
  // engines. Opens above -54 dBFS, closes below -60 dBFS after a hold. The
  // bring-up measured the input noise floor at about -81 dBFS RMS.
  static constexpr float kGateOpenLevel     = 0.002f;
  static constexpr float kGateCloseLevel    = 0.001f;
  static constexpr float kGateHoldTime      = 0.1f;
  static constexpr float kGateDetectAttack  = 0.001f;
  static constexpr float kGateDetectRelease = 0.05f;
  static constexpr float kGateFadeIn        = 0.002f;
  static constexpr float kGateFadeOut       = 0.08f;

  // Mono input: a cable in L only leaves R at the codec's noise floor, so L is
  // copied to R. Mono once L is above the gate's open level while R stays below
  // its close level for kMonoHoldTime; stereo again as soon as R reaches the
  // open level. With no signal on either side the state stays as it was. The
  // switch crossfades R between its own signal and L over kMonoFade.
  static constexpr float kMonoHoldTime = 0.25f;
  static constexpr float kMonoFade     = 0.02f;

  std::array<infrasonic::FeedbackSynth::Engine, kVoiceCount> _engines;

  // Stereo tape echo on the summed mix (end of the chain). Was previously a
  // per-engine effect; now a single instance processes the mixed output.
  using EchoDelay = infrasonic::EchoDelay<kMaxEchoDelaySamp>;
  EchoDelay    _echo_delay[2];
  float        _echo_send = 0.f;
  bool         _echo_speed_jumps = false;

  bleeptools::SynClock    _clock;
  Tempo                   _tempo;
  Divider                 _divider;
  Dispatcher<kVoiceCount> _dispatcher;
  Duck                    _duck;

  float _fb_norm;
  float _aftertouch = 0.f;
  float _aftertouch_sensitivity = 1.f;
  // Per-voice poly aftertouch and the note it was set for
  std::array<float, kVoiceCount> _voice_aftertouch {};
  std::array<uint8_t, kVoiceCount> _voice_aftertouch_note {};
  // Per-voice scale (pad pressure) and the note it was set for
  std::array<float, kVoiceCount> _voice_fb_scale;
  std::array<uint8_t, kVoiceCount> _voice_fb_scale_note;
  // The voice carrying the drone (stashed, or playing the plate that took the stash),
  // kNoVoice if none. Written in the main loop, read in the audio callback
  volatile uint8_t _drone_vox = kNoVoice;
  float _drone_fade_step; // scale change per callback
  float _body_norm;
  float _in_level;

  float _gate_detect   = 0.f;
  float _gate_gain     = 0.f;
  bool  _gate_open     = false;
  uint32_t _gate_hold  = 0;
  uint32_t _gate_hold_samples;
  float _gate_detect_attack_kof;
  float _gate_detect_release_kof;
  float _gate_fade_in_kof;
  float _gate_fade_out_kof;

  float _mono_detect_l = 0.f;
  float _mono_detect_r = 0.f;
  float _mono_mix      = 0.f; // 0: R is R, 1: R is L
  bool  _mono          = false;
  uint32_t _mono_hold  = 0;
  uint32_t _mono_hold_samples;
  float _mono_fade_kof;
  float _out_level_norm;
  float _pump_mult;
  float _max_pump_sec;
  float _pump_duration_norm;
  float pump_gain_;
  float _output_level;
  OnePoleSmoother _level_follower;

  float _output_brightness;
  float _hf_split_state;
  float _total_env;
  float _hf_env;
  float _hf_split_kof;
  float _bright_attack_kof;
  float _bright_decay_kof;

  std::array<float, kVoiceCount> _voice_level {};
  float _voice_attack_kof;
  float _voice_decay_kof;

  bool _diverse_timbre;
  bool _auto_pump;
  volatile uint32_t _quarters = 0;
  volatile bool _restart_on_tick = false; // set by tap(), taken in tick()
  uint8_t  _pump_quarters = 4;
  float    _quarter_sec = .5f; // the clock's last quarter, from the timer interrupt
  uint32_t _pump_count = 0; // quarters since the downbeat, in the timer interrupt
  float _block_peak = 0.f;
};
};
};
