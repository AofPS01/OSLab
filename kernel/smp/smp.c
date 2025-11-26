#include <atomic.h>
#include <os/irq.h>
#include <os/kernel.h>
#include <os/lock.h>
#include <os/mm.h>
#include <os/sched.h>
#include <os/smp.h>
#include <printk.h>

spin_lock_t kernel_lock; // 全局内核锁，保护内核临界区

// smp -- 对称多处理（系统）
void smp_init() { // 副核初始化函数
    /* TODO: P3-TASK3 multicore*/

}

void wakeup_other_hart() {
    /* TODO: P3-TASK3 multicore*/
    /* Use a stable mask variable when calling firmware */
    static unsigned long hart_mask = HART2MASK(1);
    send_ipi(&hart_mask);
}

void lock_kernel() {
    /* TODO: P3-TASK3 multicore*/
    spin_lock_acquire(&kernel_lock);
}

void unlock_kernel() {
    /* TODO: P3-TASK3 multicore*/
    spin_lock_release(&kernel_lock);
}
