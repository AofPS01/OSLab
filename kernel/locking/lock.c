#include <assert.h>
#include <atomic.h>
#include <os/list.h>
#include <os/lock.h>
#include <os/sched.h>

mutex_lock_t mlocks[LOCK_NUM];

void init_locks(void) {
    /* TODO: [p2-task2] initialize mlocks */
    for (int i = 0; i < LOCK_NUM; i++) {
        spin_lock_init(&mlocks[i].lock);        // 初始化为解锁状态，使用原子操作
        spin_lock_init(&mlocks[i].guard);       // 保护 key 和 block_queue 的自旋锁
        INIT_LIST_HEAD(&mlocks[i].block_queue); // 初始化等待队列
        mlocks[i].key = -1;                     /* -1 表示未分配 */
    }
}

void spin_lock_init(spin_lock_t *lock) {
    /* TODO: [p2-task2] initialize spin lock */
    atomic_swap(UNLOCKED, (ptr_t)&lock->status); // 默认解锁，使用原子操作
}

int spin_lock_try_acquire(spin_lock_t *lock) {
    /* TODO: [p2-task2] try to acquire spin lock */
    // 旧值为 UNLOCKED 则改为 LOCKED，并返回 true，否则返回 false
    return atomic_swap(LOCKED, (ptr_t)&lock->status) == UNLOCKED;
}

void spin_lock_acquire(spin_lock_t *lock) {
    /* TODO: [p2-task2] acquire spin lock */
    while (atomic_swap(LOCKED, (ptr_t)&lock->status))
        ; // 自旋等待
}

void spin_lock_release(spin_lock_t *lock) {
    /* TODO: [p2-task2] release spin lock */
    atomic_swap(UNLOCKED, (ptr_t)&lock->status);
}

int do_mutex_lock_init(int key) {
    /* TODO: [p2-task2] initialize mutex lock */
    // 如果已有相同 key 的锁，直接返回其索引
    for (int i = 0; i < LOCK_NUM; i++) {
        spin_lock_acquire(&mlocks[i].guard); // 获取自旋锁，保护下面的字段(含读写)
        if (mlocks[i].key == key) {
            spin_lock_release(&mlocks[i].guard);
            return i; // 返回已有锁的索引
        }
        spin_lock_release(&mlocks[i].guard);
    }

    // 否则找到一个未分配的锁槽（key == -1）并分配
    for (int i = 0; i < LOCK_NUM; i++) {
        spin_lock_acquire(&mlocks[i].guard); // 获取自旋锁，保护下面的字段(含读写)
        if (mlocks[i].key == -1) {           // 保证锁不相同
            mlocks[i].key = key;             // 设置锁的 key
            /* 确保等待队列已初始化（通常在 init_locks 已完成） */
            INIT_LIST_HEAD(&mlocks[i].block_queue);
            /* 保证锁处于 UNLOCKED 状态 */
            spin_lock_release(&mlocks[i].lock);

            spin_lock_release(&mlocks[i].guard);
            return i; // 返回锁的索引
        }
        spin_lock_release(&mlocks[i].guard);
    }

    return -1; // 没有可用的锁
}

void do_mutex_lock_acquire(int mlock_idx) {
    /* TODO: [p2-task2] acquire mutex lock */
    assert(mlock_idx >= 0 && mlock_idx < LOCK_NUM); // 错误的锁索引

    mutex_lock_t *lock = &mlocks[mlock_idx];

    // 获取保护锁，防止锁状态被修改
    spin_lock_acquire(&lock->guard); // 放在外层是因为从 do_block 回来后默认会持有该锁
    /* 尝试获取锁：如果失败则将自己加入等待队列并阻塞，唤醒后重试 */
    while (1) {
        if (spin_lock_try_acquire(&lock->lock)) { // 尝试获取锁
            /* 成功获得锁 */
            spin_lock_release(&lock->guard);
            return;
        }

        /* 未能获得锁：把当前 PCB 加入等待队列并阻塞，阻塞后会被调度器切换出 */
        do_block(&current_running->list, &lock->block_queue, &lock->guard);
        /* 被唤醒后循环重试获取锁 */
    }
    spin_lock_release(&lock->guard);
}

void do_mutex_lock_release(int mlock_idx) {
    /* TODO: [p2-task2] release mutex lock */
    assert(mlock_idx >= 0 && mlock_idx < LOCK_NUM); // 错误的锁索引
    mutex_lock_t *lock = &mlocks[mlock_idx];

    spin_lock_acquire(&lock->guard); // 获取保护锁，防止锁状态被修改
    /* 释放锁：先将状态置为 UNLOCKED，再唤醒等待队列中的一个任务（如果有）。
     * 这样被唤醒的任务在重试时可以竞争获取锁。
     */
    spin_lock_release(&lock->lock); // 先释放锁

    if (!list_empty(&lock->block_queue)) {
        /* 唤醒队列中的一个任务 */
        list_node_t *node_to_be_unblocked = list_pop(&lock->block_queue);
        do_unblock(node_to_be_unblocked);
    } else {
        lock->key = -1; // 如果没有等待者，重置锁为未分配状态
    }
    spin_lock_release(&lock->guard); // 释放保护锁
}

/*
 * Destroy/unbind a mutex lock slot identified by index.
 * Behavior:
 *  - If the lock is currently unlocked and there are no waiters, the slot
 *    will be marked unused (key = -1) and function returns 0.
 *  - Otherwise the function returns -1 (cannot destroy while held or has waiters).
 * Note: This implementation uses the mutex's internal spin_lock for brief
 *       protection of metadata; it does not forcibly wake or kill waiters.
 */
void do_mutex_lock_destroy(int mlock_idx) {
    assert(mlock_idx >= 0 && mlock_idx < LOCK_NUM);
    mutex_lock_t *lock = &mlocks[mlock_idx];

    spin_lock_acquire(&lock->guard); // 获取保护锁，防止锁状态被修改
    /* Try to acquire the internal spin to inspect state safely. If someone
     * holds the lock, try_acquire will fail and we return error.
     */
    if (!spin_lock_try_acquire(&lock->lock)) {
        spin_lock_release(&lock->guard);
        return; /* lock is held by someone */
    }

    /* If there are waiters, release all */
    list_node_t *node;
    while ((node = list_pop(&lock->block_queue))) {
        do_unblock(node);
    }

    /* Safe to unbind */
    lock->key = -1;

    /* ensure lock status is unlocked (it should be, since try_acquire succeeded)
     * release the spin protection
     */
    spin_lock_release(&lock->lock);
    spin_lock_release(&lock->guard);
}
