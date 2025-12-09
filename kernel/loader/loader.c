#include <os/kernel.h>
#include <os/loader.h>
#include <os/string.h>
#include <os/task.h>
#include <type.h>

#define USERSPACE_BASE 0xffffffc052000000
#define APPSIZE 0x10000
#define APPMEMADDR 0xffffffc052100000

/* p1-task4 */
uint64_t loadfptr(int phy_store_addr, int gap_size, uint64_t mem_store_addr) // load & find pointer in sectors
{
    int start_sector = phy_store_addr / SECTOR_SIZE;
    int end_addr = phy_store_addr + gap_size;
    int end_sector = end_addr / SECTOR_SIZE + (end_addr % SECTOR_SIZE != 0);
    int bytes_offset = phy_store_addr % SECTOR_SIZE;
    bios_sd_read(mem_store_addr, end_sector - start_sector, start_sector);
    return mem_store_addr + bytes_offset;
}

uint64_t load_task_img(char *taskname) {
    /**
     * TODO:
     * 1. [p1-task3] load task from image via task id, and return its entrypoint
     * 2. [p1-task4] load task via task name, thus the arg should be 'char *taskname'
     */
    uint8_t *src, *dst;
    int taskidx = 0;
    for (taskidx = 0; taskidx < TASK_MAXNUM; ++taskidx) {
        if (strcmp(tasks[taskidx].task_name, taskname) == 0) {
            src = (uint8_t *)loadfptr(tasks[taskidx].store_addr, tasks[taskidx].task_size, APPMEMADDR);
            dst = (uint8_t *)((uintptr_t)(USERSPACE_BASE + taskidx * APPSIZE));
            memcpy(dst, src, tasks[taskidx].task_size);
            return tasks[taskidx].entry;
        }
    }
    return 0;
}

uint64_t load_task_img_by_id(int taskid) {
    /** TODO:
     * load task from image via task id, and return its entrypoint
     */
    uint8_t *src, *dst;
    if (taskid < 0 || taskid >= TASK_MAXNUM) {
        return 0;
    }
    src = (uint8_t *)loadfptr(tasks[taskid].store_addr, tasks[taskid].task_size, APPMEMADDR);
    dst = (uint8_t *)((uintptr_t)(USERSPACE_BASE + taskid * APPSIZE));
    memcpy(dst, src, tasks[taskid].task_size);
    return tasks[taskid].entry;
}
