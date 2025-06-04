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
        Data() { memset(&offset, 0, sizeof(float) * Hardware::CV_LAST); }
        ~Data() = default;

        float offset[Hardware::CV_LAST];
        infrasonic::CalibratedVOct::ReferenceReadings v_oct_a;
        infrasonic::CalibratedVOct::ReferenceReadings v_oct_b;
        uint8_t version = 1;

        bool operator != (const Data& other) const { return true; }
    };

    Calibrator(Hardware& hw);
    ~Calibrator() = default;

    void init();

    void next();
    void previous();

    void collect();

    void store();
    void apply_and_exit();

    float correct(Hardware::CvInputId id, const float input);
    float correctVOctA(const float value) { return _voct_a.Process(value); }
    float correctVOctB(const float value) { return _voct_b.Process(value); }

    Step step() const { return _step; }
    Phase phase() const { return _phase; } 
    State state() const { return _state; }
    Hardware::CvInputId vOctId() const { return _voctId; }

private:
    NOCOPY(Calibrator)

    void _calibrate();
    void _collect_offset();

    static constexpr uint8_t storage_version = 1;
    static constexpr uint8_t data_version = 3;
    static constexpr uint8_t kMaxAvgCount = 50;
    static constexpr float kDeviationTolerance = 0.02f;
    
    static constexpr char slug[4] = "cal";
    daisy::PersistentStorage<Data, slug, storage_version> _storage;
    Hardware& _hw;
    
    infrasonic::CalibratedVOct _voct_a;
    infrasonic::CalibratedVOct _voct_b;

    Data    _data;
    Data    _defaults;
    Phase   _phase;
    Step    _step;
    State   _state;
    Hardware::CvInputId _voctId;
    uint8_t _avg_count;
    float _average;
};
};
