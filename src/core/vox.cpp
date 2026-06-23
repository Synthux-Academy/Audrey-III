#include "vox.h"
#include "infrasonic.utils.h"
#include "expose.h"

using namespace infrasonic;
using namespace synthux::audrey;
using namespace daisysp;

void Vox::init(const float sample_rate) 
{
  sample_rate_ = sample_rate;
  fb_delay_smooth_coef_ = onepole_coef(0.2f, sample_rate);

  noise_.Init();
  noise_.SetAmp(dbfs2lin(-90.0f));

  for (unsigned int i = 0; i < 2; i++) {
    strings_[i].Init(sample_rate);
    strings_[i].SetBrightness(0.98f);
    strings_[i].SetFreq(mtof(40.0f));
    strings_[i].SetDamping(0.4f);

    fb_delayline_[i].Init();

    fb_lpf_.Init(sample_rate);
    fb_lpf_.SetQ(0.9f);
    fb_lpf_.SetCutoff(18000.0f);

    fb_hpf_.Init(sample_rate);
    fb_hpf_.SetQ(0.9f);
    fb_hpf_.SetCutoff(60.f);
  }
  _on_switch.init(sample_rate);
}

void Vox::set_active(const bool on)
{
    _on_switch.set_on(on);
}

void Vox::set_freq_norm(const float norm) 
{
  auto nn = fmap(norm, 16.0f, 72.0f);
  auto freq = mtof(nn);
  strings_[0].SetFreq(freq);
  strings_[1].SetFreq(freq);
}
void Vox::set_feedback_norm(const float norm) 
{
  float gain_db = fmap(norm, -60.0f, 12.0f);
  fb_gain_ = dbfs2lin(gain_db); 
}
void Vox::set_body_norm(const float norm) 
{
  auto delay_s = daisysp::fmap(norm, 0.001f, 0.1f, daisysp::Mapping::EXP);
  fb_delay_samp_target_ =
      DSY_CLAMP(delay_s * sample_rate_, 1.0f,
                static_cast<float>(kMaxFeedbackDelaySamp - 1));
}

void Vox::set_lpf_norm(const float norm) 
{
  auto hz = fmap(norm, 100.0f, 18000.0f, Mapping::LOG);
  fb_lpf_.SetCutoff(hz);
}
void Vox::set_hpf_norm(const float norm) 
{
  auto hz = fmap(norm, 10.0f, 4000.0f, Mapping::LOG);
  fb_hpf_.SetCutoff(hz);
}

void Vox::process(const float in0, const float in1, float &outL, float &outR) 
{
  // --- Update audio-rate-smoothed control params ---

  fonepole(fb_delay_samp_, fb_delay_samp_target_, fb_delay_smooth_coef_);

  // --- Process Samples ---

  float inL, inR, sampL, sampR, echoL, echoR, verbL, verbR;
  const float noise_samp = noise_.Process();

  // ---> Feedback Loop

  // Get noise + feedback output
  inL = fb_delayline_[0].Read(fb_delay_samp_) + noise_samp + in0;
  inR = fb_delayline_[1].Read(daisysp::fmax(1.0f, fb_delay_samp_ - 4.f)) +
        noise_samp + in1;

  // Process through KS resonator
  sampL = strings_[0].Process(inL);
  sampR = strings_[1].Process(inR);

  // Distort + Clip
  sampL = overdrive_[0].Process(sampL);
  sampR = overdrive_[1].Process(sampR);

  // Filter in feedback loop
  fb_lpf_.ProcessStereo(sampL, sampR);
  fb_hpf_.ProcessStereo(sampL, sampR);

  // ---> Resonator feedback

  // Write back into delay with attenuation
  fb_delayline_[0].Write(sampL * fb_gain_);
  fb_delayline_[1].Write(sampR * fb_gain_);

  // ---> Output
  auto attenuation = _on_switch.process();
  outL = sampL * attenuation;
  outR = sampR * attenuation;
}
