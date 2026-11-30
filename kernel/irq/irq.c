#include <os/irq.h>
#include <os/time.h>
#include <csr.h>
#include <os/sched.h>
#include <os/string.h>
#include <os/kernel.h>
#include <os/loader.h>
#include <os/mm.h>
#include <os/net.h>
#include <os/smp.h>
#include <printk.h>
#include <plic.h>
#include <assert.h>
#include <screen.h>

handler_t irq_table[IRQC_COUNT];
handler_t exc_table[EXCC_COUNT];
static spin_lock_t page_fault_lock = {UNLOCKED};

static int page_is_present(uintptr_t page_va, uintptr_t pgdir){
    uintptr_t *pgdir_va=(uintptr_t *)pa2kva(kva2pa(pgdir));
    uint64_t vpn2=(page_va>>30)&(NUM_PTE_ENTRY-1);
    uint64_t vpn1=(page_va>>21)&(NUM_PTE_ENTRY-1);
    uint64_t vpn0=(page_va>>12)&(NUM_PTE_ENTRY-1);
    if((pgdir_va[vpn2]&_PAGE_PRESENT)==0){
        return 0;
    }
    uintptr_t *pmd_va=(uintptr_t *)pa2kva(get_pa(pgdir_va[vpn2]));
    if((pmd_va[vpn1]&_PAGE_PRESENT)==0){
        return 0;
    }
    uintptr_t *pte_va=(uintptr_t *)pa2kva(get_pa(pmd_va[vpn1]));
    if((pte_va[vpn0]&_PAGE_PRESENT)==0){
        return 0;
    }
    return 1;
}

void interrupt_helper(regs_context_t *regs, uint64_t stval, uint64_t scause)
{
    // TODO: [p2-task3] & [p2-task4] interrupt handler.
    // call corresponding handler by the value of `scause`
    uint64_t isinterrupt=scause>>63;
    if(isinterrupt){
        uint64_t cause = scause & 0x7FFFFFFFFFFFFFFF;
        if(cause<IRQC_COUNT){
            handler_t handler=irq_table[cause];
            if(handler!=NULL){
                handler(regs,stval,scause);
            }
        }else{
                handle_other(regs,stval,scause);
            }
    }else{
        uint64_t cause = scause;
        if(cause<EXCC_COUNT){
            handler_t handler=exc_table[cause];
            if(handler!=NULL){
                handler(regs,stval,scause);
            }
        }else{
            handle_other(regs,stval,scause);
        }
    }
}

void handle_irq_timer(regs_context_t *regs, uint64_t stval, uint64_t scause)
{
    // TODO: [p2-task4] clock interrupt handler.
    // Note: use bios_set_timer to reset the timer and remember to reschedule
    uint64_t settime=get_ticks()+TIMER_INTERVAL;
    bios_set_timer(settime);
    do_scheduler();
}

void handle_irq_ext(regs_context_t *regs, uint64_t stval, uint64_t scause)
{
    // TODO: [p5-task4] external interrupt handler.
    // Note: plic_claim and plic_complete will be helpful ...
    uint32_t irq_id=plic_claim();
    if(irq_id==0){
        return;
    }
    if(irq_id==PLIC_E1000_PYNQ_IRQ || irq_id==PLIC_E1000_QEMU_IRQ){
        net_handle_irq();
    }
    plic_complete(irq_id);
}

void init_exception()
{
    /* TODO: [p2-task3] initialize exc_table */
    /* NOTE: handle_syscall, handle_other, etc.*/
    for(int i=0;i<EXCC_COUNT;i++){
        exc_table[i]=handle_other;
    }
    exc_table[EXCC_SYSCALL]=handle_syscall;
    for(int i=0;i<IRQC_COUNT;i++){
        irq_table[i]=handle_other;
    }
    
    /* TODO: [p2-task4] initialize irq_table */
    /* NOTE: handle_int, handle_other, etc.*/
    irq_table[IRQC_S_TIMER]=handle_irq_timer;
    irq_table[IRQC_S_SOFT]=handle_software_interrupt;
    irq_table[IRQC_S_EXT]=handle_irq_ext;
    exc_table[EXCC_INST_PAGE_FAULT]=handle_page_fault;
    exc_table[EXCC_LOAD_PAGE_FAULT]=handle_page_fault;
    exc_table[EXCC_STORE_PAGE_FAULT]=handle_page_fault;
    

    /* TODO: [p2-task3] set up the entrypoint of exceptions */
    setup_exception();
}

void handle_software_interrupt(regs_context_t *regs, uint64_t stval, uint64_t scause){
    lock_kernel();
    unsigned long mask=SIP_SSIP;
    asm volatile("csrc sip, %0"::"r"(mask):"memory");
    if(current_running->kill_pending==1){
        current_running->kill_pending=0;
        unlock_kernel();
        do_exit();
    }
    unlock_kernel();
}

void handle_page_fault(regs_context_t *regs,uint64_t stval,uint64_t scause){
    uintptr_t page_va=ROUNDDOWN(stval,PAGE_SIZE);
    if(page_va<0x10000||page_va>=0x4000000000){
        do_exit();
    }

    spin_lock_acquire(&page_fault_lock);
    if(page_is_present(page_va,current_running->pgdir)){
        local_flush_tlb_page(page_va);
        local_flush_icache_all();
        spin_lock_release(&page_fault_lock);
        return;
    }

    uintptr_t new_page=swap_in_page(page_va,current_running->pgdir);
    if(new_page==0){
        spin_lock_release(&page_fault_lock);
        do_exit();
    }
    if(new_page==-1){
        new_page=alloc_page_helper(page_va,current_running->pgdir);
        if(new_page==0){
            spin_lock_release(&page_fault_lock);
            do_exit();
        }
        if(page_va<0x10000+current_running->p_memsz){
            if(!load_task_page(current_running->app_location,
                current_running->app_size,current_running->p_memsz,page_va,new_page)){
                    spin_lock_release(&page_fault_lock);
                    do_exit();
            }
        }
    }

    local_flush_tlb_page(page_va);
    local_flush_icache_all();
    spin_lock_release(&page_fault_lock);
}

void handle_other(regs_context_t *regs, uint64_t stval, uint64_t scause)
{
    char* reg_name[] = {
        "zero "," ra  "," sp  "," gp  "," tp  ",
        " t0  "," t1  "," t2  ","s0/fp"," s1  ",
        " a0  "," a1  "," a2  "," a3  "," a4  ",
        " a5  "," a6  "," a7  "," s2  "," s3  ",
        " s4  "," s5  "," s6  "," s7  "," s8  ",
        " s9  "," s10 "," s11 "," t3  "," t4  ",
        " t5  "," t6  "
    };
    for (int i = 0; i < 32; i += 3) {
        for (int j = 0; j < 3 && i + j < 32; ++j) {
            printk("%s : %016lx ",reg_name[i+j], regs->regs[i+j]);
        }
        printk("\n\r");
    }
    printk("sstatus: 0x%lx sbadaddr: 0x%lx scause: %lu\n\r",
           regs->sstatus, regs->sbadaddr, regs->scause);
    printk("sepc: 0x%lx\n\r", regs->sepc);
    printk("tval: 0x%lx cause: 0x%lx\n", stval, scause);
    assert(0);
}
