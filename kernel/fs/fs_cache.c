#include <os/fs_cache.h>
#include <os/time.h>
#include <os/string.h>

static page_cache_entry_t page_cache[PAGE_CACHE_NUM];
static inode_cache_entry_t inode_cache[FS_INODE_NUM];
static dentry_cache_entry_t dentry_cache[DENTRY_CACHE_NUM];
static int32_t page_hash_heads[PAGE_HASH_BUCKETS];
static int32_t dentry_hash_heads[DENTRY_HASH_BUCKETS];

static uint32_t page_cache_policy;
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
    for(int i=0;i<PAGE_HASH_BUCKETS;i++){
        page_hash_heads[i]=CACHE_NULL_IDX;
    }
    for(int i=0;i<DENTRY_HASH_BUCKETS;i++){
        dentry_hash_heads[i]=CACHE_NULL_IDX;
    }
    page_cache_policy=CACHE_POLICY_WRITE_BACK;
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
    for(int i=0;i<PAGE_HASH_BUCKETS;i++){
        page_hash_heads[i]=CACHE_NULL_IDX;
    }
    for(int i=0;i<DENTRY_HASH_BUCKETS;i++){
        dentry_hash_heads[i]=CACHE_NULL_IDX;
    }
    page_cache_used=0;
    dentry_cache_used=0;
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
    int32_t slot=CACHE_NULL_IDX;
    if(page_cache_used<PAGE_CACHE_NUM){
        slot=page_cache_used++;
    }else{
        for(int i=0;i<PAGE_CACHE_NUM;i++){
            if(!page_cache[i].valid){
                slot=i;
                break;
            }
        }
    }
    if(slot==CACHE_NULL_IDX) return;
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
            if(page_cache_policy==CACHE_POLICY_WRITE_THROUGH){
                fs_raw_write_block(blk_no, buf);
                page_cache[entry_idx].dirty=0;
            }
            return;
        }
        entry_idx=page_cache[entry_idx].next;
    }
    if(page_cache_used>=PAGE_CACHE_NUM){
        fs_raw_write_block(blk_no, buf);
        return;
    }
    int32_t slot=CACHE_NULL_IDX;
    if(page_cache_used<PAGE_CACHE_NUM){
        slot=page_cache_used++;
    }else{
        for(int i=0;i<PAGE_CACHE_NUM;i++){
            if(!page_cache[i].valid){
                slot=i;
                break;
            }
        }
    }
    if(slot==CACHE_NULL_IDX) return;
    memcpy(page_cache[slot].data, (const uint8_t *)buf, FS_BLOCK_SIZE);
    page_cache[slot].valid=1;
    page_cache[slot].dirty=1;
    page_cache[slot].block_no=blk_no;
    page_cache[slot].next=page_hash_heads[hash_idx];
    page_hash_heads[hash_idx]=slot;
    if(page_cache_policy==CACHE_POLICY_WRITE_THROUGH){
        fs_raw_write_block(blk_no, buf);
        page_cache[slot].dirty=0;
    }
}

void fs_cache_flush_all(void){
    for(int i=0;i<PAGE_CACHE_NUM;i++){
        if(page_cache[i].valid==1 && page_cache[i].dirty==1){
            fs_raw_write_block(page_cache[i].block_no,page_cache[i].data);
            page_cache[i].dirty=0;
        }
    }
    last_write_back_time=get_timer();
}

static uint32_t dentry_hash(uint32_t parent_ino, const char *name){
    uint32_t h=parent_ino*131u+5381u;
    while(*name){
        h=((h<<5)+h)+(uint8_t)(*name++);
    }
    return h%DENTRY_HASH_BUCKETS;
}

int dentry_cache_lookup(uint32_t parent_ino, const char *name, dentry_t *out){
    if(!cache_enabled){
        return -1;
    }
    uint32_t hash_idx=dentry_hash(parent_ino, name);
    int32_t entry_idx=dentry_hash_heads[hash_idx];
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

void dentry_cache_insert(uint32_t parent_ino, const char *name, uint32_t child_ino, uint32_t type){
    if(!cache_enabled){
        return;
    }
    uint32_t hash_idx=dentry_hash(parent_ino, name);
    int found=0;
    int32_t entry_idx=dentry_hash_heads[hash_idx];
    while(entry_idx!=CACHE_NULL_IDX){
        if(dentry_cache[entry_idx].valid && dentry_cache[entry_idx].parent_ino==parent_ino 
                        && strcmp(dentry_cache[entry_idx].name, name)==0){
            dentry_cache[entry_idx].child_ino=child_ino;
            dentry_cache[entry_idx].type=type;
            found=1;
            break;
        }
        entry_idx=dentry_cache[entry_idx].next;
    }
    if(!found){
        int32_t slot=CACHE_NULL_IDX;
        if(dentry_cache_used<DENTRY_CACHE_NUM){
            slot=dentry_cache_used++;
        }else{
            for(int i=0;i<DENTRY_CACHE_NUM;i++){
                if(!dentry_cache[i].valid){
                    slot=i;
                    break;
                }
            }
        }
        if(slot==CACHE_NULL_IDX) return;
        dentry_cache[slot].valid=1;
        dentry_cache[slot].parent_ino=parent_ino;
        dentry_cache[slot].child_ino=child_ino;
        dentry_cache[slot].type=type;
        strcpy(dentry_cache[slot].name, name);
        dentry_cache[slot].next=dentry_hash_heads[hash_idx];
        dentry_hash_heads[hash_idx]=slot;
    }
}

void dentry_cache_remove(uint32_t parent_ino, const char *name){
    if(!cache_enabled){
        return;
    }
    uint32_t hash_idx=dentry_hash(parent_ino, name);
    int32_t prev_idx=CACHE_NULL_IDX;
    int32_t entry_idx=dentry_hash_heads[hash_idx];
    while(entry_idx!=CACHE_NULL_IDX){
        if(dentry_cache[entry_idx].valid && dentry_cache[entry_idx].parent_ino==parent_ino 
                        && strcmp(dentry_cache[entry_idx].name, name)==0){
            if(prev_idx==CACHE_NULL_IDX){
                dentry_hash_heads[hash_idx]=dentry_cache[entry_idx].next;
            }else{
                dentry_cache[prev_idx].next=dentry_cache[entry_idx].next;
            }
            dentry_cache[entry_idx].valid=0;
            return;
        }
        prev_idx=entry_idx;
        entry_idx=dentry_cache[entry_idx].next;
    }
}

int inode_cache_get(uint32_t ino, inode_t *dst){
    if(!cache_enabled){
        return -1;
    }
    if(ino>=FS_INODE_NUM){
        return -1;
    }
    if(inode_cache[ino].valid==0){
        return -1;
    }
    memcpy((uint8_t *)dst, (const uint8_t *)&inode_cache[ino].inode, sizeof(inode_t));
    return 0;
}

void inode_cache_put(const inode_t *src){
    if(!cache_enabled){
        return;
    }
    if(src->ino>=FS_INODE_NUM){
        return;
    }
    inode_cache[src->ino].valid=1;
    memcpy((uint8_t *)&inode_cache[src->ino].inode, (const uint8_t *)src, sizeof(inode_t));
}

void inode_cache_invalidate(uint32_t ino){
    if(!cache_enabled){
        return;
    }
    if(ino>=FS_INODE_NUM){
        return;
    }
    inode_cache[ino].valid=0;
}

static int str_has_prefix(const char *s, uint32_t rem, const char *prefix){
    uint32_t i=0;
    while(prefix[i]!='\0'){
        if(i>=rem || s[i]!=prefix[i]){
            return 0;
        }
        i++;
    }
    return 1;
}

int fs_cache_apply_vm_config(const char *content, uint32_t len){
    if(content==NULL || len==0){
        return -1;
    }
    int old_policy=page_cache_policy;
    int new_policy=page_cache_policy;
    uint64_t new_freq=cache_write_back_freq;
    int saw_policy=0, saw_freq=0;
    uint32_t i=0;
    while(i<len){
        while(i<len && (content[i]==' ' || content[i]=='\t' || content[i]=='\r' || content[i]=='\n')){
            i++;
        }
        if(i>=len){
            break;
        }
        uint32_t line_start=i;
        while(i<len && content[i]!='\n' && content[i]!='\r'){
            i++;
        }
        uint32_t line_len=i-line_start;
        const char *line=content+line_start;

        if(str_has_prefix(line, line_len, "page_cache_policy")){
            uint32_t k=17;
            while(k<line_len && line[k]!='='){
                k++;
            }
            if(k>=line_len || line[k]!='='){
                return -1;
            }
            k++;
            while(k<line_len && (line[k]==' ' || line[k]=='\t')){
                k++;
            }
            const char *val=line+k;
            uint32_t vlen=line_len-k;
            if(str_has_prefix(val, vlen, "write through") ||
               str_has_prefix(val, vlen, "write_through") ||
               str_has_prefix(val, vlen, "write-through")){
                new_policy=CACHE_POLICY_WRITE_THROUGH;
                saw_policy=1;
            }else if(str_has_prefix(val, vlen, "write back") ||
                     str_has_prefix(val, vlen, "write_back") ||
                     str_has_prefix(val, vlen, "write-back")){
                new_policy=CACHE_POLICY_WRITE_BACK;
                saw_policy=1;
            }else{
                return -1;
            }
        }else if(str_has_prefix(line, line_len, "write_back_freq")){
            uint32_t k=15;
            while(k<line_len && line[k]!='='){
                k++;
            }
            if(k>=line_len || line[k]!='='){
                return -1;
            }
            k++;
            while(k<line_len && (line[k]==' ' || line[k]=='\t')){
                k++;
            }
            uint64_t num=0;
            int has_digit=0;
            while(k<line_len && line[k]>='0' && line[k]<='9'){
                num=num*10+(uint64_t)(line[k]-'0');
                has_digit=1;
                k++;
            }
            if(!has_digit || num==0){
                return -1;
            }
            new_freq=num;
            saw_freq=1;
        }
    }

    if(!saw_policy && !saw_freq){
        return -1;
    }

    page_cache_policy=new_policy;
    cache_write_back_freq=new_freq;

    if(old_policy==CACHE_POLICY_WRITE_BACK && page_cache_policy==CACHE_POLICY_WRITE_THROUGH){
        fs_cache_flush_all();
    }
    return 0;
}


int fs_cache_need_flush(void){
    if(!cache_enabled || page_cache_policy!=CACHE_POLICY_WRITE_BACK){
        return 0;
    }
    return (get_timer() - last_write_back_time >= cache_write_back_freq) ? 1 : 0;
}

void fs_cache_set_enabled(int en){
    cache_enabled = en ? 1 : 0;
}
