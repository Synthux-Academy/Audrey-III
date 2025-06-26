#include "tester.h"
#include <cstring>
#include <daisy_seed.h>
#include <bitset>
#include "ui/color.h"
#include "../common.h"
#include "buffer.sdram.h"

using namespace spotykach;
using namespace daisy;
using namespace infrasonic;
using infrasonic::Log;
using spotykach::Hardware;

#if DEBUG
    StopwatchTimer log_timer;
    void           logDebugInfo();
#endif

Tester::Tester(Hardware& hw):
_hw { hw },
_card_state { SDCardTestState::idle }
{}

void Tester::Run(std::function<void()> on_finish)
{
    _on_finish = on_finish;

    _is_running = true;

    led_timer.Init();
    midi_timer.Init();

    test_note_on = false;

    pot_monitor.Init(ui_queue, _hw, 500, 0.005f, 0.002f);
    last_pot_moved_a = 0;
    last_pot_moved_b = 0;

    for(size_t i = 0; i < 8; i++)
    {
        osc[i].Init(48000);
        osc[i].SetWaveform(daisysp::Oscillator::WAVE_POLYBLEP_TRI);
        osc[i].SetAmp(0.25f);
    }
    
    if (_card_state == SDCardTestState::idle) {
        _card_state = SDCardTestState::write_queued;
    }

    // _hw.leds.SetBrightnessLimit(0.75f);
}

void Tester::Process()
{
    static float cvphase = 0.0f;

    _hw.ProcessDigitalControls();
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
            _hw.midi_uart.EnqueueMessage(MidiTxMessage::NoteOn(0, 60, 127));
        }
        else
        {
            _hw.midi_uart.EnqueueMessage(MidiTxMessage::NoteOff(0, 60, 64));
        }
        _hw.SetGateOutA(test_note_on);
        _hw.SetGateOutB(test_note_on);
    }

    // Modified libDaisy MIDI handlers require explicit call to transmit
    // enqueued messages instead of blocking every time a message is sent
    _hw.midi_uart.TransmitEnqueuedMessages();

    // The LED refresh should run at least 200Hz for temporal dithering,
    // but faster is better
    if(led_timer.HasPassedMs(2))
    {
        led_timer.Restart();
        _hw.leds.Clear();

        drawTestState();
        _hw.leds.Show();

        // Piggy back on this timer for very rough CV output demo
        cvphase += 1.0f / 500.0f;
        cvphase -= floorf(cvphase);
        _cv_out = sinf(cvphase * 2.0f * M_PI) * 0.5f + 0.5f;

        switch(_card_state) {
            case SDCardTestState::write_queued: testWrite(); break;
            case SDCardTestState::read_queued: testRead(); break;
            default: break;
        }
    }
}

void Tester::ProcessAudio(AudioHandle::InputBuffer  in,
                           AudioHandle::OutputBuffer out,
                           size_t                    size)
{
    _hw.ProcessAnalogControls();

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

// This is only used for detecting pot changes for the test LED patterns,
// the PotMonitor + queue makes this easy
void Tester::processUIQueue()
{
    while(!ui_queue.IsQueueEmpty())
    {
        auto event = ui_queue.GetAndRemoveNextEvent();
        if(event.type == UiEventQueue::Event::EventType::potMoved)
        {
            if(event.asPotMoved.id <= Hardware::CTRL_ENV_A)
                last_pot_moved_a = event.asPotMoved.id;
            else if(event.asPotMoved.id <= Hardware::CTRL_ENV_B)
                last_pot_moved_b = event.asPotMoved.id;
        }
    }
}

void Tester::processMidi()
{
    _hw.midi_uart.Listen();
    while(_hw.midi_uart.HasEvents())
    {
        auto event = _hw.midi_uart.PopEvent();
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

void Tester::drawTestState()
{
    switch(_card_state) {
        case SDCardTestState::write_queued: 
            _hw.leds.Set(Hardware::LED_ORBIT_A, 0xffffff, 1.0f);
            _hw.leds.Set(Hardware::LED_ORBIT_B, 0xffffff, 1.0f);
            _hw.leds.Set(Hardware::LED_DRIFT_A, 0xffffff, 1.0f);
            _hw.leds.Set(Hardware::LED_DRIFT_B, 0xffffff, 1.0f);
            return;

        case SDCardTestState::read_queued: 
            _hw.leds.Set(Hardware::LED_ORBIT_A, 0x0000ff, 1.0f);
            _hw.leds.Set(Hardware::LED_ORBIT_B, 0x0000ff, 1.0f);
            _hw.leds.Set(Hardware::LED_DRIFT_A, 0x0000ff, 1.0f);
            _hw.leds.Set(Hardware::LED_DRIFT_B, 0x0000ff, 1.0f);
            return;

        case SDCardTestState::failed:
            _hw.leds.Set(Hardware::LED_ORBIT_A, 0xff0000, 1.0f);
            _hw.leds.Set(Hardware::LED_ORBIT_B, 0xff0000, 1.0f);
            _hw.leds.Set(Hardware::LED_DRIFT_A, 0xff0000, 1.0f);
            _hw.leds.Set(Hardware::LED_DRIFT_B, 0xff0000, 1.0f);
            return;
        
        default: break;
    }


    // --- Gate I/O ---
    if(_hw.GetClockInputState())
    {
        _hw.leds.Set(Hardware::LED_CLOCK_IN, 0xff0000, 1.0f);
    }
    if(_hw.GetGateInputAState())
    {
        _hw.leds.Set(Hardware::LED_GATE_OUT_A, 0xff0000, 1.0f);
    }
    if(_hw.GetGateInputBState())
    {
        _hw.leds.Set(Hardware::LED_GATE_OUT_B, 0xff0000, 1.0f);
    }

    // --- Switches (Shift registers) ---

    // construct into 8-bit set from inverted bitmask state
    // (all inputs are inverted due to pullups)
    std::bitset<8> sr1 = ~_hw.GetShiftRegState(0);
    std::bitset<8> sr2 = ~_hw.GetShiftRegState(1);

    // Mode A/B/C switch
    if(sr1.test(2))
    {
        _hw.leds.Set(Hardware::LED_MODE_RIGHT, 0xff0000, 1.0f);
    }
    else if(sr1.test(3))
    {
        _hw.leds.Set(Hardware::LED_MODE_LEFT, 0xff0000, 1.0f);
    }
    else
    {
        _hw.leds.Set(Hardware::LED_MODE_CENTER, 0xff0000, 1.0f);
    }

    // Mod A Type switch
    if(sr1.test(0))
    {
        _hw.leds.Set(Hardware::LED_CYCLE_A, 0x00ff00, 1.0f);
    }
    else if(sr1.test(1))
    {
        _hw.leds.Set(Hardware::LED_CYCLE_A, 0x0000ff, 1.0f);
    }
    else
    {
        _hw.leds.Set(Hardware::LED_CYCLE_A, 0xff0000, 1.0f);
    }

    // Mode A switch
    if(sr1.test(6))
    {
        _hw.leds.Set(Hardware::LED_ORBIT_A, 0x00ff00, 1.0f);
    }
    else if(sr1.test(7))
    {
        _hw.leds.Set(Hardware::LED_ORBIT_A, 0x0000ff, 1.0f);
    }
    else
    {
        _hw.leds.Set(Hardware::LED_ORBIT_A, 0xff0000, 1.0f);
    }

    // Size/Pos A switch
    if(sr1.test(4))
    {
        _hw.leds.Set(Hardware::LED_REV_A, 0x00ff00, 1.0f);
    }
    else if(sr1.test(5))
    {
        _hw.leds.Set(Hardware::LED_REV_A, 0x0000ff, 1.0f);
    }
    else
    {
        _hw.leds.Set(Hardware::LED_REV_A, 0xff0000, 1.0f);
    }

    // Mod B Type switch
    if(sr2.test(4))
    {
        _hw.leds.Set(Hardware::LED_CYCLE_B, 0x00ff00, 1.0f);
    }
    else if(sr2.test(5))
    {
        _hw.leds.Set(Hardware::LED_CYCLE_B, 0x0000ff, 1.0f);
    }
    else
    {
        _hw.leds.Set(Hardware::LED_CYCLE_B, 0xff0000, 1.0f);
    }

    // Mode B switch
    if(sr2.test(2))
    {
        _hw.leds.Set(Hardware::LED_ORBIT_B, 0x00ff00, 1.0f);
    }
    else if(sr2.test(3))
    {
        _hw.leds.Set(Hardware::LED_ORBIT_B, 0x0000ff, 1.0f);
    }
    else
    {
        _hw.leds.Set(Hardware::LED_ORBIT_B, 0xff0000, 1.0f);
    }

    // Size/Pos B switch
    if(sr2.test(0))
    {
        _hw.leds.Set(Hardware::LED_REV_B, 0x00ff00, 1.0f);
    }
    else if(sr2.test(1))
    {
        _hw.leds.Set(Hardware::LED_REV_B, 0x0000ff, 1.0f);
    }
    else
    {
        _hw.leds.Set(Hardware::LED_REV_B, 0xff0000, 1.0f);
    }

    // Manual tempo tap switch
    auto tapped = false;
    if(sr2.test(6))
    {
        tapped = true;
        _hw.leds.Set(Hardware::LED_CLOCK_IN, 0xffffff, 1.0f);
    }

    // LED RINGS / POTS
    const uint16_t ring_val_a
        = _hw.GetAnalogControlValue((Hardware::AnalogControlId)last_pot_moved_a)
          * Hardware::kNumLedsPerRing;
    const uint16_t ring_val_b
        = _hw.GetAnalogControlValue((Hardware::AnalogControlId)last_pot_moved_b)
          * Hardware::kNumLedsPerRing;
    auto inc = 1;
    auto counter = 0;
    for(uint16_t i = 0; i < Hardware::kNumLedsPerRing; i += 1)
    {
        // start at bottom, wrap clockwise
        uint16_t ledidx_a = Hardware::LED_RING_A;
        uint16_t ledidx_b = Hardware::LED_RING_B;
        // = is_on_left ? Hardware::LED_RING_A : Hardware::LED_RING_B;
        if(i <= 16)
        {
            ledidx_a += (Hardware::kNumLedsPerRing / 2) - i;
            ledidx_b += (Hardware::kNumLedsPerRing / 2) - i;
        }
        else
        {
            ledidx_a += Hardware::kNumLedsPerRing - 1;
            ledidx_a -= (i - (Hardware::kNumLedsPerRing / 2 + 1));

            ledidx_b += Hardware::kNumLedsPerRing - 1;
            ledidx_b -= (i - (Hardware::kNumLedsPerRing / 2 + 1));
        }
        auto b = 1.f;
        if(ring_val_a > i)
        {
            _hw.leds.Set(ledidx_a, 0x00ff00, b);
        }
        if(ring_val_b > i)
        {
            _hw.leds.Set(ledidx_b, 0x00ff00, b);
        }
        counter ++;
        if (inc == 3) {
            inc = 1;
        }
        if (counter == 2) {
            inc = 3;
            counter = 0;
        }
        
    }

    // Spotykach Slider
    float skval
        = (_hw.GetAnalogControlValue(Hardware::CTRL_SPOTYKACH) * 2.0f - 1.0f)
          + _hw.GetControlVoltageValue(Hardware::CV_CROSSFADE);
    skval = daisysp::fclamp(skval, -1.0f, 1.0f);
    _hw.leds.Set(
        Hardware::LED_SPOTY_SLIDER_B, 0xff0000, daisysp::fmax(skval, 0.0f));
    _hw.leds.Set(
        Hardware::LED_SPOTY_SLIDER_A, 0x0000ff, daisysp::fmax(-skval, 0.0f));

    // --- CV INPUTS ---

    // For these we just add together the 3 CVs on each side and
    // render to drift LEDs
    float cv_a = _hw.GetControlVoltageValue(Hardware::CV_MIX_A);
    cv_a += _hw.GetControlVoltageValue(Hardware::CV_V_OCT_A);
    cv_a += _hw.GetControlVoltageValue(Hardware::CV_SIZE_POS_A);
    _hw.leds.Set(
        Hardware::LED_DRIFT_A, cv_a >= 0.0f ? 0xff0000 : 0x0000ff, fabsf(cv_a));

    float cv_b = _hw.GetControlVoltageValue(Hardware::CV_MIX_B);
    cv_b += _hw.GetControlVoltageValue(Hardware::CV_V_OCT_B);
    cv_b += _hw.GetControlVoltageValue(Hardware::CV_SIZE_POS_B);
    _hw.leds.Set(
        Hardware::LED_DRIFT_B, cv_b >= 0.0f ? 0xff0000 : 0x0000ff, fabsf(cv_b));


    // --- MIDI INPUT ---
    if(midi_in_note_on)
        _hw.leds.Set(Hardware::LED_SPOTY_PAD, 0xff0000);

    // --- TOUCH PADS ---

    // These will override the corresponding LED of the touchpad with WHITE if the pad
    // is being pressed, otherwise default behavior from above
    std::bitset<16> touch = _hw.GetMpr121TouchStates();

    // Mapping from pad bit position (electrode) to LED
    // for illuminating on touch for test purposes
    // Bit position acts as index into array
    constexpr Hardware::LedId kPadMapping[12] = {Hardware::LED_PLAY_A,
                                                 Hardware::LED_REV_A,
                                                 Hardware::LED_ORBIT_A,
                                                 Hardware::LED_DRIFT_A,
                                                 Hardware::LED_CYCLE_A,
                                                 Hardware::LED_CYCLE_B,
                                                 Hardware::LED_DRIFT_B,
                                                 Hardware::LED_ORBIT_B,
                                                 Hardware::LED_REV_B,
                                                 Hardware::LED_PLAY_B,
                                                 Hardware::LED_SPOTY_PAD,
                                                 Hardware::LED_ALT_A};
    for(uint16_t i = 0; i < 12; i++)
    {
        if(touch.test(i))
        {
            _hw.leds.Set(kPadMapping[i], 0xffffff);
            if(i == 11)
            {
                // Alt pads share the same touch electrode
                _hw.leds.Set(Hardware::LED_ALT_B, 0xffffff);
                if (tapped) {
                    if (_on_finish) _on_finish();
                    _is_running = false;
                }
            }
        }
    }
}

// SD Card test stuff
#define TEST_FILE_NAME "test_data"
#define TEST_FLAG_FILE_NAME "testme"
SdmmcHandler   sd;
FatFSInterface fsi;
FIL            SDFile;

void Tester::testWrite() {
    _card_state = SDCardTestState::write;

    auto& pool = SDRAMBuffer::pool();
    auto bytesize = pool.sourceBufferSize() * 4; //32bit flot -> 4 bytes
    uint8_t* buf = reinterpret_cast<uint8_t*>(pool.testBuffer()); //as bytes

    uint32_t len, byteswritten;

    for(size_t i = 0; i < bytesize; i++)
    {
        buf[i] = rand() & 255;
    }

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
        while(offset < bytesize)
        {
            len = std::min(bytesize - offset, 32768ul);
            f_write(&SDFile, &(buf[offset]), len, (UINT*)&byteswritten);
            offset += 32768ul;
        }
    }
    else
    {
        Log::PrintLine("Failed to open file for writing");
        _card_state = SDCardTestState::failed;
        return;
    }
    f_close(&SDFile);

    uint32_t write_time = System::GetNow() - start;
    Log::PrintLine("Write took %u ms", write_time);

    _card_state = SDCardTestState::read_queued;
}

void Tester::testRead() 
{
    _card_state = SDCardTestState::read;

    auto& pool = SDRAMBuffer::pool();
    auto bytesize = pool.sourceBufferSize() * 4; //32bit flot -> 4 bytes
    uint8_t* buf = reinterpret_cast<uint8_t*>(pool.testBuffer()); //as bytes

    Log::PrintLine(
        "Reading ~11.5MB (approx 60s stereo 16-bit audio) from file...");

    // Read back the test file from the SD Card.
    uint32_t bytesread;
    uint32_t offset = 0;
    uint32_t start  = System::GetNow();
    if(f_open(&SDFile, TEST_FILE_NAME, FA_OPEN_EXISTING | FA_READ) == FR_OK)
    {
        Log::PrintLine("Opened file for reading");
        while(offset < bytesize)
        {
            FRESULT res;
            res = f_read(&SDFile, &buf[offset], 32768, (UINT*)&bytesread);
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
        _card_state = SDCardTestState::failed;
        return;
    }

    f_close(&SDFile);

    _card_state = SDCardTestState::done;
}


bool Tester::ShouldTest() {
    // Init SD Card
    SdmmcHandler::Config sd_cfg;
    sd_cfg.Defaults();
    sd_cfg.speed = SdmmcHandler::Speed::STANDARD;
    sd_cfg.width = SdmmcHandler::BusWidth::BITS_1;
    sd.Init(sd_cfg);

    // Links libdaisy i/o to fatfs driver.
    fsi.Init(FatFSInterface::Config::MEDIA_SD);

    // Mount SD Card
    if (f_mount(&fsi.GetSDFileSystem(), "/", 1) != FR_OK) {}

    auto should_test = false;
    auto res = f_open(&SDFile, TEST_FLAG_FILE_NAME, FA_OPEN_EXISTING | FA_READ);
    if (res == FR_OK) {
        should_test = true;
    }
    f_close(&SDFile);
    return should_test;
}
