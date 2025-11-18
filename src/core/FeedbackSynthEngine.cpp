#include "FeedbackSynthEngine.h"
#include "memory/sdram_alloc.h"
#include "env.h"
#include "../common.h"

using namespace infrasonic;
using namespace infrasonic::FeedbackSynth;
using namespace daisysp;


void Engine::Init(const float sample_rate) {
  

  _env.Init(sample_rate);
  _env.SetMode(synthux::Envelope::Mode::ASR);
  _env.SetShape(0.0f);

  _osc.Init(sample_rate);
  _osc.SetFreq(440);
  _osc.SetAmp(0.0f);
  _osc.SetWaveform(daisysp::Oscillator::WAVE_SIN);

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


    overdrive_[i].Init();
    overdrive_[i].SetDrive(0.4);
  }
  fb_lpf_.Init(sample_rate);
  fb_lpf_.SetQ(0.9f);
  fb_lpf_.SetCutoff(18000.0f);

  fb_hpf_.Init(sample_rate);
  fb_hpf_.SetQ(0.9f);
  fb_hpf_.SetCutoff(60.f);
}

void Engine::SetStringPitch(const float nn) {
  const auto freq = mtof(nn);
  strings_[0].SetFreq(freq);
  strings_[1].SetFreq(freq);
}

void Engine::SetFeedbackGain(const float gain_db) {
  fb_gain_ = dbfs2lin(gain_db);
}

void Engine::SetFeedbackDelay(const float delay_s) {
  fb_delay_samp_target_ =
      DSY_CLAMP(delay_s * sample_rate_, 1.0f,
                static_cast<float>(kMaxFeedbackDelaySamp - 1));
}

void Engine::SetFeedbackLPFCutoff(const float cutoff_hz) {
  fb_lpf_.SetCutoff(cutoff_hz);
}

void Engine::SetFeedbackHPFCutoff(const float cutoff_hz) {
  fb_hpf_.SetCutoff(cutoff_hz);
}

void Engine::SetEchoDelayTime(const float echo_time) {
  
}

void Engine::SetEchoDelayFeedback(const float echo_fb) {
  
}

void Engine::SetEchoDelaySendAmount(const float echo_send) {
  echo_send_ = echo_send;
}

void Engine::SetReverbMix(const float mix) {
}

void Engine::SetReverbFeedback(const float time) {  }

void Engine::SetOutputLevel(const float level) { output_level_ = level; }

void Engine::SetWetLevel(const float level) { wet_level = level; }

void Engine::SetInputLevel(const float level) { input_level_ = level; }

void Engine::NoteOn() {_env.Trigger(); _osc.SetAmp(1.0f);}

void Engine::NoteOff() {_env.Release(); _osc.SetAmp(0.0f);}

void Engine::DroneMode(bool mode) {drone = mode;}

void Engine::SetShape(const float shape) {_env.SetShape(shape);}

float Engine::SimpleProcess() {
  
}

void Engine::Process(float in, float &outL, float &outR) {
  // --- Update audio-rate-smoothed control params ---

  fonepole(fb_delay_samp_, fb_delay_samp_target_, fb_delay_smooth_coef_);

  // --- Process Samples ---

  float inL, inR, sampL, sampR, echoL, echoR, verbL, verbR;
  const float noise_samp = noise_.Process();
  auto env = _env.Process();

  // ---> Feedback Loop

  // Get noise + feedback output
  inL = fb_delayline_[0].Read(fb_delay_samp_) + noise_samp + (in * input_level_);
  inR = fb_delayline_[1].Read(daisysp::fmax(1.0f, fb_delay_samp_ - 4.f)) +
        noise_samp + (in * input_level_);

  // Process through KS resonator
  sampL = strings_[0].Process(inL);
  sampR = strings_[1].Process(inR);

  // Distort + Clip
  sampL = overdrive_[0].Process(sampL);
  sampR = overdrive_[1].Process(sampR);

  // Filter in feedback loop
  fb_lpf_.ProcessStereo(sampL, sampR);
  fb_hpf_.ProcessStereo(sampL, sampR);

  // ---> Reverb


  //       (sampL * (1.0f - verb_mix_)) + verbL * verb_mix_;
  //       sampL - sampL * verb_mix + verbL * verb_mix_;
  

  // ---> Resonator feedback

  // Write back into delay with attenuation
  fb_delayline_[0].Write(sampL * (fb_gain_ * (drone ? 1.0f : env)));
  fb_delayline_[1].Write(sampR * (fb_gain_ * (drone ? 1.0f : env)));

  // ---> Echo Delay


  sampL = 0.5f * (sampL );
  sampR = 0.5f * (sampR );

  // Dry/wet level
  outL = (inL * (1.0f - wet_level)) + (sampL * wet_level);
  outR = (inR * (1.0f - wet_level)) + (sampR * wet_level);

  // ---> Output
  outL = outL * output_level_;
  outR = outR * output_level_;
  // outL= _osc.Process();
  // outR= _osc.Process();
}
