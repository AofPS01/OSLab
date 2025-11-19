#include <asm/biosdef.h>

// os size location (os_size could be sectors [p1-task3] or bytes [p1-task4])
.equ os_size_loc, 0x502001fc

// kernel address (move kernel to here, and jmp here to start kernel)
.equ kernel, 0x50201000

// BIOS function entry (jump here to use BIOS APIs)
.equ bios_func_entry, 0x50150000

# // task info location (for p1-task4)
# .equ taskinfo_store_addr, 0x502001f4

.text
.global main

main:
	// fence on all memory and I/O
	fence
    // a0 is mhartid
	bnez a0, secondary

	// TODO: [p1-task1] call BIOS to print string "It's bootblock!"
	la	a0, msg		// load string
	li	a7, BIOS_PUTSTR
	jal bios_func_entry

	// TODO: [p1-task2] call BIOS to read kernel in SD card
	la  a0, kernel	// load kernel address
	la  a1, os_size_loc
	lh  a1, 0(a1)
	li  a2, 1		// read from 1st sector
	li  a7, BIOS_SDREAD
	jal bios_func_entry

	# // TODO: [p1-task4] load task-related arguments and pass them to kernel
	# la  t0, taskinfo_store_addr
	# lw  a0, 0(t0)	// load task info physical address
	# lw  a1, 4(t0)	// load task number

	// TODO: [p1-task2] jump to kernel to start UCAS-OS
	jal kernel

	/************************************************************/
secondary:
	/* TODO [P3-task3]: 
	 * 1. Mask all interrupts
	 * 2. let stvec pointer to kernel_main
	 * 3. enable software interrupt for ipi
	 */

wait_for_wakeup:
	wfi
	j wait_for_wakeup

	/************************************************************/
// while(1) --> stop here
stop:
	j stop
	nop

.data

msg: .string "It's [Hu Sihan]'s bootloader...\n\r"

