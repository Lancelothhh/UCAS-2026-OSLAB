#ifndef FS_CACHE_H
#define FS_CACHE_H

#include <type.h>
#include <os/fs.h>

#define CACHE_POLICY_WRITE_BACK 0
#define CACHE_POLICY_WRITE_THROUGH 1

#define DEFAULT_WRITE_BACK_FREQ    30//s

/* Page Cache（2048 * 4KB = 8 MiB） */
#define PAGE_CACHE_NUM             2048
#define PAGE_HASH_BUCKETS          4096

/* Dentry Hash Cache（支持单目录 5000+ 文件 O(1) 查找） */
#define DENTRY_CACHE_NUM           8192
#define DENTRY_HASH_BUCKETS        8192

/* 哈希链表尾哨兵 */
#define CACHE_NULL_IDX             (-1)

typedef struct page_cache_entry_t{
    uint32_t block_no;
    int next;
    uint8_t dirty;
    uint8_t valid;
    uint8_t data[FS_BLOCK_SIZE];
} page_cache_entry_t;

typedef struct dentry_cache_entry_t{
    uint32_t parent_ino;
    uint32_t child_ino;
    uint32_t type;
    int next;
    uint8_t valid;
    char name[MAX_NAME_LEN];   
} dentry_cache_entry_t;

typedef struct inode_cache_entry_t{
    uint8_t valid;
    inode_t inode;
} inode_cache_entry_t;

void fs_raw_read_block(uint32_t blk_no, void *buf);

  
void fs_raw_write_block(uint32_t blk_no, const void *buf);


void fs_cache_init(void);
void fs_cache_invalidate_all(void);
void fs_cache_read_block(uint32_t blk_no, void *buf);
void fs_cache_write_block(uint32_t blk_no, const void *buf);
void fs_cache_flush_all(void);

int  dentry_cache_lookup(uint32_t parent_ino, const char *name, dentry_t *out);
void dentry_cache_insert(uint32_t parent_ino, const char *name, uint32_t child_ino, uint32_t type);
void dentry_cache_remove(uint32_t parent_ino, const char *name);

int  inode_cache_get(uint32_t ino, inode_t *dst);
void inode_cache_put(const inode_t *src);
void inode_cache_invalidate(uint32_t ino);

int  fs_cache_apply_vm_config(const char *content, uint32_t len);
int  fs_cache_need_flush(void);
void fs_cache_set_enabled(int en);

#endif