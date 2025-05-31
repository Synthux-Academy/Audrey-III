#pragma once

#include "hw/hardware.h"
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
        infrasonic::CalibratedVOct::ReferenceReadings v_oct_a;
        infrasonic::CalibratedVOct::ReferenceReadings v_oct_b;
        uint8_t version;
    };

    Calibrator();
    ~Calibrator() = default;

    void init(Hardware& hw);

    void calibrate(Hardware& hw);

    void next();
    void previous();

    void collect(Hardware& hw);

    void store();
    void exit();

    Step step() const { return _step; }
    Phase phase() const { return _phase; } 
    State state() const { return _state; }
    Hardware::CvInputId vOctId() const { return _voctId; }

private:
    NOCOPY(Calibrator)

    void _collect_offset(Hardware& hw);

    static constexpr uint8_t version = 1;
    static constexpr uint8_t kMaxAvgCount = 10;
    static constexpr float kDeviationTolerance = 0.05f;

    Data    _data;
    Phase   _phase;
    Step    _step;
    State   _state;
    Hardware::CvInputId _voctId;
    uint8_t _avg_count;
    float _average;
};
};
