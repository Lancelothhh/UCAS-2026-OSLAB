#include <os/fs_cache.h>
#include <os/time.h>

static page_cache_entry_t page_cache[PAGE_CACHE_NUM];
static inode_cache_entry_t inode_cache[FS_INODE_NUM];
static dentry_cache_entry_t dentry_cache[DENTRY_CACHE_NUM];
static int32_t page_hash_heads[4096];

static uint32_t cache_write_policy;
static uint32_t cache_write_back_freq;
static uint64_t last_write_back_time;
static uint8_t cache_enabled;

static uint64_t page_cache_used=0;
static uint64_t dentry_cache_used=0;

void fs_cache_init(void){
    for(int i=0;i<PAGE_CACHE_NUM;i++){
        page_cache[i].valid=0;
        page_cache[i].dirty=0;
        page_cache[i].next=CACHE_NULL_IDX;
    }
    for(int i=0;i<FS_INODE_NUM;i++){
        inode_cache[i].valid=0;
    }
    for(int i=0;i<DENTRY_CACHE_NUM;i++){
        dentry_cache[i].valid=0;
        dentry_cache[i].next=CACHE_NULL_IDX;
    }
    for(int i=0;i<4096;i++){
        page_hash_heads[i]=CACHE_NULL_IDX;
    }
    cache_write_policy=CACHE_POLICY_WRITE_BACK;
    cache_write_back_freq=DEFAULT_WRITE_BACK_FREQ;
    last_write_back_time=get_timer();
    cache_enabled=1;
    page_cache_used=0;
    dentry_cache_used=0;
}

void fs_cache_invalidate_all(void){
    for(int i=0;i<PAGE_CACHE_NUM;i++){
        page_cache[i].valid=0;
        page_cache[i].dirty=0;
        page_cache[i].next=CACHE_NULL_IDX;
    }
    for(int i=0;i<FS_INODE_NUM;i++){
        inode_cache[i].valid=0;
    }
    for(int i=0;i<DENTRY_CACHE_NUM;i++){
        dentry_cache[i].valid=0;
        dentry_cache[i].next=CACHE_NULL_IDX;
    }
    for(int i=0;i<4096;i++){
        page_hash_heads[i]=CACHE_NULL_IDX;
    }
}

void fs_cache_read_block(uint32_t blk_no, void *buf){
    if(!cache_enabled){
        fs_raw_read_block(blk_no, buf);
        return;
    }
    uint32_t hash_idx=blk_no%PAGE_HASH_BUCKETS;
    int32_t entry_idx=page_hash_heads[hash_idx];
    while(entry_idx!=CACHE_NULL_IDX){
        if(page_cache[entry_idx].valid && page_cache[entry_idx].block_no==blk_no){
            memcpy((uint8_t *)buf, page_cache[entry_idx].data, FS_BLOCK_SIZE);
            return;
        }
        entry_idx=page_cache[entry_idx].next;
    }
    if(page_cache_used>=PAGE_CACHE_NUM){
        fs_raw_read_block(blk_no, buf);
        return;
    }
    int32_t slot=page_cache_used++;
    fs_raw_read_block(blk_no, page_cache[slot].data);
    page_cache[slot].valid=1;
    page_cache[slot].dirty=0;
    page_cache[slot].block_no=blk_no;
    page_cache[slot].next=page_hash_heads[hash_idx];
    page_hash_heads[hash_idx]=slot;
    memcpy((uint8_t *)buf, page_cache[slot].data, FS_BLOCK_SIZE);
}

void fs_cache_write_block(uint32_t blk_no, const void *buf){
    if(!cache_enabled){
        fs_raw_write_block(blk_no, buf);
        return;
    }
    uint32_t hash_idx=blk_no%PAGE_HASH_BUCKETS;
    int32_t entry_idx=page_hash_heads[hash_idx];
    while(entry_idx!=CACHE_NULL_IDX){
        if(page_cache[entry_idx].valid && page_cache[entry_idx].block_no==blk_no){
            memcpy(page_cache[entry_idx].data, (const uint8_t *)buf, FS_BLOCK_SIZE);
            page_cache[entry_idx].dirty=1;
            return;
        }
        entry_idx=page_cache[entry_idx].next;
    }
    if(page_cache_used>=PAGE_CACHE_NUM){
        fs_raw_write_block(blk_no, buf);
        return;
    }
    int32_t slot=page_cache_used++;
    memcpy(page_cache[slot].data, (const uint8_t *)buf, FS_BLOCK_SIZE);
    page_cache[slot].valid=1;
    page_cache[slot].dirty=1;
    page_cache[slot].block_no=blk_no;
    page_cache[slot].next=page_hash_heads[hash_idx];
    page_hash_heads[hash_idx]=slot;
}

void fs_cache_flush_all(void){
    for(int i=0;i<PAGE_CACHE_NUM;i++){
        if(page_cache[i].valid==1 && page_cache[i].dirty==1){
            fs_raw_write_block(page_cache[i].block_no,page_cache[i].data);
            page_cache[i].dirty=0;
            last_write_back_time=get_timer();
        }
    }
}

static uint32_t dentry_hash(uint32_t parent_ino, const char *name){
    uint32_t h=parent_ino*131u+5381u;
    while(*name){
        h=((h<<5)+h)+(uint8_t)(*name++);
    }
    return h%DENTRY_HASH_BUCKETS;
}

int dentry_cache_lookup(uint32_t parent_ino, const char *name, dentry_t *out){
    uint32_t hash_idx=dentry_hash(parent_ino, name);
    int32_t entry_idx=dentry_cache[hash_idx].next;
    while(entry_idx!=CACHE_NULL_IDX){
        if(dentry_cache[entry_idx].valid && dentry_cache[entry_idx].parent_ino==parent_ino 
                        && strcmp(dentry_cache[entry_idx].name, name)==0){
            if(out!=NULL){
                out->ino=dentry_cache[entry_idx].child_ino;
                out->type=dentry_cache[entry_idx].type;
                strcpy(out->name, dentry_cache[entry_idx].name);
                return 0;
            }
            return 0;
        }
        entry_idx=dentry_cache[entry_idx].next;
    }
    return -1;
}

