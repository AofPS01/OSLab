.global main

.equ RESULT_ADDR, 0x50000100  # define constant
# Noticed @Makefile, entry_point is set at 0x5000_0000

main:
    li t0, 0            # record sum of all numbers
    li t1, 1            # show the current number
    li t2, 50           # set the upper bound
loop:
    add t0, t0, t1      # t0 = t0 + t1
    addi t1, t1, 1      # t1++
    ble t1, t2, loop    # loop @ t1 <= 50(t2)

    la t3, RESULT_ADDR  # load address -- the constant address
    sw t0, 0(t3)        # store the result to constant address

trap:
    j trap              # while (1), convenient for gdb (set breakpoint, press c, for continue)
