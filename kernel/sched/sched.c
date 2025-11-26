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

pcb_t *cur_running_hart[NR_CPUS];
pcb_t pcb[NUM_MAX_TASK];
int pcb_used[NUM_MAX_TASK] = {1}; // 0-unused/zombie, 1-used
const ptr_t pid0_stack = INIT_KERNEL_STACK + PAGE_SIZE;
// 这个是kernel使用的进程，所以为0
pcb_t pid0_pcb = {
    .pid = 0,
    .kernel_sp = (ptr_t)pid0_stack,
    .user_sp = (ptr_t)pid0_stack};

// ready queue to run
LIST_HEAD(ready_queue);
// sleep queue to be blocked in
LIST_HEAD(sleep_queue);

/* global process id allocate */
// 这个是用来给各个进程分配pid的，全局唯一，从1开始
pid_t process_id = 1;

const char *status_str[] = {
    "UNUSED ",
    "ZOMBIE ",
    "BLOCKED",
    "READY  ",
    "RUNNING"};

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
        sp -= sizeof(ptr_t) * (argc + 1); // argv数组空间
        ptr_t argv_base = sp;
        for (int i = 0; i < argc; i++) {
            printl("argv[%d] = %s\n", i, argv[i]);
            sp -= strlen(argv[i]) + 1;      // 字符串空间
            strcpy((char *)sp, argv[i]);    // 拷贝字符串到用户栈
            *((ptr_t *)argv_base + i) = sp; // 设置argv[i]
        }
        *((ptr_t *)argv_base + argc) = 0; // argv[argc] = NULL
        while (sp % 16)
            sp--;                             // 栈 16 字节对齐(128 bits)
        pt_regs->regs[10] = (reg_t)argc;      // 设置 a0 为 argc
        pt_regs->regs[11] = (reg_t)argv_base; // 设置 a1 为 argv
    }
    pt_regs->regs[2] = (reg_t)sp;                  // 设置 sp 为用户栈指针
    pt_regs->regs[4] = (reg_t)pcb;                 // tp 指向当前进程 PCB
    pt_regs->sepc = (reg_t)entry_point;            // 设置程序入口地址
    pt_regs->sstatus = (reg_t)(SR_SPIE & ~SR_SPP); // 设置 sstatus，启用用户态中断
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

pid_t initpcb(int i, ptr_t entry, char *name, int argc, char **argv) {
    pcb_used[i] = 1;
    pcb[i].pid = process_id++;
    pcb[i].status = TASK_READY;
    init_pcb_stack(
        allocKernelPage(1) + PAGE_SIZE,
        allocUserPage(1) + PAGE_SIZE,
        entry,
        pcb + i,
        argc, argv);
    INIT_LIST_HEAD(&pcb[i].list);
    INIT_LIST_HEAD(&pcb[i].wait_list);
    list_add_tail(&pcb[i].list, &ready_queue);
    printl("> [EXEC] Load task %s, entry point = 0x%x, pid = %d\n", name, entry, pcb[i].pid);
    return pcb[i].pid;
}

void do_scheduler(void) {
    // TODO: [p2-task3] Check sleep queue to wake up PCBs
    check_sleeping();
    /************************************************************/
    /* Do not touch this comment. Reserved for future projects. */
    /************************************************************/
    pcb_t *prev = current_running;
    // TODO: [p2-task1] Modify the current_running pointer.
    list_node_t *next_node;
    if (prev->status == TASK_RUNNING) // 主动轮转，防止一个进程一直运行
    {
        prev->status = TASK_READY;                // 先更新状态
        list_add_tail(&prev->list, &ready_queue); // 再加入就绪队列
    }

    if (list_empty(&ready_queue)) {
        /* 没有就绪任务：如果 prev 仍为可运行（刚被放回 ready），直接返回继续运行；
         * 否则切换到 pid0（idle）以保持系统稳定。避免递归调用 do_scheduler。
         */
        if (prev->status == TASK_READY) {
            return; /* prev 是唯一可运行任务，继续执行 */
        }
        /* prev 不是可运行的（可能 BLOCKED/EXITED），尝试切换到 shell（pcb[1]）
         * 如果 shell 不存在或不可用则回退到 pid0（idle）。
         */
        // if (1 < NUM_MAX_TASK && pcb[1].status != TASK_UNUSED && &pcb[1] != prev) {
        //     pcb_t *shell = &pcb[1];
        //     shell->status = TASK_RUNNING;
        //     current_running = shell;
        //     switch_to(prev, shell);
        // } else if (&pid0_pcb != prev) {
        //     pcb_t *idle = &pcb[0];
        //     idle->status = TASK_RUNNING;
        //     current_running = idle;
        //     switch_to(prev, idle);
        // }
        // return;
        do_scheduler();
    }

    next_node = list_pop(&ready_queue);
    current_running = list_entry(next_node, pcb_t, list);
    current_running->status = TASK_RUNNING;

    // TODO: [p2-task1] switch_to current_running
    switch_to(prev, current_running);
}

flight_info_t flights[NUM_MAX_TASK];
const int MAXTIMESLICE = 8;
int isinit = 1;

// void do_scheduler(void)
// {
//     pcb_t *prev = current_running;
//     list_node_t *next_node;
//     if(prev->status==TASK_RUNNING)  // 处理主动中断的情况
//     {
//         list_add_tail(&prev->list, &ready_queue);   // 轮转式调度
//         prev->status = TASK_READY;
//     }
//     if(list_empty(&ready_queue))
//     {
//         do_scheduler(); // nothing to do, maybe dangerous
//         return;
//     }
//     get_proper_task(&ready_queue);
//     next_node = list_pop(&ready_queue);
//     current_running = list_entry(next_node, pcb_t, list);
//     current_running->status = TASK_RUNNING;
//     int ts = flights[current_running->pid].timeslice;
//     if (ts <= 0 || current_running->pid <= 0 || current_running->pid >= NUM_MAX_TASK) ts = 1;
//     bios_set_timer(get_ticks() + TIMER_INTERVAL * ts);
//     switch_to(prev, current_running);
// }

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
        list_add_tail(pcb_node, queue);
        list_entry(pcb_node, pcb_t, list)->status = TASK_BLOCKED;
        /* release guard before scheduling */
        spin_lock_release(lock);
        do_scheduler();
        /* reacquire guard after being unblocked */
        spin_lock_acquire(lock);
    } else {
        list_add_tail(pcb_node, queue);
        list_entry(pcb_node, pcb_t, list)->status = TASK_BLOCKED;
        do_scheduler();
    }
}

void do_unblock(list_node_t *pcb_node) {
    // TODO: [p2-task2] unblock the `pcb` from the block queue
    list_add_tail(pcb_node, &ready_queue);
    list_entry(pcb_node, pcb_t, list)->status = TASK_READY;
}

// [p2-task5] designed by myself, used in fly1.c ~ fly5.c to upload current position of plane

void set_sche_workload(int remain_length, int check2end) {
    pcb_t *p = current_running;
    flights[p->pid].progress = (remain_length >= check2end) ? (remain_length - check2end) * 3600 / (60 - check2end) : remain_length * 3600 / check2end;
    flights[p->pid].needstop = (flights[p->pid].stage == 1 && remain_length == 0) || (flights[p->pid].stage == 0 && remain_length == check2end);
}

void get_proper_task(list_head *rdq) {
    int maxremain = -1;
    int correspid = 1; // default pid=1
    pcb_t *p;
    flight_info_t *f;
    if (isinit) {
        // 初始化各个 flight_info 结构体
        list_for_each_entry(p, rdq, list) {
            flights[p->pid].progress = 3600;
            flights[p->pid].needstop = 0;
            flights[p->pid].stage = 0;
            flights[p->pid].timeslice = 1;
        }
        isinit = 0;
    }
    list_for_each_entry(p, rdq, list) {
        f = &flights[p->pid];
        if (f->needstop) // skip those need to stop
            continue;
        if (f->progress > maxremain) // 如果长度多于当前最大值，更新
        {
            maxremain = f->progress;
            correspid = p->pid;
        }
    }
    if (maxremain <= 0) // all need to stop
    {
        // reset all needstop flags
        list_for_each_entry(p, rdq, list) {
            flights[p->pid].progress = 3600;
            flights[p->pid].stage ^= 1; // switch stage
            flights[p->pid].needstop = 0;
            flights[p->pid].timeslice = 1; // reset timeslice
        }
        return;
    }
    list_for_each_entry(p, rdq, list) {
        f = &flights[p->pid];
        if (p->pid == correspid) {
            int newts = f->timeslice * 2;
            if (newts > MAXTIMESLICE)
                newts = MAXTIMESLICE;
            f->timeslice = newts;
        } else {
            int newts = f->timeslice / 2;
            if (newts < 1)
                newts = 1;
            f->timeslice = newts;
        }
    }
    if (correspid >= 0) {
        list_for_each_entry(p, rdq, list) {
            if (p->pid == correspid) {
                /* 把 p->list 从队列中摘下并加到头部（list_add = add at head） */
                list_delete(&p->list);
                list_add_head(&p->list, rdq); /* list_add 插入在 rdq head 之后，成为队首 */
                break;
            }
        }
    }
    return;
}

// [p3-task1] syscall related.
pid_t do_exec(char *name, int argc, char **argv) {
    ptr_t entry = load_task_img(name);
    if (!entry) {
        printl("Error: load task image %s failed!\n", name);
        return 0;
    }
    // find a free pcb (scan from 1..NUM_MAX_TASK-1)
    int i;
    for (i = 1; i < NUM_MAX_TASK; i++) {
        if (!pcb_used[i])
            break;
    }
    if (i == NUM_MAX_TASK) {
        printl("Error: no free pcb for new task %s!\n", name);
        return 0;
    }
    if (argv[argc - 1][0] == '&' && argv[argc - 1][1] == '\0')
        argc--; // remove '&' from argv
    return initpcb(i, entry, name, argc, argv);
}

void do_exit() {
    do_kill(current_running->pid);
    do_scheduler();
}

int do_kill(pid_t pid) { // 杀死进程即为将其状态设为 ZOMBIE 并从就绪队列中删除
    // 杀死进程并回收资源（资源回收均暂时无法做到）
    for (int i = 1; i < NUM_MAX_TASK; i++) {
        if (pcb[i].status != TASK_UNUSED) {
            if (pcb[i].pid == pid) {
                pcb[i].status = TASK_ZOMBIE;
                list_delete(&pcb[i].list); // 将其从就绪队列中删除

                // wakeup all the node blocked on wait_list
                list_node_t *node;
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
        if (pcb[i].status == TASK_UNUSED)
            continue;
        if (pcb[i].pid != pid)
            continue;

        /* If child is not yet a zombie, block current process on child's wait_list. */
        while (pcb[i].status != TASK_ZOMBIE) {
            printl("Now pid is %d, current_running pid is %d\n", pid, current_running->pid);
            do_block(&current_running->list, &pcb[i].wait_list, NULL);
            /* when unblocked, re-check status */
        }

        /* Child is ZOMBIE: perform cleanup and free PCB slot */
        pcb[i].status = TASK_ZOMBIE; // 不能直接设置为 UNUSED，因为还未被回收（p4 p5不知道哪个，但是实现了虚拟内存之后再做处理）
        // pcb_used[i] = 0;    // 暂时先对此不做处理
        return pid;
    }
    return 0;
}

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

void do_process_show() {
    // have bug: i 不再表示 pid
    printk("[Process Table]\n");
    for (int i = 0, j = 1; i < NUM_MAX_TASK; i++) {
        if (pcb[i].status != TASK_UNUSED) {
            printk("[%02d]  PID : %02d  STATUS : %s\n", j++, pcb[i].pid, status_str[pcb[i].status]);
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

    return 0;
}
