#include <assert.h>
#include <atomic.h>
#include <os/list.h>
#include <os/lock.h>
#include <os/sched.h>

barrier_t barriers[BARRIER_NUM];

// Initialize all barriers
void init_barriers() {
    for (int i = 0; i < BARRIER_NUM; i++) {
        spin_lock_init(&barriers[i].lock);       // 初始化为解锁状态，使用原子操作
        INIT_LIST_HEAD(&barriers[i].wait_queue); // 初始化等待队列
        barriers[i].goal = 0;
        barriers[i].count = 0;
        barriers[i].key = -1; // -1 表示未分配
    }
}

// 获取一个 barrier 的索引，如果没有可用的则返回 -1
int do_barrier_init(int key, int goal) // key 用于标识同一把 barrier，goal 是屏障尺寸
{
    for (int i = 0; i < BARRIER_NUM; i++) {
        spin_lock_acquire(&barriers[i].lock); // 获取自旋锁，保护下面的字段(含读写)
        if (barriers[i].key == key) {
            assert(barriers[i].goal == goal); // 已有相同 key 的 barrier，goal 应该一致
            /* we assume that goal can be changed by calls with the same key
               however, when the goal changes,
               those already blocked won't be unblocked until another process calls wait */
            spin_lock_release(&barriers[i].lock);
            return i; // 已有相同 key 的 barrier，直接返回其索引
        }
        spin_lock_release(&barriers[i].lock);
    }
    for (int i = 0; i < BARRIER_NUM; i++) {
        spin_lock_acquire(&barriers[i].lock); // 获取自旋锁，保护下面的字段(含读写)
        if (barriers[i].key == -1) {          // 找到一个未分配的 barrier
            barriers[i].key = key;
            barriers[i].goal = goal;
            INIT_LIST_HEAD(&barriers[i].wait_queue);
            spin_lock_release(&barriers[i].lock);
            return i; // 返回新分配的 barrier 索引
        }
        spin_lock_release(&barriers[i].lock);
    }
    return -1; // 没有可用的 barrier
}

// 等待 barrier 变量
void do_barrier_wait(int bar_idx) {
    assert(bar_idx >= 0 && bar_idx < BARRIER_NUM);
    barrier_t *barrier = &barriers[bar_idx];

    spin_lock_acquire(&barrier->lock); // 获取自旋锁，保护下面的字段

    barrier->count++; // 到达屏障的人数加一

    if (barrier->count < barrier->goal) {
        // 未达到屏障人数，阻塞当前进程
        do_block(&current_running->list, &barrier->wait_queue, &barrier->lock);
    } else {
        // 达到屏障人数，唤醒所有等待的进程
        list_node_t *node;
        while ((node = list_pop(&barrier->wait_queue))) {
            do_unblock(node);
        }
        barrier->count = 0; // 重置计数器，准备下一次使用
    }
    spin_lock_release(&barrier->lock); // 释放自旋锁
}

// 销毁 barrier 变量
void do_barrier_destroy(int bar_idx) {
    assert(bar_idx >= 0 && bar_idx < BARRIER_NUM);
    barrier_t *barrier = &barriers[bar_idx];

    spin_lock_acquire(&barrier->lock); // 获取自旋锁，保护下面的字段

    // 唤醒所有等待的进程
    list_node_t *node;
    while ((node = list_pop(&barrier->wait_queue))) {
        do_unblock(node);
    }
    // 重置 barrier 状态
    barrier->key = -1;
    barrier->goal = 0;
    barrier->count = 0;
    INIT_LIST_HEAD(&barrier->wait_queue);

    spin_lock_release(&barrier->lock); // 释放自旋锁
}
