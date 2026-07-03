#pragma once

#include <array>
#include <daisysp.h>
#include "biquad.h"

namespace synthux {
namespace audrey {

class FxEngine {
public:
    FxEngine() = default;
    ~FxEngine() = default;

    void init(const float sample_rate);
    void process(const float in0, const float in1, float& out0, float& out1);

    void set_resonator_on(const bool, const uint8_t idx);

    void set_resonator_freq_hz(const float, const uint8_t idx);
    void set_resonator_brightness(const float, const uint8_t idx);
    void set_resonator_nonlinearity(const float, const uint8_t idx);
    void set_resonator_damping(const float, const uint8_t idx);

    void set_lpf_norm(const float);
    void set_hpf_norm(const float);

private:

    static constexpr uint8_t kResonatorsCount = 5;

    std::array<daisysp::String, kResonatorsCount> _resonators_l;
    std::array<daisysp::String, kResonatorsCount> _resonators_r;
    std::array<bool, kResonatorsCount> _resonator_on = {};

    infrasonic::LPF12 _lpf;
    infrasonic::HPF12 _hpf;
};

}
}
