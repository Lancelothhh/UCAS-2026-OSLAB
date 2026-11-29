#include <os/ioremap.h>
#include <os/mm.h>
#include <pgtable.h>
#include <type.h>

// maybe you can map it to IO_ADDR_START ?
static uintptr_t io_base = IO_ADDR_START;

void *ioremap(unsigned long phys_addr, unsigned long size)
{
    // TODO: [p5-task1] map one specific physical region to virtual address
    uint64_t offset=phys_addr & (NORMAL_PAGE_SIZE - 1);
    uint64_t pa_start=ROUNDDOWN(phys_addr, NORMAL_PAGE_SIZE);  
    uint64_t total_size=ROUND(size+offset, NORMAL_PAGE_SIZE);
    uint64_t va_start=io_base;
    io_base+=total_size;
    PTE *entry2=(PTE *)PGDIR_VA;
    for(uint64_t va=va_start;va<va_start+total_size;va+=NORMAL_PAGE_SIZE){
        uint64_t vpn2=(va>>(NORMAL_PAGE_SHIFT+PPN_BITS*2))&(NUM_PTE_ENTRY-1);
        uint64_t vpn1=(va>>(NORMAL_PAGE_SHIFT+PPN_BITS))&(NUM_PTE_ENTRY-1);
        uint64_t vpn0=(va>>NORMAL_PAGE_SHIFT)&(NUM_PTE_ENTRY-1);
        uintptr_t new_entry1=0;
        uintptr_t new_entry0=0;

        if(entry2[vpn2]==0){
        new_entry1=allocPage(1);
        if(new_entry1==0){
            return 0;
        }
        clear_pgdir(new_entry1);
        set_pfn(&entry2[vpn2],kva2pa(new_entry1)>>NORMAL_PAGE_SHIFT);
        set_attribute(&entry2[vpn2],_PAGE_PRESENT);
        }

        PTE *entry1=(PTE *)pa2kva(get_pa(entry2[vpn2]));

        if(entry1[vpn1]==0){
            new_entry0=allocPage(1);
            if(new_entry0==0){
                if(new_entry1!=0){
                    entry2[vpn2]=0;
                    freePage(new_entry1);
                }
                return 0;
            }
            clear_pgdir(new_entry0);
            set_pfn(&entry1[vpn1],kva2pa(new_entry0)>>NORMAL_PAGE_SHIFT);
            set_attribute(&entry1[vpn1],_PAGE_PRESENT);
        }

        PTE *entry0=(PTE *)pa2kva(get_pa(entry1[vpn1]));

        if(entry0[vpn0]==0){
            set_pfn(&entry0[vpn0],pa_start>>NORMAL_PAGE_SHIFT);
            set_attribute(&entry0[vpn0],_PAGE_PRESENT|_PAGE_READ|_PAGE_WRITE|_PAGE_ACCESSED|_PAGE_DIRTY);
        }
        pa_start+=NORMAL_PAGE_SIZE;
    }

    local_flush_tlb_all();

    return (void *)(va_start+offset);
}

void iounmap(void *io_addr)
{
    // TODO: [p5-task1] a very naive iounmap() is OK
    // maybe no one would call this function?
}
