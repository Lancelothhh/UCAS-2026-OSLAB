/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *            Copyright (C) 2018 Institute of Computing Technology, CAS
 *               Author : Han Shukai (email : hanshukai@ict.ac.cn)
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *         The kernel's entry, where most of the initialization work is done.
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this
 * software and associated documentation files (the "Software"), to deal in the Software
 * without restriction, including without limitation the rights to use, copy, modify,
 * merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
 * persons to whom the Software is furnished to do so, subject to the following conditions:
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

#include <common.h>
#include <asm.h>
#include <asm/unistd.h>
#include <os/loader.h>
#include <os/irq.h>
#include <os/sched.h>
#include <os/lock.h>
#include <os/kernel.h>
#include <os/task.h>
#include <os/string.h>
#include <os/mm.h>
#include <os/smp.h>
#include <os/time.h>
#include <os/ioremap.h>
#include <sys/syscall.h>
#include <plic.h>
#include <atomic.h>
#include <screen.h>
#include <e1000.h>
#include <os/net.h>
#include <printk.h>
#include <assert.h>
#include <type.h>
#include <csr.h>
#include <os/fs.h>

int secondary_online=0;
int tlb_done=0;
int secondary_tlb_done=0;

extern void ret_from_exception();

// Task info array
task_info_t tasks[TASK_MAXNUM];
static uint8_t taskinfo_buf[NBYTES2SEC(sizeof(task_info_t)*TASK_MAXNUM)*SECTOR_SIZE];
const char *shellname="shell";


static void init_jmptab(void)
{
    volatile long (*(*jmptab))() = (volatile long (*(*))())KERNEL_JMPTAB_BASE;

    jmptab[CONSOLE_PUTSTR]  = (long (*)())port_write;
    jmptab[CONSOLE_PUTCHAR] = (long (*)())port_write_ch;
    jmptab[CONSOLE_GETCHAR] = (long (*)())port_read_ch;
    jmptab[SD_READ]         = (long (*)())sd_read;
    jmptab[SD_WRITE]        = (long (*)())sd_write;
    jmptab[QEMU_LOGGING]    = (long (*)())qemu_logging;
    jmptab[SET_TIMER]       = (long (*)())set_timer;
    jmptab[READ_FDT]        = (long (*)())read_fdt;
    jmptab[MOVE_CURSOR]     = (long (*)())screen_move_cursor;
    jmptab[PRINT]           = (long (*)())printk;
    jmptab[YIELD]           = (long (*)())do_scheduler;
    jmptab[MUTEX_INIT]      = (long (*)())do_mutex_lock_init;
    jmptab[MUTEX_ACQ]       = (long (*)())do_mutex_lock_acquire;
    jmptab[MUTEX_RELEASE]   = (long (*)())do_mutex_lock_release;
    

    // TODO: [p2-task1] (S-core) initialize system call table.
    jmptab[WRITE]    = (long (*)())screen_new_write;
    jmptab[REFLUSH]  = (long (*)())screen_reflush;
}

static void init_task_info(uint16_t tasknum, uint16_t taskinfo_sector)
{
    // TODO: [p1-task4] Init 'tasks' array via reading app-info sector
    // NOTE: You need to get some related arguments from bootblock first
    if(tasknum > TASK_MAXNUM)
    return;

    uint32_t taskinfo_bytes=sizeof(task_info_t)*tasknum;
    uint32_t taskinfo_sectors=NBYTES2SEC(taskinfo_bytes);

    bios_sd_read((unsigned)taskinfo_buf,taskinfo_sectors,taskinfo_sector);
    memcpy((uint8_t *)tasks,taskinfo_buf,taskinfo_bytes);
}

/************************************************************/
void init_pcb_stack(
    ptr_t kernel_stack, ptr_t user_stack, ptr_t entry_point, 
    pcb_t *pcb, uint64_t argc, char *argv[])
{
     /* TODO: [p2-task3] initialization of registers on kernel stack
      * HINT: sp, ra, sepc, sstatus
      * NOTE: To run the task in user mode, you should set corresponding bits
      *     of sstatus(SPP, SPIE, etc.).
      */
    regs_context_t *pt_regs =
        (regs_context_t *)(kernel_stack - sizeof(regs_context_t));
    
    for(int i=0;i<32;i++){
        pt_regs->regs[i]=0;
    }
    pt_regs->regs[2]=user_stack;
    pt_regs->regs[4]=(long)pcb;
    pt_regs->regs[10]=argc;
    pt_regs->regs[11]=(long)argv;
    pt_regs->sepc=entry_point;
    pt_regs->sbadaddr=0;
    pt_regs->scause=0;
    pt_regs->sstatus=SR_SPIE;
    pt_regs->sstatus=pt_regs->sstatus & ~SR_SPP ;



    /* TODO: [p2-task1] set sp to simulate just returning from switch_to
     * NOTE: you should prepare a stack, and push some values to
     * simulate a callee-saved context.
     */
    switchto_context_t *pt_switchto =
        (switchto_context_t *)((ptr_t)pt_regs - sizeof(switchto_context_t));
    
    pt_switchto->regs[0]=(reg_t)ret_from_exception;
    pt_switchto->regs[1]=(ptr_t)pt_regs;
    for(int i=2;i<14;i++){
        pt_switchto->regs[i]=0;
    }
    pcb->kernel_sp = (ptr_t)pt_switchto;
    pcb->user_sp = user_stack;

}

static void init_pcb(void)
{
    //get tasknum
    int mytasknum;
    for(mytasknum=0;mytasknum < TASK_MAXNUM && tasks[mytasknum].name[0]!='\0'; mytasknum++);
    int i;

    //init pcb
    for(i=0;i<NUM_MAX_TASK;i++){
        pcb[i].pid=-25;
        pcb[i].status=TASK_EXITED;
        pcb[i].cursor_x=0;
        pcb[i].cursor_y=0;
        pcb[i].wakeup_time=0;
        pcb[i].blocked_type=BLOCKED_NONE;
        pcb[i].blocked_index=-1;
        pcb[i].blocked_round=0;
        pcb[i].barrier_mask=0;
        pcb[i].cpus_allowed=0;
        pcb[i].kill_pending=0;
        pcb[i].cpu_current=0;
        pcb[i].pgdir=0;
        pcb[i].app_location=0;
        pcb[i].app_size=0;
        pcb[i].p_memsz=0;
        pcb[i].tgid=0;
        for(int j=0;j<MBOX_NUM;j++){
            pcb[i].mbox_open_count[j]=0;
        }
        pcb[i].wait_list.next=pcb[i].wait_list.prev=&pcb[i].wait_list;
    }
    
    pid0_pcb0.status=TASK_RUNNING;
    current_running=&pid0_pcb0;
    do_exec("shell",0,0);
    
}



static void init_syscall(void)
{
    // TODO: [p2-task3] initialize system call table.
    memset((void *)syscall, 0, sizeof(syscall));

    syscall[SYSCALL_SLEEP]        = (long (*)())do_sleep;
    syscall[SYSCALL_YIELD]        = (long (*)())do_scheduler;
    syscall[SYSCALL_WRITE]        = (long (*)())screen_new_write;
    syscall[SYSCALL_CURSOR]       = (long (*)())screen_move_cursor;
    syscall[SYSCALL_REFLUSH]      = (long (*)())screen_reflush;
    syscall[SYSCALL_GET_TIMEBASE] = (long (*)())get_time_base;
    syscall[SYSCALL_GET_TICK]     = (long (*)())get_ticks;
    syscall[SYSCALL_LOCK_INIT]    = (long (*)())do_mutex_lock_init;
    syscall[SYSCALL_LOCK_ACQ]     = (long (*)())do_mutex_lock_acquire;
    syscall[SYSCALL_LOCK_RELEASE] = (long (*)())do_mutex_lock_release;


    //[p3-task1]
    syscall[SYSCALL_EXEC] = (long (*)())do_exec;
    syscall[SYSCALL_EXIT] = (long (*)())do_exit;
    syscall[SYSCALL_KILL] = (long (*)())do_kill;
    syscall[SYSCALL_WAITPID] = (long (*)())do_waitpid;
    syscall[SYSCALL_GETPID] = (long (*)())do_getpid;
    syscall[SYSCALL_PS] = (long (*)())do_process_show;
    syscall[SYSCALL_READCH] = (long (*)())bios_getchar;
    syscall[SYSCALL_CLEAR] = (long (*)())screen_clear;

    //[p3-task2]
    syscall[SYSCALL_BARR_INIT] = (long (*)())do_barrier_init;
    syscall[SYSCALL_BARR_WAIT] = (long (*)())do_barrier_wait;
    syscall[SYSCALL_BARR_DESTROY] = (long (*)())do_barrier_destroy;

    syscall[SYSCALL_COND_INIT] = (long (*)())do_condition_init;
    syscall[SYSCALL_COND_WAIT] = (long (*)())do_condition_wait;
    syscall[SYSCALL_COND_SIGNAL] = (long (*)())do_condition_signal;
    syscall[SYSCALL_COND_BROADCAST] = (long (*)())do_condition_broadcast;
    syscall[SYSCALL_COND_DESTROY] = (long (*)())do_condition_destroy;

    syscall[SYSCALL_MBOX_OPEN] = (long (*)())do_mbox_open;
    syscall[SYSCALL_MBOX_CLOSE] = (long (*)())do_mbox_close;
    syscall[SYSCALL_MBOX_SEND] = (long (*)())do_mbox_send;
    syscall[SYSCALL_MBOX_RECV] = (long (*)())do_mbox_recv;
    syscall[SYSCALL_TASKSET] = (long (*)())do_taskset;
    syscall[SYSCALL_TASKSET_PID] = (long (*)())do_taskset_pid;

    syscall[SYSCALL_PTHREAD_CREATE] = (long (*)())do_pthread_create;
    syscall[SYSCALL_PTHREAD_JOIN] = (long (*)())do_pthread_join;

    syscall[SYSCALL_SHM_GET] = (long (*)())shm_page_get;
    syscall[SYSCALL_SHM_DT] = (long (*)())shm_page_dt;

    syscall[SYSCALL_NET_SEND] = (long (*)())do_net_send;
    syscall[SYSCALL_NET_RECV] = (long (*)())do_net_recv;

    syscall[SYSCALL_SCREEN_WRITE] = (long (*)())screen_new_write;
    syscall[SYSCALL_FS_MKFS]      = (long (*)())do_mkfs;
    syscall[SYSCALL_FS_STATFS]    = (long (*)())do_statfs;
    syscall[SYSCALL_FS_CD]        = (long (*)())do_cd;
    syscall[SYSCALL_FS_MKDIR]     = (long (*)())do_mkdir;
    syscall[SYSCALL_FS_RMDIR]     = (long (*)())do_rmdir;
    syscall[SYSCALL_FS_LS]        = (long (*)())do_ls;
    syscall[SYSCALL_FS_TOUCH]  = (long (*)())do_touch;
    syscall[SYSCALL_FS_CAT]    = (long (*)())do_cat;
    syscall[SYSCALL_FS_OPEN]   = (long (*)())do_open;
    syscall[SYSCALL_FS_READ]   = (long (*)())do_read;
    syscall[SYSCALL_FS_WRITE]  = (long (*)())do_write;
    syscall[SYSCALL_FS_CLOSE]  = (long (*)())do_close;
    syscall[SYSCALL_FS_LN]     = (long (*)())do_ln;
    syscall[SYSCALL_FS_RM]     = (long (*)())do_rm;
    syscall[SYSCALL_FS_LSEEK]  = (long (*)())do_lseek;
    syscall[SYSCALL_FS_SYNC]   = (long (*)())do_fs_sync;
    syscall[SYSCALL_FS_PWD]       = (long (*)())do_pwd;
    syscall[SYSCALL_FS_MV]        = (long (*)())do_mv;
    syscall[SYSCALL_FS_VM_APPLY]  = (long (*)())do_vm_apply;
}
/*
 * Once a CPU core calls this function,
 * it will stop executing!
 */
static void kernel_brake(void)
{
    disable_interrupt();
    while (1)
        __asm__ volatile("wfi");
}

static void clear_boot_mapping(){
    PTE *pgdir=(PTE *)pa2kva(PGDIR_PA);
    PTE *pmd=(PTE *)pa2kva(get_pa(pgdir[1]));
    for(uintptr_t va=0x50000000lu;va<0x51000000lu;va+=LARGE_PAGE_SIZE){
        uint64_t vpn1=(va>>LARGE_PAGE_SHIFT)&(NUM_PTE_ENTRY-1);
        pmd[vpn1]=0;
    }
    local_flush_tlb_all();
}

/************************************************************/

int main(void)
{
    //[p1-task5]
    unsigned short app_image_start_sector=*(unsigned short *)0x502001fa;

    // Init jump table provided by kernel and bios(ΦωΦ)
    init_jmptab();

    //[p1-task5]
    bios_sd_read((unsigned)taskinfo_buf,1, app_image_start_sector);
    unsigned short taskinfo_sector=*(unsigned short *)taskinfo_buf+app_image_start_sector;
    unsigned short tasknum=*(unsigned short *)(taskinfo_buf+2);

    // Init task information (〃'▽'〃)`
    init_task_info(tasknum, taskinfo_sector);

    init_locks();

    // Read Flatten Device Tree (｡•ᴗ-)_
    time_base = bios_read_fdt(TIMEBASE);
    e1000 = (volatile uint8_t *)bios_read_fdt(ETHERNET_ADDR);
    uint64_t plic_addr = bios_read_fdt(PLIC_ADDR);
    uint32_t nr_irqs = (uint32_t)bios_read_fdt(NR_IRQS);

    // IOremap
    plic_addr = (uintptr_t)ioremap((uint64_t)plic_addr, 0x4000 * NORMAL_PAGE_SIZE);
    e1000 = (uint8_t *)ioremap((uint64_t)e1000, 8 * NORMAL_PAGE_SIZE);

     // Init Process Control Blocks |•'-'•) ✧
    init_pcb();
    printk("> [INIT] PCB initialization succeeded.\n");


    // Init lock mechanism o(´^｀)o
    printk("> [INIT] Lock mechanism initialization succeeded.\n");
    
    printk("> [INIT] IOremap initialization succeeded.\n");
    
    printk("> [INIT] e1000: %lx, plic_addr: %lx, nr_irqs: %lx.\n", e1000, plic_addr, nr_irqs);

    // Read CPU frequency (｡•ᴗ-)_
    time_base = bios_read_fdt(TIMEBASE);

    // Init interrupt (^_^)
    init_exception();
    printk("> [INIT] Interrupt processing initialization succeeded.\n");

    // TODO: [p5-task4] Init plic
    plic_init(plic_addr, nr_irqs);
    printk("> [INIT] PLIC initialized successfully. addr = 0x%lx, nr_irqs=0x%x\n", plic_addr, nr_irqs);

    // Init network device
    e1000_init();
    printk("> [INIT] E1000 device initialized successfully.\n");

    // Init system call table (0_0)
    init_syscall();
    printk("> [INIT] System call initialized successfully.\n");

    // Init screen (QAQ)
    init_screen();
    printk("> [INIT] SCREEN initialization succeeded.\n");

    //[p3-task2] 
    init_barriers();
    init_conditions();
    init_mbox();
    init_fs();
    printk("> [INIT] Barrier, Condition, Mbox and FS initialization succeeded.\n");

    smp_init();

    wakeup_other_hart();
    /*
     * Just start kernel with VM and print this string
     * in the first part of task 1 of project 4.
     * NOTE: if you use SMP, then every CPU core should call
     *  `kernel_brake()` to stop executing!
     */

    while(atomic_swap(0,(ptr_t)&secondary_online) == 0);
    clear_boot_mapping();
    tlb_done=1;
    while(atomic_swap(0,(ptr_t)&secondary_tlb_done) == 0);
    
    uint64_t settime=get_ticks()+TIMER_INTERVAL;
    bios_set_timer(settime);
    enable_interrupt();
    

    // Infinite while loop, where CPU stays in a low-power state (QAQQQQQQQQQQQ)
    while (1)
    {
        // If you do non-preemptive scheduling, it's used to surrender control
        

        // If you do preemptive scheduling, they're used to enable CSR_SIE and wfi
        enable_preempt();
        asm volatile("wfi");
    }

    return 0;
}
int secondary_main(void){
    secondary_online=1;
    while(atomic_swap(0,(ptr_t)&tlb_done) == 0);
    local_flush_tlb_all();
    secondary_tlb_done=1;

    
    pid0_pcb1.status=TASK_RUNNING;
    current_running=&pid0_pcb1;
    setup_exception();
    uint64_t settime=get_ticks()+TIMER_INTERVAL;
    bios_set_timer(settime);
    enable_interrupt();


    while (1)
    {
        enable_preempt();
        asm volatile("wfi");
    }



}