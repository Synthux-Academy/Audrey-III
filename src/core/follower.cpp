#include "follower.h"
#include "daisysp.h"
#include <math.h>

using namespace spotykach;

Follower::Follower():
_value	{ 0.f },
_amp	{ 1.f }
{}

void Follower::set_speed(const float ms)
{
    _attack_ms = std::exp(ms * kof);
    _release_ms = std::exp((ms + 10.f) * kof);
}

void Follower::set_amp(const float val)
{
	_amp = val;
}

void Follower::process(const float in)
{
	//mean-square

	auto sqin = in * in;

	auto mult = sqin > _value ? _attack_ms : _release_ms;
	auto value = mult * (_value - sqin) + sqin;
	
	if ((value > 0.f 
		&& value <= 1.175494351e-38f)
        || (value < 0.f 
		&& value >= -1.175494351e-38f)) value = 0;
	
	_value = daisysp::fclamp(value, 0.f, 1.f);
}
