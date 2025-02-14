#pragma once

#include <cmath>
#include <array>
#include <functional>

#include "../nocopy.h"

static constexpr float kBPMMin = 40;
static constexpr float kBPMRange = 200;

inline static bool fcomp(const float lhs, const float rhs, const int precision = 2) {
    auto digits = precision * 10;
    auto lhs_int = static_cast<int32_t>(roundf(lhs * digits));
    auto rhs_int = static_cast<int32_t>(roundf(rhs * digits));
    return lhs_int == rhs_int;
}

namespace spotykach {

class SynClock {
public:
    SynClock();
    ~SynClock() {}

    void Init(const float update_interval_mks, const int32_t ppqn_in, const int32_t ppqn_out);

    /*
    Called by internal interrupt timer (audio callback in this implementation).
    */
    void Tick() { if (_is_running) _emit_ticks(false); }

    void SetOnTick(std::function<void(const bool)> on_tick) { _on_tick = on_tick; }

    /*
    Read external clock pin
    */
    void Process(const bool state);
    
    float Tempo() { return 60000000.f / _tempo_mks; }

    /*
    Setting tempo from internal control. 
    Has no effect in case of syncing to extrnal clock.
    */
    void SetTempo(const float norm_value);

    /*
    In case of external clock sync this
    method only schedules playback. Actual playback 
    starts on the first tick of the external clock.
    see clock_in_tick() below.
    */
    void Run() {
      if (_external_clock()) _is_about_to_run = true; else _is_running = true;
    }

    void Stop() {
      _is_running = false;
      _reset();
    }

    bool IsRunning() { return _is_running; };

private:
    NOCOPY(SynClock)

    bool _external_clock() { return _raw_manual_tempo < 0.05; }
    /*
    External clock received
    This method starts playback on first received clock
    after playback was scheduled. After that, calls sync 
    for every tick received.
    */
    void _external_clock_tick();

    /*
    See cpp file for details
    */
    void _emit_ticks(const bool on_external_tick);
    
    void _reset();
    
    uint32_t _get_tempo_mks(const float tempo) { return static_cast<uint32_t>(60.f * 1e6 / tempo); }

    std::function<void(const bool)> _on_tick;

    static constexpr float kExtClockOffset = .05f;

    float _manual_tempo;
    float _raw_manual_tempo;

    int32_t _ppqn_in;
    int32_t _ppqn_out;
    int32_t _tr_time;
    int32_t _ticks_per_clock;
    int32_t _ticks;
    int32_t _fticks;
    int32_t _ticks_at_last_clock;
    int32_t _tempo_ticks;
    int32_t _tempo_mks;
    bool _hold;
    bool _is_running;
    bool _is_about_to_run;
    bool _last_state;
};

};
