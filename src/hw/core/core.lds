/* Audrey integrated board (make BOARD=integrated): STM32H743VIT6, program in
 * internal flash after the Audrey bootloader (DaisyBootloader, audrey/), no
 * SDRAM, no QSPI. (Written for the Audrey Core module, which used the same
 * platform.)
 *
 * Based on libDaisy core/STM32H750IB_flash.lds and the app's alt_sram.lds.
 * Changes and why:
 *  - FLASH 896 KB from 0x08020000: bank 1 after the bootloader's 128 KB sector.
 *    The image is ~150 KB; staying out of bank 2 avoids the ROM loader's bank-2
 *    erase issue (AN2606 Table 124, V9.1).
 *  - _estack = 0x2001FFE0: leaves 0x2001FFF0 for the bootloader request word
 *    (IntegratedSeed::EnterBootloader). Also, the ROM loader (V9.0-V9.2) only jumps reliably to an
 *    application whose stack pointer is below RAM end - 16 bytes (AN2606 Table 124).
 *  - .itcm_text: the audio path runs from ITCM (copied from flash before main,
 *    src/hw/core/core_board.cpp), not from flash through the 16 KB I-cache.
 *  - .bss stays in AXI SRAM as on the Daisy (DMA-reachable). DMA buffers stay in
 *    the first 32 KB of D2 (.sram1_bss, non-cacheable through libDaisy's MPU setup).
 *  - The delay lines (src/core/core.cpp) sit in .dtcmram_bss, .axi_bss, .d2_bss
 *    and .d3_bss through src/hw/mem_sections.h. MEM_ITCM maps to .axi_bss here,
 *    because ITCM holds the audio code.
 *  - Heap: a fixed 8 KB in DTCM with a limit (_sbrk in core_board.cpp).
 *  - Stack: the rest of DTCM, at least 16 KB (checked below), painted at start-up.
 */

ENTRY(Reset_Handler)

MEMORY
{
	FLASH       (RX)  : ORIGIN = 0x08020000, LENGTH = 896K
	DTCMRAM     (RWX) : ORIGIN = 0x20000000, LENGTH = 128K
	SRAM        (RWX) : ORIGIN = 0x24000000, LENGTH = 512K
	RAM_D2_DMA  (RWX) : ORIGIN = 0x30000000, LENGTH = 32K
	RAM_D2      (RWX) : ORIGIN = 0x30008000, LENGTH = 256K
	RAM_D3      (RWX) : ORIGIN = 0x38000000, LENGTH = 64K
	BACKUP_SRAM (RWX) : ORIGIN = 0x38800000, LENGTH = 4K
	ITCMRAM     (RWX) : ORIGIN = 0x00000000, LENGTH = 64K
}

_estack = 0x2001FFE0;
/* First word of the image, never used as a stack pointer: Reset_Handler loads
 * _estack at once. flash.daisy.audio calls an image invalid unless it reads this. */
_vector_sp = 0x20020000;
_core_heap_size = 8K;
_core_min_stack = 16K;

SECTIONS
{
	.isr_vector :
	{
		. = ALIGN(4);
		KEEP(*(.isr_vector))
		. = ALIGN(4);
	} > FLASH

	/* Audio path: Core::process, the engines, strings, reverb, filters, and the
	 * DaisySP pieces they call per sample. Placed before .text so these input
	 * sections land here first. The app objects are matched as "*" "/" name,
	 * whatever the build folder is called; archive members only match their
	 * "archive:member" lines (their names have no "/"). */
	.itcm_text :
	{
		. = ALIGN(8);
		_sitcm_text = .;
		*/core.o(.text .text.*)
		*/engine.o(.text .text.*)
		*/KarplusString.o(.text .text.*)
		*/reverbsc.o(.text .text.*)
		*/biquad.o(.text .text.*)
		*/duck.o(.text .text.*)
		*/DCBlock.o(.text .text.*)
		*libdaisysp.a:overdrive.o(.text .text.*)
		*libdaisysp.a:crossfade.o(.text .text.*)
		*libdaisysp.a:dcblock.o(.text .text.*)
		*libdaisysp-lgpl.a:tone.o(.text .text.*)
		*libdaisy.a:audio.o(.text .text.*)
		. = ALIGN(8);
		_eitcm_text = .;
	} > ITCMRAM AT > FLASH
	_siitcm_text = LOADADDR(.itcm_text);

	.text :
	{
		. = ALIGN(4);
		_stext = .;

		*(.text)
		*(.text*)
		*(.rodata)
		*(.rodata*)
		*(.glue_7)
		*(.glue_7t)
		KEEP(*(.init))
		KEEP(*(.fini))
		. = ALIGN(4);
		_etext = .;
	} > FLASH

	.ARM.extab :
	{
		. = ALIGN(4);
		*(.ARM.extab)
		*(.gnu.linkonce.armextab.*)
		. = ALIGN(4);
	} > FLASH

	.exidx :
	{
		. = ALIGN(4);
		PROVIDE(__exidx_start = .);
		*(.ARM.exidx*)
		. = ALIGN(4);
		PROVIDE(__exidx_end = .);
	} > FLASH

	.ARM.attributes 0 : { *(.ARM.attributes) }

	.preinit_array :
	{
		PROVIDE_HIDDEN(__preinit_array_start = .);
		KEEP(*(.preinit_array*))
		PROVIDE_HIDDEN(__preinit_array_end = .);
	} > FLASH

	.init_array :
	{
		PROVIDE_HIDDEN(__init_array_start = .);
		KEEP(*(SORT(.init_array.*)))
		KEEP(*(.init_array*))
		PROVIDE_HIDDEN(__init_array_end = .);
	} > FLASH

	.fini_array :
	{
		PROVIDE_HIDDEN(__fini_array_start = .);
		KEEP(*(.fini_array*))
		KEEP(*(SORT(.fini_array.*)))
		PROVIDE_HIDDEN(__fini_array_end = .);
	} > FLASH

	/* ---------------------------------------------------------------- DTCM */
	.data :
	{
		. = ALIGN(4);
		_sdata = .;
		PROVIDE(__data_start__ = _sdata);
		*(.data)
		*(.data*)
		. = ALIGN(4);
		_edata = .;
		PROVIDE(__data_end__ = _edata);
	} > DTCMRAM AT > FLASH

	_sidata = LOADADDR(.data);

	.dtcmram_bss (NOLOAD) :
	{
		. = ALIGN(8);
		_sdtcmram_bss = .;
		PROVIDE(__dtcmram_bss_start__ = _sdtcmram_bss);
		*(.dtcmram_bss)
		*(.dtcmram_bss*)
		. = ALIGN(8);
		_edtcmram_bss = .;
		PROVIDE(__dtcmram_bss_end__ = _edtcmram_bss);
	} > DTCMRAM

	.core_heap (NOLOAD) :
	{
		. = ALIGN(8);
		_core_heap_start = .;
		. = . + _core_heap_size;
		_core_heap_end = .;
		_core_stack_bottom = .;
	} > DTCMRAM

	ASSERT(_estack - _core_stack_bottom >= _core_min_stack, "Audrey Core: less than 16 KB of DTCM left for the stack")

	/* ---------------------------------------------------------------- AXI SRAM */
	.bss (NOLOAD) :
	{
		. = ALIGN(4);
		_sbss = .;
		PROVIDE(__bss_start__ = _sbss);
		*(.bss)
		*(.bss*)
		*(COMMON)
		. = ALIGN(4);
		_ebss = .;
		PROVIDE(__bss_end__ = _ebss);
	} > SRAM

	PROVIDE(end = .);

	.axi_bss (NOLOAD) :
	{
		. = ALIGN(8);
		*(.axi_bss)
		*(.axi_bss*)
		. = ALIGN(8);
	} > SRAM

	/* ---------------------------------------------------------------- D2 SRAM */
	.sram1_bss (NOLOAD) :
	{
		. = ALIGN(4);
		_ssram1_bss = .;
		PROVIDE(__sram1_bss_start__ = _sram1_bss);
		*(.sram1_bss)
		*(.sram1_bss*)
		. = ALIGN(4);
		_esram1_bss = .;
		PROVIDE(__sram1_bss_end__ = _esram1_bss);
	} > RAM_D2_DMA

	.d2_bss (NOLOAD) :
	{
		. = ALIGN(8);
		_sd2_bss = .;
		PROVIDE(__d2_bss_start__ = _d2_bss);
		*(.d2_bss)
		*(.d2_bss*)
		. = ALIGN(8);
		_ed2_bss = .;
		PROVIDE(__d2_bss_end__ = _ed2_bss);
	} > RAM_D2

	/* ---------------------------------------------------------------- D3 SRAM */
	.d3_bss (NOLOAD) :
	{
		. = ALIGN(8);
		*(.d3_bss)
		*(.d3_bss*)
		. = ALIGN(8);
	} > RAM_D3

	.backup_sram (NOLOAD) :
	{
		. = ALIGN(4);
		_sbackup_sram = .;
		PROVIDE(__backup_sram_start = _sbackup_sram);
		*(.backup_sram)
		*(.backup_sram*)
		. = ALIGN(4);
		_ebackup_sram = .;
		PROVIDE(__backup_sram_end = _ebackup_sram);
	} > BACKUP_SRAM

	/* Nothing may land in SDRAM or QSPI: neither exists on the module */
	/DISCARD/ :
	{
		*(.sdram_bss*)
		*(.qspiflash_text*)
		*(.qspiflash_data*)
		*(.qspiflash_bss*)
	}
}
