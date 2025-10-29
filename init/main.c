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

#define VERSION_BUF 50
#define TASK_MEM_ENTRY (TASK_MEM_BASE + TASK_SIZE * TASK_MAXNUM)    // 0x52100000
#define BATCH_MEM_ENTRY (TASK_MEM_ENTRY + GENERAL_SIZE)             // 0x52110000
#define FILE_STORE_FLAG 0x502001f0
// 0x502001f0, regard it as an unsigned int number (4 bytes),
// bit 0 : whether there is a batch file (1: yes, 0: no)

int version = 2; // version must between 0 and 9
char buf[VERSION_BUF];
int file_status;

extern void ret_from_exception();

// Task info array
task_info_t tasks[TASK_MAXNUM];
// batch_name_t batches[BATCH_TASK_MAXNUM];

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

static void init_task_info(int taskinfo_store_addr, int tasknum)    // only read task list
{
    // TODO: [p1-task4] Init 'tasks' array via reading app-info sector
    // NOTE: You need to get some related arguments from bootblock first
    int start_sector = taskinfo_store_addr / SECTOR_SIZE;
    int bytes_offset = taskinfo_store_addr % SECTOR_SIZE;
    int end_addr = taskinfo_store_addr + tasknum * sizeof(task_info_t);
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
    // 在内核栈顶为寄存器上下文分配空间
    regs_context_t *pt_regs =
        (regs_context_t *)(kernel_stack - sizeof(regs_context_t));

    memset(pt_regs, 0, sizeof(regs_context_t)); // 清空寄存器上下文
    pt_regs->regs[2] = user_stack;              // 设置用户栈指针
    pt_regs->regs[4]    = (reg_t) pcb;          // tp
    pt_regs->sepc = entry_point;                // 设置程序入口地址
    pt_regs->sstatus    = (reg_t) (SR_SPIE & ~SR_SPP);  // 设置 sstatus，启用用户态中断

    /* TODO: [p2-task1] set sp to simulate just returning from switch_to
     * NOTE: you should prepare a stack, and push some values to
     * simulate a callee-saved context.
     */
    // 紧挨着寄存器上下文存储任务切换上下文
    switchto_context_t *pt_switchto =
        (switchto_context_t *)((ptr_t)pt_regs - sizeof(switchto_context_t));
    
    memset(pt_switchto, 0, sizeof(switchto_context_t)); // 清空任务切换上下文
    // pt_switchto->regs[0] = (reg_t) ret_from_exception;  // 设置返回地址为异常处理返回点
    pt_switchto->regs[0] = (reg_t) entry_point;  // 设置返回地址为任务入口点 // 暂时这样设置，因为还没有实现异常返回
    pt_switchto->regs[1] = (reg_t) pt_switchto;         // 设置栈指针指向寄存器上下文

    /* 初始化 PCB */
    pcb->kernel_sp = (reg_t)pt_switchto;    // 设置内核栈指针
    pcb->user_sp = user_stack;
}

static void init_pcb(void)
{
    /* TODO: [p2-task1] load needed tasks and init their corresponding PCB */
    char needed_task_name[][32] = {"print1", "print2", "lock1", "lock2", "fly"};
    // char needed_task_name[][32] = {"print1", "print2"};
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
    pcb[0] = pid0_pcb;

    /* TODO: [p2-task1] remember to initialize 'current_running' */
    asm volatile("mv tp, %0" : :"r"(pcb));  // 设置当前运行的 PCB 为 pid0_pcb
    current_running->status = TASK_BLOCKED; // to stop pcb0 from being pushed into ready_queue

}

static void init_syscall(void)
{
    // TODO: [p2-task3] initialize system call table.
}
/************************************************************/

int main(int taskinfo_store_addr, int tasknum)
{
    // Init jump table provided by kernel and bios(ΦωΦ)
    init_jmptab();

    // Init task information (〃'▽'〃)
    init_task_info(taskinfo_store_addr, tasknum);
    // file_status = *(volatile int *)(FILE_STORE_FLAG);

    // Init Process Control Blocks |•'-'•) ✧
    init_pcb();
    printk("> [INIT] PCB initialization succeeded.\n");

    // Read CPU frequency (｡•ᴗ-)_
    time_base = bios_read_fdt(TIMEBASE);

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
    


    // TODO: Load tasks by either task id [p1-task3] or task name [p1-task4],
    //   and then execute them.
    // int ch;
    // char cmd_buf[128] = "\0";
    // int cmd_pos = 0;
    // int batch_store_addr = taskinfo_store_addr + tasknum * sizeof(task_info_t);
    // int batch_start_sector = (batch_store_addr) / SECTOR_SIZE;
    // int batch_offset = (batch_store_addr) % SECTOR_SIZE;
    // int batch_end_sector = NBYTES2SEC(batch_store_addr + sizeof(batches));
    // int batch_mem_store = BATCH_MEM_ENTRY + batch_offset;
    // int batch_num = 0;
    // int didntread = 1; // whether sd_read batch file, only once
    // char temp[BATCH_TASK_NAME_MAXLEN];
    // uint64_t entry = 0;
    while (1)
    {
        // If you do non-preemptive scheduling, it's used to surrender control
        do_scheduler();

        // If you do preemptive scheduling, they're used to enable CSR_SIE and wfi
        // enable_preempt();

    //     print("> ");
    //     ch = inputc();
    //     newline();
    //     switch (ch) {
    //         case 'h': help(); break;    // help
    //         case 'c': clr(); break;     // clear screen
    //         case 'v': printd(anl("Hello OS!\n\rVersion: %d"), version); break; // show version
    //         case '\n': case '\r': break;    // newline(); break;
    //         case 'p': println(cmd_buf); break;  // print command buffer
    //         case 'l': // list tasks
    //             println("-- Task List --");
    //             println("0. .batch");
    //             for (int i = 0; i < TASK_MAXNUM; ++i) {
    //                 if (tasks[i].task_name[0] != '\0') {
    //                     printd("%d. ", i + 1);
    //                     println(tasks[i].task_name);
    //                 }
    //             }
    //             println("---------------");
    //             break;
    //         case '.': // run tasks, like "source" in Linux
    //             entry = load_task_img(cmd_buf);
    //             if (entry != 0) {
    //                 // Jump to the entry point of the user program
    //                 void (*user_prog)() = (void (*)())entry;
    //                 user_prog();
    //                 newline();
    //             }
    //             else {
    //                 prints("%s is an invalid task name!\n\r", cmd_buf);
    //             }
    //             break;
    //         case '/': // echo & input command(temporarily)
    //             while (ch = inputcn(), ch != '\n' && ch != '\r') {
    //                 if (ch == 27) {
    //                     cmd_pos = 0;
    //                     print("\n\r^[Escape] Cancelled");
    //                     break;
    //                 }
    //                 else if (ch == 127) { // Backspace (find)
    //                     if (cmd_pos > 0) {
    //                         cmd_pos--;
    //                         backspace();
    //                     }
    //                     else alarm(); // actually it doesn't bell
    //                 }
    //                 else if (ch >= 32 && ch <= 126) { // Printable characters
    //                     if (cmd_pos < sizeof(cmd_buf) - 1) {
    //                         cmd_buf[cmd_pos++] = (char)ch;
    //                         outputc(ch);
    //                     }
    //                     else {
    //                         print("\n\rCommand buffer full!\n\r");
    //                         print(cmd_buf);
    //                     }
    //                 }
    //             }
    //             cmd_buf[cmd_pos] = '\0';
    //             print(cmd_pos ? "\n\rStored successfully!\n\r" : "\n\r");
    //             cmd_pos = 0;
    //             break;
    //         case 'b': // start batch engine
    //         if (file_status & 0x1){
    //             if (didntread) bios_sd_read(BATCH_MEM_ENTRY, batch_end_sector - batch_start_sector, batch_start_sector);
    //             memcpy((uint8_t *)batches, (uint8_t *)((uintptr_t)(batch_mem_store)), sizeof(batches));
    //             batch_num = get_batch_num((char *)batches[0].batchname);
    //         } else {
    //             memset(batches, 0xFF, sizeof(batches)); // set all to invalid
    //             batch_num = 0;
    //         }
    //             println("------ Batch Engine Started ------");
    //             batch("version");
    //             batch("help");
    //             println("----------------------------------");
    //         while (1) {
    //             print("batch> ");
    //             ch = inputc();
    //             newline();
    //             if (ch == 27 || ch == 'q') break;   // Escape or 'q' to quit
    //         switch (ch) {
    //             case 'h': batch("help"); break; // help
    //             case 'v': batch("version"); break; // show version
    //             case 'c': clr(); break;     // clear screen
    //             case '\n': case '\r': break;// newline(); break;
    //             case 'l': // list all tasks
    //                 println("-- Task List --");
    //                 println("0. .batch");
    //                 for (int i = 0; i < tasknum; ++i) {
    //                     printd("%d. ", i + 1);
    //                     println(tasks[i].task_name);
    //                 }
    //                 println("---------------");
    //                 break;
    //             case 'p': // list tasks in batch
    //                 println("-- Batch Task List --");
    //                 println("Batch file name: .batch");
    //                 printd("Total %d tasks in batch file:\n\r", batch_num);
    //                 for (int i = 0; i < batch_num; ++i) {
    //                     printd("%d. ", i + 1);
    //                     get_batch_name(temp, batches[i].batchname);
    //                     println(temp);
    //                 }
    //                 println("---------------------");
    //                 break;
    //             case 'r': // run tasks in batch
    //                 println("-- Start Running Batch Tasks --");
    //                 for (int i = 0; i < batch_num; ++i) {
    //                     get_batch_name(temp, batches[i].batchname);
    //                     entry = load_task_img(temp);
    //                     if (entry != 0) {
    //                         prints("*Running task %s...\n\r\n\r", temp);
    //                         void (*user_prog)() = (void (*)())entry;
    //                         user_prog();
    //                         prints("\n\r*Task %s finished.\n\r", temp);
    //                         printd("*Processed %d", i + 1);
    //                         printd("/%d tasks in batch file.\n\r", batch_num);
    //                     }
    //                     else {
    //                         prints("*%s is an invalid task name!\n\r", temp);
    //                     }
    //                     println("------------------------------");
    //                 }
    //                 printd("All %d tasks in batch file executed.\n\r", batch_num);
    //                 break;
    //             case 'w': // write back batch file to disk
    //                 printd("Input your batch tasks number (max %d): ", BATCH_TASK_MAXNUM);
    //                 int new_batch_num = inputd();
    //                 if (new_batch_num == 0) {
    //                     print("No task in batch file now.\n\r");
    //                     memset(batches, 0xFF, sizeof(batches)); // set all to invalid
    //                     batch_num = 0;
    //                     memcpy((uint8_t *)(uintptr_t)batch_mem_store, (uint8_t *)batches, sizeof(batches));
    //                     bios_sd_write(BATCH_MEM_ENTRY, batch_end_sector - batch_start_sector, batch_start_sector);
    //                     break;
    //                 }
    //                 else if (new_batch_num < 0 || new_batch_num > BATCH_TASK_MAXNUM) {
    //                     printd("Invalid number! It should be between 0 and %d.\n\r", BATCH_TASK_MAXNUM);
    //                     println("Nothing changed.");
    //                     break;
    //                 }
    //                 batch_num = new_batch_num;
    //                 memset(batches, batch_num - 1, sizeof(batches));   // set all to task num
    //                 printd("Input your batch tasks name, each name ends with Enter (max %d chars each):\n\r", BATCH_TASK_NAME_MAXLEN - 1);
    //                 int len = 0;
    //                 for (int i = 0; i < batch_num; ++i) {
    //                     printd("Task %d: ", i + 1);
    //                     inputsmax(temp, BATCH_TASK_NAME_MAXLEN);
    //                     len = strlen(temp);
    //                     if (len <= 0) {
    //                         println("Input again!");
    //                         i--;
    //                         continue;
    //                     }
    //                     memcpy((uint8_t *)batches[i].batchname, (uint8_t *)temp, len);
    //                 }
    //                 memcpy((uint8_t *)(uintptr_t)batch_mem_store, (uint8_t *)batches, sizeof(batches));
    //                 bios_sd_write(BATCH_MEM_ENTRY, batch_end_sector - batch_start_sector, batch_start_sector);
    //                 file_status |= 0x1; // set bit 0 to 1
    //                 *(volatile int *)(FILE_STORE_FLAG) = file_status;
    //                 bios_sd_write(BOOT_ADDR, 1, 0); // write back boot block
    //                 printd("Batch file is written back to image at sector %d. \n\r", batch_start_sector);
    //                 printd("Occupied %d sectors.\n\r", batch_end_sector - batch_start_sector);
    //                 break;
    //             default: continue;
    //         }
    //         }
    //             break;
    //         default: continue;
    //     }
    }
    // // Infinite while loop, where CPU stays in a low-power state (QAQQQQQQQQQQQ)
    // while (1)
    // {
    //     asm volatile("wfi");
    // }

    return 0;
}
