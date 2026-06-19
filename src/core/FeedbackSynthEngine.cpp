#include "FeedbackSynthEngine.h"
#include "core.h"
#include "memory/sdram_alloc.h"
#include "../common.h"

using namespace daisysp;
using namespace audrey;
using namespace infrasonic;

Engine::Engine(): 
_freq_mult  { 1.0f },
_divider    { synthux::Divider(kPPQN) }
{}

void Engine::init(const float sample_rate, ParameterManager *params, audrey::Core *core, float buffer_size)
{
  using ED = EchoDelay<kMaxEchoDelaySamp>;
  
  verb_ = VerbPtr(SDRAM::allocate<daisysp::ReverbSc>());

  sample_rate_ = sample_rate;

  fb_delay_smooth_coef_ = onepole_coef(0.2f, sample_rate);

  echo_delay_[0] = EchoDelayPtr(SDRAM::allocate<ED>());
  echo_delay_[1] = EchoDelayPtr(SDRAM::allocate<ED>());

  noise_.Init();
  noise_.SetAmp(dbfs2lin(-90.0f));

  for (unsigned int i = 0; i < 2; i++) {

    strings_[i].Init(sample_rate);
    strings_[i].SetBrightness(0.98f);
    strings_[i].SetFreq(daisysp::mtof(40.0f));
    strings_[i].SetDamping(0.4f);

    fb_delayline_[i] = SDRAM::allocate<daisysp::DelayLine<float, kMaxFeedbackDelaySamp>>();
    fb_delayline_[i]->Init();

    echo_delay_[i]->Init(sample_rate);
    echo_delay_[i]->SetDelayTime(5.0f, true);
    echo_delay_[i]->SetFeedback(0.5f);
    echo_delay_[i]->SetLagTime(0.5f);



    overdrive_[i].Init();
    overdrive_[i].SetDrive(0.4);
  }

  verb_->Init(sample_rate);
  verb_->SetFeedback(0.85f);
  verb_->SetLpFreq(12000.0f);

  fb_lpf_.Init(sample_rate);
  fb_lpf_.SetQ(0.9f);
  fb_lpf_.SetCutoff(18000.0f);

  fb_hpf_.Init(sample_rate);
  fb_hpf_.SetQ(0.9f);
  fb_hpf_.SetCutoff(250.f);

  // input filter

  in_lpf_.Init(sample_rate);
  in_lpf_.SetQ(0.9f);
  in_lpf_.SetCutoff(18000.0f);

  in_hpf_.Init(sample_rate);
  in_hpf_.SetQ(0.9f);
  in_hpf_.SetCutoff(250.0f);

  _animator.Init(sample_rate);
  _animator.SetRate(0.01f);
}

// Frequency
void Engine::set_frequency(const float norm) {
  const float nn = daisysp::fmap(norm, 16.0f, 72.0f, daisysp::Mapping::LINEAR);
  const auto freq = daisysp::mtof(nn);
  strings_[0].SetFreq(freq);
  strings_[1].SetFreq(freq);
}

// Feedback
void Engine::set_feedback(const float norm) {
  float gain_db = daisysp::fmap(norm, -60.0f, 12.0f, daisysp::Mapping::LINEAR);
  fb_gain_ = dbfs2lin(gain_db); 
}

// body
void Engine::set_body(const float norm) {
  delay_s = daisysp::fmap(norm, 0.001f, 0.1f, daisysp::Mapping::EXP);
}

// LPF
void Engine::set_lpf(const float norm) {
  LP_cutoff_hz = daisysp::fmap(norm, 100.0f, 18000.0f, daisysp::Mapping::LOG);
}

// HPF
void Engine::set_hpf(const float norm) {
  HP_cutoff_hz = daisysp::fmap(norm, 10.0f, 4000.0f, daisysp::Mapping::LOG);
}

//DEALY//
void Engine::set_delay_send(const float echo_send) {
  echo_send_ = echo_send;
}

void Engine::set_delay_speed(const float echo_time) {
  echo_delay_[0]->SetDelayTime(echo_time);
  echo_delay_[1]->SetDelayTime(echo_time);
}

void Engine::set_delay_reps(const float echo_fb) {
  echo_delay_[0]->SetFeedback(echo_fb);
  echo_delay_[1]->SetFeedback(echo_fb);
}

//REVERB//
void Engine::set_reverb_send(const float reverb_send) {
  reverb_send_ = reverb_send;
}

void Engine::set_reverb_decay(const float norm) { 
  float time = daisysp::fmap(norm, 0.2f, 1.0f, daisysp::Mapping::LINEAR);
  verb_->SetFeedback(time); 
}

//MOD//

void Engine::set_pump_decay(const float decay) {
  _envelope.set_decay(decay);
}

void Engine::set_pump_depth(const float depth) {
  pump_depth_ = depth;
}

void Engine::set_trigger_source(const bool external) {
  ext_trigger = external;
}

void Engine::set_animate(const float value) {
  
  //Body//
  animator_body_depth_ = value * 0.03f;

  //LP/HP//
  if(value >= 0.2f) {
      float filt_val = (value - 0.2f) / 0.8f;
      animator_LP_depth_ = daisysp::fmap(filt_val, 0.0f, 400.0f, daisysp::Mapping::LOG);
      animator_HP_depth_ = daisysp::fmap(filt_val, 0.0f, 400.0f, daisysp::Mapping::LOG);
  } else {
      animator_LP_depth_ = 0.f;
      animator_HP_depth_ = 0.f;
  }

  //Correlation//
  if(value >= 0.4f) {
      float corr_val = std::clamp(1.f - ((value - 0.4f) / 0.6f), 0.f, 1.f);
      _animator.SetCorrelation(corr_val);
  } else {
      _animator.SetCorrelation(1.f);
  }

  //Rate//
  if(value >= 0.2f) {
      float rate_val = (value - 0.2f) / 0.8f;
      rate_val = daisysp::fmap(rate_val, 0.01f, 0.03f, daisysp::Mapping::EXP);
      _animator.SetRate(rate_val);
  } else {
      _animator.SetRate(0.01f);
  }
}


//I/O//
void Engine::set_output_level(const float level) { output_level_target_ = daisysp::fmap(level, 0.0f, 1.0f, daisysp::Mapping::EXP); }

void Engine::set_input_level(const float level) { input_level_ = daisysp::fmap(level, 0.0f, 4.0f, daisysp::Mapping::EXP); }

void Engine::set_dj_filter(const float norm) {
  if (norm < 0.49f) {
    float lp = norm * 2.0f;
    cutoff_hz_lp = daisysp::fmap(lp, 50.0f, 13000.0f, daisysp::Mapping::LOG);
    cutoff_hz_hp = 10.0f;
  } else if( norm >= 0.49f && norm <= 0.51f) {
    cutoff_hz_lp = 18000.0f;
    cutoff_hz_hp = 10.0f;
  } else if (norm > 0.51f) {
    float hp = (norm - 0.5f) * 2.0f;
    cutoff_hz_lp = 18000.0f;
    cutoff_hz_hp = daisysp::fmap(hp, 50.0f, 13000.0f, daisysp::Mapping::LOG);
  }
  in_lpf_.SetCutoff(cutoff_hz_lp);
  in_hpf_.SetCutoff(cutoff_hz_hp);

}

void Engine::Process(float in, float &outL, float &outR) {
    // process all modulators
    float envelope = _envelope.process(1.0f);
    _animator.Process();

    fb_delay_samp_target_ = DSY_CLAMP((delay_s + (_animator.GetOut(0)*animator_body_depth_)) * sample_rate_, 1.0f, static_cast<float>(kMaxFeedbackDelaySamp - 1));
    fb_hpf_.SetCutoff(DSY_CLAMP(HP_cutoff_hz + (_animator.GetOut(1)*animator_HP_depth_), 10.0f, 4000.0f));
    fb_lpf_.SetCutoff(DSY_CLAMP(LP_cutoff_hz + (_animator.GetOut(2)*animator_LP_depth_), 100.0f, 18000.0f));


    // --- Update audio-rate-smoothed control params ---

    fonepole(fb_delay_samp_, fb_delay_samp_target_, fb_delay_smooth_coef_);
    fonepole(output_level_, output_level_target_, onepole_coef(0.01f, sample_rate_));

    // --- Process Samples ---

    float inL, inR, sampL, sampR, echoL, echoR, verbL, verbR, infiltr;
    const float noise_samp = noise_.Process();
    
    infiltr = in_lpf_.Process(in);
    infiltr = in_hpf_.Process(infiltr);

    // ---> Feedback Loop

    // Get noise + feedback output
    inL = fb_delayline_[0]->Read(fb_delay_samp_) + noise_samp + (infiltr * input_level_);
    inR = fb_delayline_[1]->Read(daisysp::fmax(1.0f, fb_delay_samp_ - 4.f)) +
          noise_samp + (infiltr * input_level_);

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

    verb_->Process(sampL * reverb_send_, sampR * reverb_send_, &verbL, &verbR);

    sampL = 0.5f * (sampL + verbL);
    sampR = 0.5f * (sampR + verbR);

    // ---> Resonator feedback

    // Write back into delay with attenuation
    fb_delayline_[0]->Write(sampL * fb_gain_);
    fb_delayline_[1]->Write(sampR * fb_gain_);

    // ---> Echo Delay

    echoL = echo_delay_[0]->Process(sampL * echo_send_);
    echoR = echo_delay_[1]->Process(sampR * echo_send_);

    sampL = 0.5f * (sampL + echoL);
    sampR = 0.5f * (sampR + echoR);

    // // Dry/wet level
    // outL = (inL * (1.0f - wet_level)) + (sampL * wet_level);
    // outR = (inR * (1.0f - wet_level)) + (sampR * wet_level);

    // ---> Output
    outL = sampL * output_level_ * (1.0f - (envelope * pump_depth_));
    outR = sampR * output_level_ * (1.0f - (envelope * pump_depth_));

    // Strings:
}

void Engine::reset() {
    _clock.Stop();
    _divider.reset();
};
