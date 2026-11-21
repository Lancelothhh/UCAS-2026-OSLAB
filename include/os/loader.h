#ifndef __INCLUDE_LOADER_H__
#define __INCLUDE_LOADER_H__

#include <type.h>
#include <os/task.h>
#include <os/mm.h>

int load_task_page(uint64_t app_location,uint64_t app_size,uintptr_t p_memsz,uint64_t page_va,uint64_t page_kva);
extern task_info_t tasks[TASK_MAXNUM];

#endif