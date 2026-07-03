#include "fx.engine.h"
#include "infrasonic.utils.h"

using namespace infrasonic;
using namespace synthux::audrey;
using namespace daisysp;

void FxEngine::init(const float sample_rate)
{
  for (uint8_t i = 0; i < kResonatorsCount; i++) {
    _resonators_l[i].Init(sample_rate);
    _resonators_l[i].SetBrightness(.8f);
    _resonators_l[i].SetFreq(440.f);
    _resonators_l[i].SetDamping(.5f);

    _resonators_r[i].Init(sample_rate);
    _resonators_r[i].SetBrightness(.8f);
    _resonators_r[i].SetFreq(440.f);
    _resonators_r[i].SetDamping(.5f);
  }

  _lpf.Init(sample_rate);
  _lpf.SetQ(0.9f);
  _lpf.SetCutoff(18000.0f);

  _hpf.Init(sample_rate);
  _hpf.SetQ(0.9f);
  _hpf.SetCutoff(60.f);
}

void FxEngine::set_resonator_on(const bool on, const uint8_t idx)
{
  _resonator_on[idx] = on;
}

void FxEngine::set_resonator_freq_hz(const float hz, const uint8_t idx)
{
  _resonators_l[idx].SetFreq(hz);
  _resonators_r[idx].SetFreq(hz);
}
void FxEngine::set_resonator_brightness(const float norm, const uint8_t idx)
{
  _resonators_l[idx].SetBrightness(norm);
  _resonators_r[idx].SetBrightness(norm);
}
void FxEngine::set_resonator_nonlinearity(const float norm, const uint8_t idx)
{
  _resonators_l[idx].SetNonLinearity(norm);
  _resonators_r[idx].SetNonLinearity(norm);
}
void FxEngine::set_resonator_damping(const float norm, const uint8_t idx)
{
  _resonators_l[idx].SetDamping(norm);
  _resonators_r[idx].SetDamping(norm);
}

void FxEngine::set_lpf_norm(const float norm)
{
  auto hz = fmap(norm, 100.0f, 18000.0f, Mapping::LOG);
  _lpf.SetCutoff(hz);
}
void FxEngine::set_hpf_norm(const float norm)
{
  auto hz = fmap(norm, 10.0f, 4000.0f, Mapping::LOG);
  _hpf.SetCutoff(hz);
}

void FxEngine::process(const float in0, const float in1, float& out0, float& out1)
{
  float bus0 = 0, bus1 = 0;
  for (uint8_t i = 0; i < kResonatorsCount; i++) {
    auto sampL = _resonators_l[i].Process(in0);
    auto sampR = _resonators_r[i].Process(in1);
    if (!_resonator_on[i]) continue;
    bus0 += sampL * .5f;
    bus1 += sampR * .5f;
  }

  _lpf.ProcessStereo(bus0, bus1);
  _hpf.ProcessStereo(bus0, bus1);

  out0 = SoftClip(bus0);
  out1 = SoftClip(bus1);
}
