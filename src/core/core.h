// SYNTHUX ACADEMY /////////////////////////////////////////
// SPOTYKACH ///////////////////////////////////////////////
#pragma once

#include <array>
#include <random>

#include "nocopy.h"
#include "config.h"

#include "driver.h"

#include "lfo.h"

#include "xfade.h"

#include "follower.h"

namespace spotykach {

enum class Route: uint8_t {
  DoubleMono,
  Stereo,
  GenerativeStereo
};

enum class ModType: uint8_t {
  Follow,
  LFO
};

class Core {
public:
  Core();
  ~Core() {}
  
  void init(const float sample_rate, const float buffer_size);

  Driver& driver() { return _driver; }
  Deck& deck(const Deck::Ref ref) { return _decks[ref]; }

  void set_source(const Deck::Source source, const Deck::Ref deck) { _source[deck] = source; }

  ModType mod_a_type() const { return _mod_a_type; };
  void set_mod_a_type(const ModType type);
  
  ModType mod_b_type() const { return _mod_b_type; };
  void set_mod_b_type(const ModType type);

  void set_lfo_a_type(const LFO::Type);
  void set_lfo_a_freq_norm(const float); //also follower speed
  void set_lfo_a_amp_norm(const float);

  void set_lfo_b_type(const LFO::Type);
  void set_lfo_b_freq_norm(const float); //also follower speed
  void set_lfo_b_amp_norm(const float);

  void process_mod(float& out_a, float& out_b);

  float mix() const { return _xfade.Stage(); }
  void set_mix(const float value) { _mix = value; }
  void mix_mod_in(const float value) { 
    if (value < 0.01) _mix_mod = 0.f;
    else _mix_mod = value; 
  }

  void set_route(const Route val) { _route = val; }
  Route route() const { return _route; }

  void set_click_mix(const float value) { _click_mix = value; }

  void tick(const bool external_tick) { _driver.tick(external_tick); }
  void prepare();
  void process(const float* const* in, float** out, size_t size);

private:
  NOCOPY(Core)
  
  void _resolve_mix() {
    _xfade.SetStage(std::clamp(_mix + _mix_mod, 0.f, 1.f));
  }

  static constexpr uint8_t kNotesCount = 7;
  static constexpr uint8_t kVoxCount = 4;

  std::array<Deck, Deck::Count> _decks;
  Driver                _driver;
  LFO                   _lfo_a;
  LFO                   _lfo_b;
  Follower              _follow_a;
  Follower              _follow_b;
  XFade                 _xfade;
  Click                 _click;

  std::array<float, Deck::Count> _pos_mod_amnt;

  std::default_random_engine _rand_engine;
  std::uniform_int_distribution<uint8_t> _dice;

  std::array<Deck::Source, Deck::Count> _source;

  Route _route;

  std::array<float, 2> _reverb_in;
  std::array<float, 2> _reverb_out;
  std::array<float, 2> _bus;

  float _click_mix;
  float _mix;
  float _mix_mod;
  ModType _mod_a_type;
  ModType _mod_b_type;
};

};
