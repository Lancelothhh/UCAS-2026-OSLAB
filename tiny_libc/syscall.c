#include <syscall.h>
#include <stdint.h>
#include <kernel.h>
#include <unistd.h>

static const long IGNORE = 0L;

static long invoke_syscall(long sysno, long arg0, long arg1, long arg2,
                           long arg3, long arg4)
{
    /* TODO: [p2-task3] implement invoke_syscall via inline assembly */
    register long a0 asm("a0") = arg0;
    register long a1 asm("a1") = arg1;
    register long a2 asm("a2") = arg2;
    register long a3 asm("a3") = arg3;
    register long a4 asm("a4") = arg4;
    register long a7 asm("a7") = sysno;

    asm volatile(
        "ecall"
        : "+r"(a0)
        : "r"(a1),
          "r"(a2),
          "r"(a3),
          "r"(a4),
          "r"(a7)
        : "memory"
    );

    return a0;
}

void sys_yield(void)
{
    /* TODO: [p2-task1] call call_jmptab to implement sys_yield */
    //call_jmptab(YIELD, 0,0,0,0,0);
    /* TODO: [p2-task3] call invoke_syscall to implement sys_yield */
    invoke_syscall(SYSCALL_YIELD,0,0,0,0,0);
}

void sys_move_cursor(int x, int y)
{
    /* TODO: [p2-task1] call call_jmptab to implement sys_move_cursor */
    //call_jmptab(MOVE_CURSOR, x, y, 0,0,0);
    /* TODO: [p2-task3] call invoke_syscall to implement sys_move_cursor */
    invoke_syscall(SYSCALL_CURSOR,x,y,0,0,0);
}


void sys_reflush(void)
{
    /* TODO: [p2-task1] call call_jmptab to implement sys_reflush */
    // call_jmptab(SCREEN_REFLUSH, 0,0,0,0,0);
    /* TODO: [p2-task3] call invoke_syscall to implement sys_reflush */
    invoke_syscall(SYSCALL_REFLUSH,0,0,0,0,0);
}

void sys_clear(void){
    invoke_syscall(SYSCALL_CLEAR,0,0,0,0,0);
}

int sys_mutex_init(int key)
{
    /* TODO: [p2-task2] call call_jmptab to implement sys_mutex_init */
    /* TODO: [p2-task3] call invoke_syscall to implement sys_mutex_init */
    // int ret_key=calltab(MUTEX_INIT,key,0,0,0,0);
    // return ret_key;
    return invoke_syscall(SYSCALL_LOCK_INIT,key,0,0,0,0);

}

void sys_mutex_acquire(int mutex_idx)
{
    /* TODO: [p2-task2] call call_jmptab to implement sys_mutex_acquire */
    // call_jmptab(MUTEX_ACQ,mutex_idx,0,0,0,0);
    /* TODO: [p2-task3] call invoke_syscall to implement sys_mutex_acquire */
    invoke_syscall(SYSCALL_LOCK_ACQ,mutex_idx,0,0,0,0);
}

void sys_mutex_release(int mutex_idx)
{
    /* TODO: [p2-task2] call call_jmptab to implement sys_mutex_release */
    // call_jmptab(MUTEX_RELEASE,mutex_idx,0,0,0,0);
    /* TODO: [p2-task3] call invoke_syscall to implement sys_mutex_release */
    invoke_syscall(SYSCALL_LOCK_RELEASE,mutex_idx,0,0,0,0);
}

long sys_get_timebase(void)
{
    /* TODO: [p2-task3] call invoke_syscall to implement sys_get_timebase */
    return invoke_syscall(SYSCALL_GET_TIMEBASE,0,0,0,0,0);
}

long sys_get_tick(void)
{
    /* TODO: [p2-task3] call invoke_syscall to implement sys_get_tick */
    return invoke_syscall(SYSCALL_GET_TICK,0,0,0,0,0);
}

void sys_sleep(uint32_t time)
{
    /* TODO: [p2-task3] call invoke_syscall to implement sys_sleep */
    invoke_syscall(SYSCALL_SLEEP,time,0,0,0,0);
}

//[p2-task5]
void sys_set_sche_workload(uint32_t workload){
    invoke_syscall(SYSCALL_SET_SCHE_WORKLOAD,workload,0,0,0,0);
}

/************************************************************/
#ifdef S_CORE
pid_t  sys_exec(int id, int argc, uint64_t arg0, uint64_t arg1, uint64_t arg2)
{
    /* TODO: [p3-task1] call invoke_syscall to implement sys_exec for S_CORE */
    invoke_syscall(SYSCALL_EXEC,id,argc,arg0,arg1,arg2);
}    
#else
pid_t  sys_exec(char *name, int argc, char **argv)
{
    /* TODO: [p3-task1] call invoke_syscall to implement sys_exec */
    return invoke_syscall(SYSCALL_EXEC,(long)name,argc,(long)argv,0,0);
}
#endif

void sys_exit(void)
{
    /* TODO: [p3-task1] call invoke_syscall to implement sys_exit */
    invoke_syscall(SYSCALL_EXIT,0,0,0,0,0);
}

int  sys_kill(pid_t pid)
{
    /* TODO: [p3-task1] call invoke_syscall to implement sys_kill */
    return invoke_syscall(SYSCALL_KILL,pid,0,0,0,0);
}

int  sys_waitpid(pid_t pid)
{
    /* TODO: [p3-task1] call invoke_syscall to implement sys_waitpid */
    return invoke_syscall(SYSCALL_WAITPID,pid,0,0,0,0);
}


void sys_ps(void)
{
    /* TODO: [p3-task1] call invoke_syscall to implement sys_ps */
    invoke_syscall(SYSCALL_PS,0,0,0,0,0);
}

pid_t sys_getpid()
{
    /* TODO: [p3-task1] call invoke_syscall to implement sys_getpid */
    return invoke_syscall(SYSCALL_GETPID,0,0,0,0,0);
}

int  sys_getchar(void)
{
    /* TODO: [p3-task1] call invoke_syscall to implement sys_getchar */
    return invoke_syscall(SYSCALL_READCH,0,0,0,0,0);
}

int  sys_barrier_init(int key, int goal)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_barrier_init */
    return invoke_syscall(SYSCALL_BARR_INIT,key,goal,0,0,0);
}

void sys_barrier_wait(int bar_idx)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_barrie_wait */
    invoke_syscall(SYSCALL_BARR_WAIT,bar_idx,0,0,0,0);
}

void sys_barrier_destroy(int bar_idx)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_barrie_destory */
    invoke_syscall(SYSCALL_BARR_DESTROY,bar_idx,0,0,0,0);
}

int sys_condition_init(int key)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_condition_init */
    return invoke_syscall(SYSCALL_COND_INIT,key,0,0,0,0);
}

void sys_condition_wait(int cond_idx, int mutex_idx)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_condition_wait */
    invoke_syscall(SYSCALL_COND_WAIT,cond_idx,mutex_idx,0,0,0);
}

void sys_condition_signal(int cond_idx)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_condition_signal */
    invoke_syscall(SYSCALL_COND_SIGNAL,cond_idx,0,0,0,0);
}

void sys_condition_broadcast(int cond_idx)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_condition_broadcast */
    invoke_syscall(SYSCALL_COND_BROADCAST,cond_idx,0,0,0,0);
}

void sys_condition_destroy(int cond_idx)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_condition_destroy */
    invoke_syscall(SYSCALL_COND_DESTROY,cond_idx,0,0,0,0);
}

int sys_semaphore_init(int key, int init)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_semaphore_init */
    return invoke_syscall(SYSCALL_SEMA_INIT,key,init,0,0,0);
}

void sys_semaphore_up(int sema_idx)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_semaphore_up */
    invoke_syscall(SYSCALL_SEMA_UP,sema_idx,0,0,0,0);
}

void sys_semaphore_down(int sema_idx)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_semaphore_down */
    invoke_syscall(SYSCALL_SEMA_DOWN,sema_idx,0,0,0,0);
}

void sys_semaphore_destroy(int sema_idx)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_semaphore_destroy */
    invoke_syscall(SYSCALL_SEMA_DESTROY,sema_idx,0,0,0,0);
}

int sys_mbox_open(char * name)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_mbox_open */
    return invoke_syscall(SYSCALL_MBOX_OPEN,(long)name,0,0,0,0);
}

void sys_mbox_close(int mbox_id)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_mbox_close */
    invoke_syscall(SYSCALL_MBOX_CLOSE,mbox_id,0,0,0,0);
}

int sys_mbox_send(int mbox_idx, void *msg, int msg_length)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_mbox_send */
    return invoke_syscall(SYSCALL_MBOX_SEND,mbox_idx,(long)msg,msg_length,0,0);
}

int sys_mbox_recv(int mbox_idx, void *msg, int msg_length)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_mbox_recv */
    return invoke_syscall(SYSCALL_MBOX_RECV,mbox_idx,(long)msg,msg_length,0,0);
}

int sys_taskset(char *name, int argc, char **argv, uint16_t mask){
    return invoke_syscall(SYSCALL_TASKSET,(long)name,argc,(long)argv,mask,0);
}

int sys_taskset_pid(pid_t pid, uint16_t mask){
    return invoke_syscall(SYSCALL_TASKSET_PID,pid,mask,0,0,0);
}

void* sys_shmpageget(int key)
{
    /* TODO: [p4-task4] call invoke_syscall to implement sys_shmpageget */
    return (void*)invoke_syscall(SYSCALL_SHM_GET,key,0,0,0,0);
}

void sys_shmpagedt(void *addr)
{
    /* TODO: [p4-task4] call invoke_syscall to implement sys_shmpagedt */
    invoke_syscall(SYSCALL_SHM_DT,(long)addr,0,0,0,0);
}

pthread_t sys_pthread_create(uintptr_t entry, void (*start_routine)(void *), void *arg)
{
    return invoke_syscall(SYSCALL_PTHREAD_CREATE,entry,(long)start_routine,(long)arg,0,0);
}

int sys_pthread_join(pthread_t tid)
{
    return invoke_syscall(SYSCALL_PTHREAD_JOIN,tid,0,0,0,0);
}

int sys_net_send(void *txpacket, int length)
{
    /* TODO: [p5-task1] call invoke_syscall to implement sys_net_send */
    return invoke_syscall(SYSCALL_NET_SEND,(long)txpacket,length,0,0,0);
}

int sys_net_recv(void *rxbuffer, int pkt_num, int *pkt_lens,int port)
{
    /* TODO: [p5-task2] call invoke_syscall to implement sys_net_recv */
    return invoke_syscall(SYSCALL_NET_RECV,(long)rxbuffer,pkt_num,(long)pkt_lens,(long)port,0);
}

void sys_screen_write(char *buff)
{
    invoke_syscall(SYSCALL_SCREEN_WRITE,(long)buff,0,0,0,0);
}

int sys_mkfs(void)
{
    return invoke_syscall(SYSCALL_FS_MKFS,0,0,0,0,0);
}

int sys_statfs(void)
{
    return invoke_syscall(SYSCALL_FS_STATFS,0,0,0,0,0);
}

int sys_cd(const char *path)
{
    return invoke_syscall(SYSCALL_FS_CD,(long)path,0,0,0,0);
}

int sys_mkdir(const char *path)
{
    return invoke_syscall(SYSCALL_FS_MKDIR,(long)path,0,0,0,0);
}

int sys_rmdir(const char *path)
{
    return invoke_syscall(SYSCALL_FS_RMDIR,(long)path,0,0,0,0);
}

int sys_ls(const char *path, int detail)
{
    return invoke_syscall(SYSCALL_FS_LS,(long)path,detail,0,0,0);
}

int sys_touch(const char *path)
{
    return invoke_syscall(SYSCALL_FS_TOUCH,(long)path,0,0,0,0);
}

int sys_cat(const char *path)
{
    return invoke_syscall(SYSCALL_FS_CAT,(long)path,0,0,0,0);
}

int sys_open(const char *path, int access)
{
    return invoke_syscall(SYSCALL_FS_OPEN,(long)path,access,0,0,0);
}

int sys_read(int fd, void *buffer, int count)
{
    return invoke_syscall(SYSCALL_FS_READ,fd,(long)buffer,count,0,0);
}

int sys_write(int fd, const void *buffer, int count)
{
    return invoke_syscall(SYSCALL_FS_WRITE,fd,(long)buffer,count,0,0);
}

void sys_close(int fd)
{
    invoke_syscall(SYSCALL_FS_CLOSE,fd,0,0,0,0);
}

int sys_ln(const char *old_path, const char *new_path)
{
    return invoke_syscall(SYSCALL_FS_LN,(long)old_path,(long)new_path,0,0,0);
}

int sys_rm(const char *path)
{
    return invoke_syscall(SYSCALL_FS_RM,(long)path,0,0,0,0);
}

int sys_lseek(int fd, int offset, int whence)
{
    return invoke_syscall(SYSCALL_FS_LSEEK,fd,offset,whence,0,0);
}

int sys_vm_apply(void)
{
    return invoke_syscall(SYSCALL_FS_VM_APPLY,0,0,0,0,0);
}

int sys_fs_sync(int cmd)
{
    return invoke_syscall(SYSCALL_FS_SYNC,cmd,0,0,0,0);
}

int sys_pwd(char *buf, int size)
{
    return invoke_syscall(SYSCALL_FS_PWD,(long)buf,size,0,0,0);
}

int sys_mv(const char *src_path, const char *dst_path)
{
    return invoke_syscall(SYSCALL_FS_MV,(long)src_path,(long)dst_path,0,0,0);
}
/************************************************************/