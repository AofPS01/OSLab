#include <assert.h>
#include <atomic.h>
#include <os/irq.h>
#include <os/kernel.h>
#include <os/mm.h>
#include <os/sched.h>
#include <os/smp.h>
#include <printk.h>

spin_lock_t kernel_lock;     // 所有核心可见，唯一全局内核锁，保护内核临界区
int kernel_lock_holder = -1; // 当前持有内核锁的核id，-1表示无核持有
// smp -- 对称多处理（系统）
void smp_init() { // https://blog.csdn.net/chensong_2000/article/details/129442447
    /* TODO: P3-TASK3 multicore*/
    // 从网站上找到的一句对本函数的定位：
    // 可以看得出在 smp_init 中，cpu0 依次调用 cpu_up 启动其他的 cpu，启动完成一个，再启动下一个，
    // 直到所有 cpu 都启动完毕，才继续内核剩余的启动流程，整个过程自 smp_init 开始，也至 smp_init 结束。
    // 因此本函数是主核使用的，只使用一次。
    // 自此函数起，各核会争用资源，因此需要内核锁保护临界区
    spin_lock_init(&kernel_lock); // 初始化内核锁
    lock_kernel();                // 获取内核锁，保护下面的临界区
    wakeup_other_hart();
    unlock_kernel();
}

void wakeup_other_hart() { // 只可能是主核调用，且只调用一次
    /* TODO: P3-TASK3 multicore*/
    /* Use a stable mask variable when calling firmware */
    send_ipi(NULL); // 唤醒所有核，主核也会收到
}

void lock_kernel() {
    /* TODO: P3-TASK3 multicore*/
    assert(kernel_lock_holder != get_current_cpu_id());
    spin_lock_acquire(&kernel_lock);
    kernel_lock_holder = get_current_cpu_id();
}

void unlock_kernel() {
    /* TODO: P3-TASK3 multicore*/
    kernel_lock_holder = -1;
    spin_lock_release(&kernel_lock);
}
