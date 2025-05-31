#include "calibrator.h"

using namespace spotykach;

Calibrator::Calibrator():
    _phase { Phase::idle },
    _step { Step::neg3v },
    _state { State::waiting },
    _voctId { Hardware::CV_LAST }
    {};

void Calibrator::init(Hardware& hw) {
    for (auto i = 0; i < Hardware::CvInputId::CV_LAST; i++) {
        if (i != Hardware::CvInputId::CV_V_OCT_A && i != Hardware::CvInputId::CV_V_OCT_B) {
            hw.SetControlVoltageOffset(Hardware::CvInputId(i), _data.offset[i]);
        }
    }

    hw.SetVOctReferenceValues(Hardware::CV_V_OCT_A, _data.v_oct_a);
    hw.SetVOctReferenceValues(Hardware::CV_V_OCT_B, _data.v_oct_b);
    
    //read persistent storage
    //if persistent storage version != version -> calibrate()
    // calibrate(hw);
}

void Calibrator::calibrate(Hardware& hw) 
{
    if (_phase != Phase::idle) return;
    _phase = Phase::calibrating;
    
    _collect_offset(hw);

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
                _state = State::waiting;
                _step = Step::neg3v;
            }
            break;
    }
}

void Calibrator::previous() 
{
    if (_state == State::collecting) return;
    switch (_step) {
        case Step::neg3v: 
            if (_voctId == Hardware::CV_V_OCT_B) {
                _voctId = Hardware::CV_V_OCT_A;
                _state = State::waiting;
                _step = Step::pos3v;
            }
            break;
        case Step::neg1v: _step = Step::neg3v; break;
        case Step::pos1v: _step = Step::neg1v; break;
        case Step::pos3v: _step = Step::pos1v; break;
    }
}

void Calibrator::collect(Hardware& hw) 
{
    if (_state == State::collecting) return;
    _state = State::collecting;
    auto avg = 0.f;
    for (int i = 0; i < kMaxAvgCount; i++) {
        avg += hw.GetControlVoltageValue(vOctId());
        daisy::System::Delay(4);
    }
    avg /= static_cast<float>(kMaxAvgCount);
    
    infrasonic::CalibratedVOct::ReferenceReadings defaults;
    defaults.Defaults();
    auto target = _voctId == Hardware::CV_V_OCT_A ? &(_data.v_oct_a) : &(_data.v_oct_b);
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
            if (std::abs(avg - defaults.pos3v) > kDeviationTolerance) _state = State::deviation;
            else { target->pos3v = avg; _state = State::ok; }
            break;
    }
}

void Calibrator::store() 
{
    if (_state == State::deviation) return;
    _phase = Phase::storing;
    //TODO 
    exit();
}

void Calibrator::exit() 
{
    _phase = Phase::idle;
}

void Calibrator::_collect_offset(Hardware& hw) {
    _voctId = Hardware::CvInputId::CV_LAST;
    _state = State::collecting;
    for (auto i = 0; i < Hardware::CV_LAST; i++) {
        auto avg = 0.f;
        for (auto j = 0; j < kMaxAvgCount; j++) {
            avg += hw.GetControlVoltageValue(Hardware::CvInputId(i));
            daisy::System::Delay(4);
        }
        avg /= static_cast<float>(kMaxAvgCount);
        if (std::abs(avg) > 0.03) {
            _state = State::deviation;
            return;
        }
        _data.offset[i] = avg / static_cast<float>(kMaxAvgCount);
    }
}
