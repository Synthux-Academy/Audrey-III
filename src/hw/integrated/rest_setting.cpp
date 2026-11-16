// Auto-sleep setting in flash bank 2, by register: libdaisy.a is built for
// STM32H750, whose HAL flash calls reject addresses above its 128 KB. The same
// approach as DaisyBootloader audrey/dfu_flash.cpp, on bank 2's registers (KEYR2,
// CR2, SR2, CCR2). The app and the bootloader live in bank 1, so erasing and
// programming bank 2 doesn't stall code fetches.

#include "rest_setting.h"

#include <cstring>

#include "daisy_seed.h"
#include "rest_logic.h"

namespace synthux {
namespace rest {
namespace {

// Bank 2, sector 0. Not reached by the bootloader's DFU region (bank 1 only),
// nor by ST's ROM DFU or OpenOCD unless asked to erase it, so the setting
// survives firmware updates.
constexpr uint32_t kSectorBase  = 0x08100000u;
constexpr uint32_t kSectorSize  = 0x20000u;
constexpr uint32_t kSectorIndex = 0; // SNB within bank 2
constexpr size_t   kRecords     = kSectorSize / kRecordBytes;

// Shared with the bootloader (audrey/boot_layout.h): above _estack (core.lds)
constexpr uint32_t kTapFlagAddr  = 0x2001FFF4u;
constexpr uint32_t kTapFlagMagic = 0x7A9F11B5u;

void Unlock()
{
    if(FLASH->CR2 & FLASH_CR_LOCK)
    {
        FLASH->KEYR2 = 0x45670123u;
        FLASH->KEYR2 = 0xCDEF89ABu;
    }
}
void Lock()
{
    FLASH->CR2 |= FLASH_CR_LOCK;
}
bool Busy()
{
    return (FLASH->SR2 & (FLASH_SR_QW | FLASH_SR_BSY)) != 0;
}
uint32_t Errors()
{
    return FLASH->SR2 & (FLASH_FLAG_ALL_ERRORS_BANK2 & 0x7FFFFFFFu);
}
void ClearFlags()
{
    FLASH->CCR2 = (FLASH_FLAG_ALL_ERRORS_BANK2 | FLASH_FLAG_EOP_BANK2) & 0x7FFFFFFFu;
}

// The D-cache may hold the sector's old contents
void InvalidateCache(uint32_t addr, uint32_t len)
{
    SCB_InvalidateDCache_by_Addr(reinterpret_cast<void*>(addr & ~31u),
                                 static_cast<int32_t>(len + (addr & 31u)));
}

// Reads one flash word. A word whose programming was cut short (power lost) can
// fail its ECC check, and a double error would be a bus fault: with FAULTMASK set
// and BFHFNMIGN the read returns without one, and SR2 tells.
bool ReadWord(size_t index, uint8_t* out)
{
    const uint32_t addr = kSectorBase + index * kRecordBytes;
    FLASH->CCR2         = FLASH_CCR_CLR_DBECCERR | FLASH_CCR_CLR_SNECCERR;
    const uint32_t ccr  = SCB->CCR;
    __set_FAULTMASK(1);
    SCB->CCR = ccr | SCB_CCR_BFHFNMIGN_Msk;
    __DSB();
    __ISB();
    const volatile uint32_t* src = reinterpret_cast<const volatile uint32_t*>(addr);
    for(size_t w = 0; w < kRecordBytes / 4; w++)
    {
        const uint32_t v = src[w];
        std::memcpy(out + w * 4, &v, 4);
    }
    __DSB();
    SCB->CCR = ccr;
    __DSB();
    __ISB();
    __set_FAULTMASK(0);
    const bool bad = (FLASH->SR2 & FLASH_SR_DBECCERR) != 0;
    FLASH->CCR2    = FLASH_CCR_CLR_DBECCERR | FLASH_CCR_CLR_SNECCERR;
    return !bad;
}

ScanResult Scan()
{
    InvalidateCache(kSectorBase, kSectorSize);
    return ScanRecords(kRecords, ReadWord);
}

bool EraseSector()
{
    Unlock();
    while(Busy()) {}
    ClearFlags();
    FLASH->CR2 &= ~(FLASH_CR_PSIZE | FLASH_CR_SNB | FLASH_CR_PG);
    // x32 parallelism, valid across the board's 3.3 V range
    FLASH->CR2 |= FLASH_CR_SER | FLASH_CR_PSIZE_1 | (kSectorIndex << FLASH_CR_SNB_Pos);
    FLASH->CR2 |= FLASH_CR_START;
    __DSB();
    while(Busy()) {}
    const bool ok = Errors() == 0;
    FLASH->CR2 &= ~(FLASH_CR_SER | FLASH_CR_SNB);
    ClearFlags();
    Lock();
    InvalidateCache(kSectorBase, kSectorSize);
    return ok;
}

bool ProgramWord(size_t index, const uint8_t* data)
{
    const uint32_t addr = kSectorBase + index * kRecordBytes;
    Unlock();
    while(Busy()) {}
    ClearFlags();
    FLASH->CR2 &= ~FLASH_CR_PSIZE;
    FLASH->CR2 |= FLASH_CR_PG | FLASH_CR_PSIZE_1;
    volatile uint32_t* dst = reinterpret_cast<volatile uint32_t*>(addr);
    for(size_t w = 0; w < kRecordBytes / 4; w++)
    {
        uint32_t v;
        std::memcpy(&v, data + w * 4, 4);
        dst[w] = v;
    }
    __DSB();
    while(Busy()) {}
    const bool ok = Errors() == 0;
    FLASH->CR2 &= ~FLASH_CR_PG;
    ClearFlags();
    Lock();
    InvalidateCache(addr, kRecordBytes);
    if(!ok)
        return false;
    uint8_t back[kRecordBytes];
    return ReadWord(index, back) && std::memcmp(back, data, kRecordBytes) == 0;
}

} // namespace

bool LoadAutoSleep()
{
    return Scan().on;
}

bool SaveAutoSleep(bool on)
{
    ScanResult r = Scan();
    if(r.next_free >= kRecords)
    {
        if(!EraseSector())
            return false;
        r.next_free = 0;
    }
    uint8_t rec[kRecordBytes];
    EncodeRecord(on, rec);
    return ProgramWord(r.next_free, rec);
}

bool TakeTapAtPowerOn()
{
    volatile uint32_t* flag = reinterpret_cast<volatile uint32_t*>(kTapFlagAddr);
    const bool         tap  = *flag == kTapFlagMagic;
    *flag                   = 0;
    return tap;
}

} // namespace rest
} // namespace synthux
