#include <os/mm.h>
#include <os/kernel.h>
#include <os/lock.h>
#include <csr.h>
#include <os/sched.h>

// NOTE: A/C-core
uint8_t free_page_sign[FREE_PAGE_NUM]; // 0: free, 1: used
user_page_record_t user_page_record[PAGE_MAX_NUM];
int clock=0;

static spin_lock_t page_pool_lock={UNLOCKED};
static spin_lock_t mm_state_lock={UNLOCKED};

static int swap_out_locked(int victim);
static int clock_select_victim(void);


static uint8_t swap_slot_used[SWAP_SLOT_NUM/8];
static uint16_t swap_start_sector;

shm_page_record_t shm_page_record[SHM_MAX_PAGES];
shm_map_record_t shm_map_record[SHM_MAX_MAPS];

static int shm_try_map_page(uintptr_t va, uintptr_t pgdir, uintptr_t page_kva){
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
    new_entry1=pa2kva(get_pa(entry2[vpn2]));
    if(((PTE *)new_entry1)[vpn1]==0){
        new_entry0=allocPage(1);
        if(new_entry0==0){
            return 0;
        }
        clear_pgdir(new_entry0);
        set_pfn(&((PTE *)new_entry1)[vpn1],kva2pa(new_entry0)>>NORMAL_PAGE_SHIFT);
        set_attribute(&((PTE *)new_entry1)[vpn1],_PAGE_PRESENT);
    }
    new_entry0=pa2kva(get_pa(((PTE *)new_entry1)[vpn1]));
    if(((PTE *)new_entry0)[vpn0]==0){
        set_pfn(&((PTE *)new_entry0)[vpn0],kva2pa(page_kva)>>NORMAL_PAGE_SHIFT);
        set_attribute(&((PTE *)new_entry0)[vpn0],_PAGE_PRESENT|_PAGE_READ|_PAGE_WRITE|_PAGE_EXEC|_PAGE_USER|_PAGE_ACCESSED|_PAGE_DIRTY);
        local_flush_tlb_page(va);
    }else{
        return 0;
    }
    return 1;
}

//return va
static ptr_t allocPage_unlocked(int numPage)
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

ptr_t allocPage(int numPage)
{
    spin_lock_acquire(&page_pool_lock);
    ptr_t page=allocPage_unlocked(numPage);
    spin_lock_release(&page_pool_lock);
    return page;
}

static void release_page(ptr_t baseAddr)
{
    spin_lock_acquire(&page_pool_lock);
    if(baseAddr>=FREEMEM_KERNEL&&baseAddr<KERNEL_MEM_TOP&&
       (baseAddr-FREEMEM_KERNEL)%PAGE_SIZE==0){
        int index=(baseAddr-FREEMEM_KERNEL)/PAGE_SIZE;
        free_page_sign[index]=0;
    }
    spin_lock_release(&page_pool_lock);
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
    spin_lock_acquire(&mm_state_lock);
    // TODO [P4-task1] (design you 'freePage' here if you need):
    if(baseAddr<FREEMEM_KERNEL||baseAddr>=KERNEL_MEM_TOP){
        spin_lock_release(&mm_state_lock);
        return;
    }
    if((baseAddr-FREEMEM_KERNEL)%PAGE_SIZE!=0){
        spin_lock_release(&mm_state_lock);
        return;
    }
    int start=(baseAddr-FREEMEM_KERNEL)/PAGE_SIZE;
    if(free_page_sign[start]==1){
        release_page(baseAddr);
    }
    for(int i=0;i<PAGE_MAX_NUM;i++){
        if(user_page_record[i].valid==1&&user_page_record[i].page_pa==kva2pa(baseAddr)){
            user_page_record[i].valid=0;
            break;
        }
    }
    spin_lock_release(&mm_state_lock);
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
static uintptr_t alloc_page_helper_locked(uintptr_t va, uintptr_t pgdir)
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
                release_page(new_entry1);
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
                release_page(new_entry0);
            }
            if(new_entry1!=0){
                entry2[vpn2]=0;
                release_page(new_entry1);
            }
            return 0;
        }
        clear_pgdir(page);
        set_pfn(&entry0[vpn0],kva2pa(page)>>NORMAL_PAGE_SHIFT);
        set_attribute(&entry0[vpn0],_PAGE_PRESENT|_PAGE_READ|_PAGE_WRITE|_PAGE_EXEC|_PAGE_USER|_PAGE_ACCESSED|_PAGE_DIRTY);
        int p;
        for(p=0;p<PAGE_MAX_NUM;p++){
            if(user_page_record[p].valid==0){
                user_page_record[p].pgdir=pgdir;
                user_page_record[p].page_pa=kva2pa(page);
                user_page_record[p].user_va=va;
                user_page_record[p].valid=1;
                break;
            }
        }
        if(p==PAGE_MAX_NUM){
            int victim=clock_select_victim();
            if(victim<0||swap_out_locked(victim)!=0){
                entry0[vpn0]=0;
                release_page(page);
                return 0;
            }
            user_page_record[victim].pgdir=pgdir;
            user_page_record[victim].page_pa=kva2pa(page);
            user_page_record[victim].user_va=va;
            user_page_record[victim].valid=1;
        }
    }

    return pa2kva(get_pa(entry0[vpn0]));

}


uintptr_t alloc_page_helper(uintptr_t va,uintptr_t pgdir)
{
    spin_lock_acquire(&mm_state_lock);
    uintptr_t result=alloc_page_helper_locked(va,pgdir);
    spin_lock_release(&mm_state_lock);
    return result;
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

    spin_lock_acquire(&mm_state_lock);
    for(int l=0;l<SHM_MAX_MAPS;l++){
        if(shm_map_record[l].valid==1 && shm_map_record[l].pgdir==pgdir){
            uintptr_t va=shm_map_record[l].va;
            int shm_idx=shm_map_record[l].shm_idx;
            uintptr_t page_kva=shm_page_record[shm_idx].page_va;
            PTE *entry2=(PTE *)pgdir;
            uint64_t vpn2=(va>>30)&(NUM_PTE_ENTRY-1);
            uint64_t vpn1=(va>>21)&(NUM_PTE_ENTRY-1);
            uint64_t vpn0=(va>>12)&(NUM_PTE_ENTRY-1);

            if((entry2[vpn2]&_PAGE_PRESENT)!=0){
                PTE *entry1=(PTE *)pa2kva(get_pa(entry2[vpn2]));
                if((entry1[vpn1]&_PAGE_PRESENT)!=0){
                    PTE *entry0=(PTE *)pa2kva(get_pa(entry1[vpn1]));
                    if((entry0[vpn0]&_PAGE_PRESENT)!=0){
                        entry0[vpn0]=0;
                        local_flush_tlb_page(va);
                    }
                }
            }

            shm_map_record[l].valid=0;
            shm_map_record[l].pgdir=0;
            shm_map_record[l].va=0;
            shm_map_record[l].shm_idx=-1;

            shm_page_record[shm_idx].ref_count--;
            if(shm_page_record[shm_idx].ref_count==0){
                shm_page_record[shm_idx].valid=0;
                release_page(page_kva);
            }
        }
    }
    spin_lock_release(&mm_state_lock);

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

__attribute__((optimize("O2")))
int copy_from_user(void *kernel_dst,const void *user_src,uint32_t len){
    if(len>0){
        uintptr_t uaddr=(uintptr_t)user_src;
        if(uaddr==0 || uaddr+len<uaddr){
            return -1;
        }
        if(current_running!=NULL && current_running->pid!=0 &&
           (uaddr>=0x4000000000lu || uaddr+len>0x4000000000lu)){
            return -1;
        }
    }
    uint64_t old_sstatus;
    uint64_t sum_mask=SR_SUM;
    uint8_t *dst=(uint8_t *)kernel_dst;
    const uint8_t *src=(const uint8_t *)user_src;

    asm volatile("csrrs %0, sstatus, %1"
                 :"=r"(old_sstatus)
                 :"r"(sum_mask)
                 :"memory");

    if((((uintptr_t)dst | (uintptr_t)src) & 7u) == 0){
        uint64_t *d64=(uint64_t *)dst;
        const uint64_t *s64=(const uint64_t *)src;
        while(len>=8){
            *d64++=*s64++;
            len-=8;
        }
        dst=(uint8_t *)d64;
        src=(const uint8_t *)s64;
    }
    while(len--){
        *dst++=*src++;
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
    if(src==NULL || dst==NULL || maxlen==0){
        return -1;
    }
    for(uint32_t i=0;i<maxlen;i++){
        if(copy_from_user(&dst[i],src+i,1)!=0){
            return -1;
        }
        if(dst[i]=='\0'){
            return 0;
        }
    }
    return -1;
}

__attribute__((optimize("O2")))
int copy_to_user(void *user_dst, const void *kernel_src, uint32_t len) {
    if (len > 0) {
        uintptr_t uaddr = (uintptr_t)user_dst;
        if (uaddr == 0 || uaddr + len < uaddr) {
            return -1;
        }
        if (current_running != NULL && current_running->pid != 0 &&
            (uaddr >= 0x4000000000lu || uaddr + len > 0x4000000000lu)) {
            return -1;
        }
    }
    uint64_t old_sstatus;
    uint64_t sum_mask = SR_SUM;
    uint8_t *dst = (uint8_t *)user_dst;
    const uint8_t *src = (const uint8_t *)kernel_src;

    asm volatile("csrrs %0, sstatus, %1"
                 : "=r"(old_sstatus)
                 : "r"(sum_mask)
                 : "memory");

    if ((((uintptr_t)dst | (uintptr_t)src) & 7u) == 0) {
        uint64_t *d64 = (uint64_t *)dst;
        const uint64_t *s64 = (const uint64_t *)src;
        while (len >= 8) {
            *d64++ = *s64++;
            len -= 8;
        }
        dst = (uint8_t *)d64;
        src = (const uint8_t *)s64;
    }
    while (len--) {
        *dst++ = *src++;
    }

    if ((old_sstatus & SR_SUM) == 0) {
        asm volatile("csrc sstatus, %0"
                     :
                     : "r"(sum_mask)
                     : "memory");
    }

    return 0;
}

int clock_select_victim(){
    for(int i=0;i<2*PAGE_MAX_NUM;i++){
        if(user_page_record[clock%PAGE_MAX_NUM].valid==1){
            uintptr_t va=user_page_record[clock%PAGE_MAX_NUM].user_va;
            PTE *entry2=(PTE *)user_page_record[clock%PAGE_MAX_NUM].pgdir;
            uint64_t vpn2=(va>>30)&(NUM_PTE_ENTRY-1);
            uint64_t vpn1=(va>>21)&(NUM_PTE_ENTRY-1);
            uint64_t vpn0=(va>>12)&(NUM_PTE_ENTRY-1);
            PTE *entry1=(PTE *)pa2kva(get_pa(entry2[vpn2]));
            PTE *entry0=(PTE *)pa2kva(get_pa(entry1[vpn1]));
            PTE *pte=&entry0[vpn0];
            if(get_attribute(*pte,_PAGE_ACCESSED)!=0){
                *pte&=~_PAGE_ACCESSED;
                clock=(clock+1)%PAGE_MAX_NUM;
                continue;
            }else{
                int answer=clock;
                clock=(clock+1)%PAGE_MAX_NUM;
                local_flush_tlb_page(va);
                return answer;
            }
        }
        clock=(clock+1)%(PAGE_MAX_NUM);
    }
    return -1;
}


static int alloc_swap_slot(void)
{
    for(int i=0;i<SWAP_SLOT_NUM;i++){
        uint8_t mask=1u<<(i%8);
        if((swap_slot_used[i/8]&mask)==0){
            swap_slot_used[i/8]|=mask;
            return i;
        }
    }
    return -1;
}

static void free_swap_slot(int slot)
{
    if(slot>=0&&slot<SWAP_SLOT_NUM){
        swap_slot_used[slot/8]&=~(1u<<(slot%8));
    }
}

static int swap_out_locked(int victim)
{
    if(victim<0||victim>=PAGE_MAX_NUM||user_page_record[victim].valid==0){
        return -1;
    }

    user_page_record_t *record=&user_page_record[victim];
    uintptr_t va=record->user_va;
    PTE *entry2=(PTE *)record->pgdir;
    uint64_t vpn2=(va>>30)&(NUM_PTE_ENTRY-1);
    uint64_t vpn1=(va>>21)&(NUM_PTE_ENTRY-1);
    uint64_t vpn0=(va>>12)&(NUM_PTE_ENTRY-1);

    if((entry2[vpn2]&_PAGE_PRESENT)==0){
        return -1;
    }

    PTE *entry1=(PTE *)pa2kva(get_pa(entry2[vpn2]));
    if((entry1[vpn1]&_PAGE_PRESENT)==0){
        return -1;
    }

    PTE *entry0=(PTE *)pa2kva(get_pa(entry1[vpn1]));
    PTE *pte=&entry0[vpn0];

    if((*pte&_PAGE_PRESENT)==0||get_pa(*pte)!=record->page_pa){
        return -1;
    }

    int slot=alloc_swap_slot();
    if(slot<0){
        return -1;
    }

    uintptr_t start_sector=(uintptr_t)(*(uint16_t *)pa2kva(0x50200004));
    if(start_sector==0){
        free_swap_slot(slot);
        return -1;
    }

    int result=bios_sd_write(record->page_pa,SWAP_SECTORS_PER_PAGE,
                             start_sector+slot*SWAP_SECTORS_PER_PAGE);
    if(result!=0){
        free_swap_slot(slot);
        return -1;
    }

    *pte=0;
    set_pfn(pte,(uint64_t)slot+1);
    local_flush_tlb_page(va);
    release_page(pa2kva(record->page_pa));
    record->valid=0;
    return 0;
}

static uintptr_t swap_in_page_locked(uintptr_t page_va,uintptr_t pgdir)
{
    PTE *entry2=(PTE *)pgdir;
    uint64_t vpn2=(page_va>>30)&(NUM_PTE_ENTRY-1);
    uint64_t vpn1=(page_va>>21)&(NUM_PTE_ENTRY-1);
    uint64_t vpn0=(page_va>>12)&(NUM_PTE_ENTRY-1);

    if((entry2[vpn2]&_PAGE_PRESENT)==0){
        return (uintptr_t)-1;
    }

    PTE *entry1=(PTE *)pa2kva(get_pa(entry2[vpn2]));
    if((entry1[vpn1]&_PAGE_PRESENT)==0){
        return (uintptr_t)-1;
    }

    PTE *entry0=(PTE *)pa2kva(get_pa(entry1[vpn1]));
    PTE *pte=&entry0[vpn0];

    if(*pte==0){
        return (uintptr_t)-1;
    }

    uint64_t encoded_slot=get_pfn(*pte);
    if(encoded_slot==0){
        return (uintptr_t)-1;
    }

    uint64_t slot=encoded_slot-1;
    if(slot>=SWAP_SLOT_NUM){
        return 0;
    }

    uintptr_t page=allocPage(1);
    if(page==0){
        return 0;
    }

    uintptr_t start_sector=*(uint16_t *)pa2kva(0x50200004);
    int result=bios_sd_read(kva2pa(page),SWAP_SECTORS_PER_PAGE,
                            start_sector+slot*SWAP_SECTORS_PER_PAGE);
    if(result!=0){
        release_page(page);
        return 0;
    }

    int record_index;
    for(record_index=0;record_index<PAGE_MAX_NUM;record_index++){
        if(user_page_record[record_index].valid==0){
            break;
        }
    }

    int sign_free=0;
    if(record_index==PAGE_MAX_NUM){
        free_swap_slot(slot);
        sign_free=1;
        int victim=clock_select_victim();
        if(victim<0||swap_out_locked(victim)!=0){
            swap_slot_used[slot/8]|=1u<<(slot%8);
            release_page(page);
            return 0;
        }
        record_index=victim;
    }

    *pte=0;
    set_pfn(pte,kva2pa(page)>>NORMAL_PAGE_SHIFT);
    set_attribute(pte,_PAGE_PRESENT|_PAGE_READ|_PAGE_WRITE|_PAGE_EXEC|
                  _PAGE_USER|_PAGE_ACCESSED|_PAGE_DIRTY);

    user_page_record[record_index].pgdir=pgdir;
    user_page_record[record_index].page_pa=kva2pa(page);
    user_page_record[record_index].user_va=page_va;
    user_page_record[record_index].valid=1;

    if(!sign_free){
        free_swap_slot(slot);
    }
    local_flush_tlb_page(page_va);
    return page;
}


uintptr_t swap_in_page(uintptr_t page_va,uintptr_t pgdir)
{
    spin_lock_acquire(&mm_state_lock);
    uintptr_t result=swap_in_page_locked(page_va,pgdir);
    spin_lock_release(&mm_state_lock);
    return result;
}

uintptr_t shm_page_get(int key)
{
    // TODO [P4-task4] shm_page_get:
    spin_lock_acquire(&mm_state_lock);
    uintptr_t pgdir=current_running->pgdir;
    int shm_idx=-1;
    for(int i=0;i<SHM_MAX_PAGES;i++){
        if(shm_page_record[i].valid==1&&shm_page_record[i].key==key){
            shm_idx=i;
            break;
        }
    }
    if(shm_idx==-1){
        uintptr_t page=allocPage(1);
        if(page==0){
            spin_lock_release(&mm_state_lock);
            return 0;
        }
        clear_pgdir(page);
        for(int i=0;i<SHM_MAX_PAGES;i++){
            if(shm_page_record[i].valid==0){
                shm_page_record[i].valid=1;
                shm_page_record[i].ref_count=0;
                shm_page_record[i].key=key;
                shm_page_record[i].page_va=page;
                shm_idx=i;
                break;
            }
        }
    }
    uintptr_t target_va=0;
    for(int j=0;j<SHM_VA_SLOTS;j++){
        uintptr_t va=SHM_VA_BASE+j*PAGE_SIZE;
        if(shm_try_map_page(va,pgdir,shm_page_record[shm_idx].page_va)){
            target_va=va;
            break;
        }
    }
    shm_page_record[shm_idx].ref_count++;

    for(int k=0;k<SHM_MAX_MAPS;k++){
        if(shm_map_record[k].valid==0){
            shm_map_record[k].valid=1;
            shm_map_record[k].pgdir=pgdir;
            shm_map_record[k].va=target_va;
            shm_map_record[k].shm_idx=shm_idx;
            break;
        }
    }
    
    spin_lock_release(&mm_state_lock);
    return target_va;
}



void shm_page_dt(uintptr_t addr)
{
    // TODO [P4-task4] shm_page_dt:
    spin_lock_acquire(&mm_state_lock);
    uintptr_t user_va=ROUNDDOWN(addr,PAGE_SIZE);
    for(int i=0;i<SHM_MAX_MAPS;i++){
        if(shm_map_record[i].valid==1 && shm_map_record[i].pgdir==current_running->pgdir && shm_map_record[i].va==user_va){
            PTE *entry2=(PTE *)current_running->pgdir;
            uint64_t vpn2=(user_va>>30)&(NUM_PTE_ENTRY-1);
            uint64_t vpn1=(user_va>>21)&(NUM_PTE_ENTRY-1);
            uint64_t vpn0=(user_va>>12)&(NUM_PTE_ENTRY-1);
            if((entry2[vpn2]&_PAGE_PRESENT)==0){
                continue;
            }
            PTE *entry1=(PTE *)pa2kva(get_pa(entry2[vpn2]));
            if((entry1[vpn1]&_PAGE_PRESENT)==0){
                continue;
            }
            PTE *entry0=(PTE *)pa2kva(get_pa(entry1[vpn1]));
            if((entry0[vpn0]&_PAGE_PRESENT)==0){
                continue;
            }

            entry0[vpn0]=0;
            int shm_idx=shm_map_record[i].shm_idx;
            uintptr_t page_va=shm_page_record[shm_idx].page_va;
            local_flush_tlb_page(user_va);
            shm_map_record[i].valid=0;
            shm_map_record[i].pgdir=0;
            shm_map_record[i].va=0;
            shm_map_record[i].shm_idx=-1;
            shm_page_record[shm_idx].ref_count--;
            if(shm_page_record[shm_idx].ref_count==0){
                shm_page_record[shm_idx].valid=0;
                release_page(page_va);
                shm_page_record[shm_idx].page_va=0;
            }
            break;
            
        }
    }
    spin_lock_release(&mm_state_lock);
}