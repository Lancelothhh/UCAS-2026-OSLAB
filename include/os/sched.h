/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *            Copyright (C) 2018 Institute of Computing Technology, CAS
 *               Author : Han Shukai (email : hanshukai@ict.ac.cn)
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *        Process scheduling related content, such as: scheduler, process blocking,
 *                 process wakeup, process creation, process kill, etc.
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * */

#ifndef INCLUDE_SCHEDULER_H_
#define INCLUDE_SCHEDULER_H_

#include <type.h>
#include <os/list.h>
#include <pgtable.h>
#include <os/lock.h>

#define NUM_MAX_TASK 16

/* used to save register infomation */
typedef struct regs_context
{
    /* Saved main processor registers.*/
    reg_t regs[32];

    /* Saved special registers. */
    reg_t sstatus;
    reg_t sepc;
    reg_t sbadaddr;
    reg_t scause;
} regs_context_t;

/* used to save register infomation in switch_to */
typedef struct switchto_context
{
    /* Callee saved registers.*/
    reg_t regs[14];
} switchto_context_t;

typedef enum {
    TASK_BLOCKED,
    TASK_RUNNING,
    TASK_READY,
    TASK_EXITED,
} task_status_t;

typedef enum {
    BLOCKED_NONE,
    BLOCKED_MUTEX,
    BLOCKED_BARRIER,
    BLOCKED_CONDITION,
    BLOCKED_MBOX_SEND,
    BLOCKED_MBOX_RECV
} blocked_type_t;

/* Process Control Block */
typedef struct pcb
{
    /* register context */
    // NOTE: this order must be preserved, which is defined in regs.h!!
    reg_t kernel_sp;
    reg_t user_sp;
    ptr_t kernel_stack_base;
    ptr_t user_stack_base;
    uintptr_t pgdir;

    /* previous, next pointer */
    list_node_t list;
    list_head wait_list;

    /* pgdir */
    uintptr_t pgdir;

    /* process id */
    pid_t pid;

    /* BLOCK | READY | RUNNING */
    task_status_t status;

    /* cursor position */
    int cursor_x;
    int cursor_y;

    /* time(seconds) to wake up sleeping PCB */
    uint64_t wakeup_time;

    uint8_t mbox_open_count[MBOX_NUM];
    blocked_type_t blocked_type;
    int blocked_index;
    uint64_t blocked_round;
    uint32_t barrier_mask;

    uint16_t cpus_allowed;
    //1:cpu0, 2:cpu1, 3:cpu0&cpu1
    uint8_t cpu_current;
    //1:cpu0, 2:cpu1 0:no cpu

    uint8_t kill_pending;

    uint64_t app_location;
    uint64_t app_size;
    uint64_t p_memsz;
    pid_t tgid;

} pcb_t;

/* ready queue to run */
extern list_head ready_queue;

/* sleep queue to be blocked in */
extern list_head sleep_queue;

/* current running task PCB */
register pcb_t * current_running asm("tp");
extern pid_t process_id;

extern pcb_t pcb[NUM_MAX_TASK];
extern pcb_t pid0_pcb0;
extern pcb_t pid0_pcb1;
extern const ptr_t pid0_stack0;
extern const ptr_t pid0_stack1;

extern void switch_to(pcb_t *prev, pcb_t *next);
void do_scheduler(void);
void do_scheduler_locked(void);
void do_sleep(uint32_t);
pcb_t *list_node_to_pcb(list_node_t *node);

//[p2-task5]
void do_set_sche_workload(uint32_t workload);
void scan_sub();

void do_block(list_node_t *, list_head *queue);
void do_block_blocked(list_node_t *pcb_node, list_head *queue);
void do_unblock(list_node_t *);
void do_unblock_blocked(list_node_t *pcb_node);

/************************************************************/
/* TODO [P3-TASK1] exec exit kill waitpid ps*/
#ifdef S_CORE
extern pid_t do_exec(int id, int argc, uint64_t arg0, uint64_t arg1, uint64_t arg2);
#else
extern pid_t do_exec(char *name, int argc, char *argv[]);
#endif
extern void do_exit(void);
extern int do_kill(pid_t pid);
extern int do_waitpid(pid_t pid);
extern void do_process_show();
extern pid_t do_getpid();
extern int do_taskset(char *name, int argc, char **argv, uint16_t mask);
extern int do_taskset_pid(pid_t pid, uint16_t mask);
extern pid_t do_pthread_create(uintptr_t entry, void (*start_routine)(void *), void *arg);
extern int do_pthread_join(pid_t tid);
/************************************************************/
//[p3-task1]
void init_pcb_stack(ptr_t kernel_stack, ptr_t user_stack, ptr_t entry_point, pcb_t *pcb, uint64_t argc, char *argv[]);

#endif
