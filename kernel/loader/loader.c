#include <os/task.h>
#include <os/string.h>
#include <os/kernel.h>
#include <type.h>

#define USERSPACE_BASE 0x52000000
#define APPSIZE 0x10000
#define APPMEMADDR 0x52200000

/* p1-task4 */
uint64_t loadfptr(int phy_store_addr, int gap_size, uint64_t mem_store_addr)    // load & find pointer in sectors
{
    int start_sector = phy_store_addr / SECTOR_SIZE;
    int end_sector = (phy_store_addr + gap_size - 1) / SECTOR_SIZE;
    int bytes_offset = phy_store_addr % SECTOR_SIZE;
    bios_sd_read(mem_store_addr, end_sector - start_sector + 1, start_sector);
    return mem_store_addr + bytes_offset;
}

uint64_t load_task_img(char *taskname)
{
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