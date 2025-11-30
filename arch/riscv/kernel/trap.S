#include <asm.h>
#include <csr.h>

ENTRY(setup_exception)

  /* TODO: [p2-task3] save exception_handler_entry into STVEC */
  la t0, exception_handler_entry
  csrw CSR_STVEC, t0
  # /* TODO: [p2-task4] enable interrupts globally */
  # // enable interrupts by setting corresponding bits in SIE.
  # not t0, x0
  # csrs CSR_SIE, t0
  // 没有必要再次设置中断类型使能寄存器 CSR_SIE，
  // 这部分对应的函数就是enable_preempt，在主核里面调用过，
  // 而对于副核，在 bootblock.S 的 secondary 部分已经设置过了
  jr ra

ENDPROC(setup_exception)
