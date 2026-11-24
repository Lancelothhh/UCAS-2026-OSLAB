#include <os/list.h>
#include <os/lock.h>
#include <os/sched.h>
#include <os/time.h>
#include <os/smp.h>
#include <os/string.h>
#include <os/mm.h>
#include <os/loader.h>
#include <common.h>
#include <os/task.h>
#include <screen.h>
#include <printk.h>
#include <assert.h>

pcb_t pcb[NUM_MAX_TASK];
const ptr_t pid0_stack0 = INIT_KERNEL_STACK + PAGE_SIZE;
pcb_t pid0_pcb0 = {
    .pid = 0,
    .kernel_sp = (ptr_t)pid0_stack0,
    .user_sp = (ptr_t)pid0_stack0,
    .cpus_allowed=3,
    .pgdir=PGDIR_VA
};

const ptr_t pid0_stack1 = INIT_KERNEL_CPU2_STACK;
pcb_t pid0_pcb1 = {
    .pid = 0,
    .kernel_sp = (ptr_t)pid0_stack1,
    .user_sp = (ptr_t)pid0_stack1,
    .cpus_allowed=3,
    .pgdir=PGDIR_VA
};

LIST_HEAD(ready_queue);
LIST_HEAD(sleep_queue);

/* global process id */
pid_t process_id = 1;

pcb_t *list_node_to_pcb(list_node_t *node)
{
    return (pcb_t *)((char *)node - 2 * sizeof(reg_t) - 2 * sizeof(ptr_t)- sizeof(uintptr_t));
}

static int pgdir_in_use(uintptr_t pgdir){
    for(int i=0;i<NUM_MAX_TASK;i++){
        if(pcb[i].status!=TASK_EXITED && pcb[i].pgdir==pgdir){
            return 1;
        }
    }
    return 0;
}

/* Caller holds kernel_lock; a context switch releases it in switch_to. */
void do_scheduler_locked(void)
{
    check_sleeping();

    pcb_t *prev=current_running;
    if(prev->pid!=0&&prev->status==TASK_RUNNING){
        prev->status=TASK_READY;
        prev->cpu_current=0;
        list_add_tail(&prev->list,&ready_queue);
    }

    int id=get_current_cpu_id();

    list_node_t *node = ready_queue.next;
    if(node==NULL||node==&ready_queue){
        if(prev->status==TASK_BLOCKED || prev->status==TASK_EXITED){
            
            if(id==0){
                pid0_pcb0.status=TASK_RUNNING;
                current_running=&pid0_pcb0;
                set_satp(SATP_MODE_SV39,0,kva2pa(pid0_pcb0.pgdir)>>NORMAL_PAGE_SHIFT);
                local_flush_tlb_all();
                local_flush_icache_all();
                if(prev->pid!=0 && prev->status==TASK_EXITED){
                        if(!pgdir_in_use(prev->pgdir)){
                            delete_user_pgtable(prev->pgdir);
                        }
                }
                switch_to(prev,&pid0_pcb0);
                return;
            }else if(id==1){
                pid0_pcb1.status=TASK_RUNNING;
                current_running=&pid0_pcb1;
                set_satp(SATP_MODE_SV39,0,kva2pa(pid0_pcb1.pgdir)>>NORMAL_PAGE_SHIFT);
                local_flush_tlb_all();
                local_flush_icache_all();
                if(prev->pid!=0 && prev->status==TASK_EXITED){
                        if(!pgdir_in_use(prev->pgdir)){
                            delete_user_pgtable(prev->pgdir);
                        }
                }
                switch_to(prev,&pid0_pcb1);
                return;
            }
        }
        unlock_kernel();
        return;
    }

    while(node!=&ready_queue){
        pcb_t *mypcb=list_node_to_pcb(node);
        if(mypcb->status==TASK_READY && (mypcb->cpus_allowed==3 || mypcb->cpus_allowed==id+1)){
            node=&mypcb->list;
            break;
        }else if(node->next==&ready_queue){
                if(id==0){
                    pid0_pcb0.status=TASK_RUNNING;
                    current_running=&pid0_pcb0;
                    set_satp(SATP_MODE_SV39,0,kva2pa(pid0_pcb0.pgdir)>>NORMAL_PAGE_SHIFT);
                    local_flush_tlb_all();
                    local_flush_icache_all();
                    if(prev->pid!=0 && prev->status==TASK_EXITED){
                        if(!pgdir_in_use(prev->pgdir)){
                            delete_user_pgtable(prev->pgdir);
                        }
                    }
                    switch_to(prev,&pid0_pcb0);
                    return;
                }else if(id==1){
                    pid0_pcb1.status=TASK_RUNNING;
                    current_running=&pid0_pcb1;
                    set_satp(SATP_MODE_SV39,0,kva2pa(pid0_pcb1.pgdir)>>NORMAL_PAGE_SHIFT);
                    local_flush_icache_all();
                    local_flush_tlb_all();
                    if(prev->pid!=0 && prev->status==TASK_EXITED){
                        if(!pgdir_in_use(prev->pgdir)){
                            delete_user_pgtable(prev->pgdir);
                        }
                    }
                    switch_to(prev,&pid0_pcb1);
                    return;
                }
            
            unlock_kernel();
            return;
        }else{
            node=node->next;
        }
    }

    list_del(node);
    pcb_t *next=list_node_to_pcb(node);
    next->status = TASK_RUNNING;
    next->cpu_current=id+1;
    current_running=next;
    set_satp(SATP_MODE_SV39,0,kva2pa(next->pgdir)>>NORMAL_PAGE_SHIFT);
    local_flush_tlb_all();
    local_flush_icache_all();
    if(prev->pid!=0 && prev->status==TASK_EXITED){
        if(!pgdir_in_use(prev->pgdir)){
            delete_user_pgtable(prev->pgdir);
        }
    }
    switch_to(prev, next);
}

void do_scheduler(void)
{
    lock_kernel();
    if(current_running->kill_pending==1){
        current_running->kill_pending=0;
        unlock_kernel();
        do_exit();
        return;
    }
    do_scheduler_locked();
}




void do_sleep(uint32_t sleep_time)
{
    lock_kernel();
    uint64_t cur_time=get_timer();
    current_running->wakeup_time=cur_time+sleep_time;
    do_block_blocked(&current_running->list,&sleep_queue);
    do_scheduler_locked();
}

//unused
void do_block(list_node_t *pcb_node, list_head *queue)
{
    lock_kernel();
    pcb_t *blocked_pcb=list_node_to_pcb(pcb_node);
    blocked_pcb->status=TASK_BLOCKED;
    list_add_tail(pcb_node,queue);
    do_scheduler_locked();
}

void do_block_blocked(list_node_t *pcb_node, list_head *queue){
    pcb_t *blocked_pcb=list_node_to_pcb(pcb_node);
    blocked_pcb->status=TASK_BLOCKED;
    blocked_pcb->cpu_current=0;
    list_add_tail(pcb_node,queue);
}

void do_unblock(list_node_t *pcb_node)
{
    lock_kernel();
    do_unblock_blocked(pcb_node);
    unlock_kernel();
}

void do_unblock_blocked(list_node_t *pcb_node){
    pcb_t *unblocked_pcb=list_node_to_pcb(pcb_node);
    unblocked_pcb->status=TASK_READY;
    unblocked_pcb->blocked_type=BLOCKED_NONE;
    unblocked_pcb->blocked_index=-1;
    unblocked_pcb->blocked_round=0;
    list_del(pcb_node);
    list_add_tail(pcb_node,&ready_queue);
}


pid_t do_exec(char *name, int argc, char *argv[]){

    char kernel_name[32];
    if(copy_user_string(kernel_name,name,sizeof(kernel_name))<0){
        return 0;
    }

    char *user_argv[argc+1];
    char arg_storage[argc+1][32];
    char *kernel_argv[argc+1];

    if(argc>0){
        copy_from_user(user_argv,argv,argc*sizeof(char *));
    }

    for(int j=0;j<argc;j++){
        if(copy_user_string(arg_storage[j],user_argv[j],sizeof(arg_storage[j]))<0){
            return 0;
        }
        kernel_argv[j]=arg_storage[j];
    }
    kernel_argv[argc]=NULL;

    lock_kernel();
    int i;
    for(i=0;i<TASK_MAXNUM;i++){
        if(strcmp(tasks[i].name,kernel_name)==0){
            break;
        }
    }
    if(i==TASK_MAXNUM){
        unlock_kernel();
        return 0;
    }

    uint64_t my_app_location=tasks[i].app_location;
    uint64_t my_app_size=tasks[i].app_size;
    uintptr_t my_p_memsz=tasks[i].p_memsz;
    
    for(int i=0;i<NUM_MAX_TASK;i++){
        if(pcb[i].status==TASK_EXITED){
            pcb[i].list.next=pcb[i].list.prev=&pcb[i].list;
            pcb[i].wait_list.next=pcb[i].wait_list.prev=&pcb[i].wait_list;
            pcb[i].cursor_x=0;
            pcb[i].cursor_y=0;
            pcb[i].wakeup_time=0;
            pcb[i].blocked_type=BLOCKED_NONE;
            pcb[i].blocked_index=-1;
            pcb[i].blocked_round=0;
            pcb[i].barrier_mask=0;
            pcb[i].cpus_allowed=current_running->cpus_allowed;
            pcb[i].cpu_current=0;
            pcb[i].kill_pending=0;
            pcb[i].app_location=my_app_location;
            pcb[i].app_size=my_app_size;
            pcb[i].p_memsz=my_p_memsz;
            pcb[i].kernel_stack_base=INIT_KERNEL_STACK + (i+2) * PAGE_SIZE;
            for(int j=0;j<MBOX_NUM;j++){
                pcb[i].mbox_open_count[j]=0;
            }
            
            pcb[i].pgdir=create_user_pgtable((uintptr_t)pa2kva(PGDIR_PA));
            if(pcb[i].pgdir==0){
                unlock_kernel();
                return 0;
            }
            uint64_t total_char_size=0;

            uintptr_t my_stack=alloc_page_helper(INIT_USER_STACK,pcb[i].pgdir)+PAGE_SIZE;
            if(my_stack==PAGE_SIZE){
                unlock_kernel();
                return 0;
            }

            char **myargv=(char **)(my_stack-(argc+1)*sizeof(char*));
            for(int j=0;j<argc;j++){
                total_char_size+=strlen(kernel_argv[j])+1;
            }

            uint64_t user_stack=INIT_USER_STACK+PAGE_SIZE - total_char_size -(argc+1)*sizeof(char*);
            for(int j=0;j<argc;j++){
                memcpy((uint8_t *)(uintptr_t)(my_stack - total_char_size -(argc+1)*sizeof(char*)),
                (uint8_t *)(uintptr_t)kernel_argv[j], strlen(kernel_argv[j])+1);
                myargv[j]=(char *)(INIT_USER_STACK+PAGE_SIZE - total_char_size - (argc+1)*sizeof(char*));
                total_char_size-=strlen(kernel_argv[j])+1;
            }
            myargv[argc]=NULL;

            user_stack-=user_stack%16;

            init_pcb_stack(
                INIT_KERNEL_STACK + (i+2) * PAGE_SIZE,
                user_stack,
                0x10000,
                &pcb[i],argc,(char **)(INIT_USER_STACK+PAGE_SIZE-(argc+1)*sizeof(char*)));
            
            pcb[i].pid=process_id++;
            pcb[i].tgid=pcb[i].pid;
            pcb[i].user_stack_base=INIT_USER_STACK+PAGE_SIZE;
            pcb[i].status=TASK_READY;
            list_add_tail(&pcb[i].list,&ready_queue);
            unlock_kernel();
            return pcb[i].pid;
        }
    }
    unlock_kernel();
    return 0;
}

pid_t do_getpid(){
    return current_running->pid;
}

void do_exit(){
    lock_kernel();
    if(current_running->pid==0){
        unlock_kernel();
        return; 
    }
    do_barrier_process_exit(current_running);
    list_node_t *node=current_running->wait_list.next;
     while (node!=&current_running->wait_list) {
        list_node_t *next = node->next;
        pcb_t *pcb=list_node_to_pcb(node);
        do_unblock_blocked(&pcb->list);
        node=next;
    }
    do_kill_release_mutex(current_running->pid);
    do_mbox_close_all(current_running);
    current_running->blocked_type=BLOCKED_NONE;
    current_running->blocked_index=-1;
    current_running->blocked_round=0;
    current_running->cpu_current=0;

    current_running->status=TASK_EXITED;
    do_scheduler_locked();
}

void do_process_show(){
    pid_t pids[NUM_MAX_TASK];
    task_status_t statuses[NUM_MAX_TASK];
    uint16_t cpus_allowed_list[NUM_MAX_TASK];
    uint8_t cpu_current_list[NUM_MAX_TASK];

    int count=0;
    lock_kernel();
    for(int i=0;i<NUM_MAX_TASK;i++){
        if(pcb[i].status!=TASK_EXITED && pcb[i].pid>0){
            pids[count]=pcb[i].pid;
            statuses[count]=pcb[i].status;
            cpus_allowed_list[count]=pcb[i].cpus_allowed;
            cpu_current_list[count]=pcb[i].cpu_current;
            count++;
        }
    }
    unlock_kernel();
    for(int i=0;i<count;i++){
        const char *status;
        switch (statuses[i]) {
        case TASK_BLOCKED: status = "BLOCKED"; break;
        case TASK_RUNNING: status = "RUNNING"; break;
        case TASK_READY:   status = "READY"; break;
        case TASK_EXITED:  status = "EXITED"; break;
        default:           status = "UNKNOWN"; break;
        }
        const char *cpu_allowed_str;
        switch(cpus_allowed_list[i]) {
            case 1: cpu_allowed_str="cpu0"; break;
            case 2: cpu_allowed_str="cpu1"; break;
            case 3: cpu_allowed_str="cpu0&cpu1"; break;
            default: cpu_allowed_str="UNKNOWN"; break;
        }
        const char *cpu_current_str;
        switch(cpu_current_list[i]) {
            case 0: cpu_current_str="none"; break;
            case 1: cpu_current_str="cpu0"; break;
            case 2: cpu_current_str="cpu1"; break;
            default: cpu_current_str="UNKNOWN"; break;
        }
        printk("TASK[%d] pid:%d status:%s cpu_current:%s cpu_allowed:%s\n", i, pids[i], status, cpu_current_str, cpu_allowed_str);
    }
}

int do_kill(pid_t pid)
{
    lock_kernel();
    int target_idx = -1;
    for(int i=0;i<NUM_MAX_TASK;i++){
        if(pcb[i].pid==pid) {
            target_idx=i;
            break;
        }
    }
    if(target_idx<0||pid==0) {
        unlock_kernel();
        return 0;
    }
    pcb_t *target=&pcb[target_idx];
    if(target->status==TASK_EXITED) {
        unlock_kernel();
        return 0;
    }

    if (target==current_running) {
        unlock_kernel();
        do_exit();
        return 1;
    }

    if(target->status==TASK_RUNNING){
        target->kill_pending=1;
        unsigned long hart_mask=1UL<<(target->cpu_current-1);
        unlock_kernel();
        send_ipi(&hart_mask);
        return 1;
    }

    if(target->status != TASK_READY &&
        target->status != TASK_BLOCKED) {
            unlock_kernel();
        return 0;
    }

    list_del(&target->list);
    target->status = TASK_EXITED;
    do_barrier_process_exit(target);

    do_kill_release_mutex(target->pid);
    do_mbox_close_all(target);
    target->blocked_type=BLOCKED_NONE;
    target->blocked_index=-1;
    target->blocked_round=0;
    target->cpu_current=0;

    list_node_t *node=target->wait_list.next;
    while (node!=&target->wait_list) {
        list_node_t *next = node->next;
        pcb_t *waiter=list_node_to_pcb(node);

        list_del(node);
        waiter->status=TASK_READY;
        waiter->blocked_type=BLOCKED_NONE;
        waiter->blocked_index=-1;
        waiter->blocked_round=0;
        list_add_tail(&waiter->list, &ready_queue);
        node=next;
    }
    if(!pgdir_in_use(target->pgdir)){
        delete_user_pgtable(target->pgdir);
    }
    unlock_kernel();
    return 1;
}

int do_waitpid(pid_t pid){
    lock_kernel();
    if(current_running->pid==pid){
        unlock_kernel();
        return 0;
    }
    for(int i=0;i<NUM_MAX_TASK;i++){
        if(pcb[i].pid==pid && pcb[i].status!=TASK_EXITED){
            do_block_blocked(&current_running->list,&pcb[i].wait_list);
            do_scheduler_locked();
            return pid;
        }else if(pcb[i].pid==pid && pcb[i].status==TASK_EXITED){
            unlock_kernel();
            return pid;
        }
    }
    unlock_kernel();
    return 0;
}

int do_taskset(char *name, int argc, char **argv, uint16_t mask){

    char kernel_name[32];
    if(copy_user_string(kernel_name,name,sizeof(kernel_name))<0){
        return 0;
    }

    char *user_argv[argc+1];
    char arg_storage[argc+1][32];
    char *kernel_argv[argc+1];

    if(argc>0){
        copy_from_user(user_argv,argv,argc*sizeof(char *));
    }

    for(int j=0;j<argc;j++){
        if(copy_user_string(arg_storage[j],user_argv[j],sizeof(arg_storage[j]))<0){
            return 0;
        }
        kernel_argv[j]=arg_storage[j];
    }
    kernel_argv[argc]=NULL;

    lock_kernel();
    int i;
    for(i=0;i<TASK_MAXNUM;i++){
        if(strcmp(tasks[i].name,kernel_name)==0){
            break;
        }
    }

    if(i==TASK_MAXNUM){
        unlock_kernel();
        return 0;
    }
    
    uint64_t my_app_location=tasks[i].app_location;
    uint64_t my_app_size=tasks[i].app_size;
    uintptr_t my_p_memsz=tasks[i].p_memsz;

    for(int i=0;i<NUM_MAX_TASK;i++){
        if(pcb[i].status==TASK_EXITED){
            pcb[i].list.next=pcb[i].list.prev=&pcb[i].list;
            pcb[i].wait_list.next=pcb[i].wait_list.prev=&pcb[i].wait_list;
            pcb[i].cursor_x=0;
            pcb[i].cursor_y=0;
            pcb[i].wakeup_time=0;
            pcb[i].blocked_type=BLOCKED_NONE;
            pcb[i].blocked_index=-1;
            pcb[i].blocked_round=0;
            pcb[i].barrier_mask=0;
            pcb[i].cpus_allowed=mask;
            pcb[i].cpu_current=0;
            pcb[i].app_location=my_app_location;
            pcb[i].app_size=my_app_size;
            pcb[i].p_memsz=my_p_memsz;
            pcb[i].kernel_stack_base=INIT_KERNEL_STACK + (i+2) * PAGE_SIZE;
            for(int j=0;j<MBOX_NUM;j++){
                pcb[i].mbox_open_count[j]=0;
            }

            pcb[i].pgdir=create_user_pgtable((uintptr_t)pa2kva(PGDIR_PA));
            if(pcb[i].pgdir==0){
                unlock_kernel();
                return 0;
            }
            uint64_t total_char_size=0;

            uintptr_t my_stack=alloc_page_helper(INIT_USER_STACK,pcb[i].pgdir)+PAGE_SIZE;
            if(my_stack==PAGE_SIZE){
                unlock_kernel();
                return 0;
            }

            char **myargv=(char **)(my_stack-(argc+1)*sizeof(char*));
            for(int j=0;j<argc;j++){
                total_char_size+=strlen(kernel_argv[j])+1;
            }

            uint64_t user_stack=INIT_USER_STACK+PAGE_SIZE - total_char_size -(argc+1)*sizeof(char*);
            for(int j=0;j<argc;j++){
                memcpy((uint8_t *)(uintptr_t)(my_stack - total_char_size -(argc+1)*sizeof(char*)),
                (uint8_t *)(uintptr_t)kernel_argv[j], strlen(kernel_argv[j])+1);
                myargv[j]=(char *)(INIT_USER_STACK+PAGE_SIZE - total_char_size - (argc+1)*sizeof(char*));
                total_char_size-=strlen(kernel_argv[j])+1;
            }
            myargv[argc]=NULL;

            user_stack-=user_stack%16;

            init_pcb_stack(
                INIT_KERNEL_STACK + (i+2) * PAGE_SIZE,
                user_stack,
                0x10000,
                &pcb[i],argc,(char **)(INIT_USER_STACK+PAGE_SIZE-(argc+1)*sizeof(char*)));
            
            pcb[i].pid=process_id++;
            pcb[i].tgid=pcb[i].pid;
            pcb[i].user_stack_base=INIT_USER_STACK+PAGE_SIZE;
            pcb[i].status=TASK_READY;
            list_add_tail(&pcb[i].list,&ready_queue);
            unlock_kernel();
            return pcb[i].pid;
        }
    }
    unlock_kernel();
    return 0;
}

int do_taskset_pid(pid_t pid, uint16_t mask){
    lock_kernel();
    for(int i=0;i<NUM_MAX_TASK;i++){
        if(pcb[i].pid==pid && pcb[i].status!=TASK_EXITED){
            pcb[i].cpus_allowed=mask;
            unlock_kernel();
            return 1;
        }
    }
    unlock_kernel();
    return 0;
}

pid_t do_pthread_create(uintptr_t entry, void (*start_routine)(void *), void *arg){
    lock_kernel();
    for(int i=0;i<NUM_MAX_TASK;i++){
        if(pcb[i].status==TASK_EXITED){
            pcb[i].list.next=pcb[i].list.prev=&pcb[i].list;
            pcb[i].wait_list.next=pcb[i].wait_list.prev=&pcb[i].wait_list;
            pcb[i].cursor_x=0;
            pcb[i].cursor_y=0;
            pcb[i].wakeup_time=0;
            pcb[i].blocked_type=BLOCKED_NONE;
            pcb[i].blocked_index=-1;
            pcb[i].blocked_round=0;
            pcb[i].barrier_mask=0;
            pcb[i].cpus_allowed=current_running->cpus_allowed;
            pcb[i].cpu_current=0;
            pcb[i].kill_pending=0;
            pcb[i].app_location=current_running->app_location;
            pcb[i].app_size=current_running->app_size;
            pcb[i].p_memsz=current_running->p_memsz;
            pcb[i].kernel_stack_base=INIT_KERNEL_STACK + (i+2) * PAGE_SIZE;
            for(int j=0;j<MBOX_NUM;j++){
                pcb[i].mbox_open_count[j]=0;
            }

            pcb[i].pgdir=current_running->pgdir;
            uintptr_t stack_va = USER_STACK_ADDR + (uintptr_t)(i + 1) * 16 * PAGE_SIZE;

            uintptr_t my_stack=alloc_page_helper(stack_va,pcb[i].pgdir);
            if(my_stack==0){
                unlock_kernel();
                return 0;
            }
            local_flush_tlb_page(stack_va);
            pcb[i].user_stack_base=stack_va+PAGE_SIZE;
            init_pcb_stack(
                INIT_KERNEL_STACK + (i+2) * PAGE_SIZE,
                pcb[i].user_stack_base,
                entry,
                &pcb[i],(uint64_t)start_routine,(char **)arg);
            pcb[i].pid=process_id++;
            pcb[i].tgid=current_running->tgid;
            pcb[i].app_location=current_running->app_location;
            pcb[i].app_size=current_running->app_size;
            pcb[i].p_memsz=current_running->p_memsz;
            pcb[i].status=TASK_READY;
            list_add_tail(&pcb[i].list,&ready_queue);
            unlock_kernel();
            return pcb[i].pid;
        }
    }
    unlock_kernel();
    return 0;
}

int do_pthread_join(pid_t tid){
    lock_kernel();
    if(current_running->pid==tid){
        unlock_kernel();
        return -1;
    }
    for(int i=0;i<NUM_MAX_TASK;i++){
        if(pcb[i].pid==tid && pcb[i].status!=TASK_EXITED){
            do_block_blocked(&current_running->list,&pcb[i].wait_list);
            do_scheduler_locked();
            return 0;
        }else if(pcb[i].pid==tid && pcb[i].status==TASK_EXITED){
            unlock_kernel();
            return 0;
        }
    }
    unlock_kernel();
    return -1;
}
