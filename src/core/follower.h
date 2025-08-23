#pragma once

namespace spotykach {

class Follower {
public:
    Follower();
    ~Follower() = default;

    void set_speed(const float ms);
    void set_amp(const float val);
    void process(const float in);
    float value() const { return _value * _amp; }

private:
    static constexpr auto ln367 = -0.99967234081320612357829304641019f;
    static constexpr auto kof = ln367 / 48.f; //ln(36,7) / (samplerate * 0.001)

    float _attack_ms;
    float _release_ms;
    float _value;
    float _amp;
};
};
