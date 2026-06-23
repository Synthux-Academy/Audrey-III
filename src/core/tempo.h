#pragma once

#include <array>
#include "nocopy.h"

namespace synthux {
namespace audrey {

class Tempo {
public:
    Tempo();
    ~Tempo() = default;

    float bpm() const { return _bpm; }

    void tap() { _tap = true; };

    void process();

private:
    NOCOPY(Tempo)

    void _reset();

    std::array<size_t, 4> _times;
    size_t _prev_time;
    float _bpm;
    uint8_t _pointer;
    bool _full;
    bool _tap;
};

};
};
