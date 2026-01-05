#include "app.h"
#include <cstring>
#include <daisy_seed.h>
#include <bitset>
#include "color.h"
#include "common.h"
#include "hardware.h"

using namespace daisy;
using namespace infrasonic;
using infrasonic::Log;
using spotykach::Hardware;

namespace spotykach_hwtest
{

// SD Card test stuff
#define TEST_FILE_NAME "test_data"
SdmmcHandler   sd;
FatFSInterface fsi;
FIL            SDFile;

// Simulate a one-minute 16bit stereo audio file at 48khz (about 11.5 MB)
constexpr size_t             kAudioDataBytes = 11796480;
static DSY_SDRAM_BSS uint8_t audiodata[11796480];

class AppImpl
{
  public:
    AppImpl()  = default;
    ~AppImpl() = default;

    void Init();
    void Loop();

    void ProcessAudio(AudioHandle::InputBuffer  in,
                      AudioHandle::OutputBuffer out,
                      size_t                    size);


  private:
    Hardware       hw;
    StopwatchTimer led_timer;
    StopwatchTimer midi_timer;

    UiEventQueue ui_queue;

    PotMonitor<Hardware, Hardware::kNumAnalogControls> pot_monitor;

    uint16_t last_pot_moved_a;

    bool    test_note_on;
    bool    midi_in_note_on;
    uint8_t midi_in_nn;

    daisysp::Oscillator osc[8];

#if DEBUG
    StopwatchTimer log_timer;
    void           logDebugInfo();
#endif

    void processUIQueue();
    void processMidi();

    void drawRainbowRoad();
    void drawTestState();

    void testSDCard();

    AppImpl(const AppImpl& a)            = delete;
    AppImpl& operator=(const AppImpl& a) = delete;
};
} // namespace spotykach_hwtest

using namespace spotykach_hwtest;

static AppImpl impl;

static void AudioCallback(AudioHandle::InputBuffer  in,
                          AudioHandle::OutputBuffer out,
                          size_t                    size)
{
    impl.ProcessAudio(in, out, size);
}

void AppImpl::Init()
{
    hw.Init(48000, 16);
    hw.StartAdcs();

    // this is a no-op in non-debug builds
    Log::StartLog(true);
#if DEBUG
    log_timer.Init();
#endif

    led_timer.Init();
    midi_timer.Init();

    test_note_on = false;

    pot_monitor.Init(ui_queue, hw, 500, 0.005f, 0.002f);
    last_pot_moved_a = 0;

    for(size_t i = 0; i < 8; i++)
    {
        osc[i].Init(48000);
        osc[i].SetWaveform(daisysp::Oscillator::WAVE_POLYBLEP_TRI);
        osc[i].SetAmp(0.25f);
    }

    // Uncomment this if you want to test the SD card -
    // this takes about 10s and is blocking
    //testSDCard();

    auto& audio = hw.seed.audio_handle;
    audio.SetSampleRate(SaiHandle::Config::SampleRate::SAI_48KHZ);
    audio.SetBlockSize(16);
    audio.Start(AudioCallback);
}

void AppImpl::Loop()
{

    while(true)
    {
        if (hw.GetBootButtonHeldTime() >= 3000)
        {
            System::ResetToBootloader(System::BootloaderMode::DAISY_INFINITE_TIMEOUT);
        }

        hw.ProcessDigitalControls();
        pot_monitor.Process();
        processUIQueue();
        processMidi();
        

        // Every 500ms toggle MIDI note out and gate outs
        if(midi_timer.HasPassedMs(500))
        {
            midi_timer.Restart();
            test_note_on = !test_note_on;
            if(test_note_on)
            {
                hw.midi_uart.EnqueueMessage(MidiTxMessage::NoteOn(0, 60, 127));
            }
            else
            {
                hw.midi_uart.EnqueueMessage(MidiTxMessage::NoteOff(0, 60, 64));
            }
            hw.SetClockOut(test_note_on);
        }

        // Modified libDaisy MIDI handlers require explicit call to transmit
        // enqueued messages instead of blocking every time a message is sent
        hw.midi_uart.TransmitEnqueuedMessages();

        // The LED refresh should run at least 200Hz for temporal dithering,
        // but faster is better
        if(led_timer.HasPassedMs(2))
        {
            led_timer.Restart();
            hw.leds.Clear();

            // uncomment this and comment out drawTestState()
            // for rainbow cycle on all LEDs
            //drawRainbowRoad();
            drawTestState();
            hw.leds.Show();

        }
#if DEBUG
        if(log_timer.HasPassedMs(250))
        {
            logDebugInfo();
            log_timer.Restart();
        }
#endif
    }
}

void AppImpl::ProcessAudio(AudioHandle::InputBuffer  in,
                           AudioHandle::OutputBuffer out,
                           size_t                    size)
{
    hw.ProcessAnalogControls();

    std::copy(IN_L, IN_L + size, OUT_L);
    std::copy(IN_R, IN_R + size, OUT_R);

    // Add test oscillator from MIDI input
    float s;
    for(size_t i = 0; i < size; i++)
    {
        s = 0.0f;
        for(size_t j = 0; j < 8; j++)
        {
            s += osc[j].Process();
        }
        s *= (midi_in_note_on ? 1.0f : 0.0f);
        OUT_L[i] += s;
        OUT_R[i] += s;
    }
}

#if DEBUG
void AppImpl::logDebugInfo()
{
    // float val = hw.GetAnalogControlValue(Hardware::CTRL_PITCH_A);
    // float val = hw.GetControlVoltageValue(Hardware::CV_V_OCT_A);
    // Log::PrintLine(FLT_FMT(5), FLT_VAR(5, val));
    // uint16_t touch = hw.GetMpr121TouchStates();
    // Log::PrintLine("0x%x", touch);
}
#endif

// This is only used for detecting pot changes for the test LED patterns,
// the PotMonitor + queue makes this easy
void AppImpl::processUIQueue()
{
    while(!ui_queue.IsQueueEmpty())
    {
        auto event = ui_queue.GetAndRemoveNextEvent();
        if(event.type == UiEventQueue::Event::EventType::potMoved)
        {
            last_pot_moved_a = event.asPotMoved.id;
        }
    }
}

void AppImpl::processMidi()
{
    hw.midi_uart.Listen();
    while(hw.midi_uart.HasEvents())
    {
        auto event = hw.midi_uart.PopEvent();
        switch(event.type)
        {
            case MidiMessageType::NoteOn:
                midi_in_note_on = true;
                midi_in_nn      = event.AsNoteOn().note;
                for(size_t i = 0; i < 8; i++)
                {
                    osc[i].SetFreq(daisysp::mtof(midi_in_nn + i * 0.05f));
                }
                break;

            case MidiMessageType::NoteOff:
                if(event.AsNoteOff().note == midi_in_nn)
                {
                    midi_in_note_on = false;
                }
                break;

            default: break;
        }
    }
}

void AppImpl::drawRainbowRoad()
{
    const float t = System::GetNow() / 1000.f;

    for(size_t i = 0; i < spotykach::Hardware::kNumLeds; i++)
    {
        float             phs = i / 32.0f;
        float             h   = daisysp::fastmod1f(t * 0.2f + phs);
        infrasonic::Color c   = infrasonic::Color::FromHSV(h * 255, 255, 255);
        hw.leds.Set(i, c.Hex(), 0.5f);
    }
}

void AppImpl::drawTestState()
{
    // --- Gate I/O ---
    if(hw.GetClockInputState())
    {
        for(uint16_t i = 0; i < Hardware::kNumLedsPerRing; i++)
        {
            hw.leds.Set(Hardware::LED_RING_A + i, 0x2d14e3, 1.0f);
        }
    } else if(hw.GetSwPushState())
    {  
    // --- SWITCHES ---
    
        for(uint16_t i = 0; i < Hardware::kNumLedsPerRing; i++)
        {
            hw.leds.Set(Hardware::LED_RING_A + i, 0xff0000, 1.0f);
        }
    } else {

    // LED RINGS / POTS
    const uint16_t ring_val_a
        = hw.GetAnalogControlValue((Hardware::AnalogControlId)last_pot_moved_a)
          * Hardware::kNumLedsPerRing;
    for(uint16_t i = 0; i < Hardware::kNumLedsPerRing; i++)
    {
        // start at bottom, wrap clockwise
        uint16_t ledidx_a = Hardware::LED_RING_A;
        // = is_on_left ? Hardware::LED_RING_A : Hardware::LED_RING_B;
        if(i <= 16)
        {
            ledidx_a += (Hardware::kNumLedsPerRing / 2) - i;
        }
        else
        {
            ledidx_a += Hardware::kNumLedsPerRing - 1;
            ledidx_a -= (i - (Hardware::kNumLedsPerRing / 2 + 1));
        }
        if(ring_val_a > i)
        {
            hw.leds.Set(ledidx_a, 0x00ff00, 0.5f);
        }
    }}

    // --- MIDI INPUT ---
    if(midi_in_note_on)
        hw.leds.Set(Hardware::LED_RING_A_LAST, 0xff0000);

    // --- TOUCH PADS ---

    // // These will override the corresponding LED of the touchpad with WHITE if the pad
    // // is being pressed, otherwise default behavior from above
    // std::bitset<16> touch = hw.GetMpr121TouchStates();

    // // Mapping from pad bit position (electrode) to LED
    // // for illuminating on touch for test purposes
    // // Bit position acts as index into array
    // constexpr Hardware::LedId kPadMapping[12] = {Hardware::LED_1,
    //                                              Hardware::LED_2,
    //                                              Hardware::LED_8,
    //                                              Hardware::LED_4,
    //                                              Hardware::LED_3,
    //                                              Hardware::LED_2,
    //                                              Hardware::LED_7,
    //                                              Hardware::LED_6,
    //                                              Hardware::LED_9,
    //                                              Hardware::LED_10,
    //                                              Hardware::LED_11,
    //                                              Hardware::LED_12};
    // for(uint16_t i = 0; i < 12; i++)
    // {
    //     if(touch.test(i))
    //     {
    //         hw.leds.Set(kPadMapping[i], 0xffffff);
    //     }
    // }
}

void AppImpl::testSDCard()
{
    uint32_t len, byteswritten, bytesread;

    for(size_t i = 0; i < kAudioDataBytes; i++)
    {
        audiodata[i] = rand() & 255;
    }

    // Init SD Card
    SdmmcHandler::Config sd_cfg;
    sd_cfg.Defaults();
    sd_cfg.speed = SdmmcHandler::Speed::STANDARD;
    sd_cfg.width = SdmmcHandler::BusWidth::BITS_1;
    sd.Init(sd_cfg);

    // Links libdaisy i/o to fatfs driver.
    fsi.Init(FatFSInterface::Config::MEDIA_SD);

    // Mount SD Card
    if(f_mount(&fsi.GetSDFileSystem(), "/", 1) != FR_OK) {}

    uint32_t start = System::GetNow();

    // Open and write the test file to the SD Card.
    uint32_t offset = 0;
    Log::PrintLine(
        "Writing ~11.5MB (approx 60s stereo 16-bit audio) to file...");
    if(f_open(&SDFile, TEST_FILE_NAME, (FA_CREATE_ALWAYS) | (FA_WRITE))
       == FR_OK)
    {
        Log::PrintLine("Opened file for writing");
        // write in 32kB chunks
        while(offset < kAudioDataBytes)
        {
            len = std::min(kAudioDataBytes - offset, 32768ul);
            f_write(&SDFile, &audiodata[offset], len, (UINT*)&byteswritten);
            offset += 32768ul;
        }
    }
    else
    {
        Log::PrintLine("Failed to open file for writing");
        return;
    }
    f_close(&SDFile);

    uint32_t write_time = System::GetNow() - start;
    Log::PrintLine("Write took %u ms", write_time);

    Log::PrintLine(
        "Reading ~11.5MB (approx 60s stereo 16-bit audio) from file...");

    // Read back the test file from the SD Card.
    offset = 0;
    start  = System::GetNow();
    if(f_open(&SDFile, TEST_FILE_NAME, FA_OPEN_EXISTING | FA_READ) == FR_OK)
    {
        Log::PrintLine("Opened file for reading");
        while(offset < kAudioDataBytes)
        {
            FRESULT res;
            res = f_read(&SDFile, &audiodata[offset], 32768, (UINT*)&bytesread);
            if(res != FR_OK)
            {
                Log::PrintLine("Chunk read failed: %u", res);
                break;
            }
            // Log::PrintLine("Read %u bytes in %u ms", bytesread, System::GetNow() - start);
            if(bytesread < 32768)
            {
                break;
            }
            offset += bytesread;
        }

        uint32_t read_time = System::GetNow() - start;
        Log::PrintLine("Read took %u ms", read_time);
    }
    else
    {
        Log::PrintLine("Failed to open file for reading");
        return;
    }

    f_close(&SDFile);
}


// ---------------------

void Application::Init()
{
    impl.Init();
}

void Application::Loop()
{
    impl.Loop();
}
