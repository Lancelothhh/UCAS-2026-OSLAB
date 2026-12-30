#ifndef __UNISTD_H__
#define __UNISTD_H__

#include <stdint.h>
typedef int32_t pid_t;

void sys_clear(void);
typedef pid_t pthread_t;
void sys_sleep(uint32_t time);
void sys_yield(void);
void sys_move_cursor(int x, int y);
void sys_reflush(void);
long sys_get_timebase(void);
long sys_get_tick(void);
int sys_mutex_init(int key);
void sys_mutex_acquire(int mutex_idx);
void sys_mutex_release(int mutex_idx);
int sys_taskset(char *name, int argc, char **argv, uint16_t mask);
int sys_taskset_pid(pid_t pid, uint16_t mask);

//[p2-task5]
void sys_set_sche_workload(uint32_t workload);

/************************************************************/
/* TODO: [P3 task1] ps, getchar */
void sys_ps(void);
int  sys_getchar(void);

/* TODO: [P3 task1] exec, exit, kill waitpid */
// S-core
pid_t  sys_exec(char *name, int argc, char **argv);
// A/C-core
// pid_t  sys_exec(char *name, int argc, char **argv);

void sys_exit(void);
int  sys_kill(pid_t pid);
int  sys_waitpid(pid_t pid);
pid_t sys_getpid();


/* TODO: [P3 task2] barrier */ 
int  sys_barrier_init(int key, int goal);
void sys_barrier_wait(int bar_idx);
void sys_barrier_destroy(int bar_idx);

/* TODO: [P3 task2] condition */ 
int sys_condition_init(int key);
void sys_condition_wait(int cond_idx, int mutex_idx);
void sys_condition_signal(int cond_idx);
void sys_condition_broadcast(int cond_idx);
void sys_condition_destroy(int cond_idx);

/* TODO: [P3 task2] mailbox */ 
int sys_mbox_open(char * name);
void sys_mbox_close(int mbox_id);
int sys_mbox_send(int mbox_idx, void *msg, int msg_length);
int sys_mbox_recv(int mbox_idx, void *msg, int msg_length);

/* TODO: [P4-task5] shmpageget/dt */
/* shmpageget/dt */
void* sys_shmpageget(int key);
void sys_shmpagedt(void *addr);

pthread_t sys_pthread_create(uintptr_t entry, void (*start_routine)(void *), void *arg);
int sys_pthread_join(pthread_t tid);
/* net send and recv */
int sys_net_send(void *txpacket, int length);
int sys_net_recv(void *rxbuffer, int pkt_num, int *pkt_lens,int port);

#ifndef O_RDONLY
#define O_RDONLY 1
#define O_WRONLY 2
#define O_RDWR   3
#endif
#ifndef SEEK_SET
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#endif

void sys_screen_write(char *buff);

int sys_mkfs(void);
int sys_statfs(void);
int sys_cd(const char *path);
int sys_mkdir(const char *path);
int sys_rmdir(const char *path);
int sys_ls(const char *path, int detail);
int sys_touch(const char *path);
int sys_cat(const char *path);
int sys_open(const char *path, int access);
int sys_read(int fd, void *buffer, int count);
int sys_write(int fd, const void *buffer, int count);
void sys_close(int fd);
int sys_ln(const char *old_path, const char *new_path);
int sys_rm(const char *path);
int sys_lseek(int fd, int offset, int whence);
int sys_vm_apply(void);
int sys_fs_sync(int cmd);
int sys_pwd(char *buf, int size);
int sys_mv(const char *src_path, const char *dst_path);
/************************************************************/

#endif
