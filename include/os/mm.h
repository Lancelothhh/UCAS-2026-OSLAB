/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *            Copyright (C) 2018 Institute of Computing Technology, CAS
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *                                   Memory Management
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
#ifndef MM_H
#define MM_H

#include <type.h>
#include <pgtable.h>

#define MAP_KERNEL 1
#define MAP_USER 2
#define MEM_SIZE 32
#define PAGE_MAX_NUM 1024
#define PAGE_SIZE 4096 // 4K
#define KERNEL_MEM_TOP 0xffffffc060000000
#define INIT_KERNEL_STACK 0xffffffc052000000
#define INIT_KERNEL_CPU2_STACK (INIT_KERNEL_STACK+18*PAGE_SIZE)
#define INIT_USER_STACK USER_STACK_ADDR
#define FREEMEM_KERNEL (INIT_KERNEL_STACK+20*PAGE_SIZE)

#define FREE_PAGE_NUM (KERNEL_MEM_TOP-FREEMEM_KERNEL)/PAGE_SIZE

#define SWAP_SIZE (64*1024*1024)
#define SWAP_SECTOR_SIZE 512
#define SWAP_SECTORS_PER_PAGE (PAGE_SIZE/SWAP_SECTOR_SIZE)
#define SWAP_SLOT_NUM (SWAP_SIZE/PAGE_SIZE)

#define SHM_VA_BASE 0xe00000000lu
#define SHM_VA_SLOTS 64
#define SHM_MAX_PAGES 16
#define SHM_MAX_MAPS 64



/* Rounding; only works for n = power of two */
#define ROUND(a, n)     (((((uint64_t)(a))+(n)-1)) & ~((n)-1))
#define ROUNDDOWN(a, n) (((uint64_t)(a)) & ~((n)-1))

extern ptr_t allocPage(int numPage);
// TODO [P4-task1] */
void freePage(ptr_t baseAddr);

// #define S_CORE
// NOTE: only need for S-core to alloc 2MB large page
#ifdef S_CORE
#define LARGE_PAGE_FREEMEM 0xffffffc056000000
#define USER_STACK_ADDR 0x400000
extern ptr_t allocLargePage(int numPage);
#else
// NOTE: A/C-core
#define USER_STACK_ADDR 0xf00010000
#endif

// TODO [P4-task1] */
extern void* kmalloc(size_t size);
extern void share_pgtable(uintptr_t dest_pgdir, uintptr_t src_pgdir);
extern uintptr_t alloc_page_helper(uintptr_t va, uintptr_t pgdir);
extern uintptr_t create_user_pgtable(uintptr_t pgdir_kernel);
extern void delete_user_pgtable(uintptr_t pgdir);
int copy_user_string(char *dst,const char *src,uint32_t maxlen);
int copy_from_user(void *kernel_dst,const void *user_src,uint32_t len);
int copy_to_user(void *user_dst, const void *kernel_src, uint32_t len);
uintptr_t swap_in_page(uintptr_t page_va,uintptr_t pgdir);
// TODO [P4-task4]: shm_page_get/dt */
uintptr_t shm_page_get(int key);
void shm_page_dt(uintptr_t addr);

typedef struct{
    uintptr_t pgdir;
    uintptr_t page_pa;
    uintptr_t user_va;
    int valid;
}user_page_record_t;

typedef struct{
    int key;
    uintptr_t page_va;
    uint32_t ref_count;
    int valid;
}shm_page_record_t;

typedef struct{
    uintptr_t pgdir;
    uintptr_t va;
    int shm_idx;
    int valid;
}shm_map_record_t;


#endif /* MM_H */
