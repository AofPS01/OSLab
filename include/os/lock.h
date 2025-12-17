/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *            Copyright (C) 2018 Institute of Computing Technology, CAS
 *               Author : Han Shukai (email : hanshukai@ict.ac.cn)
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *                                   Thread Lock
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * */

#ifndef INCLUDE_LOCK_H_
#define INCLUDE_LOCK_H_

#include <os/list.h>

#define LOCK_NUM 16

typedef enum {
    UNLOCKED,
    LOCKED,
} lock_status_t;

typedef struct spin_lock {
    volatile lock_status_t status;
} spin_lock_t;

typedef struct mutex_lock {
    spin_lock_t lock;  // 进程使用互斥锁的情况
    spin_lock_t guard; // 保护 key 和 block_queue 的自旋锁
    list_head block_queue;
    int key;     // 用于标识已经分配的锁，通过 key 可以找到同一把锁
    int masters; // 该锁的引用计数（用于多次初始化同一把锁的情况）
    pid_t owner; // 当前持有锁的进程 PID（用于回收资源），一把锁同一时间只能被一个进程持有，因此这样可行
} mutex_lock_t;

extern mutex_lock_t mlocks[LOCK_NUM];

void init_locks(void);

void spin_lock_init(spin_lock_t *lock);
int spin_lock_try_acquire(spin_lock_t *lock);
void spin_lock_acquire(spin_lock_t *lock);
void spin_lock_release(spin_lock_t *lock);

int do_mutex_lock_init(int key);
void do_mutex_lock_acquire(int mlock_idx);
void do_mutex_lock_release(int mlock_idx);
void do_mutex_lock_cleanup(int mlock_idx);

/************************************************************/
typedef struct barrier {
    // TODO [P3-TASK2 barrier]
    spin_lock_t lock;     // 保护下面字段的自旋锁（短期持有），保证原子操作
    list_head wait_queue; // 等待队列（阻塞在当前 barrier 的 PCB 的 list 节点）
    int key;              // 可通过 key 找到同一把 barrier（do_barrier_init 用）
    int goal;             // 需要到达的人数（屏障尺寸）
    int count;            // 当前已经到达的数量（0..goal-1）
} barrier_t;

#define BARRIER_NUM 16

void init_barriers(void);
int do_barrier_init(int key, int goal);
void do_barrier_wait(int bar_idx);
void do_barrier_destroy(int bar_idx);

typedef struct condition {
    // TODO [P3-TASK2 condition]
    spin_lock_t lock;      // 保护下面字段的自旋锁（短期持有），保证原子操作
    list_head block_queue; // 等待队列
    int key;               // 可通过 key 找到同一把 condition（do_condition_init 用）
} condition_t;

#define CONDITION_NUM 16

void init_conditions(void);
int do_condition_init(int key);
void do_condition_wait(int cond_idx, int mutex_idx);
void do_condition_signal(int cond_idx);
void do_condition_broadcast(int cond_idx);
void do_condition_destroy(int cond_idx);

typedef struct semaphore {
    // TODO [P3-TASK2 semaphore]
    spin_lock_t lock;      // 保护下面字段的自旋锁（短期持有），保证原子操作
    list_head block_queue; // 等待队列
    int key;               // 可通过 key 找到同一把 semaphore（do_semaphore_init 用）
    unsigned int count;    // 信号量计数值
} semaphore_t;

#define SEMAPHORE_NUM 16

void init_semaphores(void);
int do_semaphore_init(int key, int init);
void do_semaphore_up(int sema_idx);
void do_semaphore_down(int sema_idx);
void do_semaphore_destroy(int sema_idx);

#define MAX_MBOX_LENGTH (64)

typedef struct mailbox {
    // TODO [P3-TASK2 mailbox]
    spin_lock_t lock;      // 保护下面字段的自旋锁（短期持有），保证原子操作
    list_head block_queue; // 信箱阻塞队列
    int namecheck;         // 用于简单验证信箱一致性
    // int key;                   // 可通过 key 找到同一把 mailbox（do_mailbox_init 用），但这里简单实现为 mbox 的下标
    int citence;                   // 引用计数
    char buf[MAX_MBOX_LENGTH + 1]; // 消息缓冲区，+ 1 用作表示结束符
    int head;                      // 指示消息缓冲区的读位置
    int tail;                      // 指示消息缓冲区的写位置
    // 保证 head <= tail < MAX_MBOX_LENGTH
} mailbox_t;

#define MBOX_NUM 16

void init_mbox();
int do_mbox_open(char *name);
void do_mbox_close(int mbox_idx);
int do_mbox_send(int mbox_idx, void *msg, int msg_length);
int do_mbox_recv(int mbox_idx, void *msg, int msg_length);

/************************************************************/

#endif
