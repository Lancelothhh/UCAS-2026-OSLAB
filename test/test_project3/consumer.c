#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <time.h>
#include <assert.h>

int main(int argc, char *argv[])
{
#ifndef S_CORE
    if (argc < 5)
    {
        printf("Error: argc = %d\n", argc);
    }
    assert(argc >= 5);

    int print_location = atoi(argv[1]);
    int handle_cond = atoi(argv[2]);
    int handle_lock = atoi(argv[3]);
    int * num_staff = (int *)(atoi(argv[4])); 

    // Set random seed
    srand(clock());

    int consumption=1;
    int sum_consumption=0;
    long time_base=sys_get_timebase();
    long start_tick=0;
    long last_print_tick=0;
    int started=0;
    uint64_t tick_history[32];
    int history_head=0;
    int history_count=0;

    while (1)
    {
        sys_mutex_acquire(handle_lock);

        while (*(num_staff) == 0)
        {
            sys_condition_wait(handle_cond, handle_lock);
        }
        long consume_tick=sys_get_tick();
        if(!started){
            start_tick=consume_tick;
            last_print_tick=consume_tick;
            started=1;
        }

        tick_history[history_head]=consume_tick;
        history_head=(history_head+1)%32;
        if(history_count<32){
            history_count++;
        }
        *(num_staff) -= consumption;
        sum_consumption += consumption;

        sys_mutex_release(handle_lock);

        int next;
        while((next = rand() % 3) == 0);

        long now_tick=sys_get_tick();
        long elapsed_ticks=now_tick-start_tick;

        if(now_tick-last_print_tick>=time_base*2){
            int window_consumption=0;
            for(int i=0;i<history_count;i++){
                int index=(history_head-history_count+i+32)%32;
                if(now_tick-tick_history[index]<=time_base*10){
                    window_consumption++;
                }
            }
            long window_ticks=elapsed_ticks;
            if(window_ticks>time_base*10){
                window_ticks=time_base*10;
            }
            uint64_t total_speed100=(uint64_t)sum_consumption*(uint64_t)time_base*100/(uint64_t)elapsed_ticks;
            uint64_t recent_speed100=(uint64_t)window_consumption*(uint64_t)time_base*100/(uint64_t)window_ticks;

            sys_move_cursor(0,print_location);
            printf("> [TASK] Total %d, total avg %u.%02u, recent avg %u.%02u products/s (Sleep %d seconds)",
                sum_consumption,(unsigned)(total_speed100/100),(unsigned)(total_speed100%100),
                (unsigned)(recent_speed100/100),(unsigned)(recent_speed100%100),next);

            last_print_tick=now_tick;
        }

        sys_sleep(next);
    }
#endif

    return 0;
}