#include <os/list.h>
#include <os/lock.h>
#include <os/sched.h>
#include <os/time.h>
#include <os/mm.h>
#include <os/kernel.h>
#include <os/task.h>
#include <os/loader.h>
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

const char *status_str[] = {
    "BLOCKED",
    "RUNNING",
    "READY",
    "EXITED",
    "UNUSED"
};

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

flight_info_t flights[NUM_MAX_TASK];
const int MAXTIMESLICE = 8;
int isinit = 1;

// void do_scheduler(void)
// {
//     pcb_t *prev = current_running;
//     list_node_t *next_node;
//     if(prev->status==TASK_RUNNING)  // 处理主动中断的情况
//     {
//         list_add_tail(&prev->list, &ready_queue);   // 轮转式调度
//         prev->status = TASK_READY;
//     }
//     if(list_empty(&ready_queue))
//     {
//         do_scheduler(); // nothing to do, maybe dangerous
//         return;
//     }
//     get_proper_task(&ready_queue);
//     next_node = list_pop(&ready_queue);
//     current_running = list_entry(next_node, pcb_t, list);
//     current_running->status = TASK_RUNNING;
//     int ts = flights[current_running->pid].timeslice;
//     if (ts <= 0 || current_running->pid <= 0 || current_running->pid >= NUM_MAX_TASK) ts = 1;
//     bios_set_timer(get_ticks() + TIMER_INTERVAL * ts);

//     switch_to(prev, current_running);
// }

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

// [p2-task5] designed by myself, used in fly1.c ~ fly5.c to upload current position of plane

void set_sche_workload(int remain_length, int check2end)
{
    pcb_t *p = current_running;
    flights[p->pid].progress = (remain_length >= check2end) ? (remain_length - check2end) * 3600 / (60 - check2end) : remain_length * 3600 / check2end;
    flights[p->pid].needstop = (flights[p->pid].stage == 1 && remain_length == 0)
                            || (flights[p->pid].stage == 0 && remain_length == check2end);
}

void get_proper_task(list_head *rdq)
{
    int maxremain = -1;
    int correspid = 1; // default pid=1
    pcb_t* p;
    flight_info_t* f;
    if (isinit) {
        // 初始化各个 flight_info 结构体
        list_for_each_entry(p, rdq, list)
        {
            flights[p->pid].progress = 3600;
            flights[p->pid].needstop = 0;
            flights[p->pid].stage = 0;
            flights[p->pid].timeslice = 1;
        }
        isinit = 0;
    }
    list_for_each_entry(p, rdq, list)
    {
        f = &flights[p->pid];
        if (f->needstop)    // skip those need to stop
            continue;
        if (f->progress > maxremain)   // 如果长度多于当前最大值，更新
        {
            maxremain = f->progress;
            correspid = p->pid;
        }
    }
    if (maxremain <= 0) // all need to stop
    {
        // reset all needstop flags
        list_for_each_entry(p, rdq, list)
        {
            flights[p->pid].progress = 3600;
            flights[p->pid].stage ^= 1; // switch stage
            flights[p->pid].needstop = 0;
            flights[p->pid].timeslice = 1;  // reset timeslice
        }
        return;
    }
    list_for_each_entry(p, rdq, list)
    {
        f = &flights[p->pid];
        if (p->pid == correspid)
        {
            int newts = f->timeslice * 2;
            if (newts > MAXTIMESLICE) newts = MAXTIMESLICE;
            f->timeslice = newts;
        }
        else
        {
            int newts = f->timeslice / 2;
            if (newts < 1) newts = 1;
            f->timeslice = newts;
        }
    }
    if (correspid >= 0) {
        list_for_each_entry(p, rdq, list) {
            if (p->pid == correspid) {
                /* 把 p->list 从队列中摘下并加到头部（list_add = add at head） */
                list_delete_entry(&p->list);
                list_add_head(&p->list, rdq); /* list_add 插入在 rdq head 之后，成为队首 */
                break;
            }
        }
    }
    return;
}

// [p3-task1] syscall related.
pid_t do_exec(char *name, int argc, char **argv)
{
    return 0;
}

void do_exit()
{
    do_kill(current_running->pid);
    do_scheduler();
}

int do_kill(pid_t pid)
{
    return 0;
}

int do_waitpid(pid_t pid)
{
    return 0;
}

void do_process_show()
{

}

pid_t do_getpid()
{
    return current_running->pid;
}
