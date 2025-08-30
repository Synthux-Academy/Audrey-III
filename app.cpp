#include "app.h"

#include <functional>

#include "common.h"
#include "settings.h"
#include "hw/tester.h"
#include "hw/hardware.h"
#include "ui/core.ui.h"
#include "core/core.h"
#include "expose.h"

using namespace daisy;
using namespace infrasonic;

namespace spotykach {

class AppImpl {
  public:
    AppImpl():
    _ui     { CoreUI(_hw, _core, _settings) },
    _test   { Tester(_hw) }
    {}

    ~AppImpl() = default;

    void Init();
    void Loop();
    void tick(const bool);
    bool read_clock();
    void mod_src(float& out0, float& out1) {
        if (is_test_running()) {
            out0 = out1 = _test.CVOut();
            return;
        }
        _core.mod(Deck::A).process(out0);
        _core.mod(Deck::B).process(out1);

        _ui.set_lfo(out0, out1);
    }
    CoreUI& ui() { return _ui; }

    void ProcessAudio(AudioHandle::InputBuffer  in,
                      AudioHandle::OutputBuffer out,
                      size_t                    size);

    inline bool is_test_running() const { return _test.IsRunning(); }

  private:
    NOCOPY(AppImpl)

    void _on_test_finish();

    #if DEBUG
    StopwatchTimer _log_timer;
    void logDebugInfo();
    #endif
    bool _log_enabled;

    Core        _core;
    CoreUI      _ui;
    Hardware    _hw;
    Tester      _test;
    Settings    _settings;
};
};

using namespace spotykach;

static AppImpl impl;

bool state = false;
void TickCallback(void* data) {
    if (impl.is_test_running()) return;
	impl.tick(false);
	auto newState = impl.read_clock();
	if (newState && !state) impl.tick(true);
	state = newState;

    impl.ui().show_rec();
};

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

void DACCallback(uint16_t **out, size_t size) 
{
    for (size_t i = 0; i < size; i++) {
        float out_a = 0;
        float out_b = 0;
        impl.mod_src(out_a, out_b);
        uint16_t a = __USAT(out_a * (1 << 12), 12);
        uint16_t b = __USAT(out_b * (1 << 12), 12);

        out[0][i] = a;
        out[1][i] = b;
    }
};

static void AudioCallback(AudioHandle::InputBuffer  in,
                          AudioHandle::OutputBuffer out,
                          size_t                    size)
{
    impl.ProcessAudio(in, out, size);
};

void AppImpl::Init() 
{
    auto sample_rate = 48000;
    auto block_size = 4;
    _hw.Init(sample_rate, 16);
    _core.init(sample_rate, block_size);
    _ui.init();

    Log::StartLog(false);
#if DEBUG
    _log_timer.Init();
#endif

    StartTickCallback(TickCallback, 100);

    _hw.StartDAC(DACCallback);

    auto& audio = _hw.seed.audio_handle;
    audio.SetSampleRate(SaiHandle::Config::SampleRate::SAI_48KHZ);
    audio.SetBlockSize(16);
    audio.Start(AudioCallback);

    _settings.init(_hw);
    _settings.read();
    if (_test.ShouldTest()) {
        auto on_test_finish = std::bind(&AppImpl::_on_test_finish, this);
        _test.Run(on_test_finish);
        _log_enabled = true;
    }
    else {
        _ui.calibrate(false);
    }
}

void AppImpl::Loop()
{
    while(true) {
        // If boot button held for 3s, reset into bootloader mode for update
        if (_hw.GetBootButtonHeldTime() >= 3000)
        {
            System::ResetToBootloader(System::BootloaderMode::DAISY_INFINITE_TIMEOUT);
        }

        if (is_test_running()) {
            _test.Process();
            continue;
        }

        _ui.process();
        _core.prepare();
        
        #if DEBUG
        if(_log_timer.HasPassedMs(250))
        {
            logDebugInfo();
            _log_timer.Restart();
        }
        #endif
    }
}

void AppImpl::ProcessAudio(AudioHandle::InputBuffer  in,
                           AudioHandle::OutputBuffer out,
                           size_t                    size)
{
    _hw.ProcessAnalogControls();

    if (is_test_running()) {
        _test.ProcessAudio(in, out, size);
        return;
    }

    _ui.read_cv();
    _core.process(in, out, size);
}

void AppImpl::tick(const bool external) {
    _core.tick(external);
}

bool AppImpl::read_clock() {
    return _hw.GetClockInputState();
}

void AppImpl::_on_test_finish() {
    _ui.calibrate(true);
}

#if DEBUG
void AppImpl::logDebugInfo()
{
    auto& v = Expose::values();
    // for (auto l: v.layer) {
    //     if (l) {
    //         Log::PrintLine("S %d %d %d %d L %d %d %d", v.vox[0], v.vox[1], v.vox[2], v.vox[3], v.layer[0], v.layer[1], v.layer[2]);        
    //         v.vox.fill(0);
    //         v.layer.fill(0);
    //         break;
    //     }
    // }

    if (_log_enabled) {
        Log::PrintLine("SPEED A");
        Log::PrintLine(FLT_FMT(5), FLT_VAR(5, v.so_a));
        Log::PrintLine("SPEED B");
        Log::PrintLine(FLT_FMT(5), FLT_VAR(5, v.so_b));

        Log::PrintLine("SIZE/POS A");
        Log::PrintLine(FLT_FMT(5), FLT_VAR(5, v.pm_a));
        Log::PrintLine("SIZE/POS B");
        Log::PrintLine(FLT_FMT(5), FLT_VAR(5, v.pm_b));

        Log::PrintLine("IN/OUT MIX MOD A");
        Log::PrintLine(FLT_FMT(5), FLT_VAR(5, v.miom_a));
        Log::PrintLine("IN/OUT MIX MOD B");
        Log::PrintLine(FLT_FMT(5), FLT_VAR(5, v.miom_b));

        Log::PrintLine("CROSSFADE");
        Log::PrintLine(FLT_FMT(5), FLT_VAR(5, v.cf));
    }
    else {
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
    }

    // float val = hw.GetAnalogControlValue(Hardware::CTRL_PITCH_A);
    // float val = hw.GetControlVoltageValue(Hardware::CV_V_OCT_A);
    // Log::PrintLine(FLT_FMT(5), FLT_VAR(5, val));
    // uint16_t touch = hw.GetMpr121TouchStates();
}
#endif

void Application::Init() 
{
    impl.Init();
}

void Application::Loop() 
{
    impl.Loop();
}
