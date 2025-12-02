#include <assert.h>
#include <atomic.h>
#include <os/list.h>
#include <os/lock.h>
#include <os/sched.h>

semaphore_t semaphores[SEMAPHORE_NUM];

// Initialize all semaphores
void init_semaphores() {
    for (int i = 0; i < SEMAPHORE_NUM; i++) {
        spin_lock_init(&semaphores[i].lock);        // 初始化为解锁状态，使用原子操作
        INIT_LIST_HEAD(&semaphores[i].block_queue); // 初始化等待队列
        semaphores[i].key = -1;                     // -1 表示未分配
        semaphores[i].count = 0;                    // 初始计数值为0
    }
}

// 获取一个 semaphore 的索引，如果没有可用的则返回 -1
int do_semaphore_init(int key, int init) // key 用于标识同一把 semaphore
{
    for (int i = 0; i < SEMAPHORE_NUM; i++) {
        spin_lock_acquire(&semaphores[i].lock); // 获取自旋锁，保护下面的字段(含读写)
        if (semaphores[i].key == key) {
            spin_lock_release(&semaphores[i].lock);
            return i; // 已有相同 key 的 semaphore，直接返回其索引
        }
        spin_lock_release(&semaphores[i].lock);
    }
    for (int i = 0; i < SEMAPHORE_NUM; i++) {
        spin_lock_acquire(&semaphores[i].lock); // 获取自旋锁，保护下面的字段(含读写)
        if (semaphores[i].key == -1) {          // 找到一个未分配的 semaphore
            semaphores[i].key = key;
            semaphores[i].count = init;
            INIT_LIST_HEAD(&semaphores[i].block_queue);
            spin_lock_release(&semaphores[i].lock);
            return i; // 返回新分配的 semaphore 索引
        }
        spin_lock_release(&semaphores[i].lock);
    }
    return -1; // 没有可用的 semaphore
}

// V 操作，增加信号量计数值，唤醒等待队列中的一个任务（如果有）
void do_semaphore_up(int sema_idx) {
    assert(sema_idx >= 0 && sema_idx < SEMAPHORE_NUM);
    semaphore_t *sema = &semaphores[sema_idx];
    spin_lock_acquire(&sema->lock); // 获取信号量的自旋锁
    sema->count++;                  // 增加计数值
    if (!list_empty(&sema->block_queue)) {
        /* 唤醒队列中的一个任务 */
        list_node_t *node_to_be_unblocked = list_pop(&sema->block_queue);
        do_unblock(node_to_be_unblocked);
    }
    spin_lock_release(&sema->lock); // 释放信号量的自旋锁
}

// P 操作，减少信号量计数值，若计数值为0则将当前任务加入等待队列并阻塞
void do_semaphore_down(int sema_idx) {
    assert(sema_idx >= 0 && sema_idx < SEMAPHORE_NUM);
    semaphore_t *sema = &semaphores[sema_idx];
    spin_lock_acquire(&sema->lock); // 获取信号量的自旋锁
    /* 尝试减少计数值：如果计数值为0则将自己加入等待队列并阻塞，唤醒后重试 */
    while (sema->count == 0) {
        /* 计数值为0：把当前 PCB 加入等待队列并阻塞，阻塞后会被调度器切换出 */
        do_block(&current_running->list, &sema->block_queue, &sema->lock);
        /* 被唤醒后循环重试减少计数值 */
    }
    sema->count--;                  // 减少计数值
    spin_lock_release(&sema->lock); // 释放信号量的自旋锁
}

// 销毁 semaphore，释放其资源
void do_semaphore_destroy(int sema_idx) {
    assert(sema_idx >= 0 && sema_idx < SEMAPHORE_NUM);
    semaphore_t *sema = &semaphores[sema_idx];
    spin_lock_acquire(&sema->lock); // 获取信号量的自旋锁
    sema->key = -1;                  // 标记为未分配
    sema->count = 0;                 // 重置计数值
    // 清空等待队列（不唤醒任务，仅清空）
    INIT_LIST_HEAD(&sema->block_queue);
    spin_lock_release(&sema->lock); // 释放信号量的自旋锁
}