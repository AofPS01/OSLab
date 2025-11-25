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
// #include <assert.h> // for not used warning
#include <type.h>
#include <csr.h>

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
static void init_pcb(void)
{
    /* TODO: [p2-task1] load needed tasks and init their corresponding PCB */
    // char needed_task_name[][32] = {"fly1", "fly2", "fly3", "fly4", "fly5"}; // [p2-task5]
    // char needed_task_name[][32] = {"print1", "print2", "lock1", "lock2", "sleep", "timer", "fly"};  // [p2-task4]
    // char needed_task_name[][32] = {"print1", "print2"};
    char needed_task_name[][32] = {"shell"};
    int entry;
    for (int i = 1; i <= sizeof(needed_task_name) / 32; i++){
        entry = load_task_img(needed_task_name[i - 1]);
        initpcb(i, entry, needed_task_name[i - 1], 0, NULL);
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
    INIT_LIST_HEAD(&pcb[0].wait_list);
    INIT_LIST_HEAD(&pcb[0].list);

    /* TODO: [p2-task1] remember to initialize 'current_running' */
    asm volatile("mv tp, %0" : :"r"(pcb));  // 设置当前运行的 PCB 为 pid0_pcb
    current_running->status = TASK_UNUSED;  // to stop pcb0 from being pushed into ready_queue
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
    syscall[SYSCALL_BARR_INIT]          = (long (*)())do_barrier_init;
    syscall[SYSCALL_BARR_WAIT]          = (long (*)())do_barrier_wait;
    syscall[SYSCALL_BARR_DESTROY]       = (long (*)())do_barrier_destroy;
    syscall[SYSCALL_COND_INIT]          = (long (*)())do_condition_init;
    syscall[SYSCALL_COND_WAIT]          = (long (*)())do_condition_wait;
    syscall[SYSCALL_COND_SIGNAL]        = (long (*)())do_condition_signal;
    syscall[SYSCALL_COND_BROADCAST]     = (long (*)())do_condition_broadcast;
    syscall[SYSCALL_COND_DESTROY]       = (long (*)())do_condition_destroy;
    syscall[SYSCALL_MBOX_OPEN]          = (long (*)())do_mbox_open;
    syscall[SYSCALL_MBOX_CLOSE]         = (long (*)())do_mbox_close;
    syscall[SYSCALL_MBOX_SEND]          = (long (*)())do_mbox_send;
    syscall[SYSCALL_MBOX_RECV]          = (long (*)())do_mbox_recv;
    syscall[SYSCALL_TASKS]              = (long (*)())print_task_info;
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

    // Init barriers constructs -- [p3-task2]
    init_barriers();
    printk("> [INIT] Barrier variables initialized.\n");

    // Init conditions constructs -- [p3-task2]
    init_conditions();
    printk("> [INIT] Condition variables initialized.\n");

    // Init mailbox constructs -- [p3-task2]
    init_mbox();
    printk("> [INIT] Mailbox variables initialized.\n");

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
