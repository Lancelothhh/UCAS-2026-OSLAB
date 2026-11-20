#include <os/task.h>
#include <os/string.h>
#include <os/kernel.h>
#include <os/loader.h>
#include <os/mm.h>
#include <type.h>

#define TASK_BEGIN 0x10000


//[p1-task5]
static uint8_t sector_buf[PAGE_SIZE];

uint64_t load_task_img(char *taskname,unsigned short tasknum,uintptr_t *p_memsz){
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

int load_task_page(uint64_t app_location,uint64_t app_size,uintptr_t p_memsz,uint64_t page_va,uint64_t page_kva){
    uint64_t offset=page_va-TASK_BEGIN;
    uint64_t file_bytes;
    uint64_t copied=0;
    uint64_t disk_offset;
    uint8_t *page=(uint8_t *)(uintptr_t)page_kva;
    unsigned short app_image_start_sector=*(unsigned short *)pa2kva(0x502001fa);

    if(offset>=p_memsz){
        return -1;
    }

    memset(page,0,PAGE_SIZE);

    if(offset<app_size){
        file_bytes=app_size-offset;
        if(file_bytes>PAGE_SIZE){
            file_bytes=PAGE_SIZE;
        }

        disk_offset=app_location+offset;

        while(copied<file_bytes){
            uint64_t sector_offset=disk_offset%SECTOR_SIZE;
            uint64_t bytes=SECTOR_SIZE-sector_offset;
            if(bytes>file_bytes-copied){
                bytes=file_bytes-copied;
            }

            unsigned sector=app_image_start_sector+disk_offset/SECTOR_SIZE;
            bios_sd_read((unsigned)kva2pa((uintptr_t)sector_buf),1,sector);
            memcpy(page+copied,sector_buf+sector_offset,(uint32_t)bytes);

            copied+=bytes;
            disk_offset+=bytes;
        }
    }

    return 1;
}