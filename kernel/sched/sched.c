#include <os/list.h>
#include <os/lock.h>
#include <os/sched.h>
#include <os/time.h>
#include <os/mm.h>
#include <screen.h>
#include <printk.h>
#include <assert.h>

pcb_t pcb[NUM_MAX_TASK];
const ptr_t pid0_stack = INIT_KERNEL_STACK + PAGE_SIZE;
// 这个是kernel使用的进程，所以为0
pcb_t pid0_pcb = {
    .pid = 0,
    .kernel_sp = (ptr_t)pid0_stack,
    .user_sp = (ptr_t)pid0_stack
};

// ready queue to run
LIST_HEAD(ready_queue);
// sleep queue to be blocked in
LIST_HEAD(sleep_queue);

/* global process id */
// 这个是用来给各个进程分配pid的，全局唯一，从1开始
pid_t process_id = 1;

void do_scheduler(void)
{
    // TODO: [p2-task3] Check sleep queue to wake up PCBs
    check_sleeping();
    /************************************************************/
    /* Do not touch this comment. Reserved for future projects. */
    /************************************************************/
    pcb_t *prev = current_running;
    // TODO: [p2-task1] Modify the current_running pointer.
    list_node_t *next_node;
    if(prev->status==TASK_RUNNING)  // 处理主动中断的情况
    {
        list_add_tail(&prev->list, &ready_queue);   // 轮转式调度
        prev->status = TASK_READY;
    }
    if(list_empty(&ready_queue))
    {
        do_scheduler(); // nothing to do 
        return;
    }
    else
    {
        next_node = list_pop(&ready_queue);
    }
    current_running = list_entry(next_node, pcb_t, list);
    current_running->status = TASK_RUNNING;

    // TODO: [p2-task1] switch_to current_running
    switch_to(prev, current_running);
}

void do_sleep(uint32_t sleep_time)
{
    // TODO: [p2-task3] sleep(seconds)
    // NOTE: you can assume: 1 second = 1 `timebase` ticks
    // 1. block the current_running
    // 2. set the wake up time for the blocked task
    // 3. reschedule because the current_running is blocked.
    list_add_tail(&current_running->list, &sleep_queue);
    current_running->wakeup_time = get_timer() + sleep_time;
    current_running->status = TASK_BLOCKED;
    do_scheduler();
}

void do_block(list_node_t *pcb_node, list_head *queue)
{
    // TODO: [p2-task2] block the pcb task into the block queue
    list_add_tail(pcb_node, queue);
    list_entry(pcb_node, pcb_t, list)->status = TASK_BLOCKED;
    do_scheduler();
}

void do_unblock(list_node_t *pcb_node)
{
    // TODO: [p2-task2] unblock the `pcb` from the block queue
    list_add_tail(pcb_node, &ready_queue);
    list_entry(pcb_node, pcb_t, list)->status = TASK_READY;
}
