// Audrey Core module (make BOARD=core): see core_board.h.

#include "core_board.h"

#include <errno.h>
#include "daisy_seed.h"
#include "usbd_def.h"

extern "C"
{
    // Linker symbols (core.lds)
    extern uint32_t _sitcm_text, _eitcm_text, _siitcm_text; // ITCM code: run and load addresses
    extern uint32_t _core_heap_start, _core_heap_end;       // DTCM heap
    extern uint32_t _core_stack_bottom, _estack;            // DTCM stack

    // libDaisy's USB device on the internal full-speed port (usbd_conf.c, usb.cpp)
    extern PCD_HandleTypeDef  hpcd_USB_OTG_FS;
    extern USBD_HandleTypeDef hUsbDeviceFS;
}

namespace
{
constexpr uint32_t kStackPaint = 0xC0DEC0DEu;

// Runs before C++ constructors and main (.preinit_array), after the startup
// code has copied .data, cleared .bss and run SystemInit. (The check for a jump
// from ST's ROM loader is in startup_core.c, before any of that.)
void CorePreinit()
{
    // 1. Copy the audio-path code into ITCM (zero wait states, core.lds)
    const uint32_t* src = &_siitcm_text;
    for(uint32_t* dst = &_sitcm_text; dst < &_eitcm_text;)
        *dst++ = *src++;
    __DSB();
    __ISB();

    // 2. Paint the free stack so StackPeak() can measure the deepest use
    uint32_t* sp = reinterpret_cast<uint32_t*>(__get_MSP());
    for(uint32_t* p = &_core_stack_bottom; p < sp - 16; p++)
        *p = kStackPaint;
}

__attribute__((section(".preinit_array"), used)) void (*core_preinit)(void) = CorePreinit;

char*    heap_brk  = nullptr;
bool     crs_synced = false;
uint32_t crs_last_poll  = 0;
uint32_t crs_last_event = 0;
} // namespace

// Heap for new/malloc (std::function and the like, at start-up). A fixed
// region in DTCM with a limit check: newlib's default _sbrk has none.
extern "C" void* _sbrk(ptrdiff_t incr)
{
    if(heap_brk == nullptr)
        heap_brk = reinterpret_cast<char*>(&_core_heap_start);
    char* prev = heap_brk;
    if(heap_brk + incr > reinterpret_cast<char*>(&_core_heap_end))
    {
        errno = ENOMEM;
        return reinterpret_cast<void*>(-1);
    }
    heap_brk += incr;
    return prev;
}

namespace synthux {
namespace core_board {

void UsbInternalNoVbus()
{
    // What HAL USB_DevInit() does when vbus_sensing_enable = DISABLE:
    // VBUS detection off, B-session valid forced (RM0433 OTG_GCCFG, OTG_GOTGCTL)
    __disable_irq();
    hpcd_USB_OTG_FS.Init.vbus_sensing_enable = DISABLE;
    USB_OTG_FS->GCCFG &= ~USB_OTG_GCCFG_VBDEN;
    USB_OTG_FS->GOTGCTL |= USB_OTG_GOTGCTL_BVALOEN | USB_OTG_GOTGCTL_BVALOVAL;
    USB_OTG_FS->GINTMSK &= ~(USB_OTG_GINTMSK_SRQIM | USB_OTG_GINTMSK_OTGINT);
    __enable_irq();

    // PA9 (OTG_FS_VBUS) isn't connected on the module: pull it down rather
    // than leave libDaisy's floating input
    GPIO_InitTypeDef g = {};
    g.Pin              = GPIO_PIN_9;
    g.Mode             = GPIO_MODE_INPUT;
    g.Pull             = GPIO_PULLDOWN;
    HAL_GPIO_Init(GPIOA, &g);

    EnableCrs();
}

// HSI48 (USB clock) is 47.5-48.5 MHz untrimmed (DS12110 Table 143), outside
// USB full speed's +/-0.25 %. The ROM loader trims it from USB SOF with the
// CRS (AN2606 Table 123); so does the app.
void EnableCrs()
{
    __HAL_RCC_CRS_CLK_ENABLE();
    RCC_CRSInitTypeDef crs    = {};
    crs.Prescaler             = RCC_CRS_SYNC_DIV1;
    crs.Source                = RCC_CRS_SYNC_SOURCE_USB2; // OTG_FS (USB2) SOF, 1 kHz
    crs.Polarity              = RCC_CRS_SYNC_POLARITY_RISING;
    crs.ReloadValue           = __HAL_RCC_CRS_RELOADVALUE_CALCULATE(48000000U, 1000U);
    crs.ErrorLimitValue       = RCC_CRS_ERRORLIMIT_DEFAULT;
    crs.HSI48CalibrationValue = RCC_CRS_HSI48CALIBRATION_DEFAULT;
    HAL_RCCEx_CRSConfig(&crs);
    crs_synced     = false;
    crs_last_event = HAL_GetTick();
}

// SYNCSRC encoding: the HAL (stm32h7xx_hal_rcc_ex.h) has 00 = SYNC pin,
// 01 = LSE, 10 = USB1 (OTG_HS) SOF, 11 = USB2 (OTG_FS) SOF. RM0433 Rev 8
// (CRS_CFGR, p. 512) lists 00 = USB2 SOF and 11 = reserved. Either way a wrong
// choice only means no trimming, so if no SYNC event arrives for 3 s while
// USB is configured, try the other one.
bool CrsPoll(uint32_t now_ms)
{
    if(now_ms - crs_last_poll < 500)
        return crs_synced;
    crs_last_poll = now_ms;

    const uint32_t isr = CRS->ISR;
    if(isr & (CRS_ISR_SYNCOKF | CRS_ISR_SYNCWARNF))
    {
        crs_synced     = true;
        crs_last_event = now_ms;
    }
    else if(now_ms - crs_last_event > 3000)
    {
        crs_synced = false;
        if(hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED)
        {
            const uint32_t src  = (CRS->CFGR & CRS_CFGR_SYNCSRC) >> CRS_CFGR_SYNCSRC_Pos;
            const uint32_t next = src == 3u ? 0u : 3u;
            CRS->CR &= ~CRS_CR_CEN; // CFGR is writable only with the counter off
            CRS->CFGR = (CRS->CFGR & ~CRS_CFGR_SYNCSRC) | (next << CRS_CFGR_SYNCSRC_Pos);
            CRS->CR |= CRS_CR_CEN;
        }
        crs_last_event = now_ms;
    }
    CRS->ICR = CRS_ICR_SYNCOKC | CRS_ICR_SYNCWARNC | CRS_ICR_ERRC | CRS_ICR_ESYNCC;
    return crs_synced;
}

int Vos()
{
    // PWR_D3CR.VOS: 01 scale 3, 10 scale 2, 11 scale 1; scale 1 + SYSCFG_PWRCR.ODEN = VOS0
    const uint32_t v = (PWR->D3CR & PWR_D3CR_VOS) >> PWR_D3CR_VOS_Pos;
    const int      scale = v == 3u ? 1 : v == 2u ? 2 : 3;
    return scale == 1 && Oden() ? 0 : scale;
}

bool Oden()
{
    return (SYSCFG->PWRCR & SYSCFG_PWRCR_ODEN) != 0;
}

bool CrsSynced()
{
    return crs_synced;
}

uint32_t CrsSyncSource()
{
    return (CRS->CFGR & CRS_CFGR_SYNCSRC) >> CRS_CFGR_SYNCSRC_Pos;
}

void LedService(uint32_t now_ms, Status status, void (*set_led)(bool))
{
    static int last = -1;
    bool       on;
    if(status == Status::Ok)
    {
        on = (now_ms % 1000u) < 60u;
    }
    else
    {
        const uint32_t n = static_cast<uint32_t>(status);
        const uint32_t t = now_ms % (n * 300u + 1200u);
        on               = t < n * 300u && (t % 300u) < 150u;
    }
    if(static_cast<int>(on) != last)
    {
        set_led(on);
        last = on;
    }
}

size_t StackSize()
{
    return reinterpret_cast<uintptr_t>(&_estack) - reinterpret_cast<uintptr_t>(&_core_stack_bottom);
}

size_t StackPeak()
{
    const uint32_t* p   = &_core_stack_bottom;
    const uint32_t* top = &_estack;
    while(p < top && *p == kStackPaint)
        p++;
    return reinterpret_cast<uintptr_t>(top) - reinterpret_cast<uintptr_t>(p);
}

size_t HeapSize()
{
    return reinterpret_cast<uintptr_t>(&_core_heap_end) - reinterpret_cast<uintptr_t>(&_core_heap_start);
}

size_t HeapUsed()
{
    return heap_brk ? heap_brk - reinterpret_cast<char*>(&_core_heap_start) : 0;
}

} // namespace core_board
} // namespace synthux
