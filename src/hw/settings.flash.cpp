#include "settings.flash.h"

#include <cstring>
#include <stm32h7xx_hal.h>

using namespace synthux::audrey;

// x32 parallelism, valid over the board's whole 3.3 V supply range (as the bootloader)
static constexpr uint32_t kPsize = FLASH_CR_PSIZE_1;

// Guarded loads //////////////////////////////////////////////////////

static volatile bool guard_active = false;
static volatile bool guard_faulted = false;

// startup_core.c: outputs off, then libDaisy's HardFault_Handler
extern "C" void Integrated_FaultHandler();

/*
Bus fault while guard_active: a load from bank 2 hit an uncorrectable ECC error (RM0433,
"Error correction code"). Mark it, clear the fault and the flash ECC flags, and resume
after the faulting instruction (2 or 4 bytes, from its first halfword). Anything else
goes on to the board's fault handler. (Bus faults reach this vector only while enabled,
which is only around the guarded loads; otherwise they escalate to HardFault.)
*/
extern "C" void settings_flash_bus_fault(uint32_t* frame)
{
    if (guard_active && (SCB->CFSR & SCB_CFSR_PRECISERR_Msk)) {
        guard_faulted = true;
        const auto pc = frame[6];
        const auto op = *reinterpret_cast<const uint16_t*>(pc);
        frame[6] = pc + ((op & 0xF800) >= 0xE800 ? 4 : 2);
        SCB->CFSR = SCB_CFSR_BUSFAULTSR_Msk; // write 1 to clear
        FLASH->CCR2 = FLASH_CCR_CLR_DBECCERR | FLASH_CCR_CLR_SNECCERR;
        return;
    }
    Integrated_FaultHandler();
}

extern "C" __attribute__((naked)) void BusFault_Handler()
{
    asm volatile(
        "tst lr, #4      \n"
        "ite eq          \n"
        "mrseq r0, msp   \n"
        "mrsne r0, psp   \n"
        "b settings_flash_bus_fault \n");
}

static void invalidate(uint32_t addr, size_t size)
{
    const auto start = addr & ~31u;
    SCB_InvalidateDCache_by_Addr(reinterpret_cast<uint32_t*>(start), static_cast<int32_t>(addr + size - start));
}

bool SettingsFlash::read(uint32_t offset, void* out, size_t size)
{
    const auto addr = kBase + offset;
    invalidate(addr, size);

    // Bus faults are escalated to HardFault unless enabled; enabled only around the loads
    guard_faulted = false;
    guard_active = true;
    SCB->SHCSR |= SCB_SHCSR_BUSFAULTENA_Msk;
    __DSB();
    __ISB();
    auto* dst = static_cast<uint8_t*>(out);
    for (size_t i = 0; i < size && !guard_faulted; i += 4) {
        const uint32_t word = *reinterpret_cast<volatile const uint32_t*>(addr + i);
        std::memcpy(&dst[i], &word, std::min<size_t>(4, size - i));
    }
    __DSB();
    SCB->SHCSR &= ~SCB_SHCSR_BUSFAULTENA_Msk;
    guard_active = false;

    if (guard_faulted) invalidate(addr, size); // don't keep a half-filled line
    return !guard_faulted;
}

// Program and erase //////////////////////////////////////////////////

static void unlock()
{
    if (FLASH->CR2 & FLASH_CR_LOCK) {
        FLASH->KEYR2 = 0x45670123u;
        FLASH->KEYR2 = 0xCDEF89ABu;
    }
}

static bool busy()
{
    return (FLASH->SR2 & (FLASH_SR_QW | FLASH_SR_BSY)) != 0;
}

// Program and erase errors; the ECC flags belong to reads
static constexpr uint32_t kWriteErrors = FLASH_SR_WRPERR | FLASH_SR_PGSERR | FLASH_SR_STRBERR
                                       | FLASH_SR_INCERR | FLASH_SR_OPERR;

static bool has_errors()
{
    return (FLASH->SR2 & kWriteErrors) != 0;
}

static void clear_flags()
{
    FLASH->CCR2 = (FLASH_FLAG_ALL_ERRORS_BANK2 | FLASH_FLAG_EOP_BANK2) & 0x7FFFFFFF;
}

bool SettingsFlash::program(uint32_t offset, const void* data, size_t size)
{
    if (offset % kWordSize || size % kWordSize || offset + size > kNumSectors * kSectorSize) return false;
    if (_erasing || busy()) return false;

    const auto addr = kBase + offset;
    const auto* src = static_cast<const uint8_t*>(data);
    unlock();
    clear_flags();
    FLASH->CR2 = (FLASH->CR2 & ~FLASH_CR_PSIZE) | FLASH_CR_PG | kPsize;
    bool ok = true;
    for (size_t off = 0; ok && off < size; off += kWordSize) {
        auto* dst = reinterpret_cast<volatile uint32_t*>(addr + off);
        for (size_t w = 0; w < kWordSize / 4; w++) {
            uint32_t value;
            std::memcpy(&value, &src[off + w * 4], 4);
            dst[w] = value;
        }
        __DSB();
        while (busy()) {}
        ok = !has_errors();
    }
    FLASH->CR2 &= ~FLASH_CR_PG;
    clear_flags();
    invalidate(addr, size);
    return ok;
}

void SettingsFlash::start_erase(uint8_t sector)
{
    if (sector >= kNumSectors || _erasing) return;
    unlock();
    clear_flags();
    FLASH->CR2 = (FLASH->CR2 & ~(FLASH_CR_PSIZE | FLASH_CR_SNB))
               | FLASH_CR_SER | kPsize | (static_cast<uint32_t>(sector) << FLASH_CR_SNB_Pos);
    FLASH->CR2 |= FLASH_CR_START;
    _erasing = true;
    _erase_ok = false;
}

bool SettingsFlash::is_erasing()
{
    if (!_erasing) return false;
    if (busy()) return true;
    _erase_ok = !has_errors();
    clear_flags();
    FLASH->CR2 &= ~(FLASH_CR_SER | FLASH_CR_SNB);
    _erasing = false;
    invalidate(kBase, kNumSectors * kSectorSize);
    return false;
}
