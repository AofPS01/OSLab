/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2012 Regents of the University of California
 */

#include <asm.h>
#include <csr.h>

#define KERNEL_STACK	0xffffffc051000000  // 内核栈顶地址
#define KER_INIT_SIZE 0x1000 // 4KB for each hart

.section ".entry_function","ax"
ENTRY(_start)
  // 启动 CPU 时，所有中断均被禁止
  /* Mask all interrupts */
  csrw CSR_SIE, zero
  csrw CSR_SIP, zero

  // enable SUM
  // 允许内核态访问用户态的内存页
  li t0, SR_SUM
  csrs CSR_SSTATUS, t0

  li  t2, KER_INIT_SIZE
  bnez a0, secondary

  /* TODO: [p1-task2] setup C environment */

  /* TODO: [p1-task2] clear BSS for flat non-ELF images */
  la  t0, __bss_start
  la  t1, _end
// 仅用于内核的 BSS 段清零
bss_loop:
  bge t0, t1, bss_done
  sd  zero, 0(t0) // 8 bytes because of riscv64
  addi t0, t0, 8
  j bss_loop
bss_done:

// 每个核启动时的栈空间就是 pid0pcb 的栈空间（这点由sched.c内的声明保证）
// 但同时也是每个核的内核栈空间
  li  sp, KERNEL_STACK  // 主核栈顶地址
  call main
  j loop

secondary:
  li  sp, KERNEL_STACK
  sub sp, sp, t2  // 分配 4k 的栈空间 -- 对应于pid0pcb[1]的栈
  call main

loop:
  wfi
  j loop

END(_start)
