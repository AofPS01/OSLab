#include <asm.h>

.section ".entry_function","ax"
ENTRY(_start)

    /* TODO: [p1-task3] setup C runtime environment for the user program */
    // 用于用户程序的 BSS 段清零
    // t* registers are caller-saved, no need to save them
    la   t0, __bss_start
    la   t1, _end
    // byte clear for safety
.L_clear_bss:
    bge  t0, t1, .L_bss_cleared // if a0 >= a1, BSS is cleared
    sb   zero, (t0)             // store 0 at address in a0
    addi t0, t0, 1              // a0++
    j    .L_clear_bss
.L_bss_cleared:

    /* TODO: [p1-task3] enter main function */
    call main

    # /* TODO: [p1-task3] finish task and return to the kernel, replace this in p3-task2! */
    # jr   ra

    /************************************************************/
    /* TODO: [p3-task2] call sys_exit */
    /************************************************************/
    // return from main, has `a0' as return value, meanwhile pass it to sys_exit
    call sys_exit

// while(1) loop, unreachable here
loop:
    wfi
    j loop

END(_start)
