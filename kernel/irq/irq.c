#include <assert.h>
#include <e1000.h>
#include <os/irq.h>
#include <os/kernel.h>
#include <os/mm.h>
#include <os/net.h>
#include <os/sched.h>
#include <os/string.h>
#include <os/time.h>
#include <plic.h>
#include <printk.h>
#include <screen.h>

handler_t irq_table[IRQC_COUNT];
handler_t exc_table[EXCC_COUNT];

extern void clear_SSIP();
extern void clear_STIP();

void interrupt_helper(regs_context_t *regs, uint64_t stval, uint64_t scause) {
    // TODO: [p2-task3] & [p2-task4] interrupt handler.
    // call corresponding handler by the value of `scause`
    uint64_t code = scause & 0xf; // 取低 4 位(0 - 15)作为中断/异常代码，在本次实验中足够使用
    if (scause >> 63) {           // 中断
        assert(code < IRQC_COUNT);
        irq_table[code](regs, stval, scause);
    } else // 异常
    {
        assert(code < EXCC_COUNT);
        exc_table[code](regs, stval, scause);
    }
    /* [P4-TASK1] 刷新缓存防止出错 */
    local_flush_tlb_all();
    local_flush_icache_all();
}

void handle_ipi(regs_context_t *regs, uint64_t stval, uint64_t scause) {
    // [p3-task3] inter-processor interrupt handler.
    // currently, we just need to do nothing here.
    clear_SSIP(); // 清除核间中断
    return;
}

void handle_irq_timer(regs_context_t *regs, uint64_t stval, uint64_t scause) {
    // TODO: [p2-task4] clock interrupt handler.
    // Note: use bios_set_timer to reset the timer and remember to reschedule
    // 设置下一次时钟中断
    clear_STIP();                            // 清除时钟中断
    for (int i = 1; i < NUM_MAX_TASK; i++) { // 在时钟中断时清理僵尸进程
        if (pcb[i].status == TASK_ZOMBIE) {
            pcb_used[i] = 0; // 目前ZOMBIE状态只能够通过kill得到，可以放心回收PCB
            pcb[i].status = TASK_UNUSED;
            // 回收内存资源
            free_pcb_pgs(&pcb[i]);
        }
    }
    screen_reflush();
    bios_set_timer(get_ticks() + TIMER_INTERVAL);
    do_scheduler();
}

void handle_exc_pagefault(regs_context_t *regs, uint64_t stval, uint64_t scause) {
    printl("[in handle_page_fault] [pid %d stval 0x%lx sepc 0x%lx %s]\n",
           current_running->pid, stval, regs->sepc,
           scause == EXCC_INST_PAGE_FAULT ? "inst" : "data");

    // Validation Check，认为缺页异常只在用户态发生
    if ((stval < 0x10000ul) ||             // 低地址区域访问
        ((stval >> 38) & 1) ||             // 于用户态访问内核空间
        (scause == EXCC_INST_PAGE_FAULT && // 取指时访问到用户栈
         stval >= USER_STACK_ADDR - PAGE_SIZE && stval < USER_STACK_ADDR)) {
        printk("[pid %d stval 0x%lx sepc 0x%lx %s] ",
               current_running->pid, stval, regs->sepc,
               scause == EXCC_INST_PAGE_FAULT ? "inst" : "data");
        assert(stval >= 0x10000ul);
        assert(!((stval >> 38) & 1));
        assert(0);
    }

    PTE *pte = get_pte(stval, current_running->pgdir);
    // 有对应页表项，说明只是访问权限问题
    if (pte) {
        if (scause == EXCC_INST_PAGE_FAULT || scause == EXCC_LOAD_PAGE_FAULT) { // 读或执行异常，只需设置访问位(TODO: 考虑权限问题)
            assert(!get_attribute(*pte, _PAGE_ACCESSED));
            set_attribute(pte, _PAGE_ACCESSED | get_attribute(*pte, 0XFFlu));
        } else if (scause == EXCC_STORE_PAGE_FAULT) {
            if (!get_attribute(*pte, _PAGE_ACCESSED) || !get_attribute(*pte, _PAGE_DIRTY)) {
                set_attribute(pte, _PAGE_ACCESSED | _PAGE_DIRTY | get_attribute(*pte, 0xfflu));
            } else { // 不考虑写保护引起的异常
                assert(0);
            }
        }
    } else { // 无对应页表项，在交换区中查找该进程页或分配新页
        spgctrl_t *swp = pop_swap(stval, current_running);

        if (!swp) { // 不在交换区中，需要分配新页
            alloc_page_helper(stval, current_running);
        } else { // 在交换区中，进行换入操作
            swapin(swp, current_running);
        }
    }

    local_flush_tlb_all();
    local_flush_icache_all();

    pf_list_print(&current_running->used_pageframes);
    printl("\n");
    swp_list_print(&current_running->swapped_pageframes);
    printl("[leave handle_page_fault]\n\n");
}

void handle_irq_ext(regs_context_t *regs, uint64_t stval, uint64_t scause) {
    // TODO: [p5-task4] external interrupt handler.
    // Note: plic_claim and plic_complete will be helpful ...
    uint32_t claim_id = plic_claim();

    if (claim_id == PLIC_E1000_PYNQ_IRQ || claim_id == PLIC_E1000_QEMU_IRQ) {
        // screen_move_cursor(0, 9);
        printl("\nnet interrupt!\n");
        printl("RDH %d RDT %d\n", e1000_read_reg(e1000, E1000_RDH), e1000_read_reg(e1000, E1000_RDT));
        net_handle_irq();
    }

    plic_complete(claim_id);
}

void init_exception() {
    /* TODO: [p2-task3] initialize exc_table */
    /* NOTE: handle_syscall, handle_other, etc.*/
    for (int i = 0; i < EXCC_COUNT; i++) {
        exc_table[i] = handle_other;
    }
    exc_table[EXCC_SYSCALL] = handle_syscall;
    exc_table[EXCC_INST_PAGE_FAULT] = handle_exc_pagefault;
    exc_table[EXCC_LOAD_PAGE_FAULT] = handle_exc_pagefault;
    exc_table[EXCC_STORE_PAGE_FAULT] = handle_exc_pagefault;

    /* TODO: [p2-task4] initialize irq_table */
    /* NOTE: handle_int, handle_other, etc.*/
    for (int i = 0; i < IRQC_COUNT; i++) {
        irq_table[i] = handle_other;
    }
    irq_table[IRQC_S_SOFT] = handle_ipi;
    irq_table[IRQC_S_TIMER] = handle_irq_timer;
    irq_table[IRQC_S_EXT] = handle_irq_ext;

    /* TODO: [p2-task3] set up the entrypoint of exceptions */
    setup_exception();
}

void handle_other(regs_context_t *regs, uint64_t stval, uint64_t scause) {
    char *reg_name[] = {
        "zero ", " ra  ", " sp  ", " gp  ", " tp  ",
        " t0  ", " t1  ", " t2  ", "s0/fp", " s1  ",
        " a0  ", " a1  ", " a2  ", " a3  ", " a4  ",
        " a5  ", " a6  ", " a7  ", " s2  ", " s3  ",
        " s4  ", " s5  ", " s6  ", " s7  ", " s8  ",
        " s9  ", " s10 ", " s11 ", " t3  ", " t4  ",
        " t5  ", " t6  "};
    for (int i = 0; i < 32; i += 3) {
        for (int j = 0; j < 3 && i + j < 32; ++j) {
            printk("%s : %016lx ", reg_name[i + j], regs->regs[i + j]);
        }
        printk("\n\r");
    }
    printk("sstatus: 0x%lx sbadaddr: 0x%lx scause: %lu\n\r",
           regs->sstatus, regs->sbadaddr, regs->scause);
    printk("sepc: 0x%lx\n\r", regs->sepc);
    printk("tval: 0x%lx cause: 0x%lx\n", stval, scause);
    assert(0);
}
