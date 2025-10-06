#include <kernel.h>

int main(void)
{
    volatile int *num = (volatile int *)PIPE_ADDR;
    bios_putstr("Input a decimal number: ");
    *num = p1t5inputd();
    bios_putstr("Stored successfully!\n\r");
    bios_putstr("The number stored is: ");
    p1t5outputd(*num);
    bios_putstr("\n\r");
    return 0;
}