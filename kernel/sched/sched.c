#include <os/kernel.h>
#include <os/list.h>
#include <os/loader.h>
#include <os/lock.h>
#include <os/mm.h>
#include <os/sched.h>
#include <os/smp.h>
#include <os/string.h>
#include <os/task.h>
#include <os/time.h>
#include <printk.h>
#include <screen.h>
// #include <assert.h> // for not used warning
#include <csr.h>

pcb_t pcb[NUM_MAX_TASK];
int pcb_used[NUM_MAX_TASK] = {1}; // 0-unused/zombie, 1-used
// 每个核的 pid0pcb 栈顶地址
const ptr_t pid0pcb_stack[NR_CPUS] = {INIT_KERNEL_STACK, INIT_KERNEL_STACK - PAGE_SIZE};
// 这个是kernel使用的进程，所以为0
pcb_t pid0pcb[NR_CPUS] = {
    [0] = {
        .pid = 0,
        .kernel_sp = pid0pcb_stack[0],
        .kernel_stack_base = pid0pcb_stack[0],
        .user_sp = pid0pcb_stack[0],
        .user_stack_base = pid0pcb_stack[0],
        .cpu_id = HART0,
        .mask = 3,
        .pgdir = 0xffffffc051000000, // pa2kva(PGDIR_PA)，当前是内核态，所以页表基址为内核页表
        .status = TASK_UNUSED},
    [1] = {.pid = 0, .kernel_sp = pid0pcb_stack[1], .kernel_stack_base = pid0pcb_stack[1], .user_sp = pid0pcb_stack[1], .user_stack_base = pid0pcb_stack[1], .cpu_id = HART1, .mask = 3,
           .pgdir = 0xffffffc051000000, // pa2kva(PGDIR_PA)，当前是内核态，所以页表基址为内核页表
           .status = TASK_UNUSED},
}; // 每个核的pid0pcb

// ready queue to run
LIST_HEAD(ready_queue);
// sleep queue to be blocked in
LIST_HEAD(sleep_queue);

/* global process id allocate */
pid_t process_id = 1; // 这个是用来给各个进程分配pid的，全局唯一，从1开始

const char *status_str[] = {
    "UNUSED ",
    "ZOMBIE ",
    "BLOCKED",
    "READY  ",
    "RUNNING"};

static int ltoa(long num, char *str, int len, int base) {
    long sum = num;
    int i = 0;
    int digit;

    if (len == 0)
        return -1;

    do {
        digit = sum % base;

        if (digit < 0xA)
            str[i++] = '0' + digit;
        else
            str[i++] = 'A' + digit - 0xA;

        sum /= base;
    } while (sum && (i < (len - 1)));

    if (i == (len - 1) && sum)
        return -1;

    str[i] = '\0';
    strrev(str);

    return 0;
}

void init_pcb_stack(
    ptr_t kernel_stack, ptr_t user_stack, ptr_t entry_point,
    pcb_t *pcb, int argc, char **argv) {
    // [p3-task1] 保存 PCB 中的内核栈和用户栈的基址，以便实现资源回收
    pcb->kernel_stack_base = kernel_stack;
    pcb->user_stack_base = user_stack;
    /* TODO: [p2-task3] initialization of registers on kernel stack
     * HINT: sp, ra, sepc, sstatus
     * NOTE: To run the task in user mode, you should set corresponding bits
     *     of sstatus(SPP, SPIE, etc.).
     */

    // 在当前任务的内核栈栈顶，为 特权切换 时所需的 寄存器上下文 及 指示寄存器 分配空间
    regs_context_t *pt_regs =
        (regs_context_t *)(kernel_stack - sizeof(regs_context_t));
    ptr_t sp = user_stack;
    memset(pt_regs, 0, sizeof(regs_context_t)); // 清空特权切换寄存器上下文
    // 首先，对于int main(int argc, char **argv)，argc存放在a0中，argv存放在a1中
    // 其次，由于需要拷贝数据到用户栈中，所以需要在用户栈中为argv分配空间
    // 即sp里面只存拷贝来的数据
    // 结构是（地址从高到低）：NULL + argv[argc-1] + ... + argv[0] + 依次拷贝字符串
    printl("argc = %d\n", argc);
    if (argc) // 有参数需要传递
    {
        sp -= sizeof(ptr_t) * (argc + 1);        // argv数组空间
        ptr_t argv_base_store = sp;              // argv_base_store存放argv数组的起始地址
        ptr_t argv_base = check_va2kva(sp, pcb); // argv_base存放argv数组的起始地址
        // TODO:[p4-task3] 后续需要增加对换页的支持
        for (int i = 0; i < argc; i++) {
            printl("argv[%d] = %s\n", i, argv[i]);
            sp -= strlen(argv[i]) + 1;                       // 字符串空间
            strcpy((char *)va2kva(sp, pcb->pgdir), argv[i]); // 拷贝字符串到用户栈
            *((ptr_t *)argv_base + i) = sp;                  // 设置argv[i]
        }
        *((ptr_t *)argv_base + argc) = 0; // argv[argc] = NULL
        while (sp % 16)                   // 栈 16 字节对齐(128 bits)
            sp--;
        pt_regs->regs[10] = (reg_t)argc;            // 设置 a0 为 argc
        pt_regs->regs[11] = (reg_t)argv_base_store; // 设置 a1 为 argv
    }
    pt_regs->regs[2] = (reg_t)sp;                             // 设置 sp 为用户栈指针
    pt_regs->regs[4] = (reg_t)pcb;                            // tp 指向当前进程 PCB
    pt_regs->sepc = (reg_t)entry_point;                       // 设置程序入口地址
    pt_regs->sstatus = (reg_t)((SR_SPIE & ~SR_SPP) | SR_SUM); // 设置 sstatus，启用用户态中断，并保证内核态能访问用户态地址
    //（1）SPP表明进入S态之前的模式：当之前为user模式，则为0，其他为1
    //（2）SIE使能S态的全局中断。为0时S态的中断不发生；
    //     当运行在U态，SIE中的值被忽略，S态中断使能总被允许；
    //     可以通过sie寄存器关闭S态的独立中断源
    //（3）SPIE记录进入S态之前的中断使能情况
    /* TODO: [p2-task1] set sp to simulate just returning from switch_to
     * NOTE: you should prepare a stack, and push some values to
     * simulate a callee-saved context.
     */

    // 紧挨着寄存器上下文存储任务切换上下文（内核态使用，存储callee-saved寄存器）
    switchto_context_t *pt_switchto =
        (switchto_context_t *)((ptr_t)pt_regs - sizeof(switchto_context_t));

    memset(pt_switchto, 0, sizeof(switchto_context_t)); // 清空任务切换上下文
    pt_switchto->regs[0] = (reg_t)ret_from_exception;   // 设置返回地址为异常处理返回点
    pt_switchto->regs[1] = (reg_t)pt_switchto;          // 设置栈指针指向寄存器上下文

    /* 初始化 PCB */
    pcb->kernel_sp = (reg_t)pt_switchto; // 设置内核栈指针指向任务切换上下文
    pcb->user_sp = (reg_t)sp;            // 设置用户栈指针指向用户栈顶
}

pid_t initpcb(int i, char *name, int argc, char **argv) {
    // 我们认为，pcb[i]的所有资源都是空闲的，均被回收，可以直接使用
    pcb_used[i] = 1;
    pcb[i].pid = process_id++;
    pcb[i].status = TASK_READY;
    pcb[i].cpu_id = -1; // 初始时不绑定任何核
    pcb[i].mask = 3;    // 初始时可运行在所有核
    INIT_LIST_HEAD(&pcb[i].used_pageframes);
    INIT_LIST_HEAD(&pcb[i].swapped_pageframes);
    if (!pcb[i].pgdir) {
        // 分配 L2 页表空间(注意，是申请了空间，能容纳512个页表项，但还没有初始化)
        pcb[i].pgdir = alloc2pcb(0, pcb + i);
    }
    clear_pgdir(pcb[i].pgdir); // 清空 L2 的所有页表项

    // 共享内核空间页表项/构建内核映射，以保证用户进程能运行内核态代码
    share_pgtable(pcb[i].pgdir, current_running->pgdir);

    // ptr_t kernel_stack;
    // if (!pcb[i].kernel_stack_base) {
    //     // 分配内核栈空间，该部分不回收，而是重用
    //     kernel_stack = allocPage(1) + PAGE_SIZE;
    // } else {
    //     kernel_stack = pcb[i].kernel_stack_base;
    // }

    alloc_page_helper(USER_STACK_ADDR - PAGE_SIZE, pcb + i); // 为用户栈分配一页物理内存并映射到页表

    ptr_t entry = load_task_img(name, &pcb[i]);
    init_pcb_stack(
        alloc2pcb(0, pcb + i) + PAGE_SIZE, // 用户进程内核态运行时环境
        USER_STACK_ADDR,
        entry,
        pcb + i,
        argc, argv);
    INIT_LIST_HEAD(&pcb[i].list);
    INIT_LIST_HEAD(&pcb[i].wait_list);
    list_add_tail(&pcb[i].list, &ready_queue);
    printl("> [EXEC] Load task %s, entry point = 0x%x, pid = %d\n", name, entry, pcb[i].pid);
    printl("Ready queue is : ");
    list_node_t *pos;
    list_for_each(pos, &ready_queue) {
        pcb_t *p = list_entry(pos, pcb_t, list);
        printl("%d ", p->pid);
    }
    printl("\n");
    return pcb[i].pid;
}

void do_scheduler(void) {
    // TODO: [p2-task3] Check sleep queue to wake up PCBs
    check_sleeping();
    /************************************************************/
    // TODO: [p5-task3] Check send/recv queue to unblock PCBs
    /************************************************************/
    uint64_t hartid = get_current_cpu_id();
    pcb_t *prev = current_running;
    // TODO: [p2-task1] Modify the current_running pointer.
    list_node_t *next_node;
    if (prev->status == TASK_RUNNING) // 主动轮转，防止一个进程一直运行
    {
        prev->status = TASK_READY;                // 先更新状态
        list_add_tail(&prev->list, &ready_queue); // 再加入就绪队列
    }

    if (list_empty(&ready_queue)) { // 没有可运行的任务，运行 pid0pcb
        current_running = &pid0pcb[hartid];
        current_running->mask = prev->mask; // 继承之前进程的绑核设置
    } else {
        next_node = list_pop(&ready_queue);
        current_running = list_entry(next_node, pcb_t, list);
        current_running->mask = prev->mask;
    }
    current_running->cpu_id = hartid;
    current_running->status = TASK_RUNNING;

    // [P4-TASK1] switch page table at switching process
    set_satp(
        SATP_MODE_SV39,
        current_running->pid,
        kva2pa(current_running->pgdir) >> NORMAL_PAGE_SHIFT);
    local_flush_tlb_all();
    local_flush_icache_all();

    // TODO: [p2-task1] switch_to current_running
    switch_to(prev, current_running);
}

flight_info_t flights[NUM_MAX_TASK];
const int MAXTIMESLICE = 8;
int isinit = 1;

void do_sleep(uint32_t sleep_time) {
    // TODO: [p2-task3] sleep(seconds)
    // NOTE: you can assume: 1 second = 1 `timebase` ticks
    // 1. block the current_running
    // 2. set the wake up time for the blocked task
    // 3. reschedule because the current_running is blocked.
    list_add_tail(&current_running->list, &sleep_queue);
    current_running->wakeup_time = get_timer() + sleep_time;
    current_running->status = TASK_BLOCKED;
    do_scheduler();
}

void do_block(list_node_t *pcb_node, list_head *queue, spin_lock_t *lock) {
    // Block the pcb task into the block queue.
    // If a guard `lock` is provided, we must add the node to the queue
    // while still holding the guard, then release the guard before
    // scheduling. This prevents a "missed wakeup" where a signal
    // happens between releasing the guard and enqueueing.
    if (lock != NULL) {
        list_add_tail(pcb_node, queue); // 可以直接add，因为调用时传入的pcb节点是current_running的节点，已经从就绪队列中删除
        list_entry(pcb_node, pcb_t, list)->status = TASK_BLOCKED;
        /* release guard before scheduling */
        spin_lock_release(lock);
        do_scheduler();
        /* reacquire guard after being unblocked */
        spin_lock_acquire(lock);
    } else {
        list_add_tail(pcb_node, queue); // 可以直接add，因为调用时传入的pcb节点是current_running的节点，已经从就绪队列中删除
        list_entry(pcb_node, pcb_t, list)->status = TASK_BLOCKED;
        do_scheduler();
    }
}

void do_unblock(list_node_t *pcb_node) {
    // TODO: [p2-task2] unblock the `pcb` from the block queue
    list_add_tail(pcb_node, &ready_queue);
    list_entry(pcb_node, pcb_t, list)->status = TASK_READY;
}

// [p3-task1] syscall related.
pid_t do_exec(char *name, int argc, char **argv) {
    // find a free pcb (scan from 1..NUM_MAX_TASK-1)
    int i;
    for (i = 1; i < NUM_MAX_TASK; i++) {
        if (!pcb_used[i])
            break;
    }
    if (i == NUM_MAX_TASK) {
        // 后续可增加随机替换策略
        printl("Error: no free pcb for new task %s!\n", name);
        return 0;
    }
    if (argv[argc - 1][0] == '&' && argv[argc - 1][1] == '\0')
        argc--; // remove '&' from argv
    initpcb(i, name, argc, argv);
    pcb[i].mask = current_running->mask; // 继承父进程的绑核设置
    pcb[i].cwd_ino = current_running->cwd_ino;
    return pcb[i].pid;
}

void do_exit(int status) {
    if (status) {
        printk("Process %d exited with status %d\n", current_running->pid, status);
    }
    do_kill(current_running->pid);
    do_scheduler();
}

int do_kill(pid_t pid) { // 杀死进程即为将其状态设为 ZOMBIE 并从就绪队列中删除
    // 杀死进程并回收资源，同时唤醒等待该进程的任务
    // 当前资源有：互斥锁、栈空间（待虚拟内存实现）等
    for (int i = 1; i < NUM_MAX_TASK; i++) {
        if (pcb[i].status != TASK_UNUSED) {
            if (pcb[i].pid == pid) {
                list_delete(&pcb[i].list); // 将其从就绪队列中删除
                pcb[i].status = TASK_ZOMBIE;
                // pcb内存资源的回收在定时器中断时进行，以应对双核时一核kill另一核进程的问题
                // 但是换页部分需要在这里进行回收（抛弃已存至交换区的页面）
                list_node_t *node;
                while ((node = list_pop(&pcb[i].swapped_pageframes))) {
                    spgctrl_t *swp = list_entry(node, spgctrl_t, list);
                    // 回收到交换区空闲链表中
                    swp->va = 0;
                    swp->owner = -1;
                    list_add_tail(&swp->list, &swaparea_head);
                }

                // 回收互斥锁资源
                for (int j = 0; j < LOCK_NUM; j++) {
                    spin_lock_acquire(&mlocks[j].guard);
                    if (mlocks[j].owner == pid) {
                        // 释放该锁
                        do_mutex_lock_cleanup(j);
                    }
                    spin_lock_release(&mlocks[j].guard);
                }

                // 唤醒等待该进程的任务
                while ((node = list_pop(&pcb[i].wait_list))) {
                    do_unblock(node);
                }
                return 1; // success
            }
        }
    }
    return 0;
}

int do_waitpid(pid_t pid) {
    for (int i = 1; i < NUM_MAX_TASK; i++) {
        if (pcb[i].status == TASK_UNUSED || pcb[i].status == TASK_ZOMBIE) // 跳过未使用和等待回收的PCB
            continue;
        if (pcb[i].pid != pid)
            continue;

        /* If child is not yet a zombie, block current process on child's wait_list. */
        printl("Now pid is %d, current_running pid is %d\n", pid, current_running->pid);
        do_block(&current_running->list, &pcb[i].wait_list, NULL);

        // 不能直接在这里回收资源，因为可能只是被唤醒了，并不代表子进程已经结束
        // /* Child is ZOMBIE: perform cleanup and free PCB slot */
        // pcb[i].status = TASK_ZOMBIE; // 不能直接设置为 UNUSED，因为还未被回收（p4 p5不知道哪个，但是实现了虚拟内存之后再做处理）
        // pcb_used[i] = 0;    // 暂时先对此不做处理
        return pid;
    }
    return 0;
}

void do_process_show() {
    // have bug: i 不再表示 pid
    char mask[10];
    printk("[Process Table]\n");
    for (int i = 0, j = 1; i < NUM_MAX_TASK; i++) {
        if (pcb[i].status != TASK_UNUSED) {
            ltoa(pcb[i].mask, mask, 9, 16);
            printk("[%02d]  PID : %02d  STATUS : %s  MASK : 0x%s  ",
                   j++, pcb[i].pid, status_str[pcb[i].status], mask);
            if (pcb[i].cpu_id == -1)
                printk("NONE \n");
            else
                printk("@CPU%d \n", pcb[i].cpu_id);
        }
    }
    printk("Current Ready Queue: ");
    list_node_t *node;
    list_for_each(node, &ready_queue) {
        printk("%d ", list_entry(node, pcb_t, list)->pid);
    }
    printk("\n");
}

pid_t do_getpid() {
    return current_running->pid;
}

void print_task_info() {
    printk("TaskID   Name\n");
    int tasknum = *(int *)(TASK_INFO_STORE_ADDR + 4);
    for (int i = 0; i < tasknum; i++)
        printk("  %2d     %s\n", i, tasks[i].task_name);
}

int do_taskset(int pid, int mask) {
    // 实现绑核操作
    for (int i = 1; i < NUM_MAX_TASK; i++) {
        if (pcb[i].status == TASK_UNUSED)
            continue;
        if (pcb[i].pid != pid)
            continue;
        pcb[i].mask = mask;
    }
    return 0;
}
