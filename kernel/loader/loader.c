#include <os/task.h>
#include <os/string.h>
#include <os/kernel.h>
#include <os/loader.h>
#include <os/mm.h>
#include <type.h>

#define TASK_BEGIN 0x10000


//[p1-task5]
static uint8_t sector_buf[PAGE_SIZE];

int load_task_page(uint64_t app_location,uint64_t app_size,uintptr_t p_memsz,uint64_t page_va,uint64_t page_kva){
    uint64_t offset=page_va-TASK_BEGIN;
    uint64_t file_bytes;
    uint64_t copied=0;
    uint64_t disk_offset;
    uint8_t *page=(uint8_t *)(uintptr_t)page_kva;
    unsigned short app_image_start_sector=*(unsigned short *)pa2kva(0x502001fa);

    if(offset>=p_memsz){
        return 0;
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
    local_flush_icache_all();

    return 1;
}