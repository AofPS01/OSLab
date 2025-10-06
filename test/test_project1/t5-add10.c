#include <kernel.h>

int main(void)
{
    volatile int *num = (volatile int *)PIPE_ADDR;
    *num += 10;
    bios_putstr("Stored successfully!\n\r");
    bios_putstr("The number stored is: ");
    p1t5outputd(*num);
    bios_putstr("\n\r");
    return 0;
}

// 可以采用广播的形式实现批处理