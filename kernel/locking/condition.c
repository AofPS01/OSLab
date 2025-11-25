#include <assert.h>
#include <atomic.h>
#include <os/list.h>
#include <os/lock.h>
#include <os/sched.h>

condition_t conds[CONDITION_NUM];

// Initialize all conditions
void init_conditions() {
    for (int i = 0; i < CONDITION_NUM; i++) {
        spin_lock_init(&conds[i].lock);        // 初始化为解锁状态，使用原子操作
        INIT_LIST_HEAD(&conds[i].block_queue); // 初始化等待队列
        conds[i].key = -1;                     // -1 表示未分配
    }
}

// 获取一个 condition 的索引，如果没有可用的则返回 -1
int do_condition_init(int key) // key 用于标识同一把 condition
{
    for (int i = 0; i < CONDITION_NUM; i++) {
        spin_lock_acquire(&conds[i].lock); // 获取自旋锁，保护下面的字段(含读写)
        if (conds[i].key == key) {
            spin_lock_release(&conds[i].lock);
            return i; // 已有相同 key 的 condition，直接返回其索引
        }
        spin_lock_release(&conds[i].lock);
    }
    for (int i = 0; i < CONDITION_NUM; i++) {
        spin_lock_acquire(&conds[i].lock); // 获取自旋锁，保护下面的字段(含读写)
        if (conds[i].key == -1) {          // 找到一个未分配的 condition
            conds[i].key = key;
            INIT_LIST_HEAD(&conds[i].block_queue);
            spin_lock_release(&conds[i].lock);
            return i; // 返回新分配的 condition 索引
        }
        spin_lock_release(&conds[i].lock);
    }
    return -1; // 没有可用的 condition
}

// 等待 condition 变量
void do_condition_wait(int cond_idx, int mlock_idx) {
    assert(cond_idx >= 0 && cond_idx < CONDITION_NUM);
    condition_t *cond = &conds[cond_idx];
    spin_lock_acquire(&cond->lock); // 获取 condition 的自旋锁
    // 释放互斥锁
    do_mutex_lock_release(mlock_idx);
    // 阻塞当前进程在 condition 的等待队列上
    do_block(&current_running->list, &cond->block_queue, &cond->lock);
    // 被唤醒后重新获取互斥锁
    do_mutex_lock_acquire(mlock_idx);
    spin_lock_release(&cond->lock); // 释放 condition 的自旋锁

    // 此处顺序可能稍有混乱，但不会影响正确性
}

// 唤醒一个等待在 condition 变量上的进程
void do_condition_signal(int cond_idx) {
    assert(cond_idx >= 0 && cond_idx < CONDITION_NUM);
    condition_t *cond = &conds[cond_idx];

    spin_lock_acquire(&cond->lock);
    list_node_t *node = list_pop(&cond->block_queue);
    spin_lock_release(&cond->lock);
    if (node) {
        do_unblock(node);
    }
}

// 唤醒所有等待在 condition 变量上的进程
void do_condition_broadcast(int cond_idx) {
    assert(cond_idx >= 0 && cond_idx < CONDITION_NUM);
    condition_t *cond = &conds[cond_idx];

    spin_lock_acquire(&cond->lock);
    list_node_t *node;
    /* collect nodes to wake outside of guard (avoid calling do_unblock under guard) */
    while ((node = list_pop(&cond->block_queue))) {
        spin_lock_release(&cond->lock);
        do_unblock(node);
        spin_lock_acquire(&cond->lock);
    }
    spin_lock_release(&cond->lock);
}

// 销毁 condition 变量
void do_condition_destroy(int cond_idx) {
    assert(cond_idx >= 0 && cond_idx < CONDITION_NUM);
    condition_t *cond = &conds[cond_idx];

    spin_lock_acquire(&cond->lock);
    list_node_t *node;
    while ((node = list_pop(&cond->block_queue))) {
        spin_lock_release(&cond->lock);
        do_unblock(node);
        spin_lock_acquire(&cond->lock);
    }
    cond->key = -1;
    INIT_LIST_HEAD(&cond->block_queue);
    spin_lock_release(&cond->lock);
}
