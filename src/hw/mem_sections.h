#pragma once

// Internal RAM regions for large buffers (sections in alt_sram.lds). All of
// them are NOLOAD: start-up doesn't clear them, so the owner has to. Only the
// CPU may touch DTCM and ITCM (no DMA), and ITCM holds data only here.
//
//   DTCM     0x20000000  128K, shared with .data and the stack (keeps 16K free)
//   ITCM     0x00000000   64K, minus 32 bytes kept free at address 0
//   D2 SRAM  0x30008000  256K, cached (the first 32K is the DMA region)
//   D3 SRAM4 0x38000000   64K, cached
#define MEM_DTCM __attribute__((section(".dtcmram_bss")))
#if defined(AUDREY_BOARD_INTEGRATED)
// Integrated board (src/hw/core/core.lds): the program runs from internal flash
// and ITCM holds the audio code, so these buffers go to AXI SRAM instead, which
// has room here because no code is loaded into it.
#define MEM_ITCM __attribute__((section(".axi_bss")))
#else
#define MEM_ITCM __attribute__((section(".itcm_bss")))
#endif
#define MEM_D2   __attribute__((section(".d2_bss")))
#define MEM_D3   __attribute__((section(".d3_bss")))
