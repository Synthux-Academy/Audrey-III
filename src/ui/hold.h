#pragma once

#include <daisy_seed.h>

namespace synthux {
namespace audrey {

template<uint8_t counts>
class Hold {
public:
    void init() {
        _timer.Init();
    }
    void begin() {
        if (_count == 0) {
            _timer.Restart();
        }
        _count = 1;
    }
    bool process() {
        if (_passed) {
            return true;
        }
        else {
            _passed = _passed_threshold();
            return _passed;
        }
    }
    bool indicate() {
        return _indicate && _count > std::min(uint8_t(5), counts);
    }
    bool is_holding() { 
        return _count != 0; 
    }
    bool passed() {
        return _passed;
    }
    void end() {
        _count = 0;
        _indicate = false;
        _passed = false;
    }

private:
    bool _passed_threshold() {
        if (_count == 0) return false;
        if (_timer.HasPassedMs(50)) {
            _indicate = !_indicate;
            if (_count >= counts) {
                end();
                return true;
            }
            _count ++;
            _timer.Restart();
            return false;
        }
        return false;
    }
    daisy::StopwatchTimer _timer;
    uint8_t _count;
    bool _indicate;
    bool _passed;
};

};
};
