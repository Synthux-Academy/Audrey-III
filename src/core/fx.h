#pragma once

#include "../nocopy.h"
#include "mode.h"
#include "monoFx.h"
#include "polyFx.h"
#include "chordFx.h"
#include "biquad.h"
#include "echo.h"
#include <memory>

namespace spotykach {

class Fx {
public:
    Fx() = default;
    ~Fx() = default;

    void init(const float sample_rate);

    void set_mode_once(const Mode);
    void switch_mode();

    void set_flux_intensity(const float norm);
    void set_flux_mix(const float norm);

    void set_grit_intensity(const float norm);
    float get_grit_intensity();
    void set_grit_mix(const float norm);
    float get_grit_mix();
    void set_flux_fb(const float norm);

    void set_flux_on(const bool);
    void set_drift_on(const bool);
    void toggle_drift_lock();
    void toggle_flux_lock();

    void process(float& inout0, float& inout1);

    bool drift_lock = false;
    bool flux_lock = false;
    float flux_mix = 0.0f;
    float flux_intensity = 0.0f;
    float flux_fb = 0.0f;

    Mode mode() const { return _mode; }

private:
    static constexpr size_t kMaxFeedbackDelaySamp = 12000;
    // long enough for 5s at 48kHz
    static constexpr size_t kMaxEchoDelaySamp = 48000 * 5;
    MonoFx _mono_fx;
    PolyFx _poly_fx;
    ChordFx _chord_fx;

    float echo_send_ = 0.0f;
    float fb_delay_smooth_coef_;
    float fb_delay_samp_ = 1000.f;
    float fb_delay_samp_target_ = 64.f;

    daisysp::DelayLine<float, kMaxFeedbackDelaySamp> fb_delayline_[2];

    using EchoDelayPtr = std::unique_ptr<infrasonic::EchoDelay<kMaxEchoDelaySamp>>;
    EchoDelayPtr echo_delay_[2];

    float _sample_rate = 48000;
    
    
    Mode _mode;
    bool _drift_on = false;
    bool _flux_on = false;
    bool _mode_initialized = false;
    NOCOPY(Fx)
};

};