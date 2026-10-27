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

    int consumption = 1;
    int sum_consumption = 0;
    int last_printed_consumption=0;
    long time_base=sys_get_timebase();
    long pre_tick=sys_get_tick();

    while (1)
    {
        sys_mutex_acquire(handle_lock);

        while (*(num_staff) == 0)
        {
            sys_condition_wait(handle_cond, handle_lock);
        }

        *(num_staff) -= consumption;
        sum_consumption += consumption;

        sys_mutex_release(handle_lock);

        int next;
        while((next = rand() % 3) == 0);

        long after_tick=sys_get_tick();
        long elapsed_ticks=after_tick-pre_tick;

        if(elapsed_ticks>=time_base*2)
        {
            int consumed=sum_consumption-last_printed_consumption;
            uint64_t speed100=(uint64_t)consumed*(uint64_t)time_base*100/(uint64_t)elapsed_ticks;

            sys_move_cursor(0, print_location);
            printf("> [TASK] Total consumed %d products, speed %u.%02u products/s (Sleep %d seconds)",
                sum_consumption,(unsigned)(speed100/100),(unsigned)(speed100 % 100),next);

            pre_tick=after_tick;
            last_printed_consumption=sum_consumption;
        }

        sys_sleep(next);
    }
#endif

    return 0;
}