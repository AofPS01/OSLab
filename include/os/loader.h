#ifndef __INCLUDE_LOADER_H__
#define __INCLUDE_LOADER_H__

#include <type.h>

uint64_t loadfptr(int phy_store_addr, int gap_size, uint64_t mem_store_addr);
uint64_t load_task_img(char *taskname);
uint64_t load_task_img_by_id(int taskid);

#endif