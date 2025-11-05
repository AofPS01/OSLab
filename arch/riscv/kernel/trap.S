#include <asm.h>
#include <csr.h>

ENTRY(setup_exception)

  /* TODO: [p2-task3] save exception_handler_entry into STVEC */
  la t0, exception_handler_entry
  csrw CSR_STVEC, t0
  /* TODO: [p2-task4] enable interrupts globally */
  // enable interrupts by setting corresponding bits in SIE.
  not t0, x0
  csrs CSR_SIE, t0  // 为了方便，将所有的中断类型进行了设置
  jr ra

ENDPROC(setup_exception)
