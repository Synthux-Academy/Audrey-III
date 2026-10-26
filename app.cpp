#include "app.h"

#include <functional>

#include "infrasonic.utils.h"
#include "settings.h"
#include "hw/hardware.h"
#include "ui/core.ui.h"
#include "core/core.h"
#include "expose.h"
#ifdef AUDREY_BOARD_CORE
#include "hw/core/core_board.h"
#endif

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
    #ifdef AUDREY_BOARD_CORE
    void serviceCoreBoard();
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

#ifdef AUDREY_BOARD_CORE
// Counted in the audio callback; the main loop checks it is still moving
static volatile uint32_t audio_blocks = 0;
#endif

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
    #ifdef AUDREY_BOARD_CORE
    audio_blocks = audio_blocks + 1;
    #endif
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
    #ifdef AUDREY_BOARD_CORE
    core_board::UsbInternalNoVbus(); // the log runs on the module's internal USB port
    #endif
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
            #if defined(AUDREY_BOARD_INTEGRATED)
            // Integrated board: amp off, DAC muted, LEDs dark, then a reset with
            // SW1 still held, so Q1 holds BOOT0 high and ST's ROM DFU starts
            _hw.leds.Clear();
            _hw.leds.Show();
            _hw.seed.EnterUpdateMode();
            #elif defined(AUDREY_BOARD_CORE)
            // Audrey Core has no Daisy bootloader: ST's ROM DFU loader instead
            // (PG3 drives BOOT0 high, then a reset). The Daisy mode would return
            // without doing anything from internal flash (SPEC 1.5).
            System::ResetToBootloader(System::BootloaderMode::STM);
            #else
            System::ResetToBootloader(System::BootloaderMode::DAISY_INFINITE_TIMEOUT);
            #endif
        }

        #ifdef AUDREY_BOARD_CORE
        serviceCoreBoard();
        #endif

        _ui.process_loop_rate();

        #if defined(KNOB_DIAG) && defined(AUDREY_BOARD_CORE)
        // Diagnostic build only (make ... KNOB_DIAG=1): every 500 ms the 13 knob
        // values x1000 in AnalogControlId order, CPU load, and main-loop passes
        // and audio blocks per second
        {
            static uint32_t t_diag = 0, loops = 0, last_blocks = 0;
            loops++;
            const uint32_t now_ms = System::GetNow();
            if (now_ms - t_diag >= 500) {
                const uint32_t blocks = audio_blocks;
                const uint32_t dt     = now_ms - t_diag;
                char line[200];
                int  n = snprintf(line, sizeof line, "K");
                for (int i = 0; i < Hardware::CTRL_LAST; i++)
                    n += snprintf(line + n, sizeof line - n, " %d",
                                  static_cast<int>(_hw.GetAnalogControlValue(static_cast<Hardware::AnalogControlId>(i)) * 1000.f));
                #ifdef METER
                auto& m = Meter::cpu().load;
                n += snprintf(line + n, sizeof line - n, " | cpu avg %d max %d",
                              static_cast<int>(m.GetAvgCpuLoad() * 100.f), static_cast<int>(m.GetMaxCpuLoad() * 100.f));
                #endif
                snprintf(line + n, sizeof line - n, " | loops/s %lu blocks/s %lu",
                         static_cast<unsigned long>(loops * 1000 / dt),
                         static_cast<unsigned long>((blocks - last_blocks) * 1000 / dt));
                Log::PrintLine("%s", line);
                t_diag = now_ms; loops = 0; last_blocks = blocks;
            }
        }
        #endif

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

#ifdef AUDREY_BOARD_CORE
// Audrey Core: user LED (heartbeat or blink code), USB clock trim, and every
// 10 s a log line with stack, heap and CRS state
void AppImpl::serviceCoreBoard()
{
    using core_board::Status;
    static uint32_t last_blocks = 0, last_change = 0, last_stack_check = 0, last_log = 0;
    static Status   status = Status::Ok;
    const uint32_t  now    = System::GetNow();

    core_board::CrsPoll(now);

    if (audio_blocks != last_blocks) {
        last_blocks = audio_blocks;
        last_change = now;
    }
    if (now - last_stack_check >= 1000) {
        last_stack_check = now;
        #if defined(AUDREY_BOARD_INTEGRATED)
        // board ID, crystal, clock fallback (IntegratedSeed::BoardStatus)
        const Status board = _hw.seed.BoardStatus();
        if (board != Status::Ok)
            status = board;
        #else
        if (!_hw.seed.BoardStrapsOk())
            status = Status::BoardStraps;
        else if (_hw.seed.ClockFallback())
            status = Status::ClockFallback;
        #endif
        else if (now - last_change > 100)
            status = Status::AudioStalled;
        else if (core_board::StackSize() - core_board::StackPeak() < 1024)
            status = Status::StackLow;
        else
            status = Status::Ok;
    }
    core_board::LedService(now, status, [](bool on) { impl._hw.seed.SetLed(on); });

    #if DEBUG
    if (now - last_log >= 10000) {
        last_log = now;
        Log::PrintLine("Core: %lu MHz, VOS%d, ODEN %d, stack peak %u of %u B, heap %u of %u B, USB clock trim %s (SYNCSRC %lu), LED code %u",
                       System::GetSysClkFreq() / 1000000, core_board::Vos(), core_board::Oden() ? 1 : 0,
                       core_board::StackPeak(), core_board::StackSize(),
                       core_board::HeapUsed(), core_board::HeapSize(),
                       core_board::CrsSynced() ? "locked" : "not locked",
                       core_board::CrsSyncSource(), static_cast<unsigned>(status));
        #if defined(AUDREY_BOARD_INTEGRATED)
        Log::PrintLine("Board: ID %u%u%u (%s), crystal %s, amp %s, DAC %s",
                       (_hw.seed.BoardId() >> 2) & 1, (_hw.seed.BoardId() >> 1) & 1, _hw.seed.BoardId() & 1,
                       _hw.seed.BoardIdOk() ? "rev A" : "unknown",
                       _hw.seed.CrystalOk() ? "OK" : "FAILED, on the internal clock",
                       _hw.seed.AmpOn() ? "on" : "off", _hw.seed.XsmtHigh() ? "playing" : "muted");
        #endif
    }
    #else
    (void)last_log;
    #endif
}
#endif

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
