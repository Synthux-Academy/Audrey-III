#include "tempo.h"
#include "daisy_seed.h"
#include "../expose.h"

using namespace spotykach;
using namespace daisy;

Tempo::Tempo():
_prev_time  { 0 },
_bpm        { 120.f },
_pointer    { 0 },
_full       { false },
_tap        { false }
{};

void Tempo::process() {
    if (!_tap) return;
    _tap = false;

    auto time = System::GetNow();
    if (_prev_time != 0) {
        auto diff = time - _prev_time;
        if (diff < 239) { //~251BPM
            return;
        }

        if (diff > 3160) { //~19BPM
            _pointer = 0;
            _full = false;
            _prev_time = time;
            return;
        }
        _times[_pointer] = diff;
        _pointer ++;
        if (_pointer == _times.size()) {
            _full = true;
            _pointer = 0;
        }

        if (_full) {
            size_t summ = 0;
            auto size = _times.size();
            for (auto t: _times) summ += t;
            auto avg = static_cast<float>(summ) / static_cast<float>(size);
            _bpm = 60000.f / (avg);
        }
    }
    _prev_time = time;
};
