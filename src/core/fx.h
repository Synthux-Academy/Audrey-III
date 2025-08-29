#pragma once

#include "nocopy.h"

namespace spotykach {

class Fx {
public:
    Fx() = default;
    ~Fx() = default;

    void init(const float sample_rate);

    void set_flux_intencity(const float norm);
    void set_flux_mix(const float norm);

    void set_grit_intencity(const float norm);
    void set_grit_mix(const float norm);

    void process(float& inout0, float& inout1);

private:
    NOCOPY(Fx)
};

};
