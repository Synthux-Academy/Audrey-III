#pragma once

#include "hardware.h"
#include "nocopy.h"


namespace spotykach {
class Calibrator {
public:
    enum class Phase: uint8_t {
        idle,
        calibrating,
        storing,
        error_storing
    };

    enum class Step: uint8_t {
        neg3v,
        neg1v,
        pos1v,
        pos3v
    };

    enum class State: uint8_t {
        waiting, //yellow
        collecting, //blue
        ok, //green
        deviation //red
    };

    struct Data {
        float offset[Hardware::CV_LAST];
        infrasonic::CalibratedVOct::ReferenceReadings vOctA;
        infrasonic::CalibratedVOct::ReferenceReadings vOctB;
        uint8_t version;
    };

    Calibrator() = default;
    ~Calibrator() = default;

    void init() {
        //read persistent storage
        //if persistent storage version != version -> calibrate()
    }

    void calibrate(Hardware& hw) {
        if (_phase != Phase::idle) return;
        _phase = Phase::calibrating;
        
        _collect_offset(hw);

        _inputId = Hardware::CvInputId::CV_V_OCT_A;
        _state = State::waiting;
        _step = Step::neg3v;
    }

    void next() {
        if (_state == State::collecting || _state == State::deviation) return;
        switch (_step) {
            case Step::neg3v: _step = Step::neg1v; break;
            case Step::neg1v: _step = Step::pos1v; break;
            case Step::pos1v: _step = Step::pos3v; break;
            case Step::pos3v: 
                if (_inputId == Hardware::CV_V_OCT_A) {
                    _inputId = Hardware::CV_V_OCT_B;
                    _state = State::waiting;
                    _step = Step::neg3v;
                }
                break;
        }
    }

    void previous() {
        if (_state == State::collecting) return;
    }

    void collect(Hardware& hw) {
        if (_state == State::collecting) return;
        _state = State::collecting;
        auto avg = 0.f;
        for (int i = 0; i < kMaxAvgCount; i++) {
            avg += hw.GetControlVoltageValue(inputId());
            daisy::System::Delay(4);
        }
        avg /= static_cast<float>(kMaxAvgCount);

        using namespace infrasonic;
        CalibratedVOct::ReferenceReadings defaults;
        defaults.Defaults();
        auto target = _inputId == Hardware::CV_V_OCT_A ? &(_data.vOctA) : &(_data.vOctB);
        switch (_step) {
            case Step::neg3v:
                if (std::abs(avg - defaults.neg3v) > kDeviationTolerance) _state = State::deviation;
                else { target->neg3v = avg; _state = State::ok; }
                break;

            case Step::neg1v: 
                if (std::abs(avg - defaults.neg1v) > kDeviationTolerance) _state = State::deviation;
                else { target->neg1v = avg; _state = State::ok; }
                break;

            case Step::pos1v: 
                if (std::abs(avg - defaults.pos1v) > kDeviationTolerance) _state = State::deviation;
                else { target->pos1v = avg; _state = State::ok; }
                break;

            case Step::pos3v: 
                if (std::abs(avg - defaults.pos3v) > kDeviationTolerance) _state = State::deviation;
                else { target->pos3v = avg; _state = State::ok; }
                break;
        }
    }

    void store() {
        if (_state == State::deviation) return;
        _phase = Phase::storing;
        //TODO 
        exit();
    }

    void exit() {
        _phase = Phase::idle;
    }   

    Step step() const { return _step; }
    Phase phase() const { return _phase; } 
    State state() const { return _state; }
    Hardware::CvInputId inputId() const { return _inputId; }

private:
    NOCOPY(Calibrator)

    void _collect_offset(Hardware& hw) {
        _state = State::collecting;
        for (auto i = 0; i < Hardware::CV_LAST; i++) {
            auto avg = 0.f;
            for (auto j = 0; j < kMaxAvgCount; j++) {
                avg += hw.GetControlVoltageValue(Hardware::CvInputId(i));
                daisy::System::Delay(4);
            }
            _data.offset[i] = avg / static_cast<float>(kMaxAvgCount);
        }
    }

    static constexpr uint8_t version = 1;
    static constexpr uint8_t kMaxAvgCount = 10;
    static constexpr float kDeviationTolerance = 0.05f;

    uint8_t _avg_count;
    float _average;

    Data    _data;
    Phase   _phase;
    Step    _step;
    State   _state;
    Hardware::CvInputId _inputId;
};
};
