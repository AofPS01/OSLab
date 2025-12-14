#include <asm.h>
#include <csr.h>
#include <asm/regs.h>

.macro SAVE_CONTEXT
  /* TODO: [p2-task3] save all general purpose registers here! */
  /* HINT: Pay attention to the function of tp and sp, and save them carefully! */
  // tp 寄存器保存了当前 PCB 的地址
  // sp 寄存器保存了当前任务所在用户栈地址
  csrw CSR_SSCRATCH, t0
  ld   t0, PCB_KERNEL_SP (tp)       // 从PCB中加载当前内核栈指针到 t0，后续均使用 t0 作为内核栈指针操作

  addi t0, t0, -(OFFSET_SIZE)       // 为 pt_regs 结构体/特权切换上下文分配空间
  // zero
  sd   ra, OFFSET_REG_RA (t0)
  sd   sp, OFFSET_REG_SP (t0)       // save user stack pointer
  sd   gp, OFFSET_REG_GP (t0)
  sd   tp, OFFSET_REG_TP (t0)
# sd   t0, OFFSET_REG_T0 (t0)       // 这里 t0 已经被修改为内核栈指针，不能保存
  sd   t1, OFFSET_REG_T1 (t0)
  sd   t2, OFFSET_REG_T2 (t0)
  sd   s0, OFFSET_REG_S0 (t0)
  sd   s1, OFFSET_REG_S1 (t0)
  sd   a0, OFFSET_REG_A0 (t0)
  sd   a1, OFFSET_REG_A1 (t0)
  sd   a2, OFFSET_REG_A2 (t0)
  sd   a3, OFFSET_REG_A3 (t0)
  sd   a4, OFFSET_REG_A4 (t0)
  sd   a5, OFFSET_REG_A5 (t0)
  sd   a6, OFFSET_REG_A6 (t0)
  sd   a7, OFFSET_REG_A7 (t0)
  sd   s2, OFFSET_REG_S2 (t0)
  sd   s3, OFFSET_REG_S3 (t0)
  sd   s4, OFFSET_REG_S4 (t0)
  sd   s5, OFFSET_REG_S5 (t0)
  sd   s6, OFFSET_REG_S6 (t0)
  sd   s7, OFFSET_REG_S7 (t0)
  sd   s8, OFFSET_REG_S8 (t0)
  sd   s9, OFFSET_REG_S9 (t0)
  sd  s10, OFFSET_REG_S10(t0)
  sd  s11, OFFSET_REG_S11(t0)
  sd   t3, OFFSET_REG_T3 (t0)
  sd   t4, OFFSET_REG_T4 (t0)
  sd   t5, OFFSET_REG_T5 (t0)
  sd   t6, OFFSET_REG_T6 (t0)
  sd   t0, PCB_KERNEL_SP (tp)       // save current(-offsets后的) kernel stack pointer to PCB
  mv   sp, t0                       // 重新设置 sp 为内核栈指针，便于后续操作
  csrr t0, CSR_SSCRATCH             // restore t0
  sd   t0, OFFSET_REG_T0 (sp)       // finally save t0
  // 至此，所有用户态下的通用寄存器状态均已保存到内核栈的 pt_regs 结构体中
  /*
   * Disable user-mode memory access as it should only be set in the
   * actual user copy routines.
   *
   * Disable the FPU to detect illegal usage of floating point in kernel
   * space.
   */
  # li t0, SR_SUM | SR_FS
  li t0, SR_FS  // 仅禁用 FPU，允许内核态访问用户态内存，以实现某些系统调用
  csrc CSR_SSTATUS, t0

  /* TODO: [p2-task3] save sstatus, sepc, stval and scause on kernel stack */
  csrr t1, CSR_SSTATUS
  csrr t2, CSR_SEPC
  csrr t3, CSR_STVAL
  csrr t4, CSR_SCAUSE
  sd   t1, OFFSET_REG_SSTATUS (sp)
  sd   t2, OFFSET_REG_SEPC    (sp)
  sd   t3, OFFSET_REG_SBADADDR(sp)
  sd   t4, OFFSET_REG_SCAUSE  (sp)
.endm

.macro RESTORE_CONTEXT
  /* TODO: Restore all general purpose registers and sepc, sstatus */
  /* HINT: Pay attention to sp again! */
  // current sp normally stores the pt_regs address in kernel stack
  // so we can directly restore registers from there
  // 恢复操作系统执行 sret 所需要的寄存器
  ld t1, OFFSET_REG_SSTATUS  (sp)
  ld t2, OFFSET_REG_SEPC     (sp)
  csrw CSR_SSTATUS, t1
  csrw CSR_SEPC, t2

  // zero
  ld   ra, OFFSET_REG_RA   (sp)
  // sp
  ld   gp, OFFSET_REG_GP   (sp)
  // tp
  ld   t0, OFFSET_REG_T0   (sp)
  ld   t1, OFFSET_REG_T1   (sp)
  ld   t2, OFFSET_REG_T2   (sp)
  ld   s0, OFFSET_REG_S0   (sp)
  ld   s1, OFFSET_REG_S1   (sp)
  ld   a0, OFFSET_REG_A0   (sp)
  ld   a1, OFFSET_REG_A1   (sp)
  ld   a2, OFFSET_REG_A2   (sp)
  ld   a3, OFFSET_REG_A3   (sp)
  ld   a4, OFFSET_REG_A4   (sp)
  ld   a5, OFFSET_REG_A5   (sp)
  ld   a6, OFFSET_REG_A6   (sp)
  ld   a7, OFFSET_REG_A7   (sp)
  ld   s2, OFFSET_REG_S2   (sp)
  ld   s3, OFFSET_REG_S3   (sp)
  ld   s4, OFFSET_REG_S4   (sp)
  ld   s5, OFFSET_REG_S5   (sp)
  ld   s6, OFFSET_REG_S6   (sp)
  ld   s7, OFFSET_REG_S7   (sp)
  ld   s8, OFFSET_REG_S8   (sp)
  ld   s9, OFFSET_REG_S9   (sp)
  ld  s10, OFFSET_REG_S10  (sp)
  ld  s11, OFFSET_REG_S11  (sp)
  ld   t3, OFFSET_REG_T3   (sp)
  ld   t4, OFFSET_REG_T4   (sp)
  ld   t5, OFFSET_REG_T5   (sp)
  ld   t6, OFFSET_REG_T6   (sp)

  addi sp, sp, OFFSET_SIZE  // 此时 sp 指向内核栈顶
  sd sp, PCB_KERNEL_SP(tp)  // 将此时内核栈指针保存到 PCB 中
  ld tp, OFFSET_REG_TP-OFFSET_SIZE(sp)  // 再次加载 tp 寄存器
  ld sp, OFFSET_REG_SP-OFFSET_SIZE(sp)  // 加载用户栈指针到 sp 寄存器
.endm

// CSR_SIE: 中断类型使能寄存器
ENTRY(enable_preempt)   // 启用所有中断类型
  not t0, x0
  csrs CSR_SIE, t0
  jr ra
ENDPROC(enable_preempt)

ENTRY(disable_preempt)  // 屏蔽所有中断类型
  csrw CSR_SIE, zero
  jr ra
ENDPROC(disable_preempt)

// CSR_SSTATUS: 状态寄存器，其中的 SIE 位用于全局中断使能
ENTRY(enable_interrupt) // enable global interrupt
  li t0, SR_SIE
  csrs CSR_SSTATUS, t0
  jr ra
ENDPROC(enable_interrupt)

ENTRY(disable_interrupt)// 屏蔽所有中断
  li t0, SR_SIE
  csrc CSR_SSTATUS, t0
  jr ra
ENDPROC(disable_interrupt)

// NOTE: the address of previous pcb in a0
// NOTE: the address of next pcb in a1
ENTRY(switch_to)
  addi sp, sp, -(SWITCH_TO_SIZE)  // 现在还是在原进程的内核栈上分配空间

  /* TODO: [p2-task1] save all callee save registers on kernel stack,
   * see the definition of `struct switchto_context` in sched.h*/
  sd  ra, SWITCH_TO_RA(sp)
  sd  sp, SWITCH_TO_SP(sp)
  sd  s0, SWITCH_TO_S0(sp)
  sd  s1, SWITCH_TO_S1(sp)
  sd  s2, SWITCH_TO_S2(sp)
  sd  s3, SWITCH_TO_S3(sp)
  sd  s4, SWITCH_TO_S4(sp)
  sd  s5, SWITCH_TO_S5(sp)
  sd  s6, SWITCH_TO_S6(sp)
  sd  s7, SWITCH_TO_S7(sp)
  sd  s8, SWITCH_TO_S8(sp)
  sd  s9, SWITCH_TO_S9(sp)
  sd s10, SWITCH_TO_S10(sp)
  sd s11, SWITCH_TO_S11(sp)
  /* save current sp to previous pcb
   * 当前代码运行在内核态（因为任务切换 switch_to 是内核调度器的一部分）。*/
  sd sp, PCB_KERNEL_SP(a0)

  /* TODO: [p2-task1] restore all callee save registers from kernel stack,
   * see the definition of `struct switchto_context` in sched.h*/
  ld  sp, PCB_KERNEL_SP(a1)   // 恢复下一个任务的内核栈指针
  ld  ra, SWITCH_TO_RA(sp)
  ld  s0, SWITCH_TO_S0(sp)
  ld  s1, SWITCH_TO_S1(sp)
  ld  s2, SWITCH_TO_S2(sp)
  ld  s3, SWITCH_TO_S3(sp)
  ld  s4, SWITCH_TO_S4(sp)
  ld  s5, SWITCH_TO_S5(sp)
  ld  s6, SWITCH_TO_S6(sp)
  ld  s7, SWITCH_TO_S7(sp)
  ld  s8, SWITCH_TO_S8(sp)
  ld  s9, SWITCH_TO_S9(sp)
  ld s10, SWITCH_TO_S10(sp)
  ld s11, SWITCH_TO_S11(sp)
  # ld sp, SWITCH_TO_SP(sp)   // 应当是一致的。为了保险，重新加载一次并放在最后

  mv tp, a1                   // 更新 tp 寄存器为当前 PCB 地址 // 不太理解 // 应该不需要

  addi sp, sp, SWITCH_TO_SIZE // 对已更新的 sp 恢复现场，恢复的是下一个任务的内核栈指针
  jr ra
ENDPROC(switch_to)

ENTRY(ret_from_exception) // 在初始化pcb时就已经设置好了返回地址为本函数
  /* TODO: [p2-task3] restore context via provided macro and return to sepc */
  /* HINT: remember to check your sp, does it point to the right address? */
  call unlock_kernel
  RESTORE_CONTEXT
  sret
ENDPROC(ret_from_exception)

ENTRY(exception_handler_entry)

  /* TODO: [p2-task3] save context via the provided macro */
  SAVE_CONTEXT

  call lock_kernel  // 用户态进入内核态的唯一入口，保护临界区
  /* TODO: [p2-task3] call interrupt_helper
   * NOTE: don't forget to pass parameters for it.
   */
  mv   a0, sp
  csrr a1, CSR_STVAL
  csrr a2, CSR_SCAUSE
  call interrupt_helper // 含系统调用和中断处理

  /* TODO: [p2-task3] load ret_from_exception into $ra so that we can return to
   * ret_from_exception when interrupt_help complete.
   */
  la ra, ret_from_exception
  jr ra

ENDPROC(exception_handler_entry)

ENTRY(clear_SSIP)
  // 清除软件中断标志位 SSIP。SSIE和SSIP位置是一一对应的，因此直接使用 SSIE 的值
  li   t0, SIE_SSIE
  csrc CSR_SIP, t0
  jr ra
ENDPROC(clear_SSIP)

ENTRY(clear_STIP)
  // 清除定时器中断标志位 STIP。SSIE和SSIP位置是一一对应的，因此直接使用 SSIE 的值
  li   t0, SIE_STIE
  csrc CSR_SIP, t0
  jr ra
ENDPROC(clear_STIP)
