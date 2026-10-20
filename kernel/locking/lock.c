#include <os/lock.h>
#include <os/sched.h>
#include <os/list.h>
#include <atomic.h>

mutex_lock_t mlocks[LOCK_NUM];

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
    int old_status=atomic_cmpxchg(UNLOCKED,LOCKED,(ptr_t)&lock->status);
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
