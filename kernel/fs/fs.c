#include <os/fs.h>
#include <pgtable.h>
#include <kernel.h>
#include <os/string.h>
#include <os/time.h>
#include <printk.h>
#include <os/mm.h>
#include <os/lock.h>

uint8_t sb_buf[FS_BLOCK_SIZE];
uint8_t inode_bitmap_buf[FS_BLOCK_SIZE];
uint8_t block_bitmap_buf[FS_BLOCK_SIZE*BLOCK_BITMAP_BLOCKS];
uint8_t inode_block_buf[FS_BLOCK_SIZE];
uint8_t data_block_buf[FS_BLOCK_SIZE];
uint8_t inode_buf[INODE_SIZE];
uint8_t ino1_buf[FS_BLOCK_SIZE];
uint8_t ino2_buf[FS_BLOCK_SIZE];
uint8_t zero_buf[FS_BLOCK_SIZE];

superblock_t superblock;
spin_lock_t fs_lock;
static uint32_t current_dir_ino = ROOT_INO;



void fs_read_block(uint32_t blk_no, void *buf)
{
    uint32_t sector_no = FS_START_SECTOR + blk_no * SECTORS_PER_BLOCK;
    bios_sd_read((unsigned)kva2pa(buf), SECTORS_PER_BLOCK, sector_no);
}

void fs_write_block(uint32_t blk_no, void *buf)
{
    uint32_t sector_no = FS_START_SECTOR + blk_no * SECTORS_PER_BLOCK;
    bios_sd_write((unsigned)kva2pa(buf), SECTORS_PER_BLOCK, sector_no);
}

void sync_superblock(void)
{
    memset(sb_buf, 0, FS_BLOCK_SIZE);
    memcpy(sb_buf, &superblock, sizeof(superblock_t));
    fs_write_block(SUPERBLOCK_OFFSET, sb_buf);
    fs_write_block(SUPERBLOCK_BACKUP_OFFSET, sb_buf);
}

static uint32_t alloc_block(void){
    for(uint32_t i=0;i<FS_BLOCK_SIZE*BLOCK_BITMAP_BLOCKS;i++){
        if(block_bitmap_buf[i]==0xff){
            continue;
        }
        for(uint32_t j=0;j<8;j++){
            if((block_bitmap_buf[i]&(1<<j))==0){
                block_bitmap_buf[i]|=(1<<j);
                uint32_t block_no=i*8+j;
                uint32_t map_num=block_no/(FS_BLOCK_SIZE*8);
                fs_write_block(BLOCK_BITMAP_OFFSET+map_num,block_bitmap_buf+map_num*FS_BLOCK_SIZE);
                superblock.used_block_count++;
                fs_write_block(block_no, zero_buf);
                sync_superblock();
                return block_no;
            }
        }
    }
    return 0;
}

static void free_block(uint32_t block_no){
    if(block_no==0){
        return;
    }
    if(block_no<DATA_BLOCK_OFFSET||block_no>=SUPERBLOCK_BACKUP_OFFSET){
        return;
    }
    uint32_t map_num=block_no/(FS_BLOCK_SIZE*8);
    fs_read_block(BLOCK_BITMAP_OFFSET+map_num,block_bitmap_buf+map_num*FS_BLOCK_SIZE);
    if((block_bitmap_buf[block_no/8]&(1<<(block_no%8)))==0){
        return;
    }
    block_bitmap_buf[block_no/8]&=~(1<<(block_no%8));
    superblock.used_block_count--;
    sync_superblock();
    fs_write_block(BLOCK_BITMAP_OFFSET+map_num,block_bitmap_buf+map_num*FS_BLOCK_SIZE);
}

static uint32_t alloc_inode(void){
    for(uint32_t i=0;i<FS_INODE_NUM/8;i++){
        if(inode_bitmap_buf[i]==0xff){
            continue;
        }
        for(uint32_t j=0;j<8;j++){
            if((inode_bitmap_buf[i]&(1<<j))==0){
                inode_bitmap_buf[i]|=(1<<j);
                uint32_t inode_no=i*8+j;
                fs_read_block(INODE_TABLE_OFFSET+inode_no/INODES_PER_BLOCK, inode_block_buf);
                memset(inode_block_buf+(inode_no%INODES_PER_BLOCK)*INODE_SIZE, 0, INODE_SIZE);
                fs_write_block(INODE_TABLE_OFFSET+inode_no/INODES_PER_BLOCK, inode_block_buf);
                superblock.used_inode_count++;
                fs_write_block(INODE_BITMAP_OFFSET, inode_bitmap_buf);
                sync_superblock();
                return inode_no;
            }
        }
    }
    return 0;
}

static void free_inode(uint32_t inode_no){
    if(inode_no<=0){
        return;
    }
    if(inode_no>=FS_INODE_NUM){
        return;
    }
    if((inode_bitmap_buf[inode_no/8]&(1<<(inode_no%8)))==0){
        return;
    }
    superblock.used_inode_count--;
    inode_bitmap_buf[inode_no/8]&=~(1<<(inode_no%8));
    fs_write_block(INODE_BITMAP_OFFSET, inode_bitmap_buf);
    sync_superblock();
}

static void read_inode(uint32_t inode_no, inode_t *inode){
    if(inode_no<=0||inode_no>=FS_INODE_NUM){
        return;
    }
    fs_read_block(INODE_TABLE_OFFSET+inode_no/INODES_PER_BLOCK, inode_block_buf);
    memcpy(inode, inode_block_buf+(inode_no%INODES_PER_BLOCK)*INODE_SIZE, sizeof(inode_t));
}

static void write_inode(uint32_t inode_no, inode_t *inode){
    if(inode_no<=0||inode_no>=FS_INODE_NUM){
        return;
    }
    fs_read_block(INODE_TABLE_OFFSET+inode_no/INODES_PER_BLOCK, inode_block_buf);
    memcpy(inode_block_buf+(inode_no%INODES_PER_BLOCK)*INODE_SIZE, inode, sizeof(inode_t));
    fs_write_block(INODE_TABLE_OFFSET+inode_no/INODES_PER_BLOCK, inode_block_buf);
}

static uint32_t bmap(inode_t *inode,uint32_t logical_block_no,int alloc){
    if(logical_block_no<NDIRECT){
        if(alloc){
            if(inode->direct[logical_block_no]==0){
                inode->direct[logical_block_no]=alloc_block();
                if(inode->direct[logical_block_no]==0){
                    return 0;
                }
                write_inode(inode->ino, inode);
            }
        }
        return inode->direct[logical_block_no];
    }
    if(logical_block_no<NDIRECT+PTRS_PER_BLOCK){
        if(inode->indirect_1==0){
            if(alloc){
                inode->indirect_1=alloc_block();
                if(inode->indirect_1==0){
                    return 0;
                }
                write_inode(inode->ino, inode);
            }else{
                return 0;
            }
        }
        fs_read_block(inode->indirect_1, ino1_buf);
        uint32_t *ptrs=(uint32_t*)ino1_buf;
        if(alloc){
            if(ptrs[logical_block_no-NDIRECT]==0){
                ptrs[logical_block_no-NDIRECT]=alloc_block();
                if(ptrs[logical_block_no-NDIRECT]==0){
                    return 0;
                }
                write_inode(inode->ino, inode);
                fs_write_block(inode->indirect_1, ino1_buf);
            }
        }
        return ptrs[logical_block_no-NDIRECT];
    }
    if(logical_block_no<NDIRECT+PTRS_PER_BLOCK+PTRS_PER_BLOCK*PTRS_PER_BLOCK){
        if(inode->indirect_2==0){
            if(alloc){
                inode->indirect_2=alloc_block();
                if(inode->indirect_2==0){
                    return 0;
                }
                write_inode(inode->ino, inode);
            }else{
                return 0;
            }
        }
        fs_read_block(inode->indirect_2, ino1_buf);
        uint32_t *ptrs1=(uint32_t*)ino1_buf;
        uint32_t idx1=(logical_block_no-NDIRECT-PTRS_PER_BLOCK)/PTRS_PER_BLOCK;
        uint32_t idx2=(logical_block_no-NDIRECT-PTRS_PER_BLOCK)%PTRS_PER_BLOCK;
        if(ptrs1[idx1]==0){
            if(alloc){
                ptrs1[idx1]=alloc_block();
                if(ptrs1[idx1]==0){
                    return 0;
                }
                fs_write_block(inode->indirect_2, ino1_buf);
            }else{
                return 0;
            }
        }
        fs_read_block(ptrs1[idx1], ino2_buf);
        uint32_t *ptrs2=(uint32_t*)ino2_buf;
        if(alloc){
            if(ptrs2[idx2]==0){
                ptrs2[idx2]=alloc_block();
                if(ptrs2[idx2]==0){
                    return 0;
                }
                fs_write_block(ptrs1[idx1], ino2_buf);
            }
        }
        return ptrs2[idx2];
    }
    return 0;
}

static void free_inode_blocks(inode_t *inode){
    for(uint32_t i=0;i<NDIRECT;i++){
        if(inode->direct[i]!=0){
            free_block(inode->direct[i]);
            inode->direct[i]=0;
        }
    }
    if(inode->indirect_1!=0){
        fs_read_block(inode->indirect_1, ino1_buf);
        uint32_t *ptrs=(uint32_t*)ino1_buf;
        for(uint32_t i=0;i<PTRS_PER_BLOCK;i++){
            if(ptrs[i]!=0){
                free_block(ptrs[i]);
            }
        }
        free_block(inode->indirect_1);
        inode->indirect_1=0;
    }
    if(inode->indirect_2!=0){
        fs_read_block(inode->indirect_2, ino1_buf);
        uint32_t *ptrs1=(uint32_t*)ino1_buf;
        for(uint32_t i=0;i<PTRS_PER_BLOCK;i++){
            if(ptrs1[i]!=0){
                fs_read_block(ptrs1[i], ino2_buf);
                uint32_t *ptrs2=(uint32_t*)ino2_buf;
                for(uint32_t j=0;j<PTRS_PER_BLOCK;j++){
                    if(ptrs2[j]!=0){
                        free_block(ptrs2[j]);
                    }
                }
                free_block(ptrs1[i]);
            }
        }
        free_block(inode->indirect_2);
        inode->indirect_2=0;
    }
    inode->size=0;
    write_inode(inode->ino, inode);
}

int do_mkfs(void)
{
    printk("[FS] Start initialize filesystem!\n");
    printk("[FS] Setting superblock...\n");

    memset(&superblock, 0, sizeof(superblock_t));
    superblock.magic                    = MAGIC_NUMBER;
    superblock.fs_size                  = FS_SIZE_MB;
    superblock.fs_start_sector          = FS_START_SECTOR;
    superblock.inode_bitmap_offset      = INODE_BITMAP_OFFSET;
    superblock.block_bitmap_offset      = BLOCK_BITMAP_OFFSET;
    superblock.inode_table_offset       = INODE_TABLE_OFFSET;
    superblock.data_block_offset        = DATA_BLOCK_OFFSET;
    superblock.superblock_backup_offset = SUPERBLOCK_BACKUP_OFFSET;
    superblock.used_inode_count         = 0;
    superblock.used_block_count         = DATA_BLOCK_OFFSET + 1;
    superblock.inode_size               = INODE_SIZE;
    superblock.dentry_size              = DENTRY_SIZE;
    superblock.inode_count              = FS_INODE_NUM;
    superblock.block_count              = FS_TOTAL_BLOCKS;

    memset(inode_bitmap_buf, 0, FS_BLOCK_SIZE);
    memset(block_bitmap_buf, 0, FS_BLOCK_SIZE * BLOCK_BITMAP_BLOCKS);
    memset(inode_block_buf, 0, FS_BLOCK_SIZE);
    memset(data_block_buf, 0, FS_BLOCK_SIZE);
    memset(zero_buf, 0, FS_BLOCK_SIZE);
    memset(sb_buf, 0, FS_BLOCK_SIZE);

    inode_bitmap_buf[0] |= 1;
    for (uint32_t b = 0; b < DATA_BLOCK_OFFSET; b++) {
        block_bitmap_buf[b / 8] |= (1u << (b % 8));
    }
    block_bitmap_buf[SUPERBLOCK_BACKUP_OFFSET / 8] |= (1u << (SUPERBLOCK_BACKUP_OFFSET % 8));

    sync_superblock();

    printk("[FS] Setting inode-map...\n");
    fs_write_block(INODE_BITMAP_OFFSET, inode_bitmap_buf);

    printk("[FS] Setting block-map...\n");
    for (uint32_t i = 0; i < BLOCK_BITMAP_BLOCKS; i++) {
        fs_write_block(BLOCK_BITMAP_OFFSET + i, block_bitmap_buf + i * FS_BLOCK_SIZE);
    }

    printk("[FS] Setting inode...\n");
    fs_write_block(INODE_TABLE_OFFSET, zero_buf);

    inode_t root_inode;
    memset(&root_inode, 0, sizeof(inode_t)); 
    uint64_t now = get_ticks();

    root_inode.ino    = alloc_inode();
    root_inode.type   = INODE_TYPE_DIR;
    root_inode.mode   = 0755;
    root_inode.nlinks = 2;         
    root_inode.size   = 2 * DENTRY_SIZE;
    root_inode.atime  = now;
    root_inode.mtime  = now;
    root_inode.ctime  = now;

    uint32_t root_blk = bmap(&root_inode, 0, 1);
    if (root_blk == 0) {
        return -1;
    }

    memset(data_block_buf, 0, FS_BLOCK_SIZE);
    dentry_t *entries = (dentry_t *)data_block_buf;

    entries[0].ino  = root_inode.ino;
    entries[0].type = INODE_TYPE_DIR;
    strcpy(entries[0].name, ".");

    entries[1].ino  = root_inode.ino;
    entries[1].type = INODE_TYPE_DIR;
    strcpy(entries[1].name, "..");

    fs_write_block(root_blk, data_block_buf);
    write_inode(root_inode.ino, &root_inode);

    current_dir_ino = root_inode.ino;

    printk("    magic : 0x%x\n", superblock.magic);
    printk("    num blocks : %u (%u sectors), start sector : %u\n",
           superblock.block_count, FS_TOTAL_SECTORS, superblock.fs_start_sector);
    printk("    inode map offset : %u (%u)\n", INODE_BITMAP_OFFSET, INODE_BITMAP_BLOCKS);
    printk("    block map offset : %u (%u)\n", BLOCK_BITMAP_OFFSET, BLOCK_BITMAP_BLOCKS);
    printk("    inode offset : %u (%u)\n", INODE_TABLE_OFFSET, INODE_TABLE_BLOCKS);
    printk("    data offset : %u (%u)\n", DATA_BLOCK_OFFSET,
           SUPERBLOCK_BACKUP_OFFSET - DATA_BLOCK_OFFSET);
    printk("    inode entry size : %uB, dir entry size : %uB\n",
           superblock.inode_size, superblock.dentry_size);
    printk("[FS] Initialize filesystem finished!\n");

    return 0;
}

void init_fs(){
    spin_lock_init(&fs_lock);
    memset(&superblock, 0, sizeof(superblock));
    fs_read_block(SUPERBLOCK_OFFSET, sb_buf);
    memcpy(&superblock, sb_buf, sizeof(superblock_t));
    if(superblock.magic!=MAGIC_NUMBER){
        fs_read_block(SUPERBLOCK_BACKUP_OFFSET, sb_buf);
        memcpy(&superblock, sb_buf, sizeof(superblock_t));
        if(superblock.magic!=MAGIC_NUMBER){
            printk("[FS] Filesystem not found, creating new filesystem...\n");
            do_mkfs();
            return;
        }
        printk("[FS] Superblock recovered from backup!\n");
        sync_superblock();
    }
    printk("[FS] Filesystem found, loading...\n");
    fs_read_block(INODE_BITMAP_OFFSET, inode_bitmap_buf);
    for(uint32_t i=0;i<BLOCK_BITMAP_BLOCKS;i++){
        fs_read_block(BLOCK_BITMAP_OFFSET+i, block_bitmap_buf+i*FS_BLOCK_SIZE);
    }
    current_dir_ino = ROOT_INO;
}

int do_statfs(void){
    printk("[FS] Filesystem status:\n");
    printk("    magic : 0x%x\n", superblock.magic);
    printk("    num blocks : %u (%u sectors), start sector : %u\n",
           superblock.block_count, FS_TOTAL_SECTORS, superblock.fs_start_sector);
    printk("    inode map offset : %u (%u)\n", INODE_BITMAP_OFFSET, INODE_BITMAP_BLOCKS);
    printk("    block map offset : %u (%u)\n", BLOCK_BITMAP_OFFSET, BLOCK_BITMAP_BLOCKS);
    printk("    inode offset : %u (%u)\n", INODE_TABLE_OFFSET, INODE_TABLE_BLOCKS);
    printk("    data offset : %u (%u)\n", DATA_BLOCK_OFFSET,
           SUPERBLOCK_BACKUP_OFFSET - DATA_BLOCK_OFFSET);
    printk("    inode entry size : %uB, dir entry size : %uB\n",
           superblock.inode_size, superblock.dentry_size);
    printk("    used inode count : %u, used block count : %u\n",
           superblock.used_inode_count, superblock.used_block_count);

    printk("    free inode count : %u, free block count : %u\n",
           superblock.inode_count - superblock.used_inode_count,
           superblock.block_count - superblock.used_block_count);

    return 0;
}

static int dir_lookup(inode_t *dir, const char *name, dentry_t *out){
    if(name==NULL||name[0]=='\0'||strlen(name)>=MAX_NAME_LEN){
        return -1;
    }
    uint32_t num_blocks=(dir->size+FS_BLOCK_SIZE-1)/FS_BLOCK_SIZE;
    for(uint32_t i=0;i<num_blocks;i++){
        uint32_t blk_no=bmap(dir, i, 0);
        if(blk_no==0){
            continue;
        }
        fs_read_block(blk_no, data_block_buf);
        dentry_t *entries=(dentry_t*)data_block_buf;
        for(uint32_t j=0;j<DENTRIES_PER_BLOCK;j++){
            if(entries[j].ino==0){
                continue;
            }
            if(strcmp(entries[j].name, name)==0){
                if(out!=NULL){
                    memcpy(out, &entries[j], sizeof(dentry_t));
                }
                return 0;
            }
        }
    }
    return -1;
}

static int dir_add_entry(inode_t *inode, const char *name, uint32_t ino, uint32_t type){
    if(name==NULL||name[0]=='\0'||strlen(name)>=MAX_NAME_LEN){
        return -1;
    }

    uint32_t num_blocks=(inode->size+FS_BLOCK_SIZE-1)/FS_BLOCK_SIZE;
    for(uint32_t i=0;i<num_blocks;i++){
        uint32_t blk_no=bmap(inode, i, 0);
        if(blk_no==0){
            continue;
        }
        fs_read_block(blk_no, data_block_buf);
        dentry_t *entries=(dentry_t*)data_block_buf;
        for(uint32_t j=0;j<DENTRIES_PER_BLOCK;j++){
            if(entries[j].ino!=0){
                continue;
            }
            memset(&entries[j], 0, DENTRY_SIZE);
            entries[j].ino=ino;
            entries[j].type=type;
            strcpy(entries[j].name, name);
            fs_write_block(blk_no, data_block_buf);
            uint64_t end_off=(uint64_t)(i*DENTRIES_PER_BLOCK+j+1)*DENTRY_SIZE;
            if(end_off>inode->size){
                inode->size=end_off;
            }
            inode->mtime=get_ticks();
            write_inode(inode->ino, inode);
            return 0;
        }
    }
    uint32_t blk_no=bmap(inode, num_blocks, 1);
    if(blk_no==0){
        return -1;
    }
    fs_read_block(blk_no, data_block_buf);
    dentry_t *entries=(dentry_t*)data_block_buf;
    memset(&entries[0], 0, DENTRY_SIZE);
    entries[0].ino=ino;
    entries[0].type=type;
    strcpy(entries[0].name, name);
    fs_write_block(blk_no, data_block_buf);
    inode->size=(uint64_t)(num_blocks*DENTRIES_PER_BLOCK+1)*DENTRY_SIZE;
    inode->mtime=get_ticks();
    write_inode(inode->ino, inode);
    return 0;
}

static int dir_remove_entry(inode_t *dir, const char *name){
    if(name==NULL||name[0]=='\0'||strlen(name)>=MAX_NAME_LEN){
        return -1;
    }
    uint32_t num_blocks=(dir->size+FS_BLOCK_SIZE-1)/FS_BLOCK_SIZE;
    for(uint32_t i=0;i<num_blocks;i++){
        uint32_t blk_no=bmap(dir, i, 0);
        if(blk_no==0){
            continue;
        }
        fs_read_block(blk_no, data_block_buf);
        dentry_t *entries=(dentry_t*)data_block_buf;
        for(uint32_t j=0;j<DENTRIES_PER_BLOCK;j++){
            if(entries[j].ino==0){
                continue;
            }
            if(strcmp(entries[j].name, name)==0){
                memset(&entries[j], 0, DENTRY_SIZE);
                fs_write_block(blk_no, data_block_buf);
                dir->mtime=get_ticks();
                write_inode(dir->ino, dir);
                return 0;
            }
        }
    }
    return -1;
}

static int dir_is_empty(inode_t *dir){
    uint32_t num_blocks=(dir->size+FS_BLOCK_SIZE-1)/FS_BLOCK_SIZE;
    for(uint32_t i=0;i<num_blocks;i++){
        uint32_t blk_no=bmap(dir, i, 0);
        if(blk_no==0){
            continue;
        }
        fs_read_block(blk_no, data_block_buf);
        dentry_t *entries=(dentry_t*)data_block_buf;
        for(uint32_t j=0;j<DENTRIES_PER_BLOCK;j++){
            if(entries[j].ino!=0){
                if(strcmp(entries[j].name, ".")!=0&&strcmp(entries[j].name, "..")!=0){
                    return 0;
                }
            }
        }
    }
    return 1;
}

static int resolve_path(const char *path, uint32_t *out_ino){
    if(path==NULL||path[0]=='\0'||out_ino==NULL){
        return -1;
    }
    const char *p=path;
    uint32_t cur_ino=(*p=='/')?ROOT_INO:current_dir_ino;
    char name[MAX_NAME_LEN];
    inode_t cur;
    dentry_t de;
    while(*p!='\0'){
        while(*p=='/'){
            p++;
        }
        if(*p=='\0'){
            break;
        }
        uint32_t len=0;
        while(*p!='\0'&&*p!='/'){
            if(len>=MAX_NAME_LEN-1){
                return -1;
            }
            name[len++]=*p++;
        }
        name[len]='\0';
        read_inode(cur_ino, &cur);
        if(cur.type!=INODE_TYPE_DIR){
            return -1;
        }
        if(dir_lookup(&cur, name, &de)!=0){
            return -1;
        }
        cur_ino=de.ino;
    }
    *out_ino=cur_ino;
    return 0;
}

static int resolve_parent_path(const char *path, uint32_t *parent_ino, char *leaf_name){
    if(path==NULL||path[0]=='\0'||parent_ino==NULL||leaf_name==NULL){
        return -1;
    }
    const char *p=path;
    uint32_t cur_ino=(*p=='/')?ROOT_INO:current_dir_ino;
    char name[MAX_NAME_LEN];
    inode_t cur;
    dentry_t de;
    while(*p!='\0'){
        while(*p=='/'){
            p++;
        }
        if(*p=='\0'){
            break;
        }
        uint32_t len=0;
        while(*p!='\0'&&*p!='/'){
            if(len>=MAX_NAME_LEN-1){
                return -1;
            }
            name[len++]=*p++;
        }
        name[len]='\0';
        while(*p=='/'){
            p++;
        }
        if(*p=='\0'){
            strcpy(leaf_name, name);
            *parent_ino=cur_ino;
            return 0;
        }
        read_inode(cur_ino, &cur);
        if(cur.type!=INODE_TYPE_DIR){
            return -1;
        }
        if(dir_lookup(&cur, name, &de)!=0){
            return -1;
        }
        cur_ino=de.ino;
    }
    return -1;
}
