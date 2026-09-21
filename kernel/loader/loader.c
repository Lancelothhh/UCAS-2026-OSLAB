#include <os/task.h>
#include <os/string.h>
#include <os/kernel.h>
#include <type.h>

//[p1-task3]
// uint64_t load_task_img(int taskid)
// {
//     /**
//      * TODO:
//      * 1. [p1-task3] load task from image via task id, and return its entrypoint
//      * 2. [p1-task4] load task via task name, thus the arg should be 'char *taskname'
//      */
//     //[p1-task3]
//     int init_sector=16+taskid*15;
//     long app_loc=TASK_MEM_BASE+taskid*TASK_SIZE;
//     bios_sd_read(app_loc,15,init_sector);
//     return app_loc;
// }

//[p1-task4]
// static uint8_t sector_buf[SECTOR_SIZE];

// uint64_t load_task_img(char *taskname){
//     uint16_t tasknum=*(volatile uint16_t *)0x502001fa;
//     if(tasknum>TASK_MAXNUM)
//     return 0;
    
//     for(int i=0;i<tasknum;i++){
//         if(strcmp(tasks[i].name,taskname)==0){
//             uint64_t app_mem=TASK_MEM_BASE+i*TASK_SIZE;
//             uint64_t app_location=tasks[i].app_location;
//             uint64_t app_size=tasks[i].app_size;

//             unsigned app_sector=app_location/SECTOR_SIZE;
//             unsigned inside_offset=app_location%512;

//             bios_sd_read((unsigned)(uintptr_t)sector_buf,1,app_sector);
//             uint64_t first_bytes=SECTOR_SIZE-inside_offset;

//             if (first_bytes>app_size){first_bytes=app_size;}
//             memcpy((uint8_t *)(uintptr_t)app_mem,sector_buf+inside_offset,(uint32_t)first_bytes);

//             uint64_t remaining=app_size-first_bytes;

//             if (remaining>0) {
//                 unsigned remaining_sectors=(unsigned)((remaining+511)/SECTOR_SIZE);
//                 bios_sd_read((unsigned)(uintptr_t)(app_mem + first_bytes),remaining_sectors,app_sector + 1);
//             }

//         return app_mem;

//         }
        
//     }
//     return 0;
// }

//[p1-task5]
static uint8_t sector_buf[SECTOR_SIZE];

uint64_t load_task_img(char *taskname,unsigned short tasknum){
    unsigned short app_image_start_sector=*(unsigned short *)0x502001fa;
    if(tasknum>TASK_MAXNUM)
    return 0;
    
    for(int i=0;i<tasknum;i++){
        if(strcmp(tasks[i].name,taskname)==0){
            uint64_t app_mem=TASK_MEM_BASE+i*TASK_SIZE;
            uint64_t app_location=tasks[i].app_location;
            uint64_t app_size=tasks[i].app_size;

            unsigned app_sector=app_location/SECTOR_SIZE+app_image_start_sector;
            unsigned inside_offset=app_location%512;

            bios_sd_read((unsigned)(uintptr_t)sector_buf,1,app_sector);
            uint64_t first_bytes=SECTOR_SIZE-inside_offset;

            if (first_bytes>app_size){first_bytes=app_size;}
            memcpy((uint8_t *)(uintptr_t)app_mem,sector_buf+inside_offset,(uint32_t)first_bytes);

            uint64_t remaining=app_size-first_bytes;

            if (remaining>0) {
                unsigned remaining_sectors=(unsigned)((remaining+511)/SECTOR_SIZE);
                bios_sd_read((unsigned)(uintptr_t)(app_mem + first_bytes),remaining_sectors,app_sector + 1);
            }

        return app_mem;

        }
        
    }
    return 0;
}