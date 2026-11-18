#pragma once

// D2 SRAM (0x30008000, 256K, cached; the first 32K before it is the DMA
// region) for large buffers that don't fit in AXI SRAM next to .bss. The
// section (.d2_bss in src/hw/core/core.lds) is NOLOAD: start-up doesn't clear
// it, so the owner has to.
#define MEM_D2 __attribute__((section(".d2_bss")))
