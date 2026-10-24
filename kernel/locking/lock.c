#include <os/lock.h>
#include <os/sched.h>
#include <os/list.h>
#include <atomic.h>
#include <os/string.h>

mutex_lock_t mlocks[LOCK_NUM];
barrier_t barriers[BARRIER_NUM];
condition_t conditions[CONDITION_NUM];
mailbox_t mailboxes[MBOX_NUM];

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

int do_mutex_lock_init(int key)
{
    /* TODO: [p2-task2] initialize mutex lock */
    for(int i=0;i<LOCK_NUM;i++){
        if(mlocks[i].key==key){
            return i;
        }
    }
    for(int i=0;i<LOCK_NUM;i++){
        if(mlocks[i].key==-25&&mlocks[i].lock.status==UNLOCKED&&list_empty(&mlocks[i].block_queue)){
            mlocks[i].key=key;
            return i;
        }
    }
    return -1;
}

void do_mutex_lock_acquire(int mlock_idx)
{
    /* TODO: [p2-task2] acquire mutex lock */
    if(mlock_idx<0||mlock_idx>=LOCK_NUM){
        return;
    }
    while(!spin_lock_try_acquire(&mlocks[mlock_idx].lock)){
        do_block(&current_running->list,&mlocks[mlock_idx].block_queue);
    }
    mlocks[mlock_idx].owner=current_running->pid;
    return;
}

void do_mutex_lock_release(int mlock_idx)
{
    /* TODO: [p2-task2] release mutex lock */
    if(mlock_idx<0||mlock_idx>=LOCK_NUM){
        return;
    }
    if(mlocks[mlock_idx].owner!=current_running->pid){
        return;
    }
    mlocks[mlock_idx].owner=-1;
    spin_lock_release(&mlocks[mlock_idx].lock);
    if(!list_empty(&mlocks[mlock_idx].block_queue)){
        list_node_t *node=mlocks[mlock_idx].block_queue.next;
        do_unblock(node);
    }
}

void do_kill_release_mutex(pid_t pid){
    for(int i=0;i<LOCK_NUM;i++){
        if(mlocks[i].owner==pid){
            mlocks[i].owner=-1;
            spin_lock_release(&mlocks[i].lock);
            if(!list_empty(&mlocks[i].block_queue)){
                list_node_t *node=mlocks[i].block_queue.next;
                do_unblock(node);
            }
        }
    }
}

void init_barriers(void){
    for(int i=0;i<BARRIER_NUM;i++){
        barriers[i].is_used=0;
        barriers[i].key=-25;
        barriers[i].target_num=0;
        barriers[i].current_num=0;
        barriers[i].round=0;
        barriers[i].block_queue.next=&barriers[i].block_queue;
        barriers[i].block_queue.prev=&barriers[i].block_queue;
    }
}

int do_barrier_init(int key, int goal){
    if(goal<=0){
        return -1;
    }
    for(int i=0;i<BARRIER_NUM;i++){
        if(barriers[i].key==key&&barriers[i].is_used==1){
            return i;
        }
    }
    for(int i=0;i<BARRIER_NUM;i++){
        if(barriers[i].is_used==0){
            barriers[i].is_used=1;
            barriers[i].key=key;
            barriers[i].target_num=goal;
            barriers[i].current_num=0;
            barriers[i].round=0;
            return i;
        }
    }
    return -1;
}

void do_barrier_wait(int bar_idx){
    if(bar_idx<0||bar_idx>=BARRIER_NUM){
        return;
    }
    if(barriers[bar_idx].is_used==0){
        return;
    }
    uint64_t pre_round=barriers[bar_idx].round;
    barriers[bar_idx].current_num++;
    if(barriers[bar_idx].current_num==barriers[bar_idx].target_num){
        barriers[bar_idx].current_num=0;
        barriers[bar_idx].round++;
        while(!list_empty(&barriers[bar_idx].block_queue)){
            list_node_t *node=barriers[bar_idx].block_queue.next;
            do_unblock(node);
        }
    }else{
        while(barriers[bar_idx].round==pre_round&&barriers[bar_idx].is_used==1){
            current_running->blocked_type=BLOCKED_BARRIER;
            current_running->blocked_index=bar_idx;
            current_running->blocked_round=pre_round;
            do_block(&current_running->list,&barriers[bar_idx].block_queue);
        }
    }
}

void do_barrier_destroy(int bar_idx){
    if(bar_idx<0||bar_idx>=BARRIER_NUM){
        return;
    }
    barriers[bar_idx].is_used=0;
    barriers[bar_idx].key=-25;
    barriers[bar_idx].target_num=0;
    barriers[bar_idx].current_num=0;
    barriers[bar_idx].round=0;
    while(!list_empty(&barriers[bar_idx].block_queue)){
        list_node_t *node=barriers[bar_idx].block_queue.next;
        do_unblock(node);
    }
}

void do_barrier_cancel_wait(int bar_idx, uint64_t wait_round){
    if(bar_idx<0||bar_idx>=BARRIER_NUM){
        return;
    }
    if(barriers[bar_idx].is_used==0||barriers[bar_idx].round!=wait_round){
        return;
    }
    barriers[bar_idx].current_num=0;
    barriers[bar_idx].round++;
    while(!list_empty(&barriers[bar_idx].block_queue)){
        list_node_t *node=barriers[bar_idx].block_queue.next;
        do_unblock(node);
    }
}

void init_conditions(void){
    for(int i=0;i<CONDITION_NUM;i++){
        conditions[i].is_used=0;
        conditions[i].key=-25;
        conditions[i].block_queue.next=&conditions[i].block_queue;
        conditions[i].block_queue.prev=&conditions[i].block_queue;
    }
}

int do_condition_init(int key){
    for(int i=0;i<CONDITION_NUM;i++){
        if(conditions[i].key==key&&conditions[i].is_used==1){
            return i;
        }
    }
    for(int i=0;i<CONDITION_NUM;i++){
        if(conditions[i].is_used==0){
            conditions[i].is_used=1;
            conditions[i].key=key;
            return i;
        }
    }
    return -1;
}

void do_condition_wait(int cond_idx, int mutex_idx){
    if(cond_idx<0||cond_idx>=CONDITION_NUM){
        return;
    }
    if(mutex_idx<0||mutex_idx>=LOCK_NUM){
        return;
    }
    if(conditions[cond_idx].is_used==0){
        return;
    }
    if(mlocks[mutex_idx].owner!=current_running->pid){
        return;
    }
    do_mutex_lock_release(mutex_idx);
    do_block(&current_running->list,&conditions[cond_idx].block_queue);
    do_mutex_lock_acquire(mutex_idx);
}

void do_condition_signal(int cond_idx){
    if(cond_idx<0||cond_idx>=CONDITION_NUM){
        return;
    }
    if(conditions[cond_idx].is_used==0){
        return;
    }
    if(!list_empty(&conditions[cond_idx].block_queue)){
        list_node_t *node=conditions[cond_idx].block_queue.next;
        do_unblock(node);
    }
}

void do_condition_broadcast(int cond_idx){
    if(cond_idx<0||cond_idx>=CONDITION_NUM){
        return;
    }
    if(conditions[cond_idx].is_used==0){
        return;
    }
    while(!list_empty(&conditions[cond_idx].block_queue)){
        list_node_t *node=conditions[cond_idx].block_queue.next;
        do_unblock(node);
    }
}

void do_condition_destroy(int cond_idx){
    if(cond_idx<0||cond_idx>=CONDITION_NUM){
        return;
    }
    conditions[cond_idx].is_used=0;
    conditions[cond_idx].key=-25;
    while(!list_empty(&conditions[cond_idx].block_queue)){
        list_node_t *node=conditions[cond_idx].block_queue.next;
        do_unblock(node);
    }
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
    }
}

int do_mbox_open(char *name){
    for(int i=0;i<MBOX_NUM;i++){
        if(mailboxes[i].is_used==1&&strcmp(mailboxes[i].name,name)==0){
            mailboxes[i].using_num++;
            current_running->mbox_open_count[i]++;
            return i;
        }
    }
    for(int i=0;i<MBOX_NUM;i++){
        if(mailboxes[i].is_used==0){
            mailboxes[i].is_used=1;
            strcpy(mailboxes[i].name,name);
            mailboxes[i].read_p=0;
            mailboxes[i].using_num=1;
            mailboxes[i].used_char=0;
            mailboxes[i].write_p=0;
            mailboxes[i].buffer[0]='\0';
            current_running->mbox_open_count[i]++;
            return i;
        }
    }
    return -1;
}

int do_mbox_send(int mbox_idx, void * msg, int msg_length){
    if(mbox_idx<0||mbox_idx>=MBOX_NUM){
        return -1;
    }
    if(mailboxes[mbox_idx].is_used==0){
        return -1;
    }
    if(msg_length>MAX_MBOX_LENGTH){
        return -1;
    }
    int blocked=0;
    while(MAX_MBOX_LENGTH-mailboxes[mbox_idx].used_char<msg_length){
        do_block(&current_running->list,&mailboxes[mbox_idx].sent_queue);
        blocked++;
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
    
    while(!list_empty(&mailboxes[mbox_idx].recv_queue)){
        list_node_t *node=mailboxes[mbox_idx].recv_queue.next;
        do_unblock(node);
    }
    return blocked;
}

int do_mbox_recv(int mbox_idx, void * msg, int msg_length){
    if(mbox_idx<0||mbox_idx>=MBOX_NUM){
        return -1;
    }
    if(mailboxes[mbox_idx].is_used==0){
        return -1;
    }
    if(msg_length>MAX_MBOX_LENGTH){
        return -1;
    }
    int blocked=0;
    while(mailboxes[mbox_idx].used_char<msg_length){
        do_block(&current_running->list,&mailboxes[mbox_idx].recv_queue);
        blocked++;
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
    while(!list_empty(&mailboxes[mbox_idx].sent_queue)){
        list_node_t *node=mailboxes[mbox_idx].sent_queue.next;
        do_unblock(node);
    }
    return blocked;
}

void do_mbox_close(int mbox_idx){
    if(mbox_idx<0||mbox_idx>=MBOX_NUM){
        return;
    }
    if(mailboxes[mbox_idx].is_used==0){
        return;
    }
    if(current_running->mbox_open_count[mbox_idx]==0){
        return;
    }
    current_running->mbox_open_count[mbox_idx]--;
    mailboxes[mbox_idx].using_num--;
    if(mailboxes[mbox_idx].using_num==0){
        mailboxes[mbox_idx].is_used=0;
        mailboxes[mbox_idx].read_p=0;
        mailboxes[mbox_idx].write_p=0;
        mailboxes[mbox_idx].name[0]='\0';
        mailboxes[mbox_idx].buffer[0]='\0';
        mailboxes[mbox_idx].used_char=0;
        mailboxes[mbox_idx].using_num=0;
        mailboxes[mbox_idx].sent_queue.next=&mailboxes[mbox_idx].sent_queue;
        mailboxes[mbox_idx].sent_queue.prev=&mailboxes[mbox_idx].sent_queue;
        mailboxes[mbox_idx].recv_queue.next=&mailboxes[mbox_idx].recv_queue;
        mailboxes[mbox_idx].recv_queue.prev=&mailboxes[mbox_idx].recv_queue;
       
    }
}

void do_mbox_close_all(struct pcb *task){
    for(int i=0;i<MBOX_NUM;i++){
        while(task->mbox_open_count[i]>0){
            task->mbox_open_count[i]--;
            mailboxes[i].using_num--;
        }
        if(mailboxes[i].is_used==1&&mailboxes[i].using_num==0){
            mailboxes[i].is_used=0;
            mailboxes[i].read_p=0;
            mailboxes[i].write_p=0;
            mailboxes[i].name[0]='\0';
            mailboxes[i].buffer[0]='\0';
            mailboxes[i].used_char=0;
            mailboxes[i].using_num=0;
            mailboxes[i].sent_queue.next=&mailboxes[i].sent_queue;
            mailboxes[i].sent_queue.prev=&mailboxes[i].sent_queue;
            mailboxes[i].recv_queue.next=&mailboxes[i].recv_queue;
            mailboxes[i].recv_queue.prev=&mailboxes[i].recv_queue;
        }
    }
}
