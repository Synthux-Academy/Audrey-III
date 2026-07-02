#include "feedback.engine.h"
#include "hw/sdram_alloc.h"
#include "infrasonic.utils.h"
#include "expose.h"

using namespace infrasonic;
using namespace synthux::audrey;
using namespace daisysp;

void FeedbackEngine::init(const float sample_rate) 
{
  sample_rate_ = sample_rate;

  auto i = 0;
  for (auto& v: _vox) {
    v.ref = i++;
    v.set_fb_smooth(i > 1);
    v.init(sample_rate);
  }

  using ED = EchoDelay<kMaxEchoDelaySamp>;
  for (auto i = 0; i < 2; i++) {
    echo_delay_[i] = EchoDelayPtr(SDRAM::allocate<ED>());
    echo_delay_[i]->Init(sample_rate);
    echo_delay_[i]->SetDelayTime(5.0f, true);
    echo_delay_[i]->SetFeedback(0.5f);
    echo_delay_[i]->SetLagTime(0.5f);
  }

  verb_ = VerbPtr(SDRAM::allocate<ReverbSc>());
  verb_->Init(sample_rate);
  verb_->SetFeedback(0.85f);
  verb_->SetLpFreq(12000.0f);

  _vox[0].set_active(true);
}

void FeedbackEngine::set_frequency_norm(const float norm) 
{
  auto nn = fmap(norm, 16.0f, 72.0f);
  auto freq = mtof(nn);
  for (auto& v: _vox) v.set_base_freq_hz(freq);
}
void FeedbackEngine::set_feedback_norm(const float norm) 
{
  float gain_db = fmap(norm, -60.0f, 12.0f);
  auto gain_norm = dbfs2lin(gain_db); 
  for (auto& v: _vox) v.set_fb_norm(gain_norm);
}
void FeedbackEngine::set_body_norm(const float norm) 
{
  auto delay_s = daisysp::fmap(norm, 0.001f, 0.1f, daisysp::Mapping::EXP);
  auto fb_delay_samp = DSY_CLAMP(delay_s * sample_rate_, 1.0f, static_cast<float>(FeedbackVox::kMaxFeedbackDelaySamp - 1));
  for (auto& v: _vox) v.set_fb_delay_samp(fb_delay_samp);
}

void FeedbackEngine::set_lpf_norm(const float norm) 
{
  auto hz = fmap(norm, 100.0f, 18000.0f, Mapping::LOG);
  for (auto& v: _vox) v.set_lpf_hz(hz);
}
void FeedbackEngine::set_hpf_norm(const float norm) 
{
  auto hz = fmap(norm, 10.0f, 4000.0f, Mapping::LOG);
  for (auto& v: _vox) v.set_hpf_hz(hz);
}

void FeedbackEngine::set_echo_send_norm(const float norm) 
{
  echo_send_ = norm;
}
void FeedbackEngine::set_echo_speed_norm(const float norm) 
{
  echo_delay_[0]->SetDelayTime(norm * kMaxEchoDelaySec);
  echo_delay_[1]->SetDelayTime(norm * kMaxEchoDelaySec);
}
void FeedbackEngine::set_echo_fb_norm(const float norm) 
{
  echo_delay_[0]->SetFeedback(norm);
  echo_delay_[1]->SetFeedback(norm);
}

void FeedbackEngine::set_reverb_send_norm(const float norm) 
{
  verb_mix_ = fclamp(norm, 0.0f, 1.0f);
}
void FeedbackEngine::set_reverb_decay_norm(const float norm) 
{ 
  auto time = fmap(norm, 0.2f, 1.0f);
  verb_->SetFeedback(time);
}

void FeedbackEngine::set_output_level_norm(const float norm) 
{ 
  output_level_ = fmap(norm, 0.0f, 1.0f, daisysp::Mapping::EXP); 
}
void FeedbackEngine::set_input_level_norm(const float norm) 
{ 
  input_level_ = fmap(norm, 0.0f, 4.0f, daisysp::Mapping::EXP); 
}

void FeedbackEngine::set_active_voxs(const float* freq_mult, const uint16_t count)
{
  size_t i;
  for (i = 1; i < _vox.size(); i++) {
    _vox[i].set_active(false);
  }

  auto cnt = std::min((size_t)count, _vox.size() - 1);
  for (i = 1; i < cnt + 1; i++) {
    _vox[i].set_active(true);
    _vox[i].set_freq_mult(freq_mult[i-1]);
  }
}

void FeedbackEngine::process(float in0, float in1, float &outL, float &outR)
{
  // --- Process Samples ---
  float bus0 = 0, bus1 = 0, vox0 = 0, vox1 = 0, echo0 = 0, echo1 = 0, verb0 = 0, verb1 = 0;

  in0 *= input_level_;
  in1 *= input_level_;

  // ---> Voices
  for (size_t i = 0; i < _vox.size(); i++) {
    _vox[i].process(in0, in1, vox0, vox1);
    if (!_vox[i].is_active()) continue;
    if (i == 0) {
      bus0 += vox0;
      bus1 += vox1;
    }
    else {
      bus0 += vox0 * .25f;
      bus1 += vox1 * .25f;
    }
  }

  bus0 = SoftClip(bus0);
  bus1 = SoftClip(bus1);

  // ---> Post voices
  verb_->Process(bus0, bus1, &verb0, &verb1);
  bus0 -= (bus0 - verb0) * verb_mix_;
  bus1 -= (bus1 - verb1) * verb_mix_;

  // ---> Echo Delay
  echo0 = echo_delay_[0]->Process(bus0 * echo_send_);
  echo1 = echo_delay_[1]->Process(bus1 * echo_send_);
  bus0 = .5f * (bus0 + echo0);
  bus1 = .5f * (bus1 + echo1);

  // ---> Output
  outL = bus0 * output_level_;
  outR = bus1 * output_level_;
}
