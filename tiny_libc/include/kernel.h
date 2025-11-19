#ifndef __INCLUDE_KERNEL_H__
#define __INCLUDE_KERNEL_H__

#include <stdint.h>

#define KERNEL_JMPTAB_BASE 0x51ffff00
#define PIPE_ADDR 0x52190000    // 0x52110000 - 0x52120000, 64KB for pipe
#define PIPE_SIZE 0x10000       // 64KB for pipe

typedef enum {
    CONSOLE_PUTSTR,
    CONSOLE_PUTCHAR,
    CONSOLE_GETCHAR,
    SD_READ,
    SD_WRITE,
    QEMU_LOGGING,
    SET_TIMER,
    READ_FDT,
    MOVE_CURSOR,
    PRINT,
    YIELD,
    MUTEX_INIT,
    MUTEX_ACQ,
    MUTEX_RELEASE,
    NUM_ENTRIES,
    WRITE,
    CLEAR,
    REFLUSH,
    EXEC,
    EXIT,
    KILL,
    WAITPID,
    PS,
    GETPID,
    BARRIER_INIT,
    BARRIER_WAIT,
    BARRIER_DESTROY
} jmptab_idx_t;


static inline long call_jmptab(long which, long arg0, long arg1, long arg2, long arg3, long arg4)
{
    unsigned long val = \
        *(unsigned long *)(KERNEL_JMPTAB_BASE + sizeof(unsigned long) * which);
    long (*func)(long, long, long, long, long) = (long (*)(long, long, long, long, long))val;

    return func(arg0, arg1, arg2, arg3, arg4);
}

static inline void bios_putstr(char *str)
{
    call_jmptab(CONSOLE_PUTSTR, (long)str, 0, 0, 0, 0);
}

static inline void bios_putchar(int ch)
{
    call_jmptab(CONSOLE_PUTCHAR, (long)ch, 0, 0, 0, 0);
}

static inline int bios_getchar(void)
{
    return call_jmptab(CONSOLE_GETCHAR, 0, 0, 0, 0, 0);
}

int p1t5inputd()    // int decimal input
{
    int ch;
    int flag = 1;
    int num = 0;
    while (1) {
        ch = bios_getchar();
        if (ch == -1) continue;
        else if (ch == '-') {
            flag = -flag;
            bios_putchar(ch);
        }
        else if (ch >= '0' && ch <= '9') {
            bios_putchar(ch);
            num = (num) * 10 + (ch - '0');
        }
        else if (ch == '\n' || ch == '\r') {
            bios_putstr("\n\r");
            break;
        }
        else if (ch == 27) {   // Escape
            num = -1;
            bios_putstr("\n\r^[Escape] Cancelled\n\r");
            break;
        }
        else if (ch == 127) { // Backspace
            if (num > 0) {
                num /= 10;
                bios_putstr("\b \b");
            }
            else bios_putstr("\a"); // actually it doesn't bell
        }
        else {
            bios_putstr("\a"); // actually it doesn't bell
        }
    }
    return num * flag;
}

void p1t5outputd(int num) // int decimal output
{
    if (num == 0) {
        bios_putchar('0');
        return;
    }
    if (num < 0) {
        bios_putchar('-');
        num = -num;
    }
    int rev = 0, n = 0;
    while (num > 0) {
        rev = rev * 10 + num % 10;
        num /= 10;
        n++;
    }
    while (n-- > 0) {
        bios_putchar(rev % 10 + '0');
        rev /= 10;
    }
}

#endif