#include <os/mm.h>

// NOTE: A/C-core
uint8_t free_page_sign[FREE_PAGE_NUM]; // 0: free, 1: used

ptr_t allocPage(int numPage)
{
    // align PAGE_SIZE
    if(numPage<=0||numPage>FREE_PAGE_NUM){
        return 0;
    }
    int count=0;
    int start=0;
    for(int i=0;i<FREE_PAGE_NUM;i++){
        if(free_page_sign[i]==0){
            if(count==0){
                start=i;
            }
            count++;
            if(count==numPage){
                for(int idx=start;idx<=i;idx++){
                    free_page_sign[idx]=1;
                }
                return FREEMEM_KERNEL+start*PAGE_SIZE;
            }
        }else{
            count=0;
        }
    }
    return 0;
}


// NOTE: Only need for S-core to alloc 2MB large page
#ifdef S_CORE
static ptr_t largePageMemCurr = LARGE_PAGE_FREEMEM;
ptr_t allocLargePage(int numPage)
{
    // align LARGE_PAGE_SIZE
    ptr_t ret = ROUND(largePageMemCurr, LARGE_PAGE_SIZE);
    largePageMemCurr = ret + numPage * LARGE_PAGE_SIZE;
    return ret;    
}
#endif

void freePage(ptr_t baseAddr)
{
    // TODO [P4-task1] (design you 'freePage' here if you need):
    if(baseAddr<FREEMEM_KERNEL||baseAddr>=KERNEL_MEM_TOP){
        return;
    }
    if((baseAddr-FREEMEM_KERNEL)%PAGE_SIZE!=0){
        return;
    }
    int start=(baseAddr-FREEMEM_KERNEL)/PAGE_SIZE;
    if(free_page_sign[start]==1){
        free_page_sign[start]=0;
    }
    return;
}

void *kmalloc(size_t size)
{
    // TODO [P4-task1] (design you 'kmalloc' here if you need):
}


/* this is used for mapping kernel virtual address into user page table */
void share_pgtable(uintptr_t dest_pgdir, uintptr_t src_pgdir)
{
    // TODO [P4-task1] share_pgtable:
}

/* allocate physical page for `va`, mapping it into `pgdir`,
   return the kernel virtual address for the page
   */
uintptr_t alloc_page_helper(uintptr_t va, uintptr_t pgdir)
{
    // TODO [P4-task1] alloc_page_helper:
    PTE* entry2=(PTE *)pgdir;
    uint64_t vpn2=(va >> (NORMAL_PAGE_SHIFT + PPN_BITS*2)) & (NUM_PTE_ENTRY - 1);
    if(entry2[vpn2]==0){
        uint64_t padr=allocPage(1);
        if(padr==0){
            return 0;
        }
        set_pfn(&entry2[vpn2],kva2pa(padr)>>NORMAL_PAGE_SHIFT);
        set_attribute(&entry2[vpn2],_PAGE_PRESENT);
        clear_pgdir(padr);
    }

    PTE* entry1=(PTE *)pa2kva(get_pa(entry2[vpn2]));
    uint64_t vpn1=(va >> (NORMAL_PAGE_SHIFT + PPN_BITS)) & (NUM_PTE_ENTRY - 1);
    if(entry1[vpn1]==0){
        uint64_t padr=allocPage(1);
        if(padr==0){
            return 0;
        }
        set_pfn(&entry1[vpn1],kva2pa(padr)>>NORMAL_PAGE_SHIFT);
        set_attribute(&entry1[vpn1],_PAGE_PRESENT);
        clear_pgdir(padr);
    }

    PTE* entry0=(PTE *)pa2kva(get_pa(entry1[vpn1]));
    uint64_t vpn0=(va >> NORMAL_PAGE_SHIFT) & (NUM_PTE_ENTRY - 1);
    if(entry0[vpn0]==0){
        uint64_t padr=allocPage(1);
        if(padr==0){
            return 0;
        }
        set_pfn(&entry0[vpn0],kva2pa(padr)>>NORMAL_PAGE_SHIFT);
        set_attribute(&entry0[vpn0],_PAGE_PRESENT|_PAGE_READ|_PAGE_WRITE|_PAGE_EXEC|_PAGE_USER|_PAGE_ACCESSED|_PAGE_DIRTY);
        clear_pgdir(padr);
    }
    uint64_t pa=get_pa(entry0[vpn0]);
    return pa2kva(pa);

}

uintptr_t shm_page_get(int key)
{
    // TODO [P4-task4] shm_page_get:
}

void shm_page_dt(uintptr_t addr)
{
    // TODO [P4-task4] shm_page_dt:
}