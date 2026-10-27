#include <sys/syscall.h>
#include <os/irq.h>
#include <os/smp.h>

long (*syscall[NUM_SYSCALLS])();

void handle_syscall(regs_context_t *regs, uint64_t interrupt, uint64_t cause)
{
    /* TODO: [p2-task3] handle syscall exception */
    /**
     * HINT: call syscall function like syscall[fn](arg0, arg1, arg2),
     * and pay attention to the return value and sepc
     */

    lock_kernel();
    if(current_running->kill_pending==1){
        current_running->kill_pending=0;
        unlock_kernel();
        do_exit();
        return;
    }
    unlock_kernel();
    uint64_t fn=regs->regs[17];
    if(fn<NUM_SYSCALLS && syscall[fn]!=NULL){
        long ret=(*syscall[fn])(regs->regs[10],regs->regs[11],regs->regs[12],regs->regs[13]);
        regs->regs[10]=ret;
        regs->sepc+=4;
    }else{
        handle_other(regs,interrupt,cause);
    }
}
