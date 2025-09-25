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
    float flux_intensity() const { return _flux_intensity; };
    void set_flux_mix(const float norm);
    float flux_mix() const { return _flux_mix; };
    void set_flux_fb(const float norm);
    float flux_fb() const { return _flux_fb; };

    void set_grit_intensity(const float norm);
    float get_grit_intensity();
    void set_grit_mix(const float norm);
    float get_grit_mix();

    void set_flux_on(const bool);
    void set_grit_on(const bool);
    void toggle_grit_lock();
    void toggle_flux_lock();

    void process(float& inout0, float& inout1);

    bool grit_lock = false;
    bool flux_lock = false;
    
    Mode mode() const { return _mode; }
    
    private:
    static constexpr size_t kMaxFeedbackDelaySamp = 10000;
    static constexpr size_t kMaxEchoDelaySamp = 48000 * 5;
    MonoFx _mono_fx;
    PolyFx _poly_fx;
    ChordFx _chord_fx;
    
    float echo_send_ = 0.0f;
    float fb_delay_smooth_coef_;
    const float fb_delay_samp_ = 1000.f;
    const float fb_delay_samp_target_ = 64.f;
    
    std::unique_ptr<daisysp::DelayLine<float, kMaxFeedbackDelaySamp>> fb_delayline_[2];
    
    using EchoDelayPtr = std::unique_ptr<infrasonic::EchoDelay<kMaxEchoDelaySamp>>;
    EchoDelayPtr echo_delay_[2];    
    
    Mode _mode;
    bool _grit_on = false;
    bool _flux_on = false;
    bool _mode_initialized = false;
    
    float _flux_mix = 0.5f;
    float _flux_intensity = 0.5f;
    float _flux_fb = 0.25f;
    
    NOCOPY(Fx)
};

};