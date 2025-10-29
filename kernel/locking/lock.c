#include <os/lock.h>
#include <os/sched.h>
#include <os/list.h>
#include <atomic.h>

mutex_lock_t mlocks[LOCK_NUM];

void init_locks(void)
{
    /* TODO: [p2-task2] initialize mlocks */
    for (int i = 0; i < LOCK_NUM; i++)
    {
        mlocks[i].lock.status = UNLOCKED;    // 初始化为解锁状态
        INIT_LIST_HEAD(&mlocks[i].block_queue); // 初始化等待队列
    }
}

void spin_lock_init(spin_lock_t *lock)
{
    /* TODO: [p2-task2] initialize spin lock */
    lock->status = UNLOCKED;    // 默认解锁
}

int spin_lock_try_acquire(spin_lock_t *lock)
{
    /* TODO: [p2-task2] try to acquire spin lock */
    // 旧值为 UNLOCKED 则改为 LOCKED，并返回 true，否则返回 false
    return atomic_cmpxchg(UNLOCKED, LOCKED, (ptr_t)&lock->status) == UNLOCKED;
}

void spin_lock_acquire(spin_lock_t *lock)
{
    /* TODO: [p2-task2] acquire spin lock */
    while (!spin_lock_try_acquire(lock));   // 自旋等待
}

void spin_lock_release(spin_lock_t *lock)
{
    /* TODO: [p2-task2] release spin lock */
    lock->status = UNLOCKED;
}

int do_mutex_lock_init(int key)
{
    /* TODO: [p2-task2] initialize mutex lock */
    // 遍历锁数组，检查是否已有相同 key 的锁
    for (int i = 0; i < LOCK_NUM; i++)
    {
        if (mlocks[i].key == key)
        {
            return i; // 返回已有锁的索引
        }
    }

    // 找到一个空闲的锁
    for (int i = 0; i < LOCK_NUM; i++)
    {
        if (mlocks[i].lock.status == UNLOCKED && list_empty(&mlocks[i].block_queue))
        {
            mlocks[i].key = key;               // 设置锁的 key
            mlocks[i].lock.status = UNLOCKED;       // 初始化为未占用状态
            INIT_LIST_HEAD(&mlocks[i].block_queue); // 初始化等待队列
            return i; // 返回锁的索引
        }
    }

    return -1; // 没有可用的锁
}

void do_mutex_lock_acquire(int mlock_idx)
{
    /* TODO: [p2-task2] acquire mutex lock */
    if (mlock_idx < 0 || mlock_idx >= LOCK_NUM)
        return; // 错误的锁索引

    mutex_lock_t *lock = &mlocks[mlock_idx];

    // 尝试获取锁
    if (atomic_cmpxchg(UNLOCKED, LOCKED, (ptr_t)&lock->lock.status) == UNLOCKED)
        return; // 成功获取锁
    // 获取锁失败，阻塞当前任务
    do_block(&current_running->list, &lock->block_queue);
}

void do_mutex_lock_release(int mlock_idx)
{
    /* TODO: [p2-task2] release mutex lock */
    if (mlock_idx < 0 || mlock_idx >= LOCK_NUM)
        return; // 错误的锁索引
    mutex_lock_t *lock = &mlocks[mlock_idx];

    if (!list_empty(&lock->block_queue))
    {
        // 有等待任务，唤醒一个
        list_node_t *node_to_be_unblocked = list_pop(&lock->block_queue);
        do_unblock(node_to_be_unblocked);
    }
    else
    {
        // 没有等待任务，释放锁
        lock->lock.status = UNLOCKED;
    }
}
