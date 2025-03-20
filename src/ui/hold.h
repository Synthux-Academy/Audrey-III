#pragma once

#include <daisy_seed.h>

namespace spotykach {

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
    bool passed_threshold() {
        if (_count == 0) return false;
        if (_timer.HasPassedMs(40)) {
            _indicate = !_indicate;
            if (_count >= 40) {
                end();
                return true;
            }
            _count ++;
            _timer.Restart();
            return false;
        }
        return false;
    }
    bool inidcate() {
        return _indicate && _count > 5;
    }
    bool is_holding() { 
        return _count != 0; 
    }
    void end() {
        _count = 0;
        _indicate = false;
    }

private:
    daisy::StopwatchTimer _timer;
    uint8_t _count;
    bool _indicate;
};

};
