#include "calibrator.h"
#include "expose.h"

using namespace spotykach;
using namespace daisy;
using namespace infrasonic;

Calibrator::Calibrator(Hardware& hw, Settings& settings):
    _hw         { hw },
    _settings   { settings },
    _phase      { Phase::idle },
    _step       { Step::neg3v },
    _state      { State::waiting },
    _voctId     { Hardware::CV_LAST }
    {};

void Calibrator::init() 
{
    if (!_settings.is_user_defined() || !_settings.is_current()) {
        _calibrate();
    }
    else {
        apply_and_exit();
    }
}

float Calibrator::correct(Hardware::CvInputId id, const float input) {
    return input - _settings.data().offset[id];
}

void Calibrator::_calibrate() 
{
    if (_phase != Phase::idle) return;
    _phase = Phase::calibrating;
    
    daisy::System::Delay(500);

    _collect_offset();

    _voctId = Hardware::CvInputId::CV_V_OCT_A;
    _state = State::waiting;
    _step = Step::neg3v;
}

void Calibrator::next() 
{
    if (_state == State::collecting || _state == State::deviation) return;
    switch (_step) {
        case Step::neg3v: _step = Step::neg1v; break;
        case Step::neg1v: _step = Step::pos1v; break;
        case Step::pos1v: _step = Step::pos3v; break;
        case Step::pos3v: 
            if (_voctId == Hardware::CV_V_OCT_A) {
                _voctId = Hardware::CV_V_OCT_B;
                _step = Step::neg3v;
            }
            break;
    }
    _state = State::waiting;
}

void Calibrator::previous() 
{
    if (_state == State::collecting) return;
    switch (_step) {
        case Step::neg3v: 
            if (_voctId == Hardware::CV_V_OCT_B) {
                _voctId = Hardware::CV_V_OCT_A;
                _step = Step::pos3v;
            }
            break;
        case Step::neg1v: _step = Step::neg3v; break;
        case Step::pos1v: _step = Step::neg1v; break;
        case Step::pos3v: _step = Step::pos1v; break;
    }
    _state = State::waiting;
}

void Calibrator::collect() 
{
    if (_state == State::collecting) return;
    _state = State::collecting;
    auto avg = 0.f;
    for (int i = 0; i < kMaxAvgCount; i++) {
        avg += _hw.GetControlVoltageValue(vOctId(), true);
        daisy::System::Delay(4);
    }
    avg /= static_cast<float>(kMaxAvgCount);

    auto& data = _settings.data();
    auto target = _voctId == Hardware::CV_V_OCT_A ? &(data.v_oct_a) : &(data.v_oct_b);
    auto defaults = _defaults.v_oct_a;
    switch (_step) {
        case Step::neg3v: 
            if (std::fabs(avg - defaults.neg3v) > kDeviationTolerance) { 
                _state = State::deviation; 
            }
            else { 
                target->neg3v = avg;
                _state = State::ok; 
            }
            break;

        case Step::neg1v: 
            if (std::abs(avg - defaults.neg1v) > kDeviationTolerance) {
                _state = State::deviation;
            }
            else { 
                target->neg1v = avg; 
                _state = State::ok; 
            }
            break;

        case Step::pos1v: 
            if (std::abs(avg - defaults.pos1v) > kDeviationTolerance) { 
                _state = State::deviation; 
            }
            else { 
                target->pos1v = avg; 
                _state = State::ok; 
            }
            break;

        case Step::pos3v: 
            if (std::abs(avg - defaults.pos3v) > kDeviationTolerance) {
                _state = State::deviation;
            }
            else { 
                target->pos3v = avg; 
                _state = State::ok; 
            }
            break;
    }
}

void Calibrator::apply_and_exit() 
{
    _voct_a.Init(_settings.data().v_oct_a);
    _voct_b.Init(_settings.data().v_oct_b);
    _phase = Phase::idle;
}

void Calibrator::_collect_offset() {
    _voctId = Hardware::CvInputId::CV_LAST;
    _state = State::collecting;
    for (auto i = 0; i < Hardware::CV_LAST; i++) {
        auto avg = 0.f;
        for (auto j = 0; j < kMaxAvgCount; j++) {
            avg += _hw.GetControlVoltageValue(Hardware::CvInputId(i), true);
            daisy::System::Delay(4);
        }
        avg = avg / static_cast<float>(kMaxAvgCount);
        if (std::abs(avg) > 0.03) {
            _state = State::deviation;
            return;
        }
        if (i == Hardware::CvInputId::CV_SIZE_POS_A) {
            _average = avg;
        }
        _settings.data().offset[i] = avg;
    }
}
