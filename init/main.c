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
#include <os/time.h>
#include <sys/syscall.h>
#include <screen.h>
#include <printk.h>
#include <assert.h>
#include <type.h>
#include <csr.h>

extern void ret_from_exception();

// Task info array
task_info_t tasks[TASK_MAXNUM];
static uint8_t taskinfo_buf[NBYTES2SEC(sizeof(task_info_t)*TASK_MAXNUM)*SECTOR_SIZE];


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
static void init_pcb_stack(
    ptr_t kernel_stack, ptr_t user_stack, ptr_t entry_point,
    pcb_t *pcb)
{
     /* TODO: [p2-task3] initialization of registers on kernel stack
      * HINT: sp, ra, sepc, sstatus
      * NOTE: To run the task in user mode, you should set corresponding bits
      *     of sstatus(SPP, SPIE, etc.).
      */
    regs_context_t *pt_regs =
        (regs_context_t *)(kernel_stack - sizeof(regs_context_t));


    /* TODO: [p2-task1] set sp to simulate just returning from switch_to
     * NOTE: you should prepare a stack, and push some values to
     * simulate a callee-saved context.
     */
    switchto_context_t *pt_switchto =
        (switchto_context_t *)((ptr_t)pt_regs - sizeof(switchto_context_t));

}

static void init_pcb(void)
{
    /* TODO: [p2-task1] load needed tasks and init their corresponding PCB */


    /* TODO: [p2-task1] remember to initialize 'current_running' */

}

static void init_syscall(void)
{
    // TODO: [p2-task3] initialize system call table.
}
/************************************************************/

int main(void)
{
<<<<<<< HEAD
    //[p1-task4]
    // uint16_t tasknum=*(volatile uint16_t *)0x502001fa;
    // uint16_t taskinfo_sector=*(volatile uint16_t *)0x502001f8;

    //[p1-task5]
    unsigned short app_image_start_sector=*(unsigned short *)0x502001fa;

    // Check whether .bss section is set to zero
    int check = bss_check();

=======
>>>>>>> upstream/Project2
    // Init jump table provided by kernel and bios(ΦωΦ)
    init_jmptab();

    //[p1-task5]
    bios_sd_read((unsigned)taskinfo_buf,1, app_image_start_sector);
    unsigned short taskinfo_sector=*(unsigned short *)taskinfo_buf+app_image_start_sector;
    unsigned short tasknum=*(unsigned short *)(taskinfo_buf+2);

    // Init task information (〃'▽'〃)`
    init_task_info(tasknum, taskinfo_sector);

<<<<<<< HEAD
    // Output 'Hello OS!', bss check result and OS version
    char output_str[] = "bss check: _ version: _\r\n";
    char output_val[2] = {0};
    int i, output_val_pos = 0;
=======
    // Init Process Control Blocks |•'-'•) ✧
    init_pcb();
    printk("> [INIT] PCB initialization succeeded.\n");
>>>>>>> upstream/Project2

    // Read CPU frequency (｡•ᴗ-)_
    time_base = bios_read_fdt(TIMEBASE);

    // Init lock mechanism o(´^｀)o
    init_locks();
    printk("> [INIT] Lock mechanism initialization succeeded.\n");

    // Init interrupt (^_^)
    init_exception();
    printk("> [INIT] Interrupt processing initialization succeeded.\n");

    // Init system call table (0_0)
    init_syscall();
    printk("> [INIT] System call initialized successfully.\n");

    // Init screen (QAQ)
    init_screen();
    printk("> [INIT] SCREEN initialization succeeded.\n");

    // TODO: [p2-task4] Setup timer interrupt and enable all interrupt globally
    // NOTE: The function of sstatus.sie is different from sie's
    

<<<<<<< HEAD
    bios_putstr("Hello OS!\r\n");
    bios_putstr(buf);
    

    //[p1-task2]
    // char *mystr1 = "Please input a character: ";
    // char *mystr2 = "\n\r";
    // bios_putstr(mystr1);
    // while(1){
    //     int ch;
    //     if((ch=bios_getchar())!=-1){
    //         bios_putchar(ch);
    //         bios_putstr(mystr2);
    //     }
    // }
=======
>>>>>>> upstream/Project2

    // TODO: Load tasks by either task id [p1-task3] or task name [p1-task4],
    //   and then execute them.

    //[p1-task3]
    // while(1){
    //     char *mystr1="Please input taskid: ";
    // char *mystr2="Taskid is invalid, please input again: ";
    
    // int taskid=0;
    // int ch=0;
    // int has_digit=0;
    // int line_invalid=0;
    

    // bios_putstr(mystr1);
    
    // while(1){
    //     if((ch=bios_getchar())==-1)
    //         continue;

    //     if(ch>='0' && ch<='9'){
    //         bios_putchar(ch);
    //         if(!line_invalid){
    //             taskid=taskid*10+(ch-'0');
    //             has_digit=1;
    //         }
    //         continue;
    //     }

    //     if(ch=='\n'||ch=='\r'){
    //         bios_putstr("\r\n");
    //         if((taskid>=0)&&(taskid<tasknum)&&has_digit&&!line_invalid){
    //             break;
    //         }
    //         bios_putstr(mystr2);
    //         taskid = 0;
    //         has_digit = 0;
    //         line_invalid = 0;

    //         continue;
    //     }
    //     bios_putchar(ch);
    //     line_invalid=1;
    // }
    // uint64_t app_loc=load_task_img(taskid);
    // void (*app_entry)(void)=(void (*)(void))app_loc;
    // app_entry();
    // }


    //[p1-task4]
    char *mystr1="Please input taskname: ";
    char *mystr2="Taskname is invalid, please input again: ";
        

    while(1){
        
        int ch=0;
        int len=0;
        char taskname[32]={0};
        bios_putstr(mystr1);
        
        while(1){
            if((ch=bios_getchar())==-1){
                continue;
            }else if(ch=='\n'||ch=='\r'){
                bios_putstr("\r\n");
                if(len==0){
                    bios_putstr(mystr2);
                    continue;
                }
                taskname[len]='\0';
                break;
            }else{
                taskname[len]=(char)ch;
                len++;
                bios_putchar(ch);
                if(len>=32){
                    bios_putstr("\r\nTaskname is too long, please input again: ");
                    memset(taskname,0,sizeof(taskname));
                    len=0;
                }
            }
            
        }
        uint64_t app_loc=load_task_img(taskname,tasknum);
        if(app_loc==0){
            bios_putstr(mystr2);
            continue;
        }
        void (*app_entry)(void)=(void (*)(void))app_loc;
        app_entry();
    }
    

    // Infinite while loop, where CPU stays in a low-power state (QAQQQQQQQQQQQ)
    while (1)
    {
        // If you do non-preemptive scheduling, it's used to surrender control
        do_scheduler();

        // If you do preemptive scheduling, they're used to enable CSR_SIE and wfi
        // enable_preempt();
        // asm volatile("wfi");
    }

    return 0;
}
