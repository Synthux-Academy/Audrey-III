#include "app.h"

#include <functional>

#include "infrasonic.utils.h"
#include "settings.h"
#include "hw/hardware.h"
#include "ui/core.ui.h"
#include "core/core.h"
#include "expose.h"

#if DEBUG

// #define METER
#ifdef METER
#include "meter.h"
#endif

#endif

#ifdef SDRAM_TEST
#if !DEBUG
#error "SDRAM_TEST reports over the serial log, build with DEBUG=1"
#endif
#include "hw/sdram_test.h"
#endif

using namespace daisy;
using namespace infrasonic;

namespace synthux {
namespace audrey {

class AppImpl {
  public:
    AppImpl():
    _ui     { CoreUI(_hw, _core, _settings) }
    {}

    ~AppImpl() = default;

    void init();
    void loop();
    void tick();
    CoreUI& ui() { return _ui; }

    void ProcessAudio(AudioHandle::InputBuffer  in,
                      AudioHandle::OutputBuffer out,
                      size_t                    size);

  private:
    NOCOPY(AppImpl)

    #if DEBUG
    StopwatchTimer _log_timer;
    void logDebugInfo();
    #endif
    bool _log_enabled;

    #ifdef SDRAM_TEST
    SdramTest   _sdram_test;
    #endif

    Core        _core;
    CoreUI      _ui;
    Hardware    _hw;
    Settings    _settings;
};

};
};

using namespace synthux::audrey;

static AppImpl impl;

void TickCallback(void* data) {
	impl.tick();
};

bool state = false;

//According to GetPClk2Freq docs, timers run at the frequency twice faster
//as their peripheral frequency. So call_freq_hz should be twise smaller 
//then synclock period.
TimerHandle tim5_handle;
void StartTickCallback(TimerHandle::PeriodElapsedCallback cb, uint32_t call_freq_hz) {
    TimerHandle::Config timcfg;
    timcfg.periph = TimerHandle::Config::Peripheral::TIM_5;
    timcfg.dir = TimerHandle::Config::CounterDir::UP;
    timcfg.period = System::GetPClk2Freq() / call_freq_hz;
    timcfg.enable_irq = true;
    tim5_handle.Init(timcfg);
    tim5_handle.SetCallback(cb);
    tim5_handle.Start();
};

static void AudioCallback(AudioHandle::InputBuffer  in,
                          AudioHandle::OutputBuffer out,
                          size_t                    size)
{   
    impl.ProcessAudio(in, out, size);
};

void AppImpl::init() 
{
    auto sample_rate = 48000;
    auto block_size = 128;
    _hw.Init(sample_rate, block_size);
    auto callback_rate = static_cast<float>(sample_rate) / block_size;
    _core.init(sample_rate, callback_rate);
    _ui.init(sample_rate / block_size);

    #if DEBUG
    Log::StartLog(false);
    _log_timer.Init();
    #endif

    StartTickCallback(TickCallback, 250);
    auto& seed = _hw.seed;
    seed.SetAudioSampleRate(SaiHandle::Config::SampleRate::SAI_48KHZ);
    seed.SetAudioBlockSize(block_size);
    _ui.play_startup_heartbeat();
    seed.StartAudio(AudioCallback);

    _settings.init(_hw);
    _settings.read();

    #ifdef METER
    Meter::cpu().load.Init(seed.AudioSampleRate(), seed.AudioBlockSize());
    #endif

    #ifdef SDRAM_TEST
    _sdram_test.init();
    #endif
}

void AppImpl::loop()
{
    while(true) {
        // If boot button held for 3s, reset into bootloader mode for update
        if (_hw.GetBootButtonHeldTime() >= 3000)
        {
            System::ResetToBootloader(System::BootloaderMode::DAISY_INFINITE_TIMEOUT);
        }

        _ui.process_loop_rate();

        #ifdef SDRAM_TEST
        _sdram_test.step();
        #endif

        #if DEBUG
        if(_log_timer.HasPassedMs(100))
        {
            logDebugInfo();
            _log_timer.Restart();
            #ifdef METER
            auto& loadMeter = Meter::cpu().load;
            const float avgLoad = loadMeter.GetAvgCpuLoad();
            const float maxLoad = loadMeter.GetMaxCpuLoad();
            const float minLoad = loadMeter.GetMinCpuLoad();
            Log::PrintLine("Processing Load %:");
            Log::PrintLine("Max: " FLT_FMT3, FLT_VAR3(maxLoad * 100.0f));
            Log::PrintLine("Avg: " FLT_FMT3, FLT_VAR3(avgLoad * 100.0f));
            Log::PrintLine("Min: " FLT_FMT3, FLT_VAR3(minLoad * 100.0f));
            #endif
        }
        #endif
    }
}

void AppImpl::ProcessAudio(AudioHandle::InputBuffer  in,
                           AudioHandle::OutputBuffer out,
                           size_t                    size)
{
    #ifdef METER
    Meter::cpu().load.OnBlockStart();
    #endif

    _hw.ProcessAnalogControls();
    _ui.process_audio_cb_rate();
    _core.process(in, out, size);
    
    #ifdef METER
    Meter::cpu().load.OnBlockEnd();
    #endif
}

void AppImpl::tick() {
    _ui.tick();
}

#if DEBUG
void AppImpl::logDebugInfo()
{
    auto& v = Expose::values();
    
    if (v.p1 != 0) {
        Log::PrintLine("P1 %d", v.p1);
        v.p1 = 0;
    }

    if (v.p2 != 0) {
        Log::PrintLine("P2 %d", v.p2);
        v.p2 = 0;
    }

    if (v.p3 > -2) {
        Log::Print("P3 ");
        Log::PrintLine(FLT_FMT(5), FLT_VAR(5, v.p3));
        v.p3 = -2;
    }

    if (v.p4 > -2) {
        Log::Print("P4 ");
        Log::PrintLine(FLT_FMT(5), FLT_VAR(5, v.p4));
        v.p4 = -2;
    }

    if (v.p5 > -2) {
        Log::Print("P5 ");
        Log::PrintLine(FLT_FMT(5), FLT_VAR(5, v.p5));
        v.p5 = -2;
    }

    // float val = hw.GetAnalogControlValue(Hardware::CTRL_PITCH_A);
    // float val = hw.GetControlVoltageValue(Hardware::CV_V_OCT_A);
    // Log::PrintLine(FLT_FMT(5), FLT_VAR(5, val));
    // uint16_t touch = hw.GetMpr121TouchStates();
}
#endif

void Application::init() 
{
    impl.init();
}

void Application::loop() 
{
    impl.loop();
}
