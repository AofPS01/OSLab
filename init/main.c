#include <common.h>
#include <asm.h>
#include <os/kernel.h>
#include <os/task.h>
#include <os/string.h>
#include <os/loader.h>
#include <os/self.h>
#include <type.h>

#define VERSION_BUF 50
#define MEM_ENTRY (TASK_MEM_BASE + TASK_SIZE * TASK_MAXNUM) // 0x52100000

int version = 2; // version must between 0 and 9
char buf[VERSION_BUF];
int start_sector;
int end_sector;
int bytes_offset;

// Task info array
task_info_t tasks[TASK_MAXNUM];

static int bss_check(void)
{
    for (int i = 0; i < VERSION_BUF; ++i)
    {
        if (buf[i] != 0)
        {
            return 0;
        }
    }
    return 1;
}

static void init_jmptab(void)
{
    volatile long (*(*jmptab))() = (volatile long (*(*))())KERNEL_JMPTAB_BASE;

    jmptab[CONSOLE_PUTSTR]  = (long (*)())port_write;
    jmptab[CONSOLE_PUTCHAR] = (long (*)())port_write_ch;
    jmptab[CONSOLE_GETCHAR] = (long (*)())port_read_ch;
    jmptab[SD_READ]         = (long (*)())sd_read;
    jmptab[SD_WRITE]        = (long (*)())sd_write;
}

static void init_task_info(int taskinfo_store_addr, int tasknum)
{
    // TODO: [p1-task4] Init 'tasks' array via reading app-info sector
    // NOTE: You need to get some related arguments from bootblock first
    start_sector = taskinfo_store_addr / SECTOR_SIZE;
    end_sector = (taskinfo_store_addr + tasknum * sizeof(task_info_t)
                + BATCH_TASK_MAXNUM * TASK_NAME_MAXLEN - 1) / SECTOR_SIZE;
    bytes_offset = taskinfo_store_addr % SECTOR_SIZE;
    // here we read task info array and batch file into memory, which is convenient for batch writeback.
    bios_sd_read(MEM_ENTRY, end_sector - start_sector + 1, start_sector);
    memcpy((uint8_t *)tasks, (uint8_t *)(MEM_ENTRY + bytes_offset), tasknum * sizeof(task_info_t));
}

/************************************************************/
/* Do not touch this comment. Reserved for future projects. */
/************************************************************/

int main(volatile int taskinfo_store_addr, int tasknum)
{
    // Check whether .bss section is set to zero
    int check = bss_check();

    // Init jump table provided by kernel and bios(ΦωΦ)
    init_jmptab();

    // Init task information (〃'▽'〃)
    init_task_info(taskinfo_store_addr, tasknum);

    // Output 'Hello OS!', bss check result and OS version
    char output_str[] = "bss check: _ version: _\n\r";
    char output_val[2] = {0};
    int i, output_val_pos = 0;

    output_val[0] = check ? 't' : 'f';
    output_val[1] = version + '0';
    for (i = 0; i < sizeof(output_str); ++i)
    {
        buf[i] = output_str[i];
        if (buf[i] == '_')
        {
            buf[i] = output_val[output_val_pos++];
        }
    }

    // bios_putstr("\ec");
    bios_putstr("Hello OS!\n\r");
    bios_putstr(buf);

    // TODO: Load tasks by either task id [p1-task3] or task name [p1-task4],
    //   and then execute them.
    int ch;
    char cmd_buf[128] = "\0";
    int cmd_pos = 0;
    uint64_t entry = 0;
    uint64_t batch_entry = MEM_ENTRY + bytes_offset + tasknum * sizeof(task_info_t);
    int batch_num = (int)(((char *)batch_entry)[0]);
    uint64_t batch_name_start = batch_entry + 1;
    while (1)
    {
        print("> ");
        ch = inputc();
        newline();
        switch (ch) {
            case 'h': help(); break;    // help
            case 'c': clr(); break;     // clear screen
            case 'v': printd(anl("Hello OS!\n\rVersion: %d"), version); break; // show version
            case '\n': case '\r': break;    // newline(); break;
            case 'p': println(cmd_buf); break;  // print command buffer
            case 'l': // list tasks
                println("-- Task List --");
                println("0. .batch");
                for (int i = 0; i < TASK_MAXNUM; ++i) {
                    if (tasks[i].task_name[0] != '\0') {
                        printd("%d. ", i + 1);
                        println(tasks[i].task_name);
                    }
                }
                println("---------------");
                break;
            case '.': // run tasks, like "source" in Linux
                entry = load_task_img(cmd_buf);
                if (entry != 0) {
                    // Jump to the entry point of the user program
                    void (*user_prog)() = (void (*)())entry;
                    user_prog();
                    newline();
                }
                else {
                    prints("%s is an invalid task name!\n\r", cmd_buf);
                }
                break;
            case '/': // echo & input command(temporarily)
                while (ch = inputcn(), ch != '\n' && ch != '\r') {
                    if (ch == 27) {
                        cmd_pos = 0;
                        print("\n\r^[Escape] Cancelled");
                        break;
                    }
                    else if (ch == 127) { // Backspace (find)
                        if (cmd_pos > 0) {
                            cmd_pos--;
                            backspace();
                        }
                        else alarm(); // actually it doesn't bell
                    }
                    else if (ch >= 32 && ch <= 126) { // Printable characters
                        if (cmd_pos < sizeof(cmd_buf) - 1) {
                            cmd_buf[cmd_pos++] = (char)ch;
                            outputc(ch);
                        }
                        else {
                            print("\n\rCommand buffer full!\n\r");
                            print(cmd_buf);
                        }
                    }
                }
                cmd_buf[cmd_pos] = '\0';
                print(cmd_pos ? "\n\rStored successfully!\n\r" : "\n\r");
                cmd_pos = 0;
                break;
            case 'b': // start batch engine
                println("------ Batch Engine Started ------");
                char *ptr;
                batch("version");
                batch("help");
                println("----------------------------------");
            while (1) {
            print("batch> ");
            ch = inputc();
            newline();
            if (batch_entry == 0 || ch == 27 || ch == 'q') break;   // Escape or 'q' to quit
            switch (ch) {
                case 'h': batch("help"); break; // help
                case 'v': batch("version"); break; // show version
                case 'c': clr(); break;     // clear screen
                case '\n': case '\r': break;// newline(); break;
                case 'l': // list all tasks
                    println("-- Task List --");
                    println("0. .batch");
                    for (int i = 0; i < TASK_MAXNUM; ++i) {
                        if (tasks[i].task_name[0] != '\0') {
                            printd("%d. ", i + 1);
                            println(tasks[i].task_name);
                        }
                    }
                    println("---------------");
                    break;
                case 'p': // list tasks in batch
                    println("-- Batch Task List --");
                    ptr = (char *)batch_name_start;
                    println("Batch file name: .batch");
                    printd("Total %d tasks in batch file:\n\r", batch_num);
                    for (int i = 1; i <= batch_num; ++i) {
                        printd("%d. ", i);
                        println(ptr);
                        while (*ptr++ != '\0'); // move to next task name
                    }
                    println("---------------------");
                    break;
                case 'r': // run tasks in batch
                    ptr = (char *)batch_name_start;
                    println("-- Start Running Batch Tasks --");
                    for (int i = 1; i <= batch_num; ++i) {
                        entry = load_task_img(ptr);
                        if (entry != 0) {
                            prints("*Running task %s...\n\r\n\r", ptr);
                            void (*user_prog)() = (void (*)())entry;
                            user_prog();
                            prints("\n\r*Task %s finished.\n\r", ptr);
                            printd("*Processed %d", i);
                            printd("/%d tasks in batch file.\n\r", batch_num);
                        }
                        else {
                            prints("*%s is an invalid task name!\n\r", ptr);
                        }
                        println("------------------------------");
                        while (*ptr++ != '\0'); // move to next task name
                    }
                    printd("All %d tasks in batch file executed.\n\r", batch_num);
                    break;
                case 'w': // write back batch file to disk
                    printd("Input your batch tasks number (max %d): ", BATCH_TASK_MAXNUM);
                    batch_num = inputd();
                    if (batch_num == 0) {
                        print("No task in batch file now.\n\r");
                        ((char *)batch_entry)[0] = 0;
                        break;
                    }
                    else if (batch_num < 0 || batch_num > BATCH_TASK_MAXNUM) {
                        printd("Invalid number! It should be between 0 and %d.\n\r", BATCH_TASK_MAXNUM);
                        batch_num = 0;
                        break;
                    }
                    ((char *)batch_entry)[0] = (char)batch_num; // store batch task number
                    printd("Input your batch tasks name, each name ends with Enter (max %d chars each):\n\r", TASK_NAME_MAXLEN - 1);
                    ptr = (char *)batch_name_start;
                    int len = 0;
                    for (int i = 1; i <= batch_num; ++i) {
                        printd("Task %d: ", i);
                        len = inputsmax(ptr, TASK_NAME_MAXLEN);
                        if (len == 1){
                            println("Input cancelled!");
                            println("Stopping writeback and keeping previous tasks typed into batch file.");
                            batch_num = i - 1;
                            ((char *)batch_entry)[0] = (char)batch_num;
                            break;
                        }
                        len = strlen(ptr);
                        if (len <= 0 || len >= TASK_NAME_MAXLEN) {
                            println("Input again!");
                            i--;
                            continue;
                        }
                        ptr += (len + 1); // move to next task name
                    }
                    bios_sd_write(MEM_ENTRY, end_sector - start_sector + 1, start_sector);
                    printd("Batch file is written back to image at sector %d. \n\r", start_sector);
                    printd("Occupied %d sectors, ", end_sector - start_sector + 1);
                    printd("%d bytes.\n\r", (int)(ptr - (char *)batch_entry));
                    break;
                default: continue;
            }
            }
                break;
            default: continue;
        }
    }
    // // Infinite while loop, where CPU stays in a low-power state (QAQQQQQQQQQQQ)
    // while (1)
    // {
    //     asm volatile("wfi");
    // }

    return 0;
}
