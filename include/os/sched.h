/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *            Copyright (C) 2018 Institute of Computing Technology, CAS
 *               Author : Han Shukai (email : hanshukai@ict.ac.cn)
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *        Process scheduling related content, such as: scheduler, process blocking,
 *                 process wakeup, process creation, process kill, etc.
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

#ifndef INCLUDE_SCHEDULER_H_
#define INCLUDE_SCHEDULER_H_

#include <os/list.h>
#include <os/lock.h>
#include <os/smp.h>
#include <pgtable.h>
#include <type.h>

#define NUM_MAX_TASK 16

/* used to save register infomation */
/* used in privillage switch from user to supervisor or opposite */
typedef struct regs_context {
    /* Saved main processor registers.*/
    reg_t regs[32];

    /* Saved special registers. */
    reg_t sstatus;
    reg_t sepc;
    reg_t sbadaddr; // it's equivalent to stval, just different name in old&new standards.
    reg_t scause;
} regs_context_t;

/* used to save register infomation in switch_to, used in pcb switch @kernel state */
typedef struct switchto_context {
    /* Callee saved registers.*/
    reg_t regs[14];
} switchto_context_t;

typedef enum {
    /* TASK_UNUSED: PCB 槽未被使用，处于可分配状态。分配新进程时可直接使用该槽。
     * 默认为此状态
     */
    TASK_UNUSED,

    /* TASK_ZOMBIE: 进程已退出至僵尸态），保留退出信息等待父进程回收。
     *             与 TASK_UNUSED 区分：ZOMBIE 表示曾被占用且可能被父进程查询或回收。
     */
    TASK_ZOMBIE,

    /* TASK_BLOCKED: 进程被阻塞，正在等待某个事件或资源（例如等待 I/O、sleep、锁等）。
     *              不在就绪队列中，等待被唤醒后变为 TASK_READY。
     */
    TASK_BLOCKED,

    /* TASK_READY: 已准备好运行的进程，位于 `ready_queue` 中，等待调度器选中运行。
     */
    TASK_READY,

    /* TASK_RUNNING: 当前正在 CPU 上运行的进程。由 `current_running` 指向。
     *               运行期间可能被抢占回到 TASK_READY，或因等待而变为 TASK_BLOCKED，
     *               或正常退出变为 TASK_ZOMBIE。
     */
    TASK_RUNNING
} task_status_t; // 按照对 CPU 资源的使用情况排序

/* 常见状态转换示例：
 *  - READY -> RUNNING -> (BLOCKED | READY | ZOMBIE)
 *  - RUNNING -> BLOCKED -> READY
 *  - RUNNING -> ZOMBIE -> UNUSED （经父进程 wait 回收后）
 */

/* Process Control Block */
typedef struct pcb { // NOTE: this order must be preserved, which is defined in regs.h!!
    /* register context */
    reg_t kernel_sp;
    reg_t user_sp;
    ptr_t kernel_stack_base;
    ptr_t user_stack_base;

    /* previous, next pointer */
    list_node_t list;
    list_head wait_list;

    /* process id */
    pid_t pid;

    // // [p3-task2] Resource recycling related info
    // int barrier_idx;   // 当前进程阻塞的 barrier 索引，-1 表示未阻塞在 barrier 上
    // int condition_idx; // 当前进程阻塞的 condition 索引，-1 表示未阻塞在 condition 上
    // 暂不考虑这两个的资源回收，因为一个进程可能会占据多份资源，一份资源也可能被多个进程使用

    /* multi core related */
    uint64_t cpu_id; // 进程绑定的核心 ID
    uint64_t mask;   // 调度时使用，指示该进程可运行的核心集合

    // 页表基址
    PTE pgdir;                    // 进程的页表目录基址（最高一级）
    list_head used_pageframes;    // 该进程已使用的物理页框链表
    list_head swapped_pageframes; // 该进程已换出的物理页框链表

    /* BLOCK | READY | RUNNING | ZOMBIE */
    task_status_t status;

    /* cursor position */
    int cursor_x;
    int cursor_y;

    /* current working directory inode */
    uint32_t cwd_ino;

    /* time(seconds) to wake up sleeping PCB */
    uint64_t wakeup_time;

} pcb_t;

typedef struct flight_info {
    int progress;
    int needstop;
    int stage;
    int timeslice;
} flight_info_t;

extern flight_info_t flights[NUM_MAX_TASK];

/* ready queue to run */
extern list_head ready_queue;

/* sleep queue to be blocked in */
extern list_head sleep_queue;

/* current running task PCB */
register pcb_t *current_running asm("tp");
extern pid_t process_id;

extern pcb_t pcb[NUM_MAX_TASK];
extern int pcb_used[NUM_MAX_TASK];
extern pcb_t pid0pcb[NR_CPUS];

extern void switch_to(pcb_t *prev, pcb_t *next);
extern pid_t initpcb(int i, char *name, int argc, char **argv);
extern void ret_from_exception();

void do_scheduler(void);
void do_sleep(uint32_t);

void do_block(list_node_t *, list_head *queue, spin_lock_t *);
void do_unblock(list_node_t *);

void get_proper_task(list_head *queue);
void set_sche_workload(int, int);

/************************************************************/
/* TODO [P3-TASK1] exec exit kill waitpid ps*/
#ifdef S_CORE
extern pid_t do_exec(int id, int argc, uint64_t arg0, uint64_t arg1, uint64_t arg2);
#else
extern pid_t do_exec(char *name, int argc, char *argv[]);
#endif
extern void do_exit(int status);
extern int do_kill(pid_t pid);
extern int do_waitpid(pid_t pid);
extern void do_process_show();
extern pid_t do_getpid();
extern void print_task_info(void);
extern int do_taskset(int pid, int mask);
/************************************************************/

#endif
