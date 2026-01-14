#include <asm/biosdef.h>
#include <csr.h>

// os size location (os_size could be sectors [p1-task3] or bytes [p1-task4])
.equ os_size_loc, 0x502001fc

// kernel address (move kernel to here, and jmp here to start kernel)
.equ kernel, 0x50202000

// BIOS function entry (jump here to use BIOS APIs)
.equ bios_func_entry, 0x50150000

.text
.global main

// 本文件是 riscv 架构下的 bootloader 程序，负责在 CPU 上电后完成最初级的初始化工作
main:
	// fence on all memory and I/O
	fence
    // a0 is mhartid
	csrr a0, CSR_MHARTID
	bnez a0, secondary

	// TODO: [p1-task1] call BIOS to print string "It's bootblock!"
	la	a0, msg		// load string
	li	a7, BIOS_PUTSTR
	jal bios_func_entry

	// TODO: [p1-task2] call BIOS to read kernel in SD card
	// a0-addr, a1-size(in sectors), a2-start sector no.
	la	s0, kernel		// [Fixed] Use s0 for dest address (callee-saved)
	la	t0, os_size_loc
	lh	s1, 0(t0)		// [Fixed] Use s1 for remaining sectors (callee-saved)
	li	s2, 1			// [Fixed] Use s2 for current sector no (callee-saved)

readloop:
	blez s1, readdone	// Check if done

	li	t0, 64			// MAX_SECTORS
	mv	a1, s1
	ble	a1, t0, 1f		// if (remaining <= 64) read remaining
	li	a1, 64			// else read 64
1:
	// Setup args for BIOS call (must be refreshed every time)
	mv	a0, s0
	mv	a2, s2
	li	a7, BIOS_SDREAD
	
	mv	s3, a1			// Save count to s3 before call clobbers a1

	jal	bios_func_entry

	// Update pointers using saved s registers
	slli t0, s3, 9		// bytes = count * 512
	add	s0, s0, t0		// advance dest addr
	add	s2, s2, s3		// advance sector no
	sub	s1, s1, s3		// decrease remaining count

	j	readloop
readdone:

	// TODO: [p1-task2] jump to kernel to start UCAS-OS
	jal kernel

	/************************************************************/
secondary:
	/* TODO [P3-task3]: 
	 * 1. Mask all interrupts
	 * 2. let stvec pointer to kernel_main
	 * 3. enable software interrupt for ipi
	 */
	
	// 第二个核上电以后的后续步骤：
	// 默认运行 bootloader（本文件），设置好中断向量等必要信息后，等待唤醒进入操作系统
	// 唤醒由主核调用 smp_init() 中的 ipi 唤醒指令，触发核间中断（是一种软件中断）
	// 这里中断向量设置为 kernel_main，即内核入口地址，但是后续需要改回原有的中断向量处理函数地址

	// Mask all interrupts
	// 禁用所有中断类型
	csrw CSR_SIE, zero
	csrw CSR_SIP, zero
	// 禁用全局中断
	li  t0, SR_SIE
	csrc CSR_SSTATUS, t0

	// let stevec pointer to kernel_main
	la 	t0, kernel
	csrw CSR_STVEC, t0	// TODO: 需要设置回来

	// enable software interrupt for ipi
	// SSIE、STIE、SEIE：软件中断（核间中断）、定时中断、中断控制器中断
	// 此处仅启用软件中断，等待主核的唤醒
	li  t0, SIE_SSIE
	csrw CSR_SIE, t0

	// 启用全局中断
	li  t0, SR_SIE
	csrs CSR_SSTATUS, t0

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

