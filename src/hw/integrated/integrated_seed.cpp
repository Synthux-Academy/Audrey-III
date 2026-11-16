// Audrey integrated board: see integrated_seed.h. Based on CoreSeed
// (src/hw/core/core_seed.cpp), which mirrors libDaisy's DaisySeed::Init and
// ConfigureAudio (Seed2 DFM branch) at commit dcd20e1.

#include "integrated_seed.h"

#include <cmath>

using namespace daisy;
using namespace synthux;
namespace pins = synthux::integrated::pins;

namespace
{
// The codec rails come after the MCU's: +3V3D (TPS62172, 50 us + 25 mV/us soft
// start) runs from VBOOST as soon as VBUS is there; +3V3_CODEC needs the boost
// running (VBOOST > ~6.3 V for U21 -> +5VA), then TPS7A2033 tSTR 0.75-1.15 ms
// (SBVS338H). A few ms in all. SAI pins stay in their reset state (analog,
// high-Z) until ConfigureAudio, counted from HAL_Init: about 5x margin.
constexpr uint32_t kCodecPowerUpMs = 25;

// HSE start-up: typically 2 ms (DS12110 tSU(HSE)); give it 200 ms
constexpr uint32_t kHseTimeoutMs = 200;
// CPU clock at reset: HSI 64 MHz, HSIDIV 1
constexpr uint32_t kResetClockHz = 64000000;

// Flags kept in DTCM outside .data/.bss: they survive a system reset and nothing
// clears them at start-up (a power cycle leaves a random value, 1 in 2^32 to
// match). volatile: each non-zero store is followed by a reset.
volatile uint32_t boost_failed __attribute__((section(".dtcmram_bss")));
volatile uint32_t rom_request __attribute__((section(".dtcmram_bss")));
constexpr uint32_t kBoostFailed = 0xB0057FA1u;
constexpr uint32_t kRomRequest  = 0xD0F0B007u;

// Asks the Audrey bootloader to stay (DaisyBootloader, audrey/boot_layout.h). Above
// the stack (core.lds) and survives a reset; nothing here clears it.
constexpr uint32_t kBootRequestAddr  = 0x2001FFF0u;
constexpr uint32_t kBootRequestMagic = 0xB007DF11u;

// SW1 bounce, before the reset once it's released
constexpr uint32_t kSw1ReleaseSettleMs = 20;

// ST ROM loader of the STM32H74x/75x (AN2606 Rev 69, Table 3)
constexpr uint32_t kRomLoaderBase = 0x1FF09800u;

// Audio-start state, shared with the audio interrupt
AudioHandle::AudioCallback user_cb      = nullptr;
volatile uint32_t          blocks       = 0;
volatile uint32_t          xsmt_at      = 0xFFFFFFFFu;
volatile uint32_t          amp_at       = 0xFFFFFFFFu;
volatile uint32_t          amp_on_block = 0;
volatile bool              amp_wanted   = true;
volatile bool              amp_on       = false;
volatile bool              xsmt_high    = false;
float                      block_rate   = 0.f;
GPIO                       xsmt_pin, amp_pin;

// Runs in the audio interrupt: the user's callback, then the block count that
// raises XSMT and AMP_EN only while the SAI clocks really run
void AudioTrampoline(AudioHandle::InputBuffer in, AudioHandle::OutputBuffer out, size_t size)
{
    user_cb(in, out, size);
    const uint32_t n = blocks + 1;
    blocks           = n;
    if(!xsmt_high && n >= xsmt_at)
    {
        xsmt_pin.Write(true);
        xsmt_high = true;
    }
    if(amp_wanted && !amp_on && xsmt_high && n >= amp_at)
    {
        amp_pin.Write(true);
        amp_on_block = n;
        amp_on       = true;
    }
}

// Starts the HSE (crystal) and waits for it, with a timeout counted in CPU
// cycles (no tick runs yet). Leaves it running when it starts, off when not.
bool StartHse(float* start_ms)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->LAR    = 0xC5ACCE55u; // Cortex-M7: unlock the DWT registers
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    const uint32_t limit = kResetClockHz / 1000u * kHseTimeoutMs;

    RCC->CR |= RCC_CR_HSEON;
    while(!(RCC->CR & RCC_CR_HSERDY))
    {
        if(DWT->CYCCNT > limit)
        {
            RCC->CR &= ~RCC_CR_HSEON;
            *start_ms = 0.f;
            return false;
        }
    }
    *start_ms = DWT->CYCCNT / (kResetClockHz / 1000.f);
    return true;
}

void ClockError()
{
    // Same as libDaisy's Error_Handler: nothing sensible is left to do
    while(1) {}
}

// libDaisy's System::ConfigureClocks (system.cpp, dcd20e1) with the HSI (64 MHz)
// as the PLL source instead of the 16 MHz HSE: each PLL's M divider x 4, so
// every PLL input, and every clock, is the same (PLL1 4 MHz, PLL2 16 MHz,
// PLL3 2.67 MHz). Only the accuracy differs: HSI 63.7-64.3 MHz at 30 C, plus
// up to +/-1% from -20 to 105 C (DS12110 Table 47).
void ConfigureClocksHsi(bool boost)
{
    RCC_OscInitTypeDef       osc  = {};
    RCC_ClkInitTypeDef       clk  = {};
    RCC_PeriphCLKInitTypeDef peri = {};

    HAL_PWREx_ConfigSupply(PWR_LDO_SUPPLY);

    uint32_t plln_val, flash_latency;
    if(boost)
    {
        __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE0);
        plln_val      = 240;
        flash_latency = FLASH_LATENCY_4;
    }
    else
    {
        __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
        plln_val      = 200;
        flash_latency = FLASH_LATENCY_2;
    }
    while(!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY)) {}

    __HAL_RCC_PLL_PLLSOURCE_CONFIG(RCC_PLLSOURCE_HSI);
    osc.OscillatorType      = RCC_OSCILLATORTYPE_HSI48 | RCC_OSCILLATORTYPE_HSI;
    osc.HSIState            = RCC_HSI_DIV1;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.HSI48State          = RCC_HSI48_ON;
    osc.PLL.PLLState        = RCC_PLL_ON;
    osc.PLL.PLLSource       = RCC_PLLSOURCE_HSI;
    osc.PLL.PLLM            = 4 * 4;
    osc.PLL.PLLN            = plln_val;
    osc.PLL.PLLP            = 2;
    osc.PLL.PLLQ            = 5;
    osc.PLL.PLLR            = 2;
    osc.PLL.PLLRGE          = RCC_PLL1VCIRANGE_2;
    osc.PLL.PLLVCOSEL       = RCC_PLL1VCOWIDE;
    osc.PLL.PLLFRACN        = 0;
    if(HAL_RCC_OscConfig(&osc) != HAL_OK)
        ClockError();

    clk.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1
                    | RCC_CLOCKTYPE_PCLK2 | RCC_CLOCKTYPE_D3PCLK1 | RCC_CLOCKTYPE_D1PCLK1;
    clk.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
    clk.SYSCLKDivider  = RCC_SYSCLK_DIV1;
    clk.AHBCLKDivider  = RCC_HCLK_DIV2;
    clk.APB3CLKDivider = RCC_APB3_DIV2;
    clk.APB1CLKDivider = RCC_APB1_DIV2;
    clk.APB2CLKDivider = RCC_APB2_DIV2;
    clk.APB4CLKDivider = RCC_APB4_DIV2;
    if(HAL_RCC_ClockConfig(&clk, flash_latency) != HAL_OK)
        ClockError();

    peri.PeriphClockSelection
        = RCC_PERIPHCLK_USART1 | RCC_PERIPHCLK_USART6 | RCC_PERIPHCLK_USART234578
          | RCC_PERIPHCLK_LPUART1 | RCC_PERIPHCLK_RNG | RCC_PERIPHCLK_SPI1
          | RCC_PERIPHCLK_SAI2 | RCC_PERIPHCLK_SAI1 | RCC_PERIPHCLK_SDMMC
          | RCC_PERIPHCLK_I2C2 | RCC_PERIPHCLK_ADC | RCC_PERIPHCLK_I2C1
          | RCC_PERIPHCLK_USB | RCC_PERIPHCLK_QSPI | RCC_PERIPHCLK_FMC;
    peri.PLL2.PLL2N                = 12;
    peri.PLL2.PLL2M                = 1 * 4;
    peri.PLL2.PLL2P                = 8;
    peri.PLL2.PLL2Q                = 2;
    peri.PLL2.PLL2R                = 1;
    peri.PLL2.PLL2FRACN            = 4096;
    peri.PLL2.PLL2RGE              = RCC_PLL2VCIRANGE_2;
    peri.PLL2.PLL2VCOSEL           = RCC_PLL2VCOWIDE;
    peri.PLL3.PLL3M                = 6 * 4;
    peri.PLL3.PLL3N                = 295;
    peri.PLL3.PLL3P                = 16;
    peri.PLL3.PLL3Q                = 4;
    peri.PLL3.PLL3R                = 32;
    peri.PLL3.PLL3RGE              = RCC_PLL3VCIRANGE_1;
    peri.PLL3.PLL3VCOSEL           = RCC_PLL3VCOWIDE;
    peri.PLL3.PLL3FRACN            = 0;
    peri.FmcClockSelection         = RCC_FMCCLKSOURCE_PLL2;
    peri.QspiClockSelection        = RCC_QSPICLKSOURCE_D1HCLK;
    peri.SdmmcClockSelection       = RCC_SDMMCCLKSOURCE_PLL2;
    peri.Sai1ClockSelection        = RCC_SAI1CLKSOURCE_PLL3;
    peri.Sai23ClockSelection       = RCC_SAI23CLKSOURCE_PLL3;
    peri.Spi123ClockSelection      = RCC_SPI123CLKSOURCE_PLL2;
    peri.Usart234578ClockSelection = RCC_USART234578CLKSOURCE_D2PCLK1;
    peri.Usart16ClockSelection     = RCC_USART16CLKSOURCE_D2PCLK2;
    peri.I2c123ClockSelection      = RCC_I2C123CLKSOURCE_D2PCLK1;
    peri.I2c4ClockSelection        = RCC_I2C4CLKSOURCE_PLL3;
    peri.UsbClockSelection         = RCC_USBCLKSOURCE_HSI48;
    peri.AdcClockSelection         = RCC_ADCCLKSOURCE_PLL3;
    if(HAL_RCCEx_PeriphCLKConfig(&peri) != HAL_OK)
        ClockError();

    HAL_PWREx_EnableUSBVoltageDetector();
}

// libDaisy's System::ConfigureMpu (private there): skip_clocks skips it too.
// D2 SRAM1 (DMA buffers) non-cacheable, SDRAM window, backup SRAM non-cacheable.
void ConfigureMpu()
{
    MPU_Region_InitTypeDef mpu;
    HAL_MPU_Disable();
    mpu.Enable           = MPU_REGION_ENABLE;
    mpu.BaseAddress      = 0x30000000;
    mpu.Size             = MPU_REGION_SIZE_32KB;
    mpu.AccessPermission = MPU_REGION_FULL_ACCESS;
    mpu.IsBufferable     = MPU_ACCESS_NOT_BUFFERABLE;
    mpu.IsCacheable      = MPU_ACCESS_NOT_CACHEABLE;
    mpu.IsShareable      = MPU_ACCESS_SHAREABLE;
    mpu.Number           = MPU_REGION_NUMBER0;
    mpu.TypeExtField     = MPU_TEX_LEVEL1;
    mpu.SubRegionDisable = 0x00;
    mpu.DisableExec      = MPU_INSTRUCTION_ACCESS_ENABLE;
    HAL_MPU_ConfigRegion(&mpu);

    mpu.IsCacheable  = MPU_ACCESS_CACHEABLE;
    mpu.IsBufferable = MPU_ACCESS_BUFFERABLE;
    mpu.IsShareable  = MPU_ACCESS_NOT_SHAREABLE;
    mpu.Number       = MPU_REGION_NUMBER1;
    mpu.TypeExtField = MPU_TEX_LEVEL0;
    mpu.Size         = MPU_REGION_SIZE_64MB;
    mpu.BaseAddress  = 0xC0000000;
    HAL_MPU_ConfigRegion(&mpu);

    mpu.IsCacheable  = MPU_ACCESS_NOT_CACHEABLE;
    mpu.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;
    mpu.IsShareable  = MPU_ACCESS_SHAREABLE;
    mpu.Number       = MPU_REGION_NUMBER2;
    mpu.TypeExtField = MPU_TEX_LEVEL1;
    mpu.Size         = MPU_REGION_SIZE_4KB;
    mpu.BaseAddress  = 0x38800000;
    HAL_MPU_ConfigRegion(&mpu);

    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
}

// Jump to ST's ROM loader, right after a reset (nothing set up yet), as ST's
// knowledge-base article "How to jump to system bootloader from application
// code" does: interrupts and SysTick off, NVIC cleared, then the loader's stack
// pointer and reset vector.
__attribute__((noreturn)) void JumpToRomLoader()
{
    __disable_irq();
    SysTick->CTRL = 0;
    SysTick->LOAD = 0;
    SysTick->VAL  = 0;
    for(uint32_t i = 0; i < 8; i++)
    {
        NVIC->ICER[i] = 0xFFFFFFFFu;
        NVIC->ICPR[i] = 0xFFFFFFFFu;
    }
    const uint32_t* rom = reinterpret_cast<const uint32_t*>(kRomLoaderBase);
    SCB->VTOR           = kRomLoaderBase;
    __DSB();
    __ISB();
    __enable_irq();
    __asm volatile("msr msp, %0 \n bx %1 \n" : : "r"(rom[0]), "r"(rom[1]));
    for(;;) {}
}
} // namespace

void IntegratedSeed::Init(bool boost)
{
    // 0. Update mode asked for by the last run without SW1 held: the ROM loader
    // now, from a clean reset (see EnterUpdateMode)
    if(rom_request == kRomRequest)
    {
        rom_request = 0;
        JumpToRomLoader();
    }
    rom_request = 0;

    // 1. Outputs quiet from the start. XSMT has a pull-up (R163), so drive it low
    // before the DAC gets any clock; AMP_EN and LED_EN are already held low by
    // R131/R125, drive them low too.
    xsmt_pin.Init(pins::kDacXsmt, GPIO::Mode::OUTPUT);
    xsmt_pin.Write(false);
    amp_pin.Init(pins::kAmpEn, GPIO::Mode::OUTPUT);
    amp_pin.Write(false);
    led_en_.Init(pins::kLedEn, GPIO::Mode::OUTPUT);
    led_en_.Write(false);

    // 2. VOS0 (480 MHz) needs the SYSCFG clock for libDaisy's ODEN write
    // (CoreSeed::Init, GF-r1 M1). 480 MHz only on silicon revision V.
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    clock_fallback_ = boost_failed == kBoostFailed;
    boost_failed    = 0;
    boosted_        = boost && HAL_GetREVID() >= 0x2003 && !clock_fallback_;

    // 3. Crystal check before the clock set-up: libDaisy would stop in
    // Error_Handler if the HSE never starts. On a failure, set up the clocks and
    // the MPU here from the HSI, and tell libDaisy to skip both.
    System::Config syscfg;
    boosted_ ? syscfg.Boost() : syscfg.Defaults();
    crystal_ok_ = StartHse(&crystal_start_ms_);
    if(!crystal_ok_)
    {
        HAL_Init(); // tick for the HAL clock functions' timeouts
        ConfigureClocksHsi(boosted_);
        ConfigureMpu();
        syscfg.skip_clocks = true;
    }
    system.Init(syscfg);

    // 4. 480 MHz only if VOS0 really engaged; otherwise restart once at 400 MHz
    if(boosted_ && (core_board::Vos() != 0 || !(PWR->D3CR & PWR_D3CR_VOSRDY)))
    {
        xsmt_pin.Write(false); // still low: nothing has started
        amp_pin.Write(false);
        boost_failed = kBoostFailed;
        NVIC_SystemReset();
    }

    // OTG FS on the internal PHY stalls in Sleep (rest's __WFI) unless the ULPI clock is off in Sleep
    __HAL_RCC_USB2_OTG_FS_ULPI_CLK_SLEEP_DISABLE();
    __HAL_RCC_USB2_OTG_FS_CLK_SLEEP_ENABLE(); // the reset default: OTG FS keeps its clock in Sleep

    // 5. The 1 ms tick above the audio. libDaisy puts every DMA stream at
    // priority 0 and SysTick at 0x0E, so when two ticks fell due inside one audio
    // callback (~1.3 ms at 128 samples) one was lost: System::GetNow ran 12.5 %
    // slow (pilot board 1, 26 Oct). SAI1's two streams go to 1, SysTick to 0.
    // USB, UART, I2C and the other DMA streams stay at 0 and may now preempt
    // the callback briefly.
    HAL_NVIC_SetPriority(DMA1_Stream0_IRQn, 1, 0); // SAI1 block A, transmit
    HAL_NVIC_SetPriority(DMA1_Stream1_IRQn, 1, 0); // SAI1 block B, receive: runs the callback
    HAL_NVIC_SetPriority(SysTick_IRQn, 0, 0);
    uwTickPrio = 0; // HAL_InitTick re-applies this after a clock change

    status_.Init(pins::kStatus, GPIO::Mode::OUTPUT);

    // 6. Board ID: inputs with pull-up, read once (PD0 is tied to GND through R11)
    GPIO id0, id1, id2;
    id0.Init(pins::kBoardId0, GPIO::Mode::INPUT, GPIO::Pull::PULLUP);
    id1.Init(pins::kBoardId1, GPIO::Mode::INPUT, GPIO::Pull::PULLUP);
    id2.Init(pins::kBoardId2, GPIO::Mode::INPUT, GPIO::Pull::PULLUP);
    System::DelayUs(50);
    board_id_ = (id2.Read() << 2) | (id1.Read() << 1) | id0.Read();

    // 7. Codec rails, then SAI1
    while(System::GetNow() < kCodecPowerUpMs) {}
    ConfigureAudio();
    callback_rate_ = AudioSampleRate() / AudioBlockSize();
}

void IntegratedSeed::StartAudio(AudioHandle::AudioCallback cb)
{
    user_cb    = cb;
    block_rate = callback_rate_;
    // XSMT kXsmtDelayMs after the first block, the amp kAmpDelayMs after it.
    // One block more on each, for the time before the first callback.
    xsmt_at = 1 + static_cast<uint32_t>(ceilf(kXsmtDelayMs * block_rate / 1000.f));
    amp_at  = 1 + static_cast<uint32_t>(ceilf(kAmpDelayMs * block_rate / 1000.f));
    blocks  = 0;
    audio_handle.Start(AudioTrampoline);
}

void IntegratedSeed::ChangeAudioCallback(AudioHandle::AudioCallback cb)
{
    user_cb = cb;
}

void IntegratedSeed::StopAudio()
{
    MuteOutputs();
    audio_handle.Stop();
}

void IntegratedSeed::SetAudioSampleRate(SaiHandle::Config::SampleRate samplerate)
{
    audio_handle.SetSampleRate(samplerate);
    callback_rate_ = AudioSampleRate() / AudioBlockSize();
}

void IntegratedSeed::SetAudioBlockSize(size_t blocksize)
{
    audio_handle.SetBlockSize(blocksize);
    callback_rate_ = AudioSampleRate() / AudioBlockSize();
}

uint32_t IntegratedSeed::AudioBlocks() const
{
    return blocks;
}

void IntegratedSeed::SetAmp(bool on)
{
    if(on)
    {
        amp_wanted = true; // the audio interrupt raises it once allowed
        return;
    }
    // Wanted first, so the interrupt can't raise it again after the write
    amp_wanted = false;
    __DMB();
    amp_pin.Write(false);
    amp_on = false;
}

bool IntegratedSeed::AmpOn() const
{
    return amp_on;
}

uint32_t IntegratedSeed::AmpOnMs() const
{
    if(!amp_on || block_rate <= 0.f)
        return 0;
    return static_cast<uint32_t>((blocks - amp_on_block) * 1000.f / block_rate);
}

bool IntegratedSeed::XsmtHigh() const
{
    return xsmt_high;
}

void IntegratedSeed::MuteOutputs()
{
    SetAmp(false);
    xsmt_at = 0xFFFFFFFFu; // the interrupt mustn't raise XSMT again
    __DMB();
    xsmt_pin.Write(false);
    xsmt_high = false;
    // PCM5102A soft mute: 104 samples ramp, hard mute after 150 samples + 0.2 ms
    // (SLAS859C 9.3.3 and 11.3): 3.3 ms at 48 kHz
    System::Delay(5);
}

void IntegratedSeed::SetDacSoftMute(bool mute)
{
    if(mute)
    {
        xsmt_at = 0xFFFFFFFFu; // the interrupt mustn't raise XSMT again
        __DMB();
        xsmt_pin.Write(false);
        xsmt_high = false;
        return;
    }
    xsmt_pin.Write(true);
    xsmt_high = true;
}

void IntegratedSeed::EnterUpdateMode()
{
    MuteOutputs();
    SetLedPower(false);
    System::Delay(2);

    GPIO sw1;
    sw1.Init(pins::kSw1, GPIO::Mode::INPUT); // R53 pull-up on the board
    const bool sw1_held = !sw1.Read();
    if(!sw1_held)
        rom_request = kRomRequest; // the next start jumps to the ROM loader
    __DSB();
    // libDaisy's ResetToBootloader(STM) without its PG3 write (port G isn't bonded
    // on LQFP-100): with SW1 held, Q1 holds BOOT0 high through this reset
    RCC->CIER = 0x00000000;
    NVIC_SystemReset();
}

void IntegratedSeed::EnterBootloader()
{
    MuteOutputs();
    SetLedPower(false);

    GPIO sw1;
    sw1.Init(pins::kSw1, GPIO::Mode::INPUT); // R53 pull-up on the board
    while(!sw1.Read()) {}
    System::Delay(kSw1ReleaseSettleMs);

    *reinterpret_cast<volatile uint32_t*>(kBootRequestAddr) = kBootRequestMagic;
    __DSB();
    RCC->CIER = 0x00000000;
    NVIC_SystemReset();
}

void IntegratedSeed::SetLedPower(bool on)
{
    led_en_.Write(on);
}

IntegratedSeed::UsbOffer IntegratedSeed::UsbOfferFromCc(float cc1, float cc2)
{
    // USB Type-C sink voltage on CC (5.1k Rd): default USB 0.25-0.61 V,
    // 1.5 A 0.70-1.16 V, 3 A 1.31-2.04 V. Only one CC line is driven.
    const float v = cc1 > cc2 ? cc1 : cc2;
    return v < 0.2f ? UsbOffer::None
           : v < 0.66f ? UsbOffer::Default
           : v < 1.23f ? UsbOffer::A1_5
                       : UsbOffer::A3_0;
}

const char* IntegratedSeed::UsbOfferName(UsbOffer offer)
{
    switch(offer)
    {
        case UsbOffer::None: return "nothing on CC (not a USB-C source?)";
        case UsbOffer::Default: return "default USB: 0.5 A (USB 2) or 0.9 A (USB 3)";
        case UsbOffer::A1_5: return "1.5 A";
        case UsbOffer::A3_0: return "3 A";
    }
    return "?";
}

float IntegratedSeed::LedCapFor(UsbOffer offer)
{
    return offer == UsbOffer::A1_5 || offer == UsbOffer::A3_0 ? kLedCapCharger : kLedCapUsbPort;
}

float IntegratedSeed::MeasureVdda()
{
    // ADC3 (VREFINT is an ADC3-only channel, HAL ADC_CHANNEL_VREFINT). libDaisy
    // runs ADC1 with its own common block (ADC12); its MSP callbacks act on
    // ADC1 only. Kernel clock: PLL3R (24.6 MHz) / 4.
    __HAL_RCC_ADC3_CLK_ENABLE();
    ADC_HandleTypeDef h            = {};
    h.Instance                     = ADC3;
    h.Init.ClockPrescaler          = ADC_CLOCK_ASYNC_DIV4;
    h.Init.Resolution              = ADC_RESOLUTION_16B;
    h.Init.ScanConvMode            = ADC_SCAN_DISABLE;
    h.Init.EOCSelection            = ADC_EOC_SINGLE_CONV;
    h.Init.LowPowerAutoWait        = DISABLE;
    h.Init.ContinuousConvMode      = DISABLE;
    h.Init.NbrOfConversion         = 1;
    h.Init.DiscontinuousConvMode   = DISABLE;
    h.Init.ExternalTrigConv        = ADC_SOFTWARE_START;
    h.Init.ExternalTrigConvEdge    = ADC_EXTERNALTRIGCONVEDGE_NONE;
    h.Init.ConversionDataManagement = ADC_CONVERSIONDATA_DR;
    h.Init.Overrun                 = ADC_OVR_DATA_OVERWRITTEN;
    h.Init.LeftBitShift            = ADC_LEFTBITSHIFT_NONE;
    h.Init.OversamplingMode        = DISABLE;
    if(HAL_ADC_Init(&h) != HAL_OK)
        return 0.f;
    if(HAL_ADCEx_Calibration_Start(&h, ADC_CALIB_OFFSET_LINEARITY, ADC_SINGLE_ENDED) != HAL_OK)
        return 0.f;

    // VREFINT needs at least 4.3 us of sampling (DS12110 Table 28): 810.5 cycles
    // at 6.1 MHz = 132 us
    ADC_ChannelConfTypeDef ch = {};
    ch.Channel                = ADC_CHANNEL_VREFINT;
    ch.Rank                   = ADC_REGULAR_RANK_1;
    ch.SamplingTime           = ADC_SAMPLETIME_810CYCLES_5;
    ch.SingleDiff             = ADC_SINGLE_ENDED;
    ch.OffsetNumber           = ADC_OFFSET_NONE;
    if(HAL_ADC_ConfigChannel(&h, &ch) != HAL_OK)
        return 0.f;
    System::Delay(1); // VREFINT buffer start-up after VREFEN

    uint32_t sum = 0;
    constexpr int kSamples = 8;
    for(int i = 0; i < kSamples; i++)
    {
        if(HAL_ADC_Start(&h) != HAL_OK || HAL_ADC_PollForConversion(&h, 10) != HAL_OK)
            return 0.f;
        sum += HAL_ADC_GetValue(&h);
    }
    HAL_ADC_Stop(&h);
    const uint32_t avg = sum / kSamples;
    if(avg == 0)
        return 0.f;
    // VREFINT_CAL: raw 16-bit reading at VDDA = 3.3 V, 30 C (DS12110 Table 29, 0x1FF1E860)
    return __LL_ADC_CALC_VREFANALOG_VOLTAGE(avg, LL_ADC_RESOLUTION_16B) / 1000.f;
}

core_board::Status IntegratedSeed::BoardStatus() const
{
    if(!BoardIdOk())
        return core_board::Status::BoardStraps;
    if(!crystal_ok_)
        return core_board::Status::CrystalFailed;
    if(clock_fallback_)
        return core_board::Status::ClockFallback;
    return core_board::Status::Ok;
}

// SAI1 as on a Seed2 DFM (CoreSeed::ConfigureAudio): block A master TX to the
// PCM5102A, block B synchronous RX from the PCM1808, 24-bit MSB-justified
// (= left-justified, both codecs' FMT strap), 48 kHz, MCLK 256 fS for the PCM1808
void IntegratedSeed::ConfigureAudio()
{
    SaiHandle::Config sai_config;
    sai_config.periph          = SaiHandle::Config::Peripheral::SAI_1;
    sai_config.sr              = SaiHandle::Config::SampleRate::SAI_48KHZ;
    sai_config.bit_depth       = SaiHandle::Config::BitDepth::SAI_24BIT;
    sai_config.a_sync          = SaiHandle::Config::Sync::MASTER;
    sai_config.b_sync          = SaiHandle::Config::Sync::SLAVE;
    sai_config.pin_config.fs   = pins::kSaiFs;
    sai_config.pin_config.mclk = pins::kSaiMclk;
    sai_config.pin_config.sck  = pins::kSaiSck;
    sai_config.a_dir           = SaiHandle::Config::Direction::TRANSMIT;
    sai_config.pin_config.sa   = pins::kSaiSdA;
    sai_config.b_dir           = SaiHandle::Config::Direction::RECEIVE;
    sai_config.pin_config.sb   = pins::kSaiSdB;
    sai_1_handle_.Init(sai_config);

    AudioHandle::Config audio_config;
    audio_config.blocksize  = 48;
    audio_config.samplerate = SaiHandle::Config::SampleRate::SAI_48KHZ;
    audio_config.postgain   = 1.f;
    audio_handle.Init(audio_config, sai_1_handle_);
}
