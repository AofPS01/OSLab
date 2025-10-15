#include <asm.h>

.section ".entry_function","ax"
ENTRY(_start)

    /* TODO: [p1-task3] setup C runtime environment for the user program */
    // save sp, and create stack frame
    addi sp, sp, -32    # allocate stack frame
    sd   ra, 24(sp)  # save return address
    sd   s0, 16(sp)  # save s0 register
    sd   a0, 8(sp)   # save a0 register
    sd   a1, 0(sp)   # save a1 register
    addi s0, sp, 32  # set frame pointer

    la   a0, __bss_start
    la   a1, _end
    // byte clear for safety
.L_clear_bss:
    bge  a0, a1, .L_bss_cleared // if a0 >= a1, BSS is cleared
    sb   zero, (a0)             // store 0 at address in a0
    addi a0, a0, 1              // a0++
    j    .L_clear_bss
.L_bss_cleared:

    /* TODO: [p1-task3] enter main function */
    call main

    /* TODO: [p1-task3] finish task and return to the kernel, replace this in p3-task2! */
    ld   ra, 24(sp)  # restore return address
    ld   s0, 16(sp)  # restore s0 register
    ld   a0, 8(sp)   # restore a0 register
    ld   a1, 0(sp)   # restore a1 register
    addi sp, sp, 32  # deallocate stack frame
    jr   ra

    /************************************************************/
    /* Do not touch this comment. Reserved for future projects. */
    /************************************************************/
// while(1) loop, unreachable here
loop:
    wfi
    j loop

END(_start)
