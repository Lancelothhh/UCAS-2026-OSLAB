#include <os/mm.h>
#include <csr.h>

// NOTE: A/C-core
uint8_t free_page_sign[FREE_PAGE_NUM]; // 0: free, 1: used

//return va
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

//use va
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
//use va
void share_pgtable(uintptr_t dest_pgdir, uintptr_t src_pgdir)
{
    // TODO [P4-task1] share_pgtable:
    PTE *src=(PTE *)src_pgdir;
    PTE *dest=(PTE *)dest_pgdir;
    for(int i=NUM_PTE_ENTRY/2;i<NUM_PTE_ENTRY;i++){
        dest[i]=src[i];
    }

}

/* allocate physical page for `va`, mapping it into `pgdir`,
   return the kernel virtual address for the page
   */
  //use va,return va
uintptr_t alloc_page_helper(uintptr_t va, uintptr_t pgdir)
{
    // TODO [P4-task1] alloc_page_helper:
    PTE *entry2=(PTE *)pgdir;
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
        uintptr_t page=allocPage(1);
        if(page==0){
            if(new_entry0!=0){
                entry1[vpn1]=0;
                freePage(new_entry0);
            }
            if(new_entry1!=0){
                entry2[vpn2]=0;
                freePage(new_entry1);
            }
            return 0;
        }
        clear_pgdir(page);
        set_pfn(&entry0[vpn0],kva2pa(page)>>NORMAL_PAGE_SHIFT);
        set_attribute(&entry0[vpn0],_PAGE_PRESENT|_PAGE_READ|_PAGE_WRITE|_PAGE_EXEC|_PAGE_USER|_PAGE_ACCESSED|_PAGE_DIRTY);
    }

    return pa2kva(get_pa(entry0[vpn0]));

}

uintptr_t create_user_pgtable(uintptr_t pgdir_kernel){
    
    uintptr_t pgdir=allocPage(1);
    if(pgdir==0){
        return 0;
    }
    clear_pgdir(pgdir);
    share_pgtable(pgdir,(uintptr_t)pgdir_kernel);
    return pgdir;
}

void delete_user_pgtable(uintptr_t pgdir){
    if(pgdir==0){
        return;
    }
    PTE *entry2=(PTE *)pgdir;
    for(int i=0;i<NUM_PTE_ENTRY/2;i++){
        if(entry2[i]!=0){
            PTE *entry1=(PTE *)pa2kva(get_pa(entry2[i]));
            for(int j=0;j<NUM_PTE_ENTRY;j++){
                if(entry1[j]!=0){
                    PTE *entry0=(PTE *)pa2kva(get_pa(entry1[j]));
                    for(int k=0;k<NUM_PTE_ENTRY;k++){
                        if(entry0[k]!=0){
                            freePage(pa2kva(get_pa(entry0[k])));
                        }
                    }
                    freePage(pa2kva(get_pa(entry1[j])));
                }
            }
            freePage(pa2kva(get_pa(entry2[i])));
        }
    }
    freePage(pgdir);
}

int copy_from_user(void *kernel_dst,const void *user_src,uint32_t len){
    uint64_t old_sstatus;
    uint64_t sum_mask=SR_SUM;
    uint8_t *dst=(uint8_t *)kernel_dst;
    const uint8_t *src=(const uint8_t *)user_src;

    asm volatile("csrrs %0, sstatus, %1"
                 :"=r"(old_sstatus)
                 :"r"(sum_mask)
                 :"memory");

    for(uint32_t i=0;i<len;i++){
        dst[i]=src[i];
    }

    if((old_sstatus&SR_SUM)==0){
        asm volatile("csrc sstatus, %0"
                     :
                     :"r"(sum_mask)
                     :"memory");
    }

    return 0;
}

int copy_user_string(char *dst,const char *src,uint32_t maxlen){
    for(uint32_t i=0;i<maxlen;i++){
        copy_from_user(&dst[i],src+i,1);
        if(dst[i]=='\0'){
            return 0;
        }
    }
    return -1;
}




uintptr_t shm_page_get(int key)
{
    // TODO [P4-task4] shm_page_get:
}

void shm_page_dt(uintptr_t addr)
{
    // TODO [P4-task4] shm_page_dt:
}