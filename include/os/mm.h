/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *            Copyright (C) 2018 Institute of Computing Technology, CAS
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *                                   Memory Management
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
#ifndef MM_H
#define MM_H

#include <os/list.h>
#include <os/sched.h>
#include <pgtable.h>
#include <printk.h>
#include <type.h>

#define MAP_KERNEL 1
#define MAP_USER 2
#define MEM_SIZE 32
#define PAGE_SIZE 4096                       // 4K
#define INIT_KERNEL_STACK 0xffffffc051000000 // initial kernel stack physical address
#define FREEMEM_KERNEL 0xffffffc052000000    // kernel free memory start address
#define MAX_FREE_PAGE 4096                   // max free page number
#define MAX_SWAP_PAGE 32                     // max swap page number, is 256 sectors = 128KB

/* Rounding; only works for n = power of two */
#define ROUND(a, n) (((((uint64_t)(a)) + (n) - 1)) & ~((n) - 1))
#define ROUNDDOWN(a, n) (((uint64_t)(a)) & ~((n) - 1))

typedef struct pagescontrol {
    list_node_t list;
    ptr_t va;         // 不同的进程，其 va 可能相同，为实际执行时程序使用的地址。用作调试信息。
    ptr_t kva;        // 但内核态虚拟地址 kva 一定不同，存储这些程序的各种数据。这里kva约等于物理地址pa
    pid_t owner;      // 该页所属的进程id
    pcb_t *owner_pcb; // 该页所属的进程控制块
} pgctrl_t;           // 在内存的视角下

typedef struct swapedpages {
    list_node_t list;
    int blkid;   // 该页在交换区中的索引
    pid_t owner; // 该页所属的进程id
    ptr_t va;    // 该页对应的虚拟地址，用作调试信息
} spgctrl_t;     // 在SD卡的视角下

extern ptr_t allocPage(int numPage);
// TODO [P4-task1] */
void freePage(ptr_t baseAddr);

void init_pages_lists();
ptr_t alloc2pcb(uintptr_t va, pcb_t *pcb); // 由根据申请的进程，及其申请的虚拟地址，分配物理页，返回内核虚拟地址
void free_pcb_pgs(pcb_t *pcb);

void swapout(int pgid);
void swap_randomly();
void swapin(spgctrl_t *swp, pcb_t *pcb);
spgctrl_t *pop_swap(ptr_t va, pcb_t *pcb);

extern list_head freepages_head;
extern list_head swaparea_head;

uintptr_t check_va2kva(uintptr_t va, pcb_t *owner_pcb);

void map_device_page(uintptr_t va, uintptr_t pa, PTE *pgdir);

// #define S_CORE
// NOTE: only need for S-core to alloc 2MB large page
#ifdef S_CORE
#define LARGE_PAGE_FREEMEM 0xffffffc056000000
#define USER_STACK_ADDR 0x400000
extern ptr_t allocLargePage(int numPage);
#else
// NOTE: A/C-core
#define USER_STACK_ADDR 0xf00010000
#endif

// TODO [P4-task1] */
extern void *kmalloc(size_t size);
extern void share_pgtable(uintptr_t dest_pgdir, uintptr_t src_pgdir);
extern uintptr_t alloc_page_helper(uintptr_t va, pcb_t *pcb);

// TODO [P4-task4]: shm_page_get/dt */
uintptr_t shm_page_get(int key);
void shm_page_dt(uintptr_t addr);

/* For debug use */
void print_va_at_pgdir(uintptr_t va, uintptr_t pgdir_va);

static inline void pf_list_print(list_head *listptr) {
    list_node_t *next = listptr;
    while ((next = next->next) != listptr) {
        printl("kva 0x%x ", list_entry(next, pgctrl_t, list)->kva); // kva约等于物理地址pa，使用%x打印低32位足矣
        printl("owener %d ", list_entry(next, pgctrl_t, list)->owner);
        printl("va 0x%lx ", list_entry(next, pgctrl_t, list)->va);
        printl("\n");
    }
}

static inline void swp_list_print(list_head *listptr) {
    list_node_t *next = listptr;
    while ((next = next->next) != listptr) {
        printl("blkid %d ", list_entry(next, spgctrl_t, list)->blkid);
        printl("owener %d ", list_entry(next, spgctrl_t, list)->owner);
        printl("va 0x%lx ", list_entry(next, spgctrl_t, list)->va);
        printl("\n");
    }
}

#endif /* MM_H */
