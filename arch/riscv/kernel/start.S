/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2012 Regents of the University of California
 */

#include <asm.h>
#include <csr.h>

#define BOOT_STACK_SIZE 0x1000  // 4KB
/* maybe you need another stack for booting? */
.equ boot_stack_top_base, 0x50202000  // 此时仍使用物理地址

.section ".bootkernel_entry","ax"
ENTRY(_boot)
  /*
   * this is the entrypoint of the kernel. 
   * Don't clear BSS here
   */

  /* Mask all interrupts */
  csrw CSR_SIE, zero
  csrw CSR_SIP, zero

  la sp, boot_stack_top_base

  csrr a0, CSR_MHARTID 

  beqz a0, .Lspforsecondary_end
  li t0, BOOT_STACK_SIZE
  sub sp, sp, t0  // 分配 4k 的栈空间给副核
.Lspforsecondary_end:
  // this will never return
  call boot_kernel  // in kernel/boot.c


loop:
  wfi
  j loop

END(_boot)
