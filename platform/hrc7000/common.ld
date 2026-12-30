/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 The RadioFoundry Authors */
/* HR_C7000 (CK803S) application layout with a codec slot, INCLUDEd by each board's memory.ld after its codec symbols
 * and its MEMORY (docs/spec/codec-placement.md).
 *
 * Program flash (XIP at 0x03000000): the factory loader below the image (never written), the application from
 * ORIGIN(FLASH) (board.mk APP_BASE, after the first stage when there is one), then the codec slot __codec_slot ..
 * __codec_slot_end: the stock codec code and tables are merged there on the user's machine and never linked into.
 *
 * SRAM: one region for RadioFoundry from ORIGIN(RAM) (the vector table, .ramfunc: interrupt entry and the modem slot engine, the
 * zeroed .ram_lo state the core marks RFOUNDRY_CPU_RAM and the interrupt stack, then data, bss, and the RTOS heap last
 * with the start-up stack in its top), and above it the codec window __codec_run_lo .. __codec_run_hi: the slot's code is copied there at
 * boot and its address words moved. No DMA on these radios, so any of it can hold any buffer. The modem SRAM window
 * the codec's tables are copied to, __codec_tab_lo .. __codec_tab_hi, is reserved by not being in the script at all. */

ENTRY(Reset_Handler)

/* The start-up stack: main() until the scheduler starts (tasks have their own stacks, interrupts the interrupt stack).
 * It is the top of the RTOS heap (.rtos_heap below), so the tasks get its RAM afterwards: make stack-check checks main()
 * against this size, xPortStartScheduler that the tasks made before it stayed below (freertos/port.c) */
_Min_Stack_Size = 0x800;
_Irq_Stack_Size = 0x800;
_Fault_Stack_Size = 0x400;

SECTIONS
{
	.text :
	{
		KEEP(*(.entry))	/* crt0: the loader, or the first stage, jumps to the first byte */
		*(EXCLUDE_FILE(*hrc7000_dmr.o *hrc7000_bs.o *dmr_glue.o) .text EXCLUDE_FILE(*hrc7000_dmr.o *hrc7000_bs.o *dmr_glue.o) .text.*)
		*(.flashfunc .flashfunc.*)	/* HRC_FLASHFUNC: task-side code in the files placed in RAM below */
		/* ... and the engine's set-up, start and stop: task-side, once per mode change; matched here before .ramfunc */
		*hrc7000_dmr.o(.text.hrc7000_dmr_init .text.hrc7000_dmr_run .text.hrc7000_dmr_halt)
		. = ALIGN(4);
	} >FLASH

	.rodata :
	{
		*(.rodata .rodata.* .srodata .srodata.*)
		*(.eh_frame*)
		. = ALIGN(4);
	} >FLASH

	.vectors (NOLOAD) :
	{
		KEEP(*(.vectors))
	} >RAM

	.ramfunc :
	{
		. = ALIGN(4);
		__ramfunc_start = .;
		*(.ramfunc .ramfunc.*)
		*hrc7000_dmr.o(.text .text.*)	/* the slot engine: every modem interrupt runs it (modem-hrc7000.md 9 #15) */
		*hrc7000_bs.o(.text .text.*)	/* ... and the split duplex BS outbound in its place */
		*dmr_glue.o(.text .text.*)
		. = ALIGN(4);
		__ramfunc_end = .;
	} >RAM AT>FLASH
	__ramfunc_load = LOADADDR(.ramfunc);

	.ram_lo (NOLOAD) :
	{
		. = ALIGN(8);
		__ram_lo_bss_start = .;
		*(.ram_lo .ram_lo.*)
		. = ALIGN(8);
		__irq_stack_bottom = .;	/* its canary words (irq.c) */
		. = . + _Irq_Stack_Size;
		__irq_stack_top = .;
		__ram_lo_bss_end = .;
	} >RAM

	.data :
	{
		. = ALIGN(4);
		__data_start = .;
		*(.data .data.* .sdata .sdata.*)
		. = ALIGN(4);
		__data_end = .;
	} >RAM AT>FLASH
	__data_load = LOADADDR(.data);

	.bss (NOLOAD) :
	{
		. = ALIGN(4);
		__bss_start = .;
		*(.bss .bss.* .sbss .sbss.* COMMON)
		. = ALIGN(4);
		__bss_end = .;
	} >RAM

	/* N2UGS: the fault path's own stack (irq.c hrc_fault_sp): the crash capture's 256 words. It may be needed at any time, so
	 * it can't be the start-up stack's place, which the tasks get */
	.fault_stack (NOLOAD) :
	{
		. = ALIGN(8);
		__fault_stack_bottom = .;
		. = . + _Fault_Stack_Size;
		__fault_stack_top = .;
	} >RAM

	/* The RTOS heap (platform/hrc7000/main.c ucHeap), not zeroed. heap_4 puts its end marker in the last 8 bytes; the
	 * start-up stack grows down from below it. Before, the stack had 2 KB of its own after .bss, dead once the
	 * scheduler ran */
	.rtos_heap (NOLOAD) :
	{
		. = ALIGN(8);
		__rtos_heap_start = .;
		KEEP(*(.rtos_heap))
		. = ALIGN(8);
		__rtos_heap_end = .;
		PROVIDE(end = .);
		PROVIDE(_end = .);
	} >RAM
	__stack_top = __rtos_heap_end - 8;
	__startup_stack_bottom = __stack_top - _Min_Stack_Size;

	ASSERT(Reset_Handler == ORIGIN(FLASH), "crt0 must be the first byte of the application (the loader jumps there)")
	ASSERT(ADDR(.vectors) == ORIGIN(RAM) && (ORIGIN(RAM) & 0x3FF) == 0, "the vector table must start RAM (1 KB aligned for VBR)")
	ASSERT(. <= ORIGIN(RAM) + LENGTH(RAM), "RAM overflows into the codec window")
	/* Below the start-up stack the heap must hold what is made before the scheduler runs: the start, idle and timer
	 * tasks' stacks (2,560 + 576 + 1,024 B), their TCBs and the timer queue, about 4.6 KB. 4 KB here let a heap of just
	 * over 6 KB link and then fail xPortStartScheduler's check on the radio; 6 KB keeps that failure at link time */
	ASSERT(__startup_stack_bottom >= __rtos_heap_start + 0x1800,
		"the RTOS heap is too small: 6 KB below the start-up stack for the tasks made before the scheduler runs")
	ASSERT(__data_load + SIZEOF(.data) <= __codec_slot, "the image runs into the codec slot")
}
