#include <assert.h>
#include <atomic.h>
#include <os/list.h>
#include <os/lock.h>
#include <os/sched.h>
#include <os/string.h>

mailbox_t mboxes[MBOX_NUM];

typedef struct {
    int key;
    int namecheck;
} mbox_id_t; // 标识信箱

static inline mbox_id_t hash(const char *str) { // 简单的 DJB2 哈希函数
    mbox_id_t id;
    uint32_t res = 5381; // 初始值，常用的质数
    int sum = 0;
    int c;

    while ((c = *str++)) {
        res = ((res << 5) + res) + c; // res * 33 + c
        sum += c;
    }

    id.key = (int)(res % MBOX_NUM);
    id.namecheck = sum;
    return id;
}

// Initialize all mailboxes
void init_mbox(void) {
    for (int i = 0; i < MBOX_NUM; i++) {
        spin_lock_init(&mboxes[i].lock);        // 初始化为解锁状态，使用原子操作
        INIT_LIST_HEAD(&mboxes[i].block_queue); // 初始化阻塞队列
        bzero(mboxes[i].buf, MAX_MBOX_LENGTH);  // 清空消息缓冲区
        mboxes[i].namecheck = -1;               /* -1 表示未分配 */
        mboxes[i].citence = 0;                  // 引用计数初始化为0
        mboxes[i].head = 0;                     // 指示消息缓冲区的读位置
        mboxes[i].tail = 0;                     // 指示消息缓冲区的写位置
    }
}

// 获取一个 mailbox 的索引，如果没有可用的则返回 -1
int do_mbox_open(char *name) // 通过 name 哈希得到 key，用于标识同一把 mailbox
{
    printl("mailbox open name: %s\n", name);
    mbox_id_t mbox_id = hash(name);
    int i = mbox_id.key;

    spin_lock_acquire(&mboxes[i].lock); // 获取自旋锁，保护下面的字段(含读写)
    for (int times = 0;
         mboxes[i].namecheck != -1 &&
         mboxes[i].namecheck != mbox_id.namecheck;
         times++) {
        // hash 冲突，尝试下一个槽位
        i = (i + 1) % MBOX_NUM;
        spin_lock_release(&mboxes[i].lock);
        if (times >= MBOX_NUM - 1) {
            printl("No available mailbox slot!\n");
            return -1; // 没有可用的 mailbox
        }
        spin_lock_acquire(&mboxes[i].lock);
    }

    if (mboxes[i].namecheck == -1) {
        // 未分配，分配该 mailbox
        mboxes[i].namecheck = mbox_id.namecheck;
        INIT_LIST_HEAD(&mboxes[i].block_queue); // 初始化阻塞队列
        mboxes[i].head = 0;
        mboxes[i].tail = 0;
        mboxes[i].citence++; // 引用计数加一
        spin_lock_release(&mboxes[i].lock);
    } else { // 虽然有风险，但简单实现下认为相同 name 一定对应相同 namecheck
        // 已有相同 name 的 mailbox，直接返回其索引
        mboxes[i].citence++; // 引用计数加一
        spin_lock_release(&mboxes[i].lock);
    }
    printl("mailbox opened at index: %d\n", i);
    return i; // 返回新分配的 mailbox 索引
}

// 关闭 mailbox
void do_mbox_close(int mbox_idx) {
    assert(mbox_idx >= 0 && mbox_idx < MBOX_NUM);
    mailbox_t *mbox = &mboxes[mbox_idx];
    assert(mbox->citence); // 引用计数必须大于0，暗含信箱已分配

    spin_lock_acquire(&mbox->lock); // 获取自旋锁，保护下面的字段

    mbox->citence--; // 引用计数减一
    list_node_t *node;
    while ((node = list_pop(&mbox->block_queue))) { // 清空阻塞队列，让其他进程重新争抢   // 可能存在 bug
        do_unblock(node);
    }
    if (!mbox->citence) { // 释放信箱
        // 重置 mailbox 状态
        mbox->namecheck = -1;              // -1 表示未分配
        bzero(mbox->buf, MAX_MBOX_LENGTH); // 清空消息缓冲区
        mbox->head = 0;
        mbox->tail = 0;
    }
    spin_lock_release(&mbox->lock); // 释放自旋锁
}

// 发送消息到 mailbox，返回被阻塞的次数
int do_mbox_send(int mbox_idx, void *msg, int msg_length) {
    assert(mbox_idx >= 0 && mbox_idx < MBOX_NUM);

    mailbox_t *mbox = &mboxes[mbox_idx];
    assert(mbox->namecheck != -1); // 信箱必须已分配

    spin_lock_acquire(&mbox->lock);
    int ret = 0;
    while (mbox->tail + msg_length > mbox->head + MAX_MBOX_LENGTH) {
        // not enough room to store
        ret++;
        do_block(&current_running->list, &mbox->block_queue, &mbox->lock);
    }

    // msg copy
    for (int i = 0; i < msg_length; i++) {
        mbox->buf[mbox->tail % (MAX_MBOX_LENGTH + 1)] = ((char *)msg)[i];
        mbox->tail++;
    }

    list_node_t *node;
    // wake up all the node blocked on block_queue
    while ((node = list_pop(&mbox->block_queue))) {
        do_unblock(node);
    }

    spin_lock_release(&mbox->lock);
    return ret;
}

// 读取消息 from mailbox，返回被阻塞的次数
int do_mbox_recv(int mbox_idx, void *msg, int msg_length) {
    assert(mbox_idx >= 0 && mbox_idx < MBOX_NUM);

    mailbox_t *mbox = &mboxes[mbox_idx];
    assert(mbox->namecheck != -1); // 信箱必须已分配

    spin_lock_acquire(&mbox->lock);
    int ret = 0;
    while (mbox->tail < msg_length + mbox->head) {
        // not enough message to read
        ret++;
        do_block(&current_running->list, &mbox->block_queue, &mbox->lock);
    }

    // msg copy
    for (int i = 0; i < msg_length; i++) {
        ((char *)msg)[i] = mbox->buf[mbox->head % (MAX_MBOX_LENGTH + 1)];
        mbox->head++;
    }

    list_node_t *node;
    // wake up all the node blocked on block_queue
    while ((node = list_pop(&mbox->block_queue))) {
        do_unblock(node);
    }

    spin_lock_release(&mbox->lock);
    return ret;
}
