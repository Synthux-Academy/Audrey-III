#pragma once

#include <array>
#include <algorithm>

namespace spotykach {

template<size_t size>
struct LUTSin {
  std::array<float, size> table;
  constexpr LUTSin(): table() {
    auto pi = 3.14159265358979323846264338327950288;
    for (size_t i = 0; i < size; i++) {
      auto s = static_cast<float>(std::sin(2.f * pi * static_cast<float>(i) / static_cast<float>(size)));
      table[i] = std::clamp(s, -1.f, 1.f); 
    }
  }
};

class LUTSinOsc {
public:
    LUTSinOsc():
    _freq_kof         { 0 },
    _phase            { 0 },
    _phase_increment  { 0 },
    _phase_offset     { 0 },
    _amp              { 1.f }
    {}

    ~LUTSinOsc() {}

    void init(float sample_rate) {
      _freq_kof = static_cast<float>(kSize) / sample_rate;
    }

    void set_freq(const float freq) {
        _phase_increment = freq * _freq_kof;
    }

    void set_amp(const float amp) { 
      _amp = amp; 
    }

    void set_phase_offset(const float value) {
      _phase_offset = static_cast<float>(kSize) * value;
    }

    void reset() {
      _phase = 0;
    }

    float process() {
      auto size = static_cast<float>(kSize);
      auto phase = _wrap_min_max(_phase + _phase_offset, 0.f, size);

      //Do linear interpollation a + k * (b - a)
      auto _int_phase = static_cast<size_t>(phase);
      auto _frac_phase = phase - _int_phase;
      auto _next_phase = _int_phase + 1;
      while (_next_phase >= kSize) _next_phase -= kSize;
      auto sample = _lut.table[_int_phase] + _frac_phase * (_lut.table[_next_phase] - _lut.table[_int_phase]);

      //Advance phase
      _phase += _phase_increment;
      while (_phase >= size) _phase -= size;
      
      return sample * _amp;
    }

private:
    LUTSinOsc(const LUTSinOsc &other) = delete;
    LUTSinOsc(LUTSinOsc &&other) = delete;
    LUTSinOsc& operator=(const LUTSinOsc &other) = delete;
    LUTSinOsc& operator=(LUTSinOsc &&other) = delete;

    // https://stackoverflow.com/questions/4633177/how-to-wrap-a-float-to-the-interval-pi-pi
    float _wrap_max(const float x, const float max) {
      return fmodf(max + fmodf(x, max), max);
    }
    float _wrap_min_max(const float x, const float min, const float max) {
      return min + _wrap_max(x - min, max - min);
    }

    float _freq_kof;
    float _phase;
    float _phase_increment;
    float _phase_offset;
    float _amp;

    static constexpr size_t kSize = 512;
    static constexpr LUTSin<kSize> _lut = LUTSin<kSize>();
};

};
