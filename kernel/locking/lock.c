#include <os/lock.h>
#include <os/sched.h>
#include <os/smp.h>
#include <os/list.h>
#include <atomic.h>
#include <os/string.h>

mutex_lock_t mlocks[LOCK_NUM];
barrier_t barriers[BARRIER_NUM];
condition_t conditions[CONDITION_NUM];
mailbox_t mailboxes[MBOX_NUM];

static void wake_queue_locked(list_head *queue)
{
    while(!list_empty(queue)){
        list_node_t *node=queue->next;
        do_unblock_blocked(node);
    }
}


void init_locks(void)
{
    /* TODO: [p2-task2] initialize mlocks */
    for(int i=0;i<LOCK_NUM;i++){
        mlocks[i].lock.status=UNLOCKED;
        mlocks[i].key=-25;
        mlocks[i].owner=-1;
        list_node_t *node=&mlocks[i].block_queue;
        node->next=node;
        node->prev=node;
        spin_lock_init(&mlocks[i].fine_grained_lock);
    }
}

void spin_lock_init(spin_lock_t *lock)
{
    /* TODO: [p2-task2] initialize spin lock */
    lock->status = UNLOCKED;
}

int spin_lock_try_acquire(spin_lock_t *lock)
{
    /* TODO: [p2-task2] try to acquire spin lock */
    int old_status=atomic_swap(LOCKED,(ptr_t)&lock->status);
    return old_status==UNLOCKED;
}

void spin_lock_acquire(spin_lock_t *lock)
{
    /* TODO: [p2-task2] acquire spin lock */
    while (!spin_lock_try_acquire(lock));
    return;
    
}

void spin_lock_release(spin_lock_t *lock)
{
    /* TODO: [p2-task2] release spin lock */
    atomic_swap(UNLOCKED,(ptr_t)&lock->status);
    return;
}

static void mutex_release_locked(int mlock_idx, pid_t owner)
{
    if(mlocks[mlock_idx].owner!=owner){
        return;
    }
    mlocks[mlock_idx].owner=-1;
    spin_lock_release(&mlocks[mlock_idx].lock);
    if(!list_empty(&mlocks[mlock_idx].block_queue)){
        list_node_t *node=mlocks[mlock_idx].block_queue.next;
        do_unblock_blocked(node);
    }
}

int do_mutex_lock_init(int key)
{
    /* TODO: [p2-task2] initialize mutex lock */
    lock_kernel();
    for(int i=0;i<LOCK_NUM;i++){
        if(mlocks[i].key==key){
            unlock_kernel();
            return i;
        }
    }
    for(int i=0;i<LOCK_NUM;i++){
        if(mlocks[i].key==-25&&mlocks[i].lock.status==UNLOCKED&&list_empty(&mlocks[i].block_queue)){
            mlocks[i].key=key;
            unlock_kernel();
            return i;
        }
    }
    unlock_kernel();
    return -1;
}

void do_mutex_lock_acquire(int mlock_idx)
{
    /* TODO: [p2-task2] acquire mutex lock */
    if(mlock_idx<0||mlock_idx>=LOCK_NUM){
        return;
    }
    while(1){
        if(spin_lock_try_acquire(&mlocks[mlock_idx].fine_grained_lock)){
            if(spin_lock_try_acquire(&mlocks[mlock_idx].lock)){
                mlocks[mlock_idx].owner=current_running->pid;
                spin_lock_release(&mlocks[mlock_idx].fine_grained_lock);
                return;
            }
            spin_lock_release(&mlocks[mlock_idx].fine_grained_lock);
        }
        lock_kernel();
        spin_lock_acquire(&mlocks[mlock_idx].fine_grained_lock);
        if(spin_lock_try_acquire(&mlocks[mlock_idx].lock)){
            mlocks[mlock_idx].owner=current_running->pid;
            spin_lock_release(&mlocks[mlock_idx].fine_grained_lock);
            unlock_kernel();
            return;
        }
        current_running->blocked_type=BLOCKED_MUTEX;
        current_running->blocked_index=mlock_idx;
        current_running->blocked_round=0;
        do_block_blocked(&current_running->list,&mlocks[mlock_idx].block_queue);
        spin_lock_release(&mlocks[mlock_idx].fine_grained_lock);
        do_scheduler_locked();
    }
}
    

void do_mutex_lock_release(int mlock_idx)
{
    /* TODO: [p2-task2] release mutex lock */
    if(mlock_idx<0||mlock_idx>=LOCK_NUM){
        return;
    }
    spin_lock_acquire(&mlocks[mlock_idx].fine_grained_lock);
    if(list_empty(&mlocks[mlock_idx].block_queue)&&mlocks[mlock_idx].owner==current_running->pid){
        mlocks[mlock_idx].owner=-1;
        spin_lock_release(&mlocks[mlock_idx].lock);
        spin_lock_release(&mlocks[mlock_idx].fine_grained_lock);
        return;
    }
    spin_lock_release(&mlocks[mlock_idx].fine_grained_lock);    
    lock_kernel();
    spin_lock_acquire(&mlocks[mlock_idx].fine_grained_lock);
    mutex_release_locked(mlock_idx,current_running->pid);
    spin_lock_release(&mlocks[mlock_idx].fine_grained_lock);
    unlock_kernel();
}

void do_kill_release_mutex(pid_t pid){
    for(int i=0;i<LOCK_NUM;i++){
        spin_lock_acquire(&mlocks[i].fine_grained_lock);
        mutex_release_locked(i,pid);
        spin_lock_release(&mlocks[i].fine_grained_lock);
    }
}

void init_barriers(void){
    for(int i=0;i<BARRIER_NUM;i++){
        barriers[i].is_used=0;
        barriers[i].key=-25;
        barriers[i].target_num=0;
        barriers[i].current_num=0;
        barriers[i].round=0;
        barriers[i].is_broken=0;
        barriers[i].block_queue.next=&barriers[i].block_queue;
        barriers[i].block_queue.prev=&barriers[i].block_queue;
        spin_lock_init(&barriers[i].fine_grained_lock);
    }
}

int do_barrier_init(int key, int goal){
    if(goal<=0){
        return -1;
    }
    lock_kernel();
    for(int i=0;i<BARRIER_NUM;i++){
        spin_lock_acquire(&barriers[i].fine_grained_lock);
        if(barriers[i].key==key&&barriers[i].is_used==1){
            spin_lock_release(&barriers[i].fine_grained_lock);
            unlock_kernel();
            return i;
        }
        spin_lock_release(&barriers[i].fine_grained_lock);
    }
    
    for(int i=0;i<BARRIER_NUM;i++){
        spin_lock_acquire(&barriers[i].fine_grained_lock);
        if(barriers[i].is_used==0){
            barriers[i].is_used=1;
            barriers[i].key=key;
            barriers[i].target_num=goal;
            barriers[i].current_num=0;
            barriers[i].round=0;
            barriers[i].is_broken=0;
            spin_lock_release(&barriers[i].fine_grained_lock);
            unlock_kernel();
            return i;
        }
        spin_lock_release(&barriers[i].fine_grained_lock);
    }
    
    unlock_kernel();
    return -1;
}

void do_barrier_wait(int bar_idx){
    if(bar_idx<0||bar_idx>=BARRIER_NUM){
        return;
    }
    lock_kernel();
    spin_lock_acquire(&barriers[bar_idx].fine_grained_lock);
    if(barriers[bar_idx].is_used==0||barriers[bar_idx].is_broken==1){
        spin_lock_release(&barriers[bar_idx].fine_grained_lock);
        unlock_kernel();
        return;
    }
    current_running->barrier_mask|=(1U<<bar_idx);
    uint64_t pre_round=barriers[bar_idx].round;
    barriers[bar_idx].current_num++;
    if(barriers[bar_idx].current_num==barriers[bar_idx].target_num){
        barriers[bar_idx].current_num=0;
        barriers[bar_idx].round++;
        wake_queue_locked(&barriers[bar_idx].block_queue);
        spin_lock_release(&barriers[bar_idx].fine_grained_lock);
        unlock_kernel();
        return;
    }
    current_running->blocked_type=BLOCKED_BARRIER;
    current_running->blocked_index=bar_idx;
    current_running->blocked_round=pre_round;
    do_block_blocked(&current_running->list,&barriers[bar_idx].block_queue);
    spin_lock_release(&barriers[bar_idx].fine_grained_lock);
    do_scheduler_locked();
}

void do_barrier_destroy(int bar_idx){
    if(bar_idx<0||bar_idx>=BARRIER_NUM){
        return;
    }
    lock_kernel();
    spin_lock_acquire(&barriers[bar_idx].fine_grained_lock);
    barriers[bar_idx].is_used=0;
    barriers[bar_idx].key=-25;
    barriers[bar_idx].target_num=0;
    barriers[bar_idx].current_num=0;
    barriers[bar_idx].round=0;
    barriers[bar_idx].is_broken=0;
    for(int i=0;i<NUM_MAX_TASK;i++){
        pcb[i].barrier_mask&=~(1U<<bar_idx);
    }
    wake_queue_locked(&barriers[bar_idx].block_queue);
    spin_lock_release(&barriers[bar_idx].fine_grained_lock);
    unlock_kernel();
}

void do_barrier_process_exit(struct pcb *process){
    for(int i=0;i<BARRIER_NUM;i++){
        if((process->barrier_mask&(1U<<i))==0){
            continue;
        }
        spin_lock_acquire(&barriers[i].fine_grained_lock);
        if(barriers[i].is_used==1&&barriers[i].is_broken==0){
            barriers[i].is_broken=1;
            barriers[i].current_num=0;
            barriers[i].round++;
            while(!list_empty(&barriers[i].block_queue)){
                list_node_t *node=barriers[i].block_queue.next;
                do_unblock_blocked(node);
            }
        }
        spin_lock_release(&barriers[i].fine_grained_lock);
    }
    process->barrier_mask=0;
}

void init_conditions(void){
    for(int i=0;i<CONDITION_NUM;i++){
        conditions[i].is_used=0;
        conditions[i].key=-25;
        conditions[i].block_queue.next=&conditions[i].block_queue;
        conditions[i].block_queue.prev=&conditions[i].block_queue;
        spin_lock_init(&conditions[i].fine_grained_lock);
    }
}

int do_condition_init(int key){
    lock_kernel();
    for(int i=0;i<CONDITION_NUM;i++){
        spin_lock_acquire(&conditions[i].fine_grained_lock);
        if(conditions[i].key==key&&conditions[i].is_used==1){
            spin_lock_release(&conditions[i].fine_grained_lock);
            unlock_kernel();
            return i;
        }
        spin_lock_release(&conditions[i].fine_grained_lock);
    }
    for(int i=0;i<CONDITION_NUM;i++){
        spin_lock_acquire(&conditions[i].fine_grained_lock);
        if(conditions[i].is_used==0){
            conditions[i].is_used=1;
            conditions[i].key=key;
            spin_lock_release(&conditions[i].fine_grained_lock);
            unlock_kernel();
            return i;
        }
        spin_lock_release(&conditions[i].fine_grained_lock);
    }
    unlock_kernel();
    return -1;
}

void do_condition_wait(int cond_idx, int mutex_idx){
    if(cond_idx<0||cond_idx>=CONDITION_NUM||mutex_idx<0||mutex_idx>=LOCK_NUM){
        return;
    }
    lock_kernel();
    spin_lock_acquire(&conditions[cond_idx].fine_grained_lock);
    spin_lock_acquire(&mlocks[mutex_idx].fine_grained_lock);
    if(conditions[cond_idx].is_used==0||
        mlocks[mutex_idx].owner!=current_running->pid){
        spin_lock_release(&mlocks[mutex_idx].fine_grained_lock);
        spin_lock_release(&conditions[cond_idx].fine_grained_lock);
        unlock_kernel();
        return;
    }
    current_running->blocked_type=BLOCKED_CONDITION;
    current_running->blocked_index=cond_idx;
    current_running->blocked_round=0;
    do_block_blocked(&current_running->list,&conditions[cond_idx].block_queue);
    mutex_release_locked(mutex_idx,current_running->pid);
    spin_lock_release(&mlocks[mutex_idx].fine_grained_lock);
    spin_lock_release(&conditions[cond_idx].fine_grained_lock);
    do_scheduler_locked();
    do_mutex_lock_acquire(mutex_idx);
}

void do_condition_signal(int cond_idx){
    if(cond_idx<0||cond_idx>=CONDITION_NUM){
        return;
    }
    lock_kernel();
    spin_lock_acquire(&conditions[cond_idx].fine_grained_lock);
    if(conditions[cond_idx].is_used==1&&!list_empty(&conditions[cond_idx].block_queue)){
        list_node_t *node=conditions[cond_idx].block_queue.next;
        do_unblock_blocked(node);
    }
    spin_lock_release(&conditions[cond_idx].fine_grained_lock);
    unlock_kernel();
}

void do_condition_broadcast(int cond_idx){
    if(cond_idx<0||cond_idx>=CONDITION_NUM){
        return;
    }
    lock_kernel();
    spin_lock_acquire(&conditions[cond_idx].fine_grained_lock);
    if(conditions[cond_idx].is_used==1){
        wake_queue_locked(&conditions[cond_idx].block_queue);
    }
    spin_lock_release(&conditions[cond_idx].fine_grained_lock);
    unlock_kernel();
}

void do_condition_destroy(int cond_idx){
    if(cond_idx<0||cond_idx>=CONDITION_NUM){
        return;
    }
    lock_kernel();
    spin_lock_acquire(&conditions[cond_idx].fine_grained_lock);
    conditions[cond_idx].is_used=0;
    conditions[cond_idx].key=-25;
    wake_queue_locked(&conditions[cond_idx].block_queue);
    spin_lock_release(&conditions[cond_idx].fine_grained_lock);
    unlock_kernel();
}

void init_mbox(){
    for(int i=0;i<MBOX_NUM;i++){
        mailboxes[i].is_used=0;
        mailboxes[i].read_p=0;
        mailboxes[i].write_p=0;
        mailboxes[i].name[0]='\0';
        mailboxes[i].buffer[0]='\0';
        mailboxes[i].sent_queue.next=&mailboxes[i].sent_queue;
        mailboxes[i].sent_queue.prev=&mailboxes[i].sent_queue;
        mailboxes[i].recv_queue.next=&mailboxes[i].recv_queue;
        mailboxes[i].recv_queue.prev=&mailboxes[i].recv_queue;
        mailboxes[i].used_char=0;
        mailboxes[i].using_num=0;
        spin_lock_init(&mailboxes[i].fine_grained_lock);
    }
}

static void reset_mbox_locked(int mbox_idx)
{
    mailboxes[mbox_idx].is_used=0;
    mailboxes[mbox_idx].read_p=0;
    mailboxes[mbox_idx].write_p=0;
    mailboxes[mbox_idx].name[0]='\0';
    mailboxes[mbox_idx].buffer[0]='\0';
    mailboxes[mbox_idx].used_char=0;
    mailboxes[mbox_idx].using_num=0;
    wake_queue_locked(&mailboxes[mbox_idx].sent_queue);
    wake_queue_locked(&mailboxes[mbox_idx].recv_queue);
    mailboxes[mbox_idx].sent_queue.next=&mailboxes[mbox_idx].sent_queue;
    mailboxes[mbox_idx].sent_queue.prev=&mailboxes[mbox_idx].sent_queue;
    mailboxes[mbox_idx].recv_queue.next=&mailboxes[mbox_idx].recv_queue;
    mailboxes[mbox_idx].recv_queue.prev=&mailboxes[mbox_idx].recv_queue;
}

int do_mbox_open(char *name){
    lock_kernel();
    for(int i=0;i<MBOX_NUM;i++){
        spin_lock_acquire(&mailboxes[i].fine_grained_lock);
        if(mailboxes[i].is_used==1&&strcmp(mailboxes[i].name,name)==0){
            mailboxes[i].using_num++;
            current_running->mbox_open_count[i]++;
            spin_lock_release(&mailboxes[i].fine_grained_lock);
            unlock_kernel();
            return i;
        }
        spin_lock_release(&mailboxes[i].fine_grained_lock);
    }
    for(int i=0;i<MBOX_NUM;i++){
        spin_lock_acquire(&mailboxes[i].fine_grained_lock);
        if(mailboxes[i].is_used==0){
            mailboxes[i].is_used=1;
            strcpy(mailboxes[i].name,name);
            mailboxes[i].read_p=0;
            mailboxes[i].using_num=1;
            mailboxes[i].used_char=0;
            mailboxes[i].write_p=0;
            mailboxes[i].buffer[0]='\0';
            current_running->mbox_open_count[i]++;
            spin_lock_release(&mailboxes[i].fine_grained_lock);
            unlock_kernel();
            return i;
        }
        spin_lock_release(&mailboxes[i].fine_grained_lock);
    }
    unlock_kernel();
    return -1;
}

int do_mbox_send(int mbox_idx, void * msg, int msg_length){
    if(mbox_idx<0||mbox_idx>=MBOX_NUM||msg_length<0||msg_length>MAX_MBOX_LENGTH){
        return -1;
    }
    int blocked=0;
    spin_lock_acquire(&mailboxes[mbox_idx].fine_grained_lock);
    if(mailboxes[mbox_idx].is_used==0){
        spin_lock_release(&mailboxes[mbox_idx].fine_grained_lock);
        return -1;
    }
    while(MAX_MBOX_LENGTH-mailboxes[mbox_idx].used_char<msg_length){
        spin_lock_release(&mailboxes[mbox_idx].fine_grained_lock);
        lock_kernel();
        spin_lock_acquire(&mailboxes[mbox_idx].fine_grained_lock);
        if(mailboxes[mbox_idx].is_used==0){
            spin_lock_release(&mailboxes[mbox_idx].fine_grained_lock);
            unlock_kernel();
            return -1;
        }else if(MAX_MBOX_LENGTH-mailboxes[mbox_idx].used_char>=msg_length){
            unlock_kernel();
            break;
        }
        current_running->blocked_type=BLOCKED_MBOX_SEND;
        current_running->blocked_index=mbox_idx;
        current_running->blocked_round=0;
        
        do_block_blocked(&current_running->list,&mailboxes[mbox_idx].sent_queue);
        spin_lock_release(&mailboxes[mbox_idx].fine_grained_lock);
        do_scheduler_locked();
        blocked++;
        spin_lock_acquire(&mailboxes[mbox_idx].fine_grained_lock);
        if(mailboxes[mbox_idx].is_used==0){
            spin_lock_release(&mailboxes[mbox_idx].fine_grained_lock);
            return -1;
        }
    }
    if(MAX_MBOX_LENGTH-mailboxes[mbox_idx].write_p<msg_length){
        memcpy(mailboxes[mbox_idx].buffer+mailboxes[mbox_idx].write_p,
                msg,MAX_MBOX_LENGTH-mailboxes[mbox_idx].write_p);
        memcpy(mailboxes[mbox_idx].buffer,
                msg+MAX_MBOX_LENGTH-mailboxes[mbox_idx].write_p,
                msg_length-(MAX_MBOX_LENGTH-mailboxes[mbox_idx].write_p));
        mailboxes[mbox_idx].write_p=(mailboxes[mbox_idx].write_p+msg_length)%MAX_MBOX_LENGTH;
    }else{
        memcpy(mailboxes[mbox_idx].buffer+mailboxes[mbox_idx].write_p,
                msg,msg_length);
        mailboxes[mbox_idx].write_p+=msg_length;
    }
    mailboxes[mbox_idx].used_char+=msg_length;
    spin_lock_release(&mailboxes[mbox_idx].fine_grained_lock);
    lock_kernel();
    spin_lock_acquire(&mailboxes[mbox_idx].fine_grained_lock);
    wake_queue_locked(&mailboxes[mbox_idx].recv_queue);
    spin_lock_release(&mailboxes[mbox_idx].fine_grained_lock);
    unlock_kernel();
    return blocked;
}

int do_mbox_recv(int mbox_idx, void * msg, int msg_length){
    if(mbox_idx<0||mbox_idx>=MBOX_NUM||msg_length<0||msg_length>MAX_MBOX_LENGTH){
        return -1;
    }
    int blocked=0;
    spin_lock_acquire(&mailboxes[mbox_idx].fine_grained_lock);
    if(mailboxes[mbox_idx].is_used==0){
        spin_lock_release(&mailboxes[mbox_idx].fine_grained_lock);
        return -1;
    }
    while(mailboxes[mbox_idx].used_char<msg_length){
        spin_lock_release(&mailboxes[mbox_idx].fine_grained_lock);
        lock_kernel();
        spin_lock_acquire(&mailboxes[mbox_idx].fine_grained_lock);
        if(mailboxes[mbox_idx].is_used==0){
            spin_lock_release(&mailboxes[mbox_idx].fine_grained_lock);
            unlock_kernel();
            return -1;
        }else if(mailboxes[mbox_idx].used_char>=msg_length){
            unlock_kernel();
            break;
        }
        current_running->blocked_type=BLOCKED_MBOX_RECV;
        current_running->blocked_index=mbox_idx;
        current_running->blocked_round=0;
        do_block_blocked(&current_running->list,&mailboxes[mbox_idx].recv_queue);
        spin_lock_release(&mailboxes[mbox_idx].fine_grained_lock);
        do_scheduler_locked();
        blocked++;
        spin_lock_acquire(&mailboxes[mbox_idx].fine_grained_lock);
        if(mailboxes[mbox_idx].is_used==0){
            spin_lock_release(&mailboxes[mbox_idx].fine_grained_lock);
            return -1;
        }
    }
    if(MAX_MBOX_LENGTH-mailboxes[mbox_idx].read_p<msg_length){
        memcpy(msg,mailboxes[mbox_idx].buffer+mailboxes[mbox_idx].read_p,
                MAX_MBOX_LENGTH-mailboxes[mbox_idx].read_p);
        memcpy(msg+MAX_MBOX_LENGTH-mailboxes[mbox_idx].read_p,
                mailboxes[mbox_idx].buffer,
                msg_length-(MAX_MBOX_LENGTH-mailboxes[mbox_idx].read_p));
        mailboxes[mbox_idx].read_p=(mailboxes[mbox_idx].read_p+msg_length)%MAX_MBOX_LENGTH;
    }else{
        memcpy(msg,mailboxes[mbox_idx].buffer+mailboxes[mbox_idx].read_p,msg_length);
        mailboxes[mbox_idx].read_p+=msg_length;
    }
    mailboxes[mbox_idx].used_char-=msg_length;
    spin_lock_release(&mailboxes[mbox_idx].fine_grained_lock);
    lock_kernel();
    spin_lock_acquire(&mailboxes[mbox_idx].fine_grained_lock);
    wake_queue_locked(&mailboxes[mbox_idx].sent_queue);
    spin_lock_release(&mailboxes[mbox_idx].fine_grained_lock);
    unlock_kernel();
    return blocked;
}

void do_mbox_close(int mbox_idx){
    if(mbox_idx<0||mbox_idx>=MBOX_NUM){
        return;
    }
    lock_kernel();
    spin_lock_acquire(&mailboxes[mbox_idx].fine_grained_lock);
    if(mailboxes[mbox_idx].is_used==0||
       current_running->mbox_open_count[mbox_idx]==0){
        spin_lock_release(&mailboxes[mbox_idx].fine_grained_lock);
        unlock_kernel();
        return;
    }
    current_running->mbox_open_count[mbox_idx]--;
    mailboxes[mbox_idx].using_num--;
    if(mailboxes[mbox_idx].using_num==0){
        reset_mbox_locked(mbox_idx);
    }
    spin_lock_release(&mailboxes[mbox_idx].fine_grained_lock);
    unlock_kernel();
}

void do_mbox_close_all(struct pcb *task){
    for(int i=0;i<MBOX_NUM;i++){
        spin_lock_acquire(&mailboxes[i].fine_grained_lock);
        while(task->mbox_open_count[i]>0){
            task->mbox_open_count[i]--;
            mailboxes[i].using_num--;
        }
        if(mailboxes[i].is_used==1&&mailboxes[i].using_num==0){
            reset_mbox_locked(i);
            spin_lock_release(&mailboxes[i].fine_grained_lock);
            continue;
        }
        spin_lock_release(&mailboxes[i].fine_grained_lock);
    }
}
