.global main

# intend to use Euler algorithm

main:
    li  t0, 1       # set start
    li  t1, 200     # set upper bound
    li  t6, 0x50001000

loop:
    mv  a0, t0      # fake inst
    call checkprime
    li  t2, 0
    beqz a0, endsel
    li  t2, 0x11111111
endsel:
    sw   t2, 0(t6)
    addi t6, t6, 4
    addi t0, t0, 1  # t0++
    ble t0, t1, loop

trap:
    j   trap

checkprime:
    li  t2, 1
    ble a0, t2, not_prime

    li   t2, 2         # t2 = 2
    bge  a0, t2, check_loop # >=2, check

    li   a0, 1         # 2 is prime
    ret

check_loop:
    li   t3, 2         # t3 = divide num, start from 2

check_next:
    mul  t4, t3, t3    # t4 = t3 * t3
    bgt  t4, a0, is_prime # if t3*t3 > a0, a0 is a prime

    rem  t5, a0, t3    # t5 = a0 % t3
    beqz t5, not_prime # dividable, not a prime

    addi t3, t3, 1     # t3++
    j    check_next

is_prime:
    li   a0, 1         # is prime
    ret

not_prime:
    li   a0, 0         # not a prime
    ret