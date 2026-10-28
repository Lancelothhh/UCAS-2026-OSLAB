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

    int consumption=1;
    int sum_consumption=0;
    int interval_consumption=0;
    long time_base=sys_get_timebase();
    long start_tick=0;
    long last_print_tick=0;
    int started=0;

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

        *(num_staff) -= consumption;
        sum_consumption += consumption;
        interval_consumption += consumption;

        sys_mutex_release(handle_lock);


        long now_tick=sys_get_tick();
        long elapsed_ticks=now_tick-start_tick;
        long interval_ticks=now_tick-last_print_tick;

        if(interval_ticks>=time_base*5){
            uint64_t total_speed100=(uint64_t)sum_consumption*(uint64_t)time_base*100/(uint64_t)elapsed_ticks;
            uint64_t interval_speed100=(uint64_t)interval_consumption*(uint64_t)time_base*100/(uint64_t)interval_ticks;

            sys_move_cursor(0,print_location);
            printf("> [TASK] Total %d, total avg %u.%02u, recent avg %u.%02u products/s ",
                sum_consumption,(unsigned)(total_speed100/100),(unsigned)(total_speed100%100),
                (unsigned)(interval_speed100/100),(unsigned)(interval_speed100%100));

            interval_consumption=0;
            last_print_tick=now_tick;
        }

    }
#endif

    return 0;
}