#include <os/task.h>
#include <os/string.h>
#include <os/kernel.h>
#include <type.h>

#define TASKNUM_LOC 0x502001fa
#define USERSPACE_BASE 0x52000000
#define APPSIZE 0x10000
#define FIXED_TASK_SECTORS 15

uint64_t load_task_img(int taskid)
{
    /**
     * TODO:
     * 1. [p1-task3] load task from image via task id, and return its entrypoint
     * 2. [p1-task4] load task via task name, thus the arg should be 'char *taskname'
     */
    short tasknum = *((short *)TASKNUM_LOC);
    if (taskid <= 0 || taskid > tasknum)
        return 0;
    uint64_t task_entry = USERSPACE_BASE + (taskid - 1) * APPSIZE;
    bios_sd_read(task_entry, FIXED_TASK_SECTORS, 1 + taskid * FIXED_TASK_SECTORS);
    return task_entry;
}