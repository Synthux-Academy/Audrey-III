#include "fx.engine.h"
#include "infrasonic.utils.h"
#include "expose.h"

using namespace infrasonic;
using namespace synthux::audrey;
using namespace daisysp;

void FxEngine::init(const float sample_rate)
{
    _resonator.Init(sample_rate);
    _resonator.SetBrightness(.8f);
    _resonator.SetFreq(440.f);
    _resonator.SetDamping(.5f);

  _lpf.Init(sample_rate);
  _lpf.SetQ(0.9f);
  _lpf.SetCutoff(18000.0f);

  _hpf.Init(sample_rate);
  _hpf.SetQ(0.9f);
  _hpf.SetCutoff(60.f);

  for (auto& c: _chorus) {
    c.Init(sample_rate);
    c.SetLfoFreq(0.6f);
    c.SetDelay(0.5f);
    c.SetFeedback(0.f);
  }
  _chorus_mix = 0.f;

  _onoff.init(sample_rate);
}

void FxEngine::set_resonator_freq_norm(const float norm)
{
  auto nn = fmap(norm, 16.0f, 72.0f);
  _base_freq_hz = mtof(nn);
  _apply_freq();
}
void FxEngine::set_resonator_freq_mult(const float mult)
{
  _freq_mult = mult;
  _apply_freq();
}
void FxEngine::_apply_freq()
{
  auto hz = _freq_mult * _base_freq_hz;
  _resonator.SetFreq(hz);
}

void FxEngine::set_resonator_brightness(const float norm)
{
  _resonator.SetBrightness(norm);
}
void FxEngine::set_resonator_nonlinearity(const float norm)
{
  _resonator.SetNonLinearity(norm);
}
void FxEngine::set_resonator_damping(const float norm)
{
  _resonator.SetDamping(norm);
}

void FxEngine::set_drive_norm(const float norm)
{
  for (auto& d: _drive) d.SetDrive(norm);
}

void FxEngine::set_chorus_norm(const float norm)
{
  _chorus_mix = norm;
  for (auto& c: _chorus) c.SetLfoDepth(norm);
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
  auto bus0 = 0.f, bus1 = 0.f;
  
  auto att = _onoff.process();

  auto trig0 = in0 * att;
  auto trig1 = in1 * att;
  _resonator.Process(trig0, trig1, bus0, bus1);

  bus0 = _drive[0].Process(bus0);
  bus1 = _drive[1].Process(bus1);

  auto chorus0 = _chorus[0].Process(bus0);
  auto chorus1 = _chorus[1].Process(bus1);
  bus0 -= (bus0 - chorus0) * _chorus_mix;
  bus1 -= (bus1 - chorus1) * _chorus_mix;

  _lpf.ProcessStereo(bus0, bus1);
  _hpf.ProcessStereo(bus0, bus1);

  out0 = SoftClip(bus0);
  out1 = SoftClip(bus1);
}
