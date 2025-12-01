#include <sys/syscall.h>

syscall_func_t syscall[NUM_SYSCALLS];

void handle_syscall(regs_context_t *regs, uint64_t interrupt, uint64_t cause) {
    /* TODO: [p2-task3] handle syscall exception */
    /**
     * HINT: call syscall function like syscall[fn](arg0, arg1, arg2),
     * and pay attention to the return value and sepc
     */
    regs->regs[10] = syscall[regs->regs[17]]( // a0, a7
        regs->regs[10],                       // a0
        regs->regs[11],                       // a1
        regs->regs[12],                       // a2
        regs->regs[13],                       // a3
        regs->regs[14]                        // a4
    );
    regs->sepc += 4; // 指令地址后移，防止重复执行系统调用指令(对应ecall指令)
}
