#include <common.h>
#include <asm.h>
#include <os/kernel.h>
#include <os/task.h>
#include <os/string.h>
#include <os/loader.h>
#include <type.h>

#define VERSION_BUF 50

int version = 2; // version must between 0 and 9
char buf[VERSION_BUF];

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
}

static void init_task_info(int taskinfo_store_addr, int tasknum)
{
    // TODO: [p1-task4] Init 'tasks' array via reading app-info sector
    // NOTE: You need to get some related arguments from bootblock first
    uint64_t mem_entry = TASK_MEM_BASE + TASK_SIZE * TASK_MAXNUM;
    int start_sector = taskinfo_store_addr / SECTOR_SIZE;
    int end_sector = (taskinfo_store_addr + tasknum * sizeof(task_info_t) - 1) / SECTOR_SIZE;
    int bytes_offset = taskinfo_store_addr % SECTOR_SIZE;
    bios_sd_read(mem_entry, end_sector - start_sector + 1, start_sector);
    memcpy((uint8_t *)tasks, (uint8_t *)(mem_entry + bytes_offset), tasknum * sizeof(task_info_t));
}

/************************************************************/
/* Do not touch this comment. Reserved for future projects. */
/************************************************************/

int main(int taskinfo_store_addr, int tasknum)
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

    bios_putstr("\ec");
    bios_putstr("Hello OS!\n\r");
    bios_putstr(buf);

    // TODO: Load tasks by either task id [p1-task3] or task name [p1-task4],
    //   and then execute them.
    int ch;
    // char console_buf[256] = "> \0";
    // int console_pos = 0;
    char cmd_buf[128] = "\0";
    int cmd_pos = 0;
    uint64_t entry = 0;
    while (1)
    {
        ch = bios_getchar();
        if (ch == -1) {
            continue;
        }
        else if (ch == 'c') {   // clear screen
            bios_putstr("\ec");
        }
        else if (ch == 'v') {   // show version
            bios_putstr("\ec");
            bios_putstr("Hello OS!\n\r");
            bios_putstr("Version: ");
            bios_putchar(version + '0');
            bios_putstr("\n\r");
        }
        else if (ch == '\n' || ch == '\r') {
            bios_putstr("\n\r");
        }
        else if (ch == 'l') {
            bios_putstr("-- Task List --\n\r");
            for (int i = 0; i < TASK_MAXNUM; ++i) {
                if (tasks[i].task_name[0] != '\0') {
                    bios_putchar(i + '1');
                    bios_putstr(". ");
                    bios_putstr(tasks[i].task_name);
                    bios_putstr("\n\r");
                }
            }
            bios_putstr("---------------\n\r");
        }
        else if (ch == '.') {   // run tasks, like "source" in Linux
            entry = load_task_img(cmd_buf);
            if (entry != 0) {
                // Jump to the entry point of the user program
                void (*user_prog)() = (void (*)())entry;
                // bios_putstr("make entry yes\n\r"); // For debug
                user_prog();
            }
            else {
                bios_putstr(cmd_buf);
                bios_putstr(" is an invalid task name!\n\r");
            }
        }
        else if (ch == 'p') {
            bios_putstr(cmd_buf);
            bios_putstr("\n\r");
        }
        else if (ch == '/') {   // echo
            while (ch = bios_getchar(), ch != '\n' && ch != '\r') {
                if (ch == -1) continue;
                else if (ch == 27) {
                    cmd_pos = 0;
                    bios_putstr("\n\r^[Escape] Cancelled");
                    break;
                }
                else if (ch == 127) { // Backspace (find)
                    if (cmd_pos > 0) {
                        cmd_pos--;
                        // bios_putstr("\e[1D \e[1D"); // Move cursor left, print space, move cursor left again
                        bios_putstr("\b \b"); // Move cursor left, print space, move cursor
                        // both methods above work, but the latter one is more compatible
                    }
                    else bios_putstr("\a"); // actually it doesn't bell
                }
                else if (ch >= 32 && ch <= 126) { // Printable characters
                    if (cmd_pos < sizeof(cmd_buf) - 1) {
                        cmd_buf[cmd_pos++] = (char)ch;
                        bios_putchar(ch);
                    }
                    else {
                        bios_putstr("\n\rCommand buffer full!\n\r");
                        bios_putstr(cmd_buf);
                    }
                }
            }
            cmd_buf[cmd_pos] = '\0';
            bios_putstr(cmd_pos ? "\n\rStored successfully!\n\r" : "\n\r");
            cmd_pos = 0;
        }
    }

    // int ch;
    // ch = bios_getchar();
    // bios_putchar((ch == -1) ? 'c' : 'n');
    // ^ The answer is 'c', means bios_getchar is non-blocking.
    // int ch;
    // while (1)
    // {
    //     ch = bios_getchar();
    //     if (ch == -1) continue;
    //     else {
    //         bios_putchar(ch);
    //         bios_putchar('\n');
    //         bios_putchar('\r');
    //     };
    //     // bios_getchar is non-blocking (get value -1 when no input immediately),
    //     // so it will use lots of resources of cpu,
    //     // but to release Echo Loop more simply, write it like this temporarily.(QAQ, TwT)
    // }

    // // Infinite while loop, where CPU stays in a low-power state (QAQQQQQQQQQQQ)
    // while (1)
    // {
    //     asm volatile("wfi");
    // }

    return 0;
}
