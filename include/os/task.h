#ifndef __INCLUDE_TASK_H__
#define __INCLUDE_TASK_H__

#include <type.h>

#define TASK_MEM_BASE    0xffffffc052000000
#define TASK_MAXNUM      16
#define TASK_SIZE        0x10000
#define TASK_NAME_MAXLEN 16

#define TASK_MEM_ENTRY (TASK_MEM_BASE + TASK_SIZE * TASK_MAXNUM)    // 0xffffffc052100000
#define TASK_INFO_STORE_ADDR 0xffffffc0502001f4 // used after vm enabled

#define SECTOR_SIZE 512
#define NBYTES2SEC(nbytes) (((nbytes) / SECTOR_SIZE) + ((nbytes) % SECTOR_SIZE != 0))

/* TODO: [p1-task4] implement your own task_info_t! */
typedef struct {
    int store_addr; // physical address to load the task (4 bytes)
    int task_size;  // max is 2GB, 4 bytes
    uint64_t entry; // entry point of the task (8 bytes)
    char task_name[TASK_NAME_MAXLEN];
} task_info_t;

extern task_info_t tasks[TASK_MAXNUM];

#endif