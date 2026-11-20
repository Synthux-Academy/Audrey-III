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
#ifdef AUDREY_BOARD_INTEGRATED
#include "hw/integrated/rest_mode.h"
#include "hw/integrated/rest_setting.h"
#endif

#if DEBUG

// #define METER
#ifdef METER
#include "meter.h"
#endif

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
    #ifdef AUDREY_BOARD_INTEGRATED
    // Auto-sleep (specs/auto-sleep.md): the setting at start-up and its flip by
    // plate 1 held while switching on, the rest state in the main loop, the audio
    // side in the callback
    void initAutoSleep();
    bool servicePlateCheck();
    void flipAutoSleep();
    void serviceRest();
    void processAudioRest(AudioHandle::InputBuffer in, AudioHandle::OutputBuffer out, size_t size);
    rest::Machine        _rest;
    rest::ActivityReader _rest_reader;
    rest::PlateCheck     _plate_check;
    bool                 _auto_sleep = true;
    #if DEBUG
    void     tracePlateCheck(uint32_t now);
    void     logPlateCheck(uint32_t now);
    bool     _auto_sleep_saved = true;
    bool     _plate_logged     = false;
    uint32_t _plate_trace_ms   = 0;
    #endif
    #endif
    bool _log_enabled;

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
    #ifdef AUDREY_BOARD_INTEGRATED
    initAutoSleep(); // before the start-up heartbeat, which shows the setting
    _plate_check.Begin(System::GetNow()); // plate 1 held while switching on?
    #endif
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
    #ifdef AUDREY_BOARD_INTEGRATED
    // A let-go of plate 1 during the beats flips auto-sleep at once
    _ui.play_startup_heartbeat([this] { return servicePlateCheck(); });
    // Plate 1 still held, and pressed harder than at power-on: calibrated again
    // now, before the audio starts (rest::PlateCheck::BeatsOver)
    _plate_check.BeatsOver();
    if (servicePlateCheck()) _ui.show_setting_beats();
    #else
    _ui.play_startup_heartbeat();
    #endif
    seed.StartAudio(AudioCallback);

    _settings.init(_hw);
    _settings.read();

    #ifdef METER
    Meter::cpu().load.Init(seed.AudioSampleRate(), seed.AudioBlockSize());
    #endif

    #ifdef AUDREY_BOARD_INTEGRATED
    _rest.Start(System::GetNow());
    #if DEBUG
    Log::PrintLine("auto-sleep: %s%s, falling asleep after %lu s idle, rest after %lu s",
                   _auto_sleep ? "on" : "off",
                   _plate_check.Flipped() ? (_auto_sleep_saved ? " (flipped by plate 1)"
                                                               : " (flipped by plate 1, NOT SAVED: flash error)")
                                          : "",
                   static_cast<unsigned long>(rest::kFallAsleepAtMs / 1000),
                   static_cast<unsigned long>(rest::kIdleTimeoutMs / 1000));
    #endif
    #endif
}

void AppImpl::loop()
{
    while(true) {
        // If boot button held for 3s, or the manual asked over USB (the manual
        // link), reset into bootloader mode for update
        if (_hw.GetBootButtonHeldTime() >= 3000 || _ui.update_mode_requested())
        {
            #if defined(AUDREY_BOARD_INTEGRATED)
            // Integrated board: amp off, DAC muted, LEDs dark, then the Audrey
            // bootloader once SW1 is released
            _hw.leds.Clear();
            _hw.leds.Show();
            _hw.seed.EnterBootloader();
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

        #ifdef AUDREY_BOARD_INTEGRATED
        // Plate 1 let go after the start-up beats: the logo shows the new setting
        if (servicePlateCheck()) _ui.show_setting_beats();
        #if DEBUG
        logPlateCheck(System::GetNow());
        #endif
        serviceRest();
        #endif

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

    #ifdef AUDREY_BOARD_INTEGRATED
    processAudioRest(in, out, size);
    #else
    _hw.ProcessAnalogControls();
    _ui.process_audio_cb_rate();
    _core.process(in, out, size);
    #endif
    
    #ifdef METER
    Meter::cpu().load.OnBlockEnd();
    #endif
}

void AppImpl::tick() {
    _ui.tick();
}

#ifdef AUDREY_BOARD_INTEGRATED
// The stored setting; the start-up heartbeat shows it
void AppImpl::initAutoSleep()
{
    _auto_sleep = rest::LoadAutoSleep();
    _ui.set_startup_heart_color(_auto_sleep ? CoreUI::kAutoSleepOnColor : CoreUI::kAutoSleepOffColor);
    rest::GetAudio().fade.Init(48000.f);
}

// Plate 1 held while switching on, then let go (specs/auto-sleep.md 3.5,
// rest::PlateCheck): read every kPlateReadEveryMs from the start-up beats on,
// until kPlateCheckMs after start. True once, when it has just flipped the setting.
bool AppImpl::servicePlateCheck()
{
    static_assert(rest::kPlates == Hardware::kNumPads, "the check reads every plate");
    const uint32_t now = System::GetNow();
    if (!_plate_check.ReadingDue(now)) return false;
    using Action = rest::PlateCheck::Action;
    uint16_t     levels[Hardware::kNumPads];
    const bool   read   = _hw.ReadPadLevels(levels);
    const Action action = _plate_check.Update(now, read ? levels : nullptr, _hw.GetPadSetupStamp());
    #if DEBUG
    if (read) tracePlateCheck(now);
    #endif
    if (action == Action::Recalibrate) {
        // Pressed harder than when the chip calibrated it at power-on: calibrate it
        // as it is now, so letting go rises clearly (and the harder press stops
        // counting as a touch)
        _hw.RecalibratePads();
        _plate_check.Recalibrated();
        #if DEBUG
        Log::PrintLine("plate check: plate 1 pressed %ld below its reference at the end of the beats: chip calibrated again",
                       static_cast<long>(_plate_check.PressedBy()));
        #endif
        return false;
    }
    if (action != Action::Flip) return false;
    flipAutoSleep();
    // The chip calibrated plate 1 with the finger on it: once more without, so
    // the plate plays at once (otherwise it is deaf until its baseline catches up)
    _hw.RecalibratePads();
    rest::GetActivity().Note(rest::Source::Touch);
    return true;
}

void AppImpl::flipAutoSleep()
{
    _auto_sleep      = !_auto_sleep;
    const bool saved = rest::SaveAutoSleep(_auto_sleep);
    _ui.set_startup_heart_color(_auto_sleep ? CoreUI::kAutoSleepOnColor : CoreUI::kAutoSleepOffColor);
    #if DEBUG
    _auto_sleep_saved = saved;
    #else
    (void)saved;
    #endif
}

#if DEBUG
// Bench build: plate 1's rise every 100 ms while the check watches (from the start
// levels, in counts of the chip's 0-1023 reading). Lines from before a terminal
// reads the log may be dropped.
void AppImpl::tracePlateCheck(const uint32_t now)
{
    const auto& c = _plate_check;
    if (!c.Watching() || now - _plate_trace_ms < 100) return;
    _plate_trace_ms = now;
    Log::PrintLine("plate check %5lu ms: plate 1 %ld, others' median %ld",
                   static_cast<unsigned long>(now - c.BeganAt()), static_cast<long>(c.Rise()),
                   static_cast<long>(c.OthersRise()));
}

// Main loop: the result, once the check's time is up (a terminal is reading by then)
void AppImpl::logPlateCheck(const uint32_t now)
{
    const auto& c = _plate_check;
    if (_plate_logged || c.Open() || now - c.BeganAt() < rest::kPlateCheckMs) return;
    _plate_logged = true;
    if (!c.Started()) {
        Log::PrintLine("plate check: no plate readings (faceplate not answering?)");
        return;
    }
    Log::PrintLine("plate check: %s levels %u %u %u %u %u %u %u %u",
                   c.Recalibrations() ? "reference (after the recalibration)" : "start",
                   c.StartLevel(0), c.StartLevel(1), c.StartLevel(2), c.StartLevel(3),
                   c.StartLevel(4), c.StartLevel(5), c.StartLevel(6), c.StartLevel(7));
    if (c.Recalibrations())
        Log::PrintLine("plate check: recalibrated at %lu ms (plate 1 was pressed %ld below its first reference)",
                       static_cast<unsigned long>(c.RecalMs()), static_cast<long>(c.PressedBy()));
    if (c.Flipped())
        Log::PrintLine("plate check: FLIPPED at %lu ms (plate 1 rose %ld, others' median %ld): auto-sleep %s%s",
                       static_cast<unsigned long>(c.FlipMs()), static_cast<long>(c.Rise()),
                       static_cast<long>(c.OthersRise()), _auto_sleep ? "on" : "off",
                       _auto_sleep_saved ? "" : ", NOT SAVED (flash error)");
    else
        Log::PrintLine("plate check: no flip (plate 1 rose at most %ld, others' median at most %ld; flip from %ld)",
                       static_cast<long>(c.PeakRise()), static_cast<long>(c.PeakOthersRise()),
                       static_cast<long>(rest::kPlateLetGoRise));
}
#endif

// Audio callback. The knobs and their smoothing keep running in rest (a knob
// wakes it and takes its value the normal way), and so does the input check; the
// DSP stops once the output has faded to 0. Nothing here blocks.
void AppImpl::processAudioRest(AudioHandle::InputBuffer in, AudioHandle::OutputBuffer out, size_t size)
{
    auto& audio    = rest::GetAudio();
    auto& activity = rest::GetActivity();

    _hw.ProcessAnalogControls();
    _ui.process_audio_cb_rate();

    if (rest::IsInput(rest::BlockPeak(in[0], in[1], size)))
        activity.Note(rest::Source::Input);

    const bool to_rest = audio.target_rest;
    if (to_rest && audio.muted) {
        for (size_t i = 0; i < size; i++) out[0][i] = out[1][i] = 0.f;
        return;
    }
    audio.muted = false; // waking: the DSP runs again from this block

    _core.process(in, out, size);
    if (rest::IsSound(_core.block_peak()))
        activity.Note(rest::Source::Sound);

    auto& fade = audio.fade;
    if (to_rest || fade.Gain() < 1.f) {
        for (size_t i = 0; i < size; i++) {
            const float g = fade.Next(to_rest);
            out[0][i] *= g;
            out[1][i] *= g;
        }
        if (to_rest && fade.Gain() <= 0.f) audio.muted = true;
    }
}

// Main loop: the main-loop events, the rest state, and what it asks of the board
void AppImpl::serviceRest()
{
    using namespace rest;
    auto& activity = GetActivity();
    auto& audio    = GetAudio();

    // Held plates, Tap and the side button count for as long as they are held
    if (_hw.GetMpr121TouchStates() != 0) activity.Note(Source::Touch);
    if (_hw.GetSwPushState()) activity.Note(Source::Tap);
    if (_hw.GetBootButtonHeldTime() > 0) activity.Note(Source::SideButton);

    const uint32_t now     = System::GetNow();
    const Source   source  = _rest_reader.Poll(activity);
    const uint32_t idle_ms = _rest.Timer().IdleMs(now);
    const Source   last    = _rest.Timer().LastSource();
    const State    before  = _rest.GetState();
    const uint16_t actions = _rest.Update(now, source, _auto_sleep, audio.muted);

    // Wake order: DAC unmute, then the fade-in, then the LEDs. The amp stays on.
    using Display = CoreUI::RestDisplay;
    if (actions & kLedsFallAsleep) _ui.set_rest_display(Display::FallingAsleep, _rest.Timer().FallAsleepAt());
    if (actions & kStartFadeOut) audio.target_rest = true;
    if (actions & kDacMute) _hw.seed.SetDacSoftMute(true);
    if (actions & kLedsRest) _ui.set_rest_display(Display::Resting);
    if (actions & kDacUnmute) _hw.seed.SetDacSoftMute(false);
    if (actions & kStartFadeIn) audio.target_rest = false;
    if (actions & kLedsNormal) _ui.set_rest_display(Display::Normal);

    #if DEBUG
    if (actions & kLogFallAsleep)
        Log::PrintLine("rest: falling asleep (idle %lu s, last activity: %s)",
                       static_cast<unsigned long>(idle_ms / 1000), SourceName(last));
    if (actions & kLogEnter)
        Log::PrintLine("rest: enter (idle %lu s, last activity: %s)",
                       static_cast<unsigned long>(idle_ms / 1000), SourceName(last));
    if (actions & kLogWake)
        Log::PrintLine("rest: wake (%s)%s", SourceName(source),
                       before == State::Resting ? "" : ", was falling asleep");
    #else
    (void)idle_ms;
    (void)last;
    (void)before;
    #endif

    // Idle the CPU until the next interrupt: the 1 ms tick, audio, TIM5, USB,
    // UART, I2C all wake it. SysTick stays above the audio DMA (Init).
    if (_rest.GetState() == State::Resting) __WFI();
}
#endif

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
