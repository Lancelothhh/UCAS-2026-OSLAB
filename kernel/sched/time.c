#include <os/list.h>
#include <os/sched.h>
#include <type.h>
#include <os/fs.h>

uint64_t time_elapsed = 0;
uint64_t time_base = 0;

uint64_t get_ticks()
{
    uint64_t ticks;
    __asm__ __volatile__(
        "rdtime %0"
        : "=r"(ticks));
    return ticks;
}

uint64_t get_timer()
{
    return get_ticks() / time_base;
}

uint64_t get_time_base()
{
    return time_base;
}

void latency(uint64_t time)
{
    uint64_t begin_time = get_timer();

    while (get_timer() - begin_time < time);
    return;
}

void check_sleeping(void)
{
    // TODO: [p2-task3] Pick out tasks that should wake up from the sleep queue
    uint64_t cur_time=get_timer();
    list_node_t *node=sleep_queue.next;
    while(node!=&sleep_queue){
        pcb_t *task=list_node_to_pcb(node);
        if(task->wakeup_time<=cur_time){
            list_node_t *next=node->next;
            do_unblock_blocked(node);
            node=next;
        }else{
            node=node->next;
        }
    }
    fs_cache_timer_tick();
}