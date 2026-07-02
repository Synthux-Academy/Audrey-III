#pragma once

#include <daisysp.h>

namespace synthux {
namespace audrey {

class FxEngine {
public: 
    FxEngine() = default;
    ~FxEngine() = default;

    void init(const float sample_rate);
    void process(const float in0, const float in1m, float& out0, float& out1);

    void set_resonator_on(const bool, const uint8_t idx);

    void set_resonator_freq_hz(const float, const uint8_t idx);

private:

    static constexpr uint8_t kResonatorsCount = 5;

    std::array<daisysp::String, kResonatorsCount> _resonators;
};

}
}
