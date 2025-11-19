#include <common.h>
#include <asm.h>
#include <asm/unistd.h>
#include <os/loader.h>
#include <os/irq.h>
#include <os/sched.h>
#include <os/lock.h>
#include <os/kernel.h>
#include <os/task.h>
#include <os/string.h>
#include <os/mm.h>
#include <os/time.h>
#include <os/self.h>
#include <sys/syscall.h>
#include <screen.h>
#include <printk.h>
#include <assert.h>
#include <type.h>
#include <csr.h>

#define TASK_MEM_ENTRY (TASK_MEM_BASE + TASK_SIZE * TASK_MAXNUM)    // 0x52100000
#define TASK_INFO_STORE_ADDR 0x502001f4

extern void ret_from_exception();

// Task info array
task_info_t tasks[TASK_MAXNUM];

static void init_jmptab(void)
{
    volatile long (*(*jmptab))() = (volatile long (*(*))())KERNEL_JMPTAB_BASE;

    jmptab[CONSOLE_PUTSTR]  = (volatile long (*)())port_write;
    jmptab[CONSOLE_PUTCHAR] = (volatile long (*)())port_write_ch;
    jmptab[CONSOLE_GETCHAR] = (volatile long (*)())port_read_ch;
    jmptab[SD_READ]         = (volatile long (*)())sd_read;
    jmptab[QEMU_LOGGING]    = (volatile long (*)())qemu_logging;
    jmptab[SET_TIMER]       = (volatile long (*)())set_timer;
    jmptab[READ_FDT]        = (volatile long (*)())read_fdt;
    jmptab[MOVE_CURSOR]     = (volatile long (*)())screen_move_cursor;
    jmptab[PRINT]           = (volatile long (*)())printk;
    jmptab[YIELD]           = (volatile long (*)())do_scheduler;
    jmptab[MUTEX_INIT]      = (volatile long (*)())do_mutex_lock_init;
    jmptab[MUTEX_ACQ]       = (volatile long (*)())do_mutex_lock_acquire;
    jmptab[MUTEX_RELEASE]   = (volatile long (*)())do_mutex_lock_release;

    // TODO: [p2-task1] (S-core) initialize system call table.
    jmptab[WRITE]           = (volatile long (*)())screen_write;
    jmptab[REFLUSH]         = (volatile long (*)())screen_reflush;
    jmptab[SD_WRITE]        = (volatile long (*)())sd_write;
}

static void init_task_info()    // only read task list
{
    // TODO: [p1-task4] Init 'tasks' array via reading app-info sector
    // NOTE: You need to get some related arguments from bootblock first
    int taskinfo_addr = *(volatile int *)TASK_INFO_STORE_ADDR;
    int tasknum = *(volatile int *)(TASK_INFO_STORE_ADDR + 4);
    int start_sector = taskinfo_addr / SECTOR_SIZE;
    int bytes_offset = taskinfo_addr % SECTOR_SIZE;
    int end_addr = taskinfo_addr + tasknum * sizeof(task_info_t);
    int end_sector = ((end_addr) / SECTOR_SIZE) + ((end_addr) % SECTOR_SIZE != 0);
    // here we read task info array and batch file into memory, which is convenient for batch writeback.
    bios_sd_read(TASK_MEM_ENTRY, end_sector - start_sector, start_sector);
    memcpy((uint8_t *)tasks, (uint8_t *)((uintptr_t)(TASK_MEM_ENTRY + bytes_offset)), tasknum * sizeof(task_info_t));
    for (int i = 0; i < tasknum; i++) {
        printl("task %d: name=%s, store_addr=0x%x, size=%d, entry=0x%x\n",
               i, tasks[i].task_name, tasks[i].store_addr,
               tasks[i].task_size, (uint64_t)tasks[i].entry);
    }
}

/************************************************************/
static void init_pcb_stack(
    ptr_t kernel_stack, ptr_t user_stack, ptr_t entry_point,
    pcb_t *pcb)
{
     /* TODO: [p2-task3] initialization of registers on kernel stack
      * HINT: sp, ra, sepc, sstatus
      * NOTE: To run the task in user mode, you should set corresponding bits
      *     of sstatus(SPP, SPIE, etc.).
      */
    // 在当前任务的内核栈栈顶，为 特权切换 时所需的 寄存器上下文 及 指示寄存器 分配空间
    regs_context_t *pt_regs =
        (regs_context_t *)(kernel_stack - sizeof(regs_context_t));

    memset(pt_regs, 0, sizeof(regs_context_t)); // 清空特权切换寄存器上下文
    pt_regs->regs[2]    = (reg_t) user_stack;           // 设置 sp 为用户栈指针
    pt_regs->regs[4]    = (reg_t) pcb;                  // tp 指向当前进程 PCB
    pt_regs->sepc       = (reg_t) entry_point;          // 设置程序入口地址
    pt_regs->sstatus    = (reg_t) (SR_SPIE & ~SR_SPP);  // 设置 sstatus，启用用户态中断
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
    pt_switchto->regs[0] = (reg_t) ret_from_exception;  // 设置返回地址为异常处理返回点
    pt_switchto->regs[1] = (reg_t) pt_switchto;         // 设置栈指针指向寄存器上下文

    /* 初始化 PCB */
    pcb->kernel_sp  = (reg_t) pt_switchto;  // 设置内核栈指针指向任务切换上下文
    pcb->user_sp    = (reg_t) user_stack;   // 设置用户栈指针指向用户栈顶
}

static void init_pcb(void)
{
    /* TODO: [p2-task1] load needed tasks and init their corresponding PCB */
    // char needed_task_name[][32] = {"fly1", "fly2", "fly3", "fly4", "fly5"}; // [p2-task5]
    // char needed_task_name[][32] = {"print1", "print2", "lock1", "lock2", "sleep", "timer", "fly"};  // [p2-task4]
    // char needed_task_name[][32] = {"print1", "print2"};
    char needed_task_name[][32] = {"shell"};
    int entry;
    for (int i = 1; i <= sizeof(needed_task_name) / 32; i++){
        pcb[i].pid = process_id++;
        pcb[i].status = TASK_READY;
        entry = load_task_img(needed_task_name[i - 1]);
        printl("> [INIT] Load task %s, entry point = 0x%x\n", needed_task_name[i - 1], entry);
        init_pcb_stack(
            allocKernelPage(1) + PAGE_SIZE,
            allocUserPage(1) + PAGE_SIZE,
            entry, 
            pcb + i
        );
        list_add_tail(&pcb[i].list, &ready_queue);
    }
    printl("> [INIT] PCB initialization completed.\n");
    printl("Ready queue:");
    list_node_t* node;
    list_for_each(node, &ready_queue)
    {
        pcb_t* p = list_entry(node, pcb_t, list);
        printl("%d ", p->pid);
    }
    printl("\n");
    pcb[0] = pid0_pcb;

    /* TODO: [p2-task1] remember to initialize 'current_running' */
    asm volatile("mv tp, %0" : :"r"(pcb));  // 设置当前运行的 PCB 为 pid0_pcb
    current_running->status = TASK_BLOCKED; // to stop pcb0 from being pushed into ready_queue

}

static void init_syscall(void)
{
    // TODO: [p2-task3] initialize system call table.
    syscall[SYSCALL_SLEEP]              = (long (*)())do_sleep;
    syscall[SYSCALL_YIELD]              = (long (*)())do_scheduler;
    syscall[SYSCALL_WRITE]              = (long (*)())screen_write;
    syscall[SYSCALL_CURSOR]             = (long (*)())screen_move_cursor;
    syscall[SYSCALL_REFLUSH]            = (long (*)())screen_reflush;
    syscall[SYSCALL_GET_TIMEBASE]       = (long (*)())get_time_base;
    syscall[SYSCALL_GET_TICK]           = (long (*)())get_ticks;
    syscall[SYSCALL_LOCK_INIT]          = (long (*)())do_mutex_lock_init;
    syscall[SYSCALL_LOCK_ACQ]           = (long (*)())do_mutex_lock_acquire;
    syscall[SYSCALL_LOCK_RELEASE]       = (long (*)())do_mutex_lock_release;
    // TODO: [p2-task5] initialize other syscalls.
    syscall[SYSCALL_SET_SCHE_WORKLOAD]  = (long (*)())set_sche_workload;
    // TODO: [p3] initialize other syscalls.
    syscall[SYSCALL_EXEC]               = (long (*)())do_exec;
    syscall[SYSCALL_EXIT]               = (long (*)())do_exit;
    syscall[SYSCALL_KILL]               = (long (*)())do_kill;
    syscall[SYSCALL_WAITPID]            = (long (*)())do_waitpid;
    syscall[SYSCALL_PS]                 = (long (*)())do_process_show;
    syscall[SYSCALL_GETPID]             = (long (*)())do_getpid;
    syscall[SYSCALL_READCH]             = (long (*)())port_read_ch; // not use "bios_getchar" because it comes from jmptab
    syscall[SYSCALL_CLEAR]              = (long (*)())screen_clear;
}
/************************************************************/

int main()
{
    // Init jump table provided by kernel and bios(ΦωΦ)
    init_jmptab();

    // Init task information (〃'▽'〃)
    init_task_info();

    // Init Process Control Blocks |•'-'•) ✧
    init_pcb();
    printk("> [INIT] PCB initialization succeeded.\n");

    // Read CPU frequency (｡•ᴗ-)_
    time_base = bios_read_fdt(TIMEBASE);
    printl("Time is set to %d Hz\n", time_base);

    // Init lock mechanism o(´^｀)o
    init_locks();
    printk("> [INIT] Lock mechanism initialization succeeded.\n");

    // Init interrupt (^_^)
    init_exception();
    printk("> [INIT] Interrupt processing initialization succeeded.\n");

    // Init system call table (0_0)
    init_syscall();
    printk("> [INIT] System call initialized successfully.\n");

    // Init screen (QAQ)
    init_screen();
    printk("> [INIT] SCREEN initialization succeeded.\n");

    // TODO: [p2-task4] Setup timer interrupt and enable all interrupt globally
    // NOTE: The function of sstatus.sie is different from sie's
    bios_set_timer(get_ticks() + TIMER_INTERVAL);   // 默认设置定时器为下一次时间中断，需要设置，不然上板测试 [p2-t5] 时无响应
    enable_interrupt();                             // 全局开启中断(设置SSTATUS寄存器的SIE位)

    // TODO: Load tasks by either task id [p1-task3] or task name [p1-task4],
    //   and then execute them.
    while (1)
    {
        // If you do non-preemptive scheduling, it's used to surrender control
        // do_scheduler();
        // If you do preemptive scheduling, they're used to enable CSR_SIE and wfi
        enable_preempt();
        asm volatile("wfi");
    }
    // // Infinite while loop, where CPU stays in a low-power state (QAQQQQQQQQQQQ)
    // while (1)
    // {
    //     asm volatile("wfi");
    // }

    return 0;
}
