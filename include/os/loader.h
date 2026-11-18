#ifndef __INCLUDE_LOADER_H__
#define __INCLUDE_LOADER_H__

#include <type.h>
#include <os/task.h>

//[p1-task3]
//uint64_t load_task_img(int taskid);

//[p1-task4]
// uint64_t load_task_img(char *taskname);
// extern task_info_t tasks[TASK_MAXNUM];

uint64_t load_task_img(char *taskname,unsigned short tasknum,uintptr_t *p_memsz);
extern task_info_t tasks[TASK_MAXNUM];

#endif