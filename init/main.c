#include <asm.h>
#include <asm/unistd.h>
#include <common.h>
#include <csr.h>
#include <e1000.h>
#include <os/fs.h>
#include <os/ioremap.h>
#include <os/irq.h>
#include <os/kernel.h>
#include <os/loader.h>
#include <os/lock.h>
#include <os/mm.h>
#include <os/net.h>
#include <os/sched.h>
#include <os/string.h>
#include <os/task.h>
#include <os/time.h>
#include <plic.h>
#include <printk.h>
#include <screen.h>
#include <sys/syscall.h>
#include <type.h>
// #include <assert.h> // for not used warning

// Task info array
task_info_t tasks[TASK_MAXNUM];

static void init_jmptab(void) {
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
    jmptab[WRITE]    = (volatile long (*)())screen_write;
    jmptab[REFLUSH]  = (volatile long (*)())screen_reflush;
    jmptab[SD_WRITE] = (volatile long (*)())sd_write;
}

static void init_task_info() // only read task list
{
    // TODO: [p1-task4] Init 'tasks' array via reading app-info sector
    // NOTE: You need to get some related arguments from bootblock first
    static uint8_t tmpbuf[2048]; // temporary buffer to load task info and batch file, 2KB is enough
    int taskinfo_addr = *(volatile int *)TASK_INFO_STORE_ADDR;
    int tasknum       = *(volatile int *)(TASK_INFO_STORE_ADDR + 4);
    int start_sector  = taskinfo_addr / SECTOR_SIZE;
    int bytes_offset  = taskinfo_addr % SECTOR_SIZE;
    int end_addr      = taskinfo_addr + tasknum * sizeof(task_info_t);
    int end_sector    = ((end_addr) / SECTOR_SIZE) + ((end_addr) % SECTOR_SIZE != 0);
    // here we read task info array and batch file into memory, which is convenient for batch writeback.
    bios_sd_read((unsigned long)tmpbuf, end_sector - start_sector, start_sector);
    memcpy((uint8_t *)tasks, (uint8_t *)(tmpbuf + bytes_offset), tasknum * sizeof(task_info_t));
    for (int i = 0; i < tasknum; i++) {
        printl("task %d: name=%s, store_addr=0x%x, filesize=%d, memsz=%d, entry=0x%x\n",
               i, tasks[i].task_name, tasks[i].store_addr,
               tasks[i].task_size, tasks[i].task_memsz, (uint64_t)tasks[i].entry);
    }
}

/************************************************************/
static void init_pcb(void) {
    /* TODO: [p2-task1] load needed tasks and init their corresponding PCB */
    pcb[0] = pid0pcb[0]; // 初始化 pid0pcb 到 pcb[0]
    INIT_LIST_HEAD(&pcb[0].wait_list);
    INIT_LIST_HEAD(&pcb[0].list);
    INIT_LIST_HEAD(&pcb[0].used_pageframes);
    INIT_LIST_HEAD(&pcb[0].swapped_pageframes);
    /* TODO: [p2-task1] remember to initialize 'current_running' */
    asm volatile("mv tp, %0" : : "r"(&pcb[0])); // 设置主核当前运行的 PCB 为 pcb[0]
}

static void init_needed_task(void) {
    char needed_task_name[][32] = {"shell"};
    for (int i = 1; i <= sizeof(needed_task_name) / 32; i++) {
        initpcb(i, needed_task_name[i - 1], 0, NULL);
    }
}

static void init_syscall(void) {
    // TODO: [p2-task3] initialize system call table.
    syscall[SYSCALL_SLEEP]        = (long (*)())do_sleep;
    syscall[SYSCALL_YIELD]        = (long (*)())do_scheduler;
    syscall[SYSCALL_WRITE]        = (long (*)())screen_write;
    syscall[SYSCALL_CURSOR]       = (long (*)())screen_move_cursor;
    syscall[SYSCALL_REFLUSH]      = (long (*)())screen_reflush;
    syscall[SYSCALL_GET_TIMEBASE] = (long (*)())get_time_base;
    syscall[SYSCALL_GET_TICK]     = (long (*)())get_ticks;
    syscall[SYSCALL_LOCK_INIT]    = (long (*)())do_mutex_lock_init;
    syscall[SYSCALL_LOCK_ACQ]     = (long (*)())do_mutex_lock_acquire;
    syscall[SYSCALL_LOCK_RELEASE] = (long (*)())do_mutex_lock_release;
    // TODO: [p3] initialize other syscalls.
    syscall[SYSCALL_EXEC]           = (long (*)())do_exec;
    syscall[SYSCALL_EXIT]           = (long (*)())do_exit;
    syscall[SYSCALL_KILL]           = (long (*)())do_kill;
    syscall[SYSCALL_WAITPID]        = (long (*)())do_waitpid;
    syscall[SYSCALL_PS]             = (long (*)())do_process_show;
    syscall[SYSCALL_GETPID]         = (long (*)())do_getpid;
    syscall[SYSCALL_READCH]         = (long (*)())port_read_ch; // not use "bios_getchar" because it comes from jmptab
    syscall[SYSCALL_CLEAR]          = (long (*)())screen_clear;
    syscall[SYSCALL_BARR_INIT]      = (long (*)())do_barrier_init;
    syscall[SYSCALL_BARR_WAIT]      = (long (*)())do_barrier_wait;
    syscall[SYSCALL_BARR_DESTROY]   = (long (*)())do_barrier_destroy;
    syscall[SYSCALL_COND_INIT]      = (long (*)())do_condition_init;
    syscall[SYSCALL_COND_WAIT]      = (long (*)())do_condition_wait;
    syscall[SYSCALL_COND_SIGNAL]    = (long (*)())do_condition_signal;
    syscall[SYSCALL_COND_BROADCAST] = (long (*)())do_condition_broadcast;
    syscall[SYSCALL_COND_DESTROY]   = (long (*)())do_condition_destroy;
    syscall[SYSCALL_MBOX_OPEN]      = (long (*)())do_mbox_open;
    syscall[SYSCALL_MBOX_CLOSE]     = (long (*)())do_mbox_close;
    syscall[SYSCALL_MBOX_SEND]      = (long (*)())do_mbox_send;
    syscall[SYSCALL_MBOX_RECV]      = (long (*)())do_mbox_recv;
    // TODO: [p5] network syscalls
    syscall[SYSCALL_NET_SEND] = (long (*)())do_net_send;
    syscall[SYSCALL_NET_RECV] = (long (*)())do_net_recv;
    // TODO: [p6] filesystem syscalls
    syscall[SYSCALL_FS_MKFS]   = (long (*)())do_mkfs;
    syscall[SYSCALL_FS_STATFS] = (long (*)())do_statfs;
    syscall[SYSCALL_FS_CD]     = (long (*)())do_cd;
    syscall[SYSCALL_FS_MKDIR]  = (long (*)())do_mkdir;
    syscall[SYSCALL_FS_RMDIR]  = (long (*)())do_rmdir;
    syscall[SYSCALL_FS_LS]     = (long (*)())do_ls;
    syscall[SYSCALL_FS_TOUCH]  = (long (*)())do_touch;
    syscall[SYSCALL_FS_CAT]    = (long (*)())do_cat;
    syscall[SYSCALL_FS_OPEN]   = (long (*)())do_open;
    syscall[SYSCALL_FS_READ]   = (long (*)())do_read;
    syscall[SYSCALL_FS_WRITE]  = (long (*)())do_write;
    syscall[SYSCALL_FS_CLOSE]  = (long (*)())do_close;
    syscall[SYSCALL_FS_LN]     = (long (*)())do_ln;
    syscall[SYSCALL_FS_RM]     = (long (*)())do_rm;
    syscall[SYSCALL_FS_LSEEK]  = (long (*)())do_lseek;
    // self-defined syscalls
    syscall[SYSCALL_TASKS]           = (long (*)())print_task_info;
    syscall[SYSCALL_TASKSET]         = (long (*)())do_taskset;
    syscall[SYSCALL_NET_RECV_STREAM] = (long (*)())do_net_recv_stream;
}

int main() {
    uint64_t hartid = get_current_cpu_id();
    if (hartid) {
        // secondary core just setup exception and idle
        lock_kernel();
        PTE *physicalPTE = (PTE *)(0xffffffc051000000);
        PTE *pmd         = (PTE *)pa2kva(get_pa(physicalPTE[1]));
        bzero(pmd + 128, sizeof(PTE) * 8); // 清除之前的物理映射(L1)
        physicalPTE[1] = 0;                // 取消之前的物理映射(L2)
        setup_exception();                 // 此处还原 stvec 为中断处理入口
        // 初始化副核的 pid0pcb
        INIT_LIST_HEAD(&pid0pcb[hartid].wait_list);
        INIT_LIST_HEAD(&pid0pcb[hartid].list);
        INIT_LIST_HEAD(&pid0pcb[hartid].used_pageframes);
        INIT_LIST_HEAD(&pid0pcb[hartid].swapped_pageframes);
        asm volatile("mv tp, %0" : : "r"(&pid0pcb[hartid])); // 设置当前运行的 PCB 为 pid0pcb[hartid]，与主核不同
        unlock_kernel();
        printk("> [INIT] Core %d initialization succeeded.\n", hartid);
        enable_interrupt();
        bios_set_timer(get_ticks() + TIMER_INTERVAL); // 定时器应该是每个核都有一个，分别设置

        while (1) {
            enable_preempt(); // 保险起见
            asm volatile("wfi");
        }
    }
    // Init jump table provided by kernel and bios(ΦωΦ)
    init_jmptab();

    // Init task information (〃'▽'〃)
    init_task_info();

    // Initialize physical memory management (o゜▽゜)o☆
    init_pages_lists();

    // Init Process Control Blocks |•'-'•) ✧
    init_pcb();
    printk("> [INIT] PCB initialization succeeded.\n");

    // Read Flatten Device Tree (｡•ᴗ-)_
    time_base = bios_read_fdt(TIMEBASE);
    printl("Time is set to %d Hz\n", time_base);

    // e1000              = (volatile uint8_t *)bios_read_fdt(ETHERNET_ADDR);
    // uint64_t plic_addr = bios_read_fdt(PLIC_ADDR);
    // uint32_t nr_irqs   = (uint32_t)bios_read_fdt(NR_IRQS);
    // printk("> [INIT] e1000: %lx, plic_addr: %lx, nr_irqs: %lx.\n", e1000, plic_addr, nr_irqs);

    // // IOremap
    // plic_addr = (uintptr_t)ioremap((uint64_t)plic_addr, 0x4000 * NORMAL_PAGE_SIZE);
    // e1000     = (uint8_t *)ioremap((uint64_t)e1000, 8 * NORMAL_PAGE_SIZE);
    // printk("> [INIT] IOremap initialization succeeded.\n");

    // For [p5-task1]
    // note: init_needed_task MUST be put after IOremap,
    //       since IOremap records IO page table in pgdir,
    //       and the pgdir is shared with shell in init_needed_task
    init_needed_task();
    printk("> [INIT] Needed tasks initialization succeeded.\n");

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
    init_exception(); // 此处设置了 stvec 为中断处理入口而非 kernel
    printk("> [INIT] Interrupt processing initialization succeeded.\n");

    // // TODO: [p5-task4] Init plic
    // plic_init(plic_addr, nr_irqs);
    // // printk("> [INIT] PLIC initialized successfully. addr = 0x%lx, nr_irqs=0x%x\n", plic_addr, nr_irqs);

    // // Init network device
    // e1000_init();
    // printk("> [INIT] E1000 device initialized successfully.\n");

    // Init system call table (0_0)
    init_syscall();
    printk("> [INIT] System call initialized successfully.\n");

    // Init screen (QAQ)
    init_screen();
    printk("> [INIT] SCREEN initialization succeeded.\n");

    // Init file system (>_<) -- [p6-task1]
    check_fs(); // 相关调试信息已经在 check_fs 中打印

    printk("> [INIT] Core %d initialization succeeded.\n", hartid);
    /// 上面的初始化产生的效果作用于所有核心(init_pcb除外)
    smp_init(); // 多核初始化，唤醒其他核

    // TODO: [p2-task4] Setup timer interrupt and enable all interrupt globally
    // NOTE: The function of sstatus.sie is different from sie's
    enable_interrupt();                           // 全局开启中断(设置SSTATUS寄存器的SIE位)
    bios_set_timer(get_ticks() + TIMER_INTERVAL); // 默认设置定时器为下一次时间中断，需要设置，不然上板测试 [p2-t5] 时无响应

    // TODO: Load tasks by either task id [p1-task3] or task name [p1-task4],
    //   and then execute them.
    while (1) { // Infinite while loop, where CPU stays in a low-power state (QAQQQQQQQQQQQ)
        // If you do non-preemptive scheduling, it's used to surrender control
        // do_scheduler();
        // If you do preemptive scheduling, they're used to enable CSR_SIE and wfi
        enable_preempt(); // 其实已经在smp_init里调用过一次了，这里再调用一次保险起见
        asm volatile("wfi");
    }

    return 0;
}
