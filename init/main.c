#include <common.h>
#include <asm.h>
#include <os/kernel.h>
#include <os/task.h>
#include <os/string.h>
#include <os/loader.h>
#include <type.h>

#define VERSION_BUF 50

int version = 2; // version must between 0 and 9
char buf[VERSION_BUF];

// Task info array
task_info_t tasks[TASK_MAXNUM];

static int bss_check(void)
{
    for (int i = 0; i < VERSION_BUF; ++i)
    {
        if (buf[i] != 0)
        {
            return 0;
        }
    }
    return 1;
}

static void init_jmptab(void)
{
    volatile long (*(*jmptab))() = (volatile long (*(*))())KERNEL_JMPTAB_BASE;

    jmptab[CONSOLE_PUTSTR]  = (long (*)())port_write;
    jmptab[CONSOLE_PUTCHAR] = (long (*)())port_write_ch;
    jmptab[CONSOLE_GETCHAR] = (long (*)())port_read_ch;
    jmptab[SD_READ]         = (long (*)())sd_read;
}

static void init_task_info(void)
{
    // TODO: [p1-task4] Init 'tasks' array via reading app-info sector
    // NOTE: You need to get some related arguments from bootblock first
}

/************************************************************/
/* Do not touch this comment. Reserved for future projects. */
/************************************************************/

int main(void)
{
    // Check whether .bss section is set to zero
    int check = bss_check();

    // Init jump table provided by kernel and bios(ΦωΦ)
    init_jmptab();

    // Init task information (〃'▽'〃)
    init_task_info();

    // Output 'Hello OS!', bss check result and OS version
    char output_str[] = "bss check: _ version: _\r\n";
    char output_val[2] = {0};
    int i, output_val_pos = 0;

    output_val[0] = check ? 't' : 'f';
    output_val[1] = version + '0';
    for (i = 0; i < sizeof(output_str); ++i)
    {
        buf[i] = output_str[i];
        if (buf[i] == '_')
        {
            buf[i] = output_val[output_val_pos++];
        }
    }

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

    // TODO: Load tasks by either task id [p1-task3] or task name [p1-task4],
    //   and then execute them.

    //[p1-task3]
    while(1){
        char *mystr1="Please input taskid: ";
    char *mystr2="Taskid is invalid, please input again: ";
    
    int taskid=0;
    int ch=0;
    int has_digit=0;
    int line_invalid=0;
    uint16_t tasknum=*(volatile uint16_t *)0x502001fa;

    bios_putstr(mystr1);
    
    while(1){
        if((ch=bios_getchar())==-1)
            continue;

        if(ch>='0' && ch<='9'){
            bios_putchar(ch);
            if(!line_invalid){
                taskid=taskid*10+(ch-'0');
                has_digit=1;
            }
            continue;
        }

        if(ch=='\n'||ch=='\r'){
            bios_putstr("\r\n");
            if((taskid>=0)&&(taskid<tasknum)&&has_digit&&!line_invalid){
                break;
            }
            bios_putstr(mystr2);
            taskid = 0;
            has_digit = 0;
            line_invalid = 0;

            continue;
        }
        bios_putchar(ch);
        line_invalid=1;
    }
    uint64_t app_loc=load_task_img(taskid);
    void (*app_entry)(void)=(void (*)(void))app_loc;
    app_entry();
    }
    

    // Infinite while loop, where CPU stays in a low-power state (QAQQQQQQQQQQQ)
    while (1)
    {
        asm volatile("wfi");
    }

    return 0;
}
