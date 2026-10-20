#include <os/list.h>
#include <os/lock.h>
#include <os/sched.h>
#include <os/time.h>
#include <os/string.h>
#include <os/mm.h>
#include <os/loader.h>
#include <os/task.h>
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
    return (pcb_t *)((char *)node - 2 * sizeof(reg_t) - 2 * sizeof(ptr_t));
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

    // TODO: [p2-task1] switch_to current_running
    list_node_t *node = list_pop_front(&ready_queue);

    if(node==NULL){
        if(prev->status==TASK_RUNNING){
            return;
        }else if(prev->status==TASK_BLOCKED || prev->status==TASK_EXITED){
            pid0_pcb.status=TASK_RUNNING;
            current_running=&pid0_pcb;
            switch_to(prev,&pid0_pcb);
            return;
        }
    }

    pcb_t *next=list_node_to_pcb(node);
    next->status = TASK_RUNNING;
    current_running=next;

    //[p2-task5]
    // pcb_t *next=NULL;
    // for(list_node_t *node=ready_queue.next;node!=&ready_queue;node=node->next){
    //     pcb_t *pcb=list_node_to_pcb(node);
    //     if(pcb->workload_valid==0){
    //         next=pcb;
    //         break;
    //     }
    //     if(next==NULL||(pcb->total_progress)<(next->total_progress)){
    //         next=pcb;
    //     }
    // }
    // if(next==NULL)
    //     return;
    // list_del(&next->list);
    // next->status=TASK_RUNNING;
    // current_running=next;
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

pid_t do_exec(char *name, int argc, char *argv[]){
    int i;
    for(i=0;i<TASK_MAXNUM;i++){
        if(strcmp(tasks[i].name,name)==0){
            break;
        }
    }
    if(i==TASK_MAXNUM){
        return 0;
    }
    
    for(int i=0;i<NUM_MAX_TASK;i++){
        if(pcb[i].status==TASK_EXITED){
            uint64_t app_loc=load_task_img(name,TASK_MAXNUM);
            if(app_loc==0){
                return 0;
            }

            pcb[i].list.next=pcb[i].list.prev=&pcb[i].list;
            pcb[i].wait_list.next=pcb[i].wait_list.prev=&pcb[i].wait_list;
            pcb[i].cursor_x=0;
            pcb[i].cursor_y=0;
            pcb[i].wakeup_time=0;
            pcb[i].cur_workload=0;
            pcb[i].workload_valid=0;
            pcb[i].total_progress=0;
            uint64_t total_char_size=0;

            char **myargv=(char **)(INIT_USER_STACK + (i+1) * PAGE_SIZE-(argc+1)*sizeof(char*));
            for(int j=0;j<argc;j++){
                total_char_size+=strlen(argv[j])+1;
            }

            uint64_t user_stack=INIT_USER_STACK + (i+1) * PAGE_SIZE - total_char_size -(argc+1)*sizeof(char*);
            for(int j=0;j<argc;j++){
                memcpy((uint8_t *)(uintptr_t)(INIT_USER_STACK + (i+1) * PAGE_SIZE 
                - total_char_size -(argc+1)*sizeof(char*)),
                (uint8_t *)(uintptr_t)argv[j], strlen(argv[j])+1);
                myargv[j]=(char *)(INIT_USER_STACK + (i+1) * PAGE_SIZE - total_char_size - (argc+1)*sizeof(char*));
                total_char_size-=strlen(argv[j])+1;
            }
            myargv[argc]=NULL;

            user_stack-=user_stack%16;

            init_pcb_stack(
                INIT_KERNEL_STACK + (i+2) * PAGE_SIZE,
                user_stack,
                app_loc,
                &pcb[i],argc,(char **)(INIT_USER_STACK + (i+1) * PAGE_SIZE-(argc+1)*sizeof(char*)));
            
            pcb[i].pid=process_id++;
            pcb[i].status=TASK_READY;
            list_add_tail(&pcb[i].list,&ready_queue);
            return pcb[i].pid;
        }
    }
    return 0;
}

pid_t do_getpid(){
    return current_running->pid;
}

void do_exit(){
    list_node_t *node=current_running->wait_list.next;
     while (node!=&current_running->wait_list) {
        list_node_t *next = node->next;
        pcb_t *pcb=list_node_to_pcb(node);
        do_unblock(&pcb->list);
        node=next;
    }
    do_kill_release_mutex(current_running->pid);

    current_running->status=TASK_EXITED;
    do_scheduler();
}

void do_process_show(){
    int idx=0;
    for(int i=0;i<NUM_MAX_TASK;i++){
        if(pcb[i].status!=TASK_EXITED && pcb[i].pid>0){
            const char *status;
            switch (pcb[i].status) {
            case TASK_BLOCKED: status = "BLOCKED"; break;
            case TASK_RUNNING: status = "RUNNING"; break;
            case TASK_READY:   status = "READY";   break;
            case TASK_EXITED:  status = "EXITED";  break;
            default:           status = "UNKNOWN"; break;
            }
            printk("TASK[%d] pid:%d status:%s\n", idx++, pcb[i].pid, status);
        }
    }
}

int do_kill(pid_t pid)
{
    int target_idx = -1;
    for(int i=0;i<NUM_MAX_TASK;i++){
        if(pcb[i].pid==pid) {
            target_idx=i;
            break;
        }
    }
    if(target_idx<0||pid==0) {
        return 0;
    }
    pcb_t *target=&pcb[target_idx];
    if(target->status==TASK_EXITED) {
        return 0;
    }

    if (target==current_running) {
        do_exit();
        return 1;
    }

    if(target->status != TASK_READY &&
        target->status != TASK_BLOCKED) {
        return 0;
    }

    list_del(&target->list);
    target->status = TASK_EXITED;
    do_kill_release_mutex(target->pid);

    list_node_t *node=target->wait_list.next;
    while (node!=&target->wait_list) {
        list_node_t *next = node->next;
        pcb_t *waiter=list_node_to_pcb(node);

        list_del(node);
        waiter->status=TASK_READY;
        list_add_tail(&waiter->list, &ready_queue);
        node=next;
    }
    return 1;
}

int do_waitpid(pid_t pid){
    if(current_running->pid==pid){
        return 0;
    }
    for(int i=0;i<NUM_MAX_TASK;i++){
        if(pcb[i].pid==pid && pcb[i].status!=TASK_EXITED){
            do_block(&current_running->list,&pcb[i].wait_list);
            return pid;
        }else if(pcb[i].pid==pid && pcb[i].status==TASK_EXITED){
            return pid;
        }
    }
    return 0;
}
