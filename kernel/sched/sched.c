#include <os/list.h>
#include <os/lock.h>
#include <os/sched.h>
#include <os/time.h>
#include <os/mm.h>
#include <screen.h>
#include <printk.h>
#include <assert.h>

pcb_t pcb[NUM_MAX_TASK];
const ptr_t pid0_stack = INIT_KERNEL_STACK + PAGE_SIZE;
pcb_t pid0_pcb = {
    .pid = 0,
    .kernel_sp = (ptr_t)pid0_stack,
    .user_sp = (ptr_t)pid0_stack
};

LIST_HEAD(ready_queue);
LIST_HEAD(sleep_queue);

/* global process id */
pid_t process_id = 1;

pcb_t *list_node_to_pcb(list_node_t *node)
{
    return (pcb_t *)((char *)node - 2 * sizeof(reg_t));
}

void do_scheduler(void)
{
    // TODO: [p2-task3] Check sleep queue to wake up PCBs
    check_sleeping();

    /************************************************************/
    /* Do not touch this comment. Reserved for future projects. */
    /************************************************************/

    // TODO: [p2-task1] Modify the current_running pointer.
    pcb_t *prev=current_running;
    if(prev->pid!=0&&prev->status==TASK_RUNNING){
        prev->status=TASK_READY;
        list_add_tail(&prev->list,&ready_queue);
    }

    // // TODO: [p2-task1] switch_to current_running
    // list_node_t *node = list_pop_front(&ready_queue);

    // if(node==NULL)
    // return;

    // pcb_t *next=list_node_to_pcb(node);
    // next->status = TASK_RUNNING;
    // current_running=next;

    //[p2-task5]
    pcb_t *next=NULL;
    for(list_node_t *node=ready_queue.next;node!=&ready_queue;node=node->next){
        pcb_t *pcb=list_node_to_pcb(node);
        if(pcb->workload_valid==0){
            next=pcb;
            break;
        }
        if(next==NULL||(pcb->total_progress)<(next->total_progress)){
            next=pcb;
        }
    }
    if(next==NULL)
        return;
    list_del(&next->list);
    next->status=TASK_RUNNING;
    current_running=next;
    switch_to(prev, next);


}

void do_sleep(uint32_t sleep_time)
{
    // TODO: [p2-task3] sleep(seconds)
    // NOTE: you can assume: 1 second = 1 `timebase` ticks
    // 1. block the current_running
    // 2. set the wake up time for the blocked task
    // 3. reschedule because the current_running is blocked.
    uint64_t cur_time=get_timer();
    current_running->wakeup_time=cur_time+sleep_time;
    do_block(&current_running->list,&sleep_queue);
}

void do_block(list_node_t *pcb_node, list_head *queue)
{
    // TODO: [p2-task2] block the pcb task into the block queue
    pcb_t *blocked_pcb=list_node_to_pcb(pcb_node);
    blocked_pcb->status=TASK_BLOCKED;
    list_add_tail(pcb_node,queue);
    do_scheduler();
}

void do_unblock(list_node_t *pcb_node)
{
    // TODO: [p2-task2] unblock the `pcb` from the block queue
    pcb_t *unblocked_pcb=list_node_to_pcb(pcb_node);
    unblocked_pcb->status=TASK_READY;
    list_del(pcb_node);
    list_add_tail(pcb_node,&ready_queue);
}

//[p2-task5]
void scan_sub(){
    uint64_t min_total_progress=0;
    for(pcb_t *p=&pcb[0];p<&pcb[NUM_MAX_TASK];p++){
        if(p->status==TASK_EXITED || p->workload_valid==0 ||p->pid==0){
            continue;
        }
        if(min_total_progress==0 || p->total_progress<min_total_progress){
            min_total_progress=p->total_progress;
        }
    }
    if(min_total_progress>0x7FFFFFFFFFFFFFFF){
        for(pcb_t *p=&pcb[0];p<&pcb[NUM_MAX_TASK];p++){
            if(p->status==TASK_EXITED || p->workload_valid==0 ||p->pid==0){
                continue;
            }
            p->total_progress-=min_total_progress;
        }
    }
}

void do_set_sche_workload(uint32_t workload){
    if(current_running->pid==0){
        return;
    }
    if(current_running->workload_valid==0){
        current_running->cur_workload=workload;
        current_running->workload_valid=1;
        current_running->total_progress=0;
        return;
    }
    if(workload<current_running->cur_workload){
        current_running->total_progress+=current_running->cur_workload-workload;
        current_running->cur_workload=workload;
    }else if(workload>current_running->cur_workload){
        current_running->cur_workload=workload;
    }
    scan_sub();
}
