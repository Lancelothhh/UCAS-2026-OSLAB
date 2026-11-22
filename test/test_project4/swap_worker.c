#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>

#define PAGE_SIZE 4096
#define PAGE_COUNT 1025

int main(int argc,char *argv[])
{
    if(argc<4){
        return 1;
    }

    int id=atoi(argv[1]);
    int row=atoi(argv[2]);
    int handle=atoi(argv[3]);
    uintptr_t base=id==0?0x20000000UL:0x30000000UL;

    sys_move_cursor(0,row);
    printf("Swap %d ready",id);
    sys_barrier_wait(handle);
    sys_move_cursor(0,row);
    printf("Swap %d started",id);

    for(int i=0;i<PAGE_COUNT;i++){
        volatile uint64_t *page=(volatile uint64_t *)(base+(uintptr_t)i*PAGE_SIZE);
        *page=0x9e3779b97f4a7c15UL^(uint64_t)i;
        if((i+1)%256==0){
            sys_move_cursor(0,row);
            printf("Swap %d wrote %d pages",id,i+1);
        }
    }

    sys_move_cursor(0,row);
    printf("Swap %d verifying",id);
    for(int i=PAGE_COUNT-1;i>=0;i--){
        volatile uint64_t *page=(volatile uint64_t *)(base+(uintptr_t)i*PAGE_SIZE);
        uint64_t expected=0x9e3779b97f4a7c15UL^(uint64_t)i;
        if(*page!=expected){
            sys_move_cursor(0,row);
            printf("Swap %d failed at page %d",id,i);
            return 1;
        }
        if(i%256==0){
            sys_move_cursor(0,row);
            printf("Swap %d verified through %d",id,i);
        }
    }

    sys_move_cursor(0,row);
    printf("Swap %d passed: %d pages",id,PAGE_COUNT);
    return 0;
}
