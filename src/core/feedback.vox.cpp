#include "feedback.vox.h"
#include "hw/sdram_alloc.h"
#include "infrasonic.utils.h"
#include "expose.h"

using namespace infrasonic;
using namespace synthux::audrey;
using namespace daisysp;

void FeedbackVox::init(const float sample_rate) 
{
  sample_rate_ = sample_rate;
  fb_delay_smooth_coef_ = onepole_coef(0.2f, sample_rate);
  fb_gain_smooth_coef_ = onepole_coef(.5f, sample_rate);

  noise_.Init();
  noise_.SetAmp(dbfs2lin(-80.0f));

  for (unsigned int i = 0; i < 2; i++) {
    strings_[i].Init(sample_rate);
    strings_[i].SetBrightness(0.98f);
    strings_[i].SetFreq(mtof(40.0f));
    strings_[i].SetDamping(0.4f);

    overdrive_[i].Init();
    overdrive_[i].SetDrive(0.4);

    using FBD = DelayLine<float, kMaxFeedbackDelaySamp>;
    fb_delayline_[i] = FBDelayPtr(SDRAM::allocate<FBD>());
    fb_delayline_[i]->Init();
  }

  fb_lpf_.Init(sample_rate);
  fb_lpf_.SetQ(0.9f);
  fb_lpf_.SetCutoff(18000.0f);

  fb_hpf_.Init(sample_rate);
  fb_hpf_.SetQ(0.9f);
  fb_hpf_.SetCutoff(60.f);

  _switch.init(sample_rate);
}

void FeedbackVox::set_active(const bool on)
{
    _switch.set_on(on);
    if (!on && fb_gain_smmooth_) {
      fb_gain_ = 0;
    }
}

void FeedbackVox::set_base_freq_hz(const float hz) 
{
  _base_freq_hz = hz;
  _apply_freq();
}
void FeedbackVox::set_freq_mult(const float mult)
{
  _freq_mult = mult;
  _apply_freq();
}
void FeedbackVox::_apply_freq()
{
  auto freq = _base_freq_hz * _freq_mult;
  strings_[0].SetFreq(freq);
  strings_[1].SetFreq(freq);
}

void FeedbackVox::set_fb_norm(const float norm) 
{
  if (fb_gain_smmooth_) {
    fb_gain_target_ = norm;
  }
  else {
    fb_gain_ = norm;
  }
}
void FeedbackVox::set_fb_delay_samp(const float samp) 
{
  fb_delay_samp_target_ = samp;
}

void FeedbackVox::set_lpf_hz(const float hz) 
{
  fb_lpf_.SetCutoff(hz);
}
void FeedbackVox::set_hpf_hz(const float hz) 
{
  fb_hpf_.SetCutoff(hz);
}

void FeedbackVox::process(const float in0, const float in1, float &outL, float &outR) 
{
  // --- Update audio-rate-smoothed control params ---

  fonepole(fb_delay_samp_, fb_delay_samp_target_, fb_delay_smooth_coef_);
  
  if (fb_gain_smmooth_) {
    fonepole(fb_gain_, fb_gain_target_, fb_gain_smooth_coef_);
  }

  // --- Process Samples ---

  float inL, inR, sampL, sampR;
  const float noise_samp = noise_.Process();

  // ---> Feedback Loop

  // Get noise + feedback output
  inL = fb_delayline_[0]->Read(fb_delay_samp_) + noise_samp + in0;
  inR = fb_delayline_[1]->Read(daisysp::fmax(1.0f, fb_delay_samp_ - 4.f)) +
        noise_samp + in1;

  auto attenuation = _switch.process();
  inL *= attenuation;
  inR *= attenuation;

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
  fb_delayline_[0]->Write(sampL * fb_gain_);
  fb_delayline_[1]->Write(sampR * fb_gain_);

  // ---> Output
  outL = sampL;// * attenuation;
  outR = sampR;// * attenuation;
}
