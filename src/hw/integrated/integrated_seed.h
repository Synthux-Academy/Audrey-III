#pragma once

// Audrey integrated board (make BOARD=integrated): the Audrey IV main board with
// the processor and converters on the board itself: STM32H743VIT6 (LQFP-100),
// PCM1808 ADC, PCM5102A DAC, 16 MHz crystal, no SDRAM, no QSPI. The part of
// daisy::DaisySeed that the Audrey firmware and the hardware test use, like
// CoreSeed (src/hw/core) for the Audrey Core module, with these differences:
//
//  - Crystal check: the HSE is started with a 200 ms timeout before the clock
//    set-up. If it doesn't start, the board runs on the internal HSI (64 MHz)
//    with the same PLL inputs, so every clock is the same and only the accuracy
//    differs (libDaisy alone would stop in Error_Handler: a dead-looking board).
//  - Board ID on PD0/PD1/PD3 (inputs with pull-up) instead of the PD3/PD4 straps.
//  - No PG14 test point, no PB11 write (port G isn't bonded, PB11 is unconnected).
//  - Silent audio start: XSMT low until the DAC has its clocks, then the
//    headphone amp (AMP_EN) no earlier than 0.6 s after the audio starts. Both
//    are raised from the audio callback's block count, so they only come on when
//    the SAI really runs. AMP_EN and XSMT go low before every reset.
//  - Update mode (EnterBootloader): waits for SW1 to be released, then restarts
//    into the Audrey bootloader. EnterUpdateMode does the same for ST's ROM DFU:
//    with SW1 held, a reset starts it (Q1 holds BOOT0 high); without it, the next
//    start jumps to the ROM loader.
//  - LED power (LED_EN) and the brightness cap from the USB-C CC lines.
//  - VDDA (= VREF+, +3V3A) measured with VREFINT on ADC3 (libDaisy uses ADC1).
//  - Status codes on PC7 (test pad TP24), as core_board does.
//
// Pins: integrated_pins.h. USB, the CRS, stack and heap: core_board.h.

#include "daisy_seed.h"
#include "hw/core/core_board.h"
#include "hw/integrated/integrated_pins.h"

namespace synthux {

class IntegratedSeed
{
  public:
    IntegratedSeed() {}
    ~IntegratedSeed() {}

    void Init(bool boost = false);

    // Starts SAI1. XSMT goes high kXsmtDelayMs after the first audio block, and
    // the headphone amp kAmpDelayMs after it (unless SetAmp(false) was called).
    void StartAudio(daisy::AudioHandle::AudioCallback cb);
    void ChangeAudioCallback(daisy::AudioHandle::AudioCallback cb);
    void StopAudio();

    void   SetAudioSampleRate(daisy::SaiHandle::Config::SampleRate samplerate);
    float  AudioSampleRate() { return audio_handle.GetSampleRate(); }
    void   SetAudioBlockSize(size_t blocksize);
    size_t AudioBlockSize() { return audio_handle.GetConfig().blocksize; }
    float  AudioCallbackRate() const { return callback_rate_; }

    // Audio blocks played since StartAudio (counted in the audio interrupt)
    uint32_t AudioBlocks() const;

    // Headphone amp. On: it comes on once the audio has run kAmpDelayMs (at once
    // if it already has). Off: at once.
    void SetAmp(bool on);
    bool AmpOn() const;
    // Milliseconds since the amp came on (0 while off)
    uint32_t AmpOnMs() const;
    bool     XsmtHigh() const;

    // Amp off, then the DAC's soft mute, and the time the mute needs. Call
    // before any planned reset or stop. One-way: XSMT comes back only with the
    // next StartAudio, the amp only after SetAmp(true).
    // (A fault - HardFault, MemManage, BusFault, UsageFault - also switches
    // AMP_EN and XSMT off and stops SAI1 first: startup_core.c.)
    void MuteOutputs();

    // DAC soft mute for rest mode (XSMT), with the headphone amp left on: the
    // amp pops on AMP_EN (pilot board 1, specs/auto-sleep.md 7). Doesn't wait:
    // the PCM5102A ramps its own volume over 104 samples (2.2 ms at 48 kHz).
    // Mute only after the output has faded to 0; unmute only after a mute.
    void SetDacSoftMute(bool mute);

    // ST ROM DFU (USB 0483:df11): outputs muted, LEDs off, then a reset. With
    // SW1 held, Q1 holds BOOT0 high through the reset and the ROM loader starts.
    // Without SW1 (e.g. a key press in the test), a flag in DTCM makes the next
    // start jump to the ROM loader. Doesn't return.
    void EnterUpdateMode();

    // Audrey bootloader: outputs muted, LEDs off, waits for SW1 to be released,
    // then a reset with the request word set. A reset with SW1 still held would
    // start ST's ROM DFU instead (Q1 holds BOOT0 high). Doesn't return.
    void EnterBootloader();

    // LED power (U7 SY6280): LED_EN high = VLED on
    void SetLedPower(bool on);

    // What the USB-C source offers, from the CC voltages (5.1k Rd on the board)
    enum class UsbOffer
    {
        None,    // no CC voltage: not a USB-C source, or the cable has no CC line
        Default, // 0.5 A (USB 2) or 0.9 A (USB 3)
        A1_5,
        A3_0,
    };
    static UsbOffer    UsbOfferFromCc(float cc1_volts, float cc2_volts);
    static const char* UsbOfferName(UsbOffer offer);
    // LED brightness cap for that source: 80% on every source. The Ws2812
    // driver applies its gamma (2.6) after the cap, so 80% is ~56% of full LED
    // current. Measured on board 1 (27 Oct 2026): ring pink-white, all pad LEDs
    // on, audio at 100% = 0.394 A for the whole board, under a USB 2 port's
    // 0.5 A. (The earlier 20% on default USB was only ~1.5% of LED current.)
    static float LedCapFor(UsbOffer offer);
    static constexpr float kLedCapUsbPort = 0.8f;
    static constexpr float kLedCapCharger = 0.8f;
    // CC lines settle in 5 x 10k x 100n = 5 ms: read them no earlier than this
    // after start-up
    static constexpr uint32_t kCcSettleMs = 10;

    // VDDA (= VREF+, the +3V3A rail) from VREFINT and its factory calibration,
    // one 16-bit conversion on ADC3. Blocking, about 1 ms. Returns 0 on failure.
    float MeasureVdda();

    // Status pad TP24 (PC7)
    void SetLed(bool state) { status_.Write(state); }

    // Board ID PD3/PD1/PD0 as read at Init; rev A = 0b110
    uint8_t BoardId() const { return board_id_; }
    bool    BoardIdOk() const { return board_id_ == integrated::pins::kBoardIdRevA; }

    // True when the 16 MHz crystal started at Init (false: running on the HSI)
    bool CrystalOk() const { return crystal_ok_; }
    // Milliseconds the crystal took to start (0 when it didn't)
    float CrystalStartMs() const { return crystal_start_ms_; }

    // True when Init(true) could run the CPU at 480 MHz (silicon revision V)
    bool Boosted() const { return boosted_; }
    // True when 480 MHz was asked for but VOS0 didn't engage (400 MHz instead)
    bool ClockFallback() const { return clock_fallback_; }

    // The board-level fault to show on PC7, Ok if none: board ID, crystal,
    // clock fallback, in that order
    core_board::Status BoardStatus() const;

    static constexpr uint32_t kXsmtDelayMs = 20;  // PCM5102A PLL: 16 LRCK to start, lock time not given
    static constexpr uint32_t kAmpDelayMs  = 600; // codec start step settled (14 Oct Daisy test)

    daisy::AudioHandle audio_handle;
    daisy::AdcHandle   adc;
    daisy::UsbHandle   usb_handle;
    daisy::System      system;

  private:
    void ConfigureAudio();

    daisy::SaiHandle sai_1_handle_;
    daisy::GPIO      status_, xsmt_, amp_en_, led_en_;
    float            callback_rate_    = 0.f;
    float            crystal_start_ms_ = 0.f;
    uint8_t          board_id_         = 0;
    bool             crystal_ok_       = false;
    bool             boosted_          = false;
    bool             clock_fallback_   = false;
};

} // namespace synthux
