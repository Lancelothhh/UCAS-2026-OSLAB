#include <os/task.h>
#include <os/string.h>
#include <os/kernel.h>
#include <type.h>

uint64_t load_task_img(int taskid)
{
    /**
     * TODO:
     * 1. [p1-task3] load task from image via task id, and return its entrypoint
     * 2. [p1-task4] load task via task name, thus the arg should be 'char *taskname'
     */
    //[p1-task3]
    int init_sector=16+taskid*15;
    long app_loc=TASK_MEM_BASE+taskid*TASK_SIZE;
    bios_sd_read(app_loc,15,init_sector);

    

    return app_loc;
}