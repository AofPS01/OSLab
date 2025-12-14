#include <assert.h>
#include <os/kernel.h>
#include <os/loader.h>
#include <os/mm.h>
#include <os/string.h>
#include <os/task.h>
#include <pgtable.h>
#include <type.h>

uint64_t load_task_img(char *taskname, pcb_t *pcb) {
    /**
     * TODO:
     * 1. [p1-task3] load task from image via task id, and return its entrypoint
     * 2. [p1-task4] load task via task name, thus the arg should be 'char *taskname'
     */
    int taskidx = 0;
    for (taskidx = 0; taskidx < TASK_MAXNUM; ++taskidx) {
        if (strcmp(tasks[taskidx].task_name, taskname) == 0) {
            break;
        }
    }
    assert(taskidx < TASK_MAXNUM);
    return load_task_img_by_id(taskidx, pcb);
}

uint64_t load_task_img_by_id(int taskid, pcb_t *pcb) {
    /** TODO:
     * load task from image via task id, and return its entrypoint
     */
    assert(taskid >= 0 && taskid < TASK_MAXNUM);
    static uint8_t sdrdbuf[PAGE_SIZE * 2]; // temporary buffer to load task image, 8KB is for safety of 4KB read

    uint32_t start_sector = tasks[taskid].store_addr / SECTOR_SIZE;
    uint64_t offsets = tasks[taskid].store_addr % SECTOR_SIZE;
    uint64_t mem_va = tasks[taskid].entry;
    int needed_page_num = (tasks[taskid].task_memsz - 1 + PAGE_SIZE) / PAGE_SIZE;
    uint64_t mem_kva = 0;

    // the `<=` in the next line MUST be preserved !!
    // the extra page is used to transfer offseted data
    // due to the lack of padding / alignment in img
    for (int i = 0; i <= needed_page_num; i++) { // 读 2 页，写 1 页
                                                 // 多读、写的部分用于处理 offset 问题，实际对程序运行并无影响
        // alloc a new page
        mem_kva = alloc_page_helper(mem_va, pcb); // 写入到 mem_kva 处

        // read sd
        bios_sd_read(
            kva2pa((uintptr_t)sdrdbuf),
            2 * PAGE_SIZE / SECTOR_SIZE,
            start_sector);

        // shift task entrypoint to the right address
        memcpy(
            (uint8_t *)(mem_kva),
            (uint8_t *)(sdrdbuf + offsets),
            PAGE_SIZE);

        start_sector += PAGE_SIZE / SECTOR_SIZE;
        mem_va += PAGE_SIZE;
    }
    return tasks[taskid].entry;
}
