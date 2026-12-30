#include <os/fs.h>
#include <pgtable.h>
#include <os/kernel.h>
#include <os/string.h>
#include <os/fs_cache.h>
#include <atomic.h>
#include <os/time.h>
#include <printk.h>
#include <os/mm.h>
#include <os/lock.h>


#define PWD_MAX_DEPTH 32

uint8_t sb_buf[FS_BLOCK_SIZE];
uint8_t inode_bitmap_buf[FS_BLOCK_SIZE];
uint8_t block_bitmap_buf[FS_BLOCK_SIZE*BLOCK_BITMAP_BLOCKS];
uint8_t inode_block_buf[FS_BLOCK_SIZE];
uint8_t data_block_buf[FS_BLOCK_SIZE];
uint8_t inode_buf[INODE_SIZE];
uint8_t ino1_buf[FS_BLOCK_SIZE];
uint8_t ino2_buf[FS_BLOCK_SIZE];
uint8_t zero_buf[FS_BLOCK_SIZE];
static uint8_t write_stage_buf[FS_BLOCK_SIZE];

superblock_t superblock;
spin_lock_t fs_lock;
static uint32_t current_dir_ino = ROOT_INO;
static fdesc_t fdesc_table[NUM_FDESCS];
static uint32_t vm_file_ino = 0;
static int fs_initialized=0;
static char pwd_parts[PWD_MAX_DEPTH][MAX_NAME_LEN];


static int dir_add_entry(inode_t *inode, const char *name, uint32_t ino, uint32_t type);
static int resolve_path(const char *path, uint32_t *out_ino);



void fs_raw_read_block(uint32_t blk_no, void *buf)
{
    if (blk_no >= FS_TOTAL_BLOCKS) return;
    uint32_t sector_no = FS_START_SECTOR + blk_no * SECTORS_PER_BLOCK;
    bios_sd_read((unsigned)kva2pa((uintptr_t)buf), SECTORS_PER_BLOCK, sector_no);
}

void fs_raw_write_block(uint32_t blk_no, const void *buf)
{
    if (blk_no >= FS_TOTAL_BLOCKS) return;
    uint32_t sector_no = FS_START_SECTOR + blk_no * SECTORS_PER_BLOCK;
    bios_sd_write((unsigned)kva2pa((uintptr_t)buf), SECTORS_PER_BLOCK, sector_no);
}

void fs_read_block(uint32_t blk_no, void *buf)
{
    fs_cache_read_block(blk_no, buf);
}

void fs_write_block(uint32_t blk_no, const void *buf)
{
    fs_cache_write_block(blk_no, buf);
}

void sync_superblock(void)
{
    memset(sb_buf, 0, FS_BLOCK_SIZE);
    memcpy(sb_buf, (const uint8_t *)&superblock, sizeof(superblock_t));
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
    fs_read_block(INODE_TABLE_OFFSET+inode_no/INODES_PER_BLOCK, inode_block_buf);
    memset(inode_block_buf+(inode_no%INODES_PER_BLOCK)*INODE_SIZE, 0, INODE_SIZE);
    fs_write_block(INODE_TABLE_OFFSET+inode_no/INODES_PER_BLOCK, inode_block_buf);
    superblock.used_inode_count--;
    inode_bitmap_buf[inode_no/8]&=~(1<<(inode_no%8));
    fs_write_block(INODE_BITMAP_OFFSET, inode_bitmap_buf);
    sync_superblock();
    inode_cache_invalidate(inode_no);
}

static void read_inode(uint32_t inode_no, inode_t *inode){
    if(inode_no<=0||inode_no>=FS_INODE_NUM){
        return;
    }
    if(inode_cache_get(inode_no, inode)==0){
        return;
    }
    fs_read_block(INODE_TABLE_OFFSET+inode_no/INODES_PER_BLOCK, inode_block_buf);
    memcpy((uint8_t *)inode, inode_block_buf+(inode_no%INODES_PER_BLOCK)*INODE_SIZE, sizeof(inode_t));
    inode_cache_put(inode);
}

static void write_inode(uint32_t inode_no, inode_t *inode){
    if(inode_no<=0||inode_no>=FS_INODE_NUM){
        return;
    }
    fs_read_block(INODE_TABLE_OFFSET+inode_no/INODES_PER_BLOCK, inode_block_buf);
    memcpy(inode_block_buf+(inode_no%INODES_PER_BLOCK)*INODE_SIZE, (const uint8_t *)inode, sizeof(inode_t));
    fs_write_block(INODE_TABLE_OFFSET+inode_no/INODES_PER_BLOCK, inode_block_buf);
    inode_cache_put(inode);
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

static int load_vm_config_locked(void){
    if(vm_file_ino==0){
        if(resolve_path("/proc/sys/vm", &vm_file_ino)!=0){
            vm_file_ino=0;
            return -1;
        }
    }
    inode_t vm_inode;
    read_inode(vm_file_ino, &vm_inode);
    if(vm_inode.type!=INODE_TYPE_FILE || vm_inode.size==0){
        return -1;
    }
    uint32_t blk_no=bmap(&vm_inode, 0, 0);
    if(blk_no==0){
        return -1;
    }
    fs_read_block(blk_no, data_block_buf);
    uint32_t len=(vm_inode.size>FS_BLOCK_SIZE)?FS_BLOCK_SIZE:(uint32_t)vm_inode.size;
    return fs_cache_apply_vm_config((const char *)data_block_buf, len);
}

static void create_proc_sys_vm_locked(void){
    uint64_t now=get_ticks();
    inode_t root_inode;
    read_inode(ROOT_INO, &root_inode);

    /* /proc */
    uint32_t proc_ino=alloc_inode();
    if(proc_ino==0){
        return;
    }
    inode_t proc_inode;
    memset(&proc_inode, 0, sizeof(inode_t));
    proc_inode.ino=proc_ino;
    proc_inode.type=INODE_TYPE_DIR;
    proc_inode.mode=0755;
    proc_inode.nlinks=2;
    proc_inode.atime=now;
    proc_inode.mtime=now;
    proc_inode.ctime=now;
    dir_add_entry(&proc_inode, ".", proc_ino, INODE_TYPE_DIR);
    dir_add_entry(&proc_inode, "..", ROOT_INO, INODE_TYPE_DIR);
    write_inode(proc_ino, &proc_inode);
    root_inode.nlinks++;
    dir_add_entry(&root_inode, "proc", proc_ino, INODE_TYPE_DIR);

    /* /proc/sys */
    uint32_t sys_ino=alloc_inode();
    if(sys_ino==0){
        return;
    }
    inode_t sys_inode;
    memset(&sys_inode, 0, sizeof(inode_t));
    sys_inode.ino=sys_ino;
    sys_inode.type=INODE_TYPE_DIR;
    sys_inode.mode=0755;
    sys_inode.nlinks=2;
    sys_inode.atime=now;
    sys_inode.mtime=now;
    sys_inode.ctime=now;
    dir_add_entry(&sys_inode, ".", sys_ino, INODE_TYPE_DIR);
    dir_add_entry(&sys_inode, "..", proc_ino, INODE_TYPE_DIR);
    write_inode(sys_ino, &sys_inode);
    proc_inode.nlinks++;
    dir_add_entry(&proc_inode, "sys", sys_ino, INODE_TYPE_DIR);

    /* /proc/sys/vm */
    uint32_t vm_ino=alloc_inode();
    if(vm_ino==0){
        return;
    }
    inode_t vm_inode;
    memset(&vm_inode, 0, sizeof(inode_t));
    vm_inode.ino=vm_ino;
    vm_inode.type=INODE_TYPE_FILE;
    vm_inode.mode=0644;
    vm_inode.nlinks=1;
    vm_inode.atime=now;
    vm_inode.mtime=now;
    vm_inode.ctime=now;
    const char *def_cfg="page_cache_policy = write back\nwrite_back_freq = 30\n";
    uint32_t cfg_len=strlen(def_cfg);
    uint32_t blk_no=bmap(&vm_inode, 0, 1);
    if(blk_no!=0){
        memset(data_block_buf, 0, FS_BLOCK_SIZE);
        memcpy(data_block_buf, (const uint8_t *)def_cfg, cfg_len);
        fs_write_block(blk_no, data_block_buf);
        vm_inode.size=cfg_len;
    }
    write_inode(vm_ino, &vm_inode);
    dir_add_entry(&sys_inode, "vm", vm_ino, INODE_TYPE_FILE);
    vm_file_ino=vm_ino;
}

int do_mkfs(void)
{
    spin_lock_acquire(&fs_lock);
    printk("[FS] Start initialize filesystem!\n");
    printk("[FS] Setting superblock...\n");

    fs_cache_init();
    vm_file_ino=0;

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
    memset(fdesc_table, 0, sizeof(fdesc_table));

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
        spin_lock_release(&fs_lock);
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

    create_proc_sys_vm_locked();
    fs_cache_flush_all();
    fs_initialized=1;

    spin_lock_release(&fs_lock);
    return 0;
}

void init_fs(){
    spin_lock_init(&fs_lock);
    fs_cache_init();
    memset(&superblock, 0, sizeof(superblock));
    fs_read_block(SUPERBLOCK_OFFSET, sb_buf);
    memcpy((uint8_t *)&superblock, sb_buf, sizeof(superblock_t));
    if(superblock.magic!=MAGIC_NUMBER){
        fs_read_block(SUPERBLOCK_BACKUP_OFFSET, sb_buf);
        memcpy((uint8_t *)&superblock, sb_buf, sizeof(superblock_t));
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
    vm_file_ino=0;
    load_vm_config_locked();
    fs_initialized=1;
}

int do_statfs(void){
    spin_lock_acquire(&fs_lock);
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

    spin_lock_release(&fs_lock);

    return 0;
}

static int dir_lookup(inode_t *dir, const char *name, dentry_t *out){
    if(name==NULL||name[0]=='\0'||strlen(name)>=MAX_NAME_LEN){
        return -1;
    }

    if(dir->type!=INODE_TYPE_DIR){
        return -1;
    }
    
    if(dentry_cache_lookup(dir->ino,name,out)==0){
        return 0;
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
                    memcpy((uint8_t *)out, (const uint8_t *)&entries[j], sizeof(dentry_t));
                }
                dentry_cache_insert(dir->ino,name,entries[j].ino,entries[j].type);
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
            dentry_cache_insert(inode->ino,name,ino,type);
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
    dentry_cache_insert(inode->ino,name,ino,type);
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
                dentry_cache_remove(dir->ino,name);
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

int do_mkdir(char *path){
    if(path==NULL){
        return -1;
    }
    char kpath[MAX_PATH_LEN];
    if(copy_user_string(kpath, path, MAX_PATH_LEN)!=0){
        return -1;
    }

    if(kpath[0]=='\0'){
        return -1;
    }

    spin_lock_acquire(&fs_lock);
    uint32_t parent_ino;
    char leaf_name[MAX_NAME_LEN];
    if(resolve_parent_path(kpath, &parent_ino, leaf_name)!=0){
        spin_lock_release(&fs_lock);
        return -1;
    }
    inode_t parent_inode;
    read_inode(parent_ino, &parent_inode);
    if(parent_inode.type!=INODE_TYPE_DIR){
        spin_lock_release(&fs_lock);
        return -1;
    }
    dentry_t de;
    if(dir_lookup(&parent_inode, leaf_name, &de)==0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    if(strcmp(leaf_name, ".")==0||strcmp(leaf_name, "..")==0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    uint32_t new_ino=alloc_inode();
    if(new_ino==0){
        spin_lock_release(&fs_lock);
        return -1;
    }
    inode_t new_inode;
    memset(&new_inode, 0, sizeof(inode_t));
    new_inode.ino=new_ino;
    new_inode.type=INODE_TYPE_DIR;
    new_inode.mode=0755;
    new_inode.nlinks=2; 
    uint64_t now=get_ticks();
    new_inode.atime=now;
    new_inode.mtime=now;
    new_inode.ctime=now;
    dir_add_entry(&new_inode, ".", new_ino, INODE_TYPE_DIR);
    dir_add_entry(&new_inode, "..", parent_ino, INODE_TYPE_DIR);
    write_inode(new_ino,&new_inode);
    parent_inode.nlinks++;
    if(dir_add_entry(&parent_inode, leaf_name, new_ino, INODE_TYPE_DIR)!=0){
        free_inode_blocks(&new_inode);
        free_inode(new_ino);
        parent_inode.nlinks--;
        write_inode(parent_ino, &parent_inode);
        spin_lock_release(&fs_lock);
        return -1;
    }

    spin_lock_release(&fs_lock);
    return 0;
}

int do_rmdir(char *path){
    if(path==NULL){
        return -1;
    }
    char kpath[MAX_PATH_LEN];
    if(copy_user_string(kpath, path, MAX_PATH_LEN)!=0){
        return -1;
    }

    if(kpath[0]=='\0'){
        return -1;
    }

    spin_lock_acquire(&fs_lock);
    uint32_t parent_ino;
    char leaf_name[MAX_NAME_LEN];
    if(resolve_parent_path(kpath, &parent_ino, leaf_name)!=0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    if(strcmp(leaf_name, ".")==0||strcmp(leaf_name, "..")==0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    inode_t parent_inode;
    read_inode(parent_ino, &parent_inode);
    if(parent_inode.type!=INODE_TYPE_DIR){
        spin_lock_release(&fs_lock);
        return -1;
    }
    dentry_t de;
    if(dir_lookup(&parent_inode, leaf_name, &de)!=0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    if(de.ino==ROOT_INO || de.ino==current_dir_ino){
        spin_lock_release(&fs_lock);
        return -1;
    }

    inode_t target_inode;
    read_inode(de.ino, &target_inode);
    if(target_inode.type!=INODE_TYPE_DIR){
        spin_lock_release(&fs_lock);
        return -1;
    }
    if(!dir_is_empty(&target_inode)){
        spin_lock_release(&fs_lock);
        return -1;
    }
    dir_remove_entry(&parent_inode, leaf_name);
    parent_inode.nlinks--;
    free_inode_blocks(&target_inode);
    free_inode(target_inode.ino);
    write_inode(parent_ino, &parent_inode);
    spin_lock_release(&fs_lock);
    return 0;
}

int do_cd(char *path){
    spin_lock_acquire(&fs_lock);
    if(path==NULL){
        current_dir_ino=ROOT_INO;
        spin_lock_release(&fs_lock);
        return 0;
    }
    char kpath[MAX_PATH_LEN];
    if(copy_user_string(kpath, path, MAX_PATH_LEN)!=0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    if(kpath[0]=='\0'){
        current_dir_ino=ROOT_INO;
        spin_lock_release(&fs_lock);
        return 0;
    }
    
    uint32_t target_ino;
    if(resolve_path(kpath, &target_ino)!=0){
        spin_lock_release(&fs_lock);
        return -1;
    }
    inode_t target_inode;
    read_inode(target_ino, &target_inode);
    if(target_inode.type!=INODE_TYPE_DIR){
        spin_lock_release(&fs_lock);
        return -1;
    }
    current_dir_ino=target_ino;
    spin_lock_release(&fs_lock);
    return 0;
}

int do_ls(char *path, int option){
    spin_lock_acquire(&fs_lock);

    uint32_t target_ino;
    char kpath[MAX_PATH_LEN];
    kpath[0]='\0';

    if(path==NULL){
        target_ino=current_dir_ino;
    }else{
        if(copy_user_string(kpath, path, MAX_PATH_LEN)!=0){
            spin_lock_release(&fs_lock);
            return -1;
        }
        if(kpath[0]=='\0'){
            target_ino=current_dir_ino;
        }else{
            if(resolve_path(kpath, &target_ino)!=0){
                spin_lock_release(&fs_lock);
                return -1;
            }
        }
    }

    inode_t target_inode;
    read_inode(target_ino, &target_inode);

    if(target_inode.type==INODE_TYPE_FILE){
        if(option==0){
            printk("%s\n", kpath);
        }else{
            printk("type=FILE  ino=%u  nlinks=%u  size=%luB  name=%s\n",
                target_inode.ino, target_inode.nlinks, target_inode.size, kpath);
        }
        spin_lock_release(&fs_lock);
        return 0;
    }

    if(target_inode.type!=INODE_TYPE_DIR){
        if(option==0){
            printk("%s\n", kpath);
        }else{
            printk("type=UNKNOWN  ino=%u  nlinks=%u  size=%luB  name=%s\n",
                target_inode.ino, target_inode.nlinks, target_inode.size, kpath);
        }
    }

    if(target_inode.type!=INODE_TYPE_DIR && target_inode.type!=INODE_TYPE_FILE){
        spin_lock_release(&fs_lock);
        return -1;
    }

    if(target_inode.size==0){
        spin_lock_release(&fs_lock);
        return 0;
    }

    uint32_t num_blocks=(target_inode.size+FS_BLOCK_SIZE-1)/FS_BLOCK_SIZE;
    for(uint32_t i=0;i<num_blocks;i++){
        uint32_t blk_no=bmap(&target_inode, i, 0);
        if(blk_no==0){
            continue;
        }
        fs_read_block(blk_no, data_block_buf);
        dentry_t *entries=(dentry_t*)data_block_buf;
        for(uint32_t j=0;j<DENTRIES_PER_BLOCK;j++){
            if(entries[j].ino==0){
                continue;
            }
            if(option==0){
                printk("%s\n", entries[j].name);
            }else{
                inode_t child_ind;
                read_inode(entries[j].ino, &child_ind);
                const char *type_str=(child_ind.type==INODE_TYPE_DIR)?"DIR ":"FILE";
                printk("type=%s  ino=%u  nlinks=%u  size=%luB  name=%s\n",
                    type_str, child_ind.ino, child_ind.nlinks, child_ind.size, entries[j].name);
            }
        }
    }
    spin_lock_release(&fs_lock);
    return 0;
}

int do_touch(char *path){
    if(path==NULL){
        return -1;
    }
    char kpath[MAX_PATH_LEN];
    if(copy_user_string(kpath, path, MAX_PATH_LEN)!=0){
        return -1;
    }

    if(kpath[0]=='\0'){
        return -1;
    }

    spin_lock_acquire(&fs_lock);
    uint32_t parent_ino;
    char leaf_name[MAX_NAME_LEN];
    if(resolve_parent_path(kpath, &parent_ino, leaf_name)!=0){
        spin_lock_release(&fs_lock);
        return -1;
    }
    inode_t parent_inode;
    read_inode(parent_ino, &parent_inode);
    if(parent_inode.type!=INODE_TYPE_DIR){
        spin_lock_release(&fs_lock);
        return -1;
    }
    dentry_t de;
    if(dir_lookup(&parent_inode, leaf_name, &de)==0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    if(strcmp(leaf_name, ".")==0||strcmp(leaf_name, "..")==0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    uint32_t new_ino=alloc_inode();
    if(new_ino==0){
        spin_lock_release(&fs_lock);
        return -1;
    }
    inode_t new_inode;
    memset(&new_inode, 0, sizeof(inode_t));
    new_inode.ino=new_ino;
    new_inode.type=INODE_TYPE_FILE;
    new_inode.mode=0644;
    new_inode.nlinks=1; 
    uint64_t now=get_ticks();
    new_inode.atime=now;
    new_inode.mtime=now;
    new_inode.ctime=now;
    write_inode(new_ino, &new_inode);
    if(dir_add_entry(&parent_inode, leaf_name, new_ino, INODE_TYPE_FILE)){
        free_inode(new_ino);
        spin_lock_release(&fs_lock);
        return -1;
    }
    spin_lock_release(&fs_lock);
    return 0;
}

int do_open(char *path,int mode){
    if(path==NULL){
        return -1;
    }
    if(mode<1 || mode >3){
        return -1;
    }

    char kpath[MAX_PATH_LEN];
    if(copy_user_string(kpath, path, MAX_PATH_LEN)!=0){
        return -1;
    }

    if(kpath[0]=='\0'){
        return -1;
    }

    spin_lock_acquire(&fs_lock);
    uint32_t target_ino;
    if(resolve_path(kpath, &target_ino)!=0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    inode_t target_inode;
    read_inode(target_ino, &target_inode);
    if(target_inode.type!=INODE_TYPE_FILE){
        spin_lock_release(&fs_lock);
        return -1;
    }

    for(int i=0;i<NUM_FDESCS;i++){
        if(fdesc_table[i].valid==0){
            fdesc_table[i].valid=1;
            fdesc_table[i].mode=mode;
            fdesc_table[i].r_pos=0;
            fdesc_table[i].w_pos=0;
            fdesc_table[i].ino=target_ino;
            spin_lock_release(&fs_lock);
            return i;
        }
    }
    spin_lock_release(&fs_lock);
    return -1;
}

int do_read(int fd,char *buff,int length){
    if(fd<0 || fd>=NUM_FDESCS || buff==NULL || length<0){
        return -1;
    }

    spin_lock_acquire(&fs_lock);
    fdesc_t *fdesc=&fdesc_table[fd];
    if(fdesc->valid==0 || (fdesc->mode!=O_RDONLY && fdesc->mode!=O_RDWR)){
        spin_lock_release(&fs_lock);
        return -1;
    }

    if(length==0){
        spin_lock_release(&fs_lock);
        return 0;
    }

    inode_t inode;
    read_inode(fdesc->ino, &inode);
    if(inode.type!=INODE_TYPE_FILE){
        spin_lock_release(&fs_lock);
        return -1;
    }

    if(fdesc->r_pos>=inode.size){
        spin_lock_release(&fs_lock);
        return 0;
    }

    uint32_t bytes_read = 0;
    while (bytes_read < (uint32_t)length && fdesc->r_pos < inode.size) {
        uint32_t logical_block_no=fdesc->r_pos/FS_BLOCK_SIZE;
        uint32_t block_offset=fdesc->r_pos%FS_BLOCK_SIZE;

        uint64_t bytes_to_copy=(uint64_t)length-bytes_read;
        if(bytes_to_copy>FS_BLOCK_SIZE-block_offset){
            bytes_to_copy=FS_BLOCK_SIZE-block_offset;
        }
        if(bytes_to_copy>inode.size-fdesc->r_pos) {
            bytes_to_copy=inode.size-fdesc->r_pos;
        }

        uint32_t blk_no=bmap(&inode,logical_block_no,0);
        int copy_ret;
        if(blk_no==0){
            copy_ret=copy_to_user(buff+bytes_read,zero_buf,(uint32_t)bytes_to_copy);
        }else{
            fs_read_block(blk_no,data_block_buf);
            copy_ret=copy_to_user(buff+bytes_read, data_block_buf+block_offset,(uint32_t)bytes_to_copy);
        }
        if(copy_ret!=0){
            spin_lock_release(&fs_lock);
            return (bytes_read>0)?(int)bytes_read:-1;
        }

        bytes_read+=(uint32_t)bytes_to_copy;
        fdesc->r_pos+=bytes_to_copy;
    }

    spin_lock_release(&fs_lock);
    return (int)bytes_read;
}

int do_write(int fd,char *buff,int length){
    if(fd<0 || fd>=NUM_FDESCS || buff==NULL || length<0){
        return -1;
    }

    spin_lock_acquire(&fs_lock);
    fdesc_t *fdesc=&fdesc_table[fd];
    if(fdesc->valid==0 || (fdesc->mode!=O_WRONLY && fdesc->mode!=O_RDWR)){
        spin_lock_release(&fs_lock);
        return -1;
    }

    if(length==0){
        spin_lock_release(&fs_lock);
        return 0;
    }

    inode_t inode;
    read_inode(fdesc->ino, &inode);
    if(inode.type!=INODE_TYPE_FILE){
        spin_lock_release(&fs_lock);
        return -1;
    }

    uint32_t bytes_written = 0;
    while (bytes_written < (uint32_t)length) {
        uint32_t logical_block_no=fdesc->w_pos/FS_BLOCK_SIZE;
        uint32_t block_offset=fdesc->w_pos%FS_BLOCK_SIZE;

        uint64_t bytes_to_copy=(uint64_t)length-bytes_written;
        if(bytes_to_copy>FS_BLOCK_SIZE-block_offset){
            bytes_to_copy=FS_BLOCK_SIZE-block_offset;
        }

        if(copy_from_user(write_stage_buf,buff+bytes_written,(uint32_t)bytes_to_copy)!=0){
            break;
        }
        uint32_t blk_no=bmap(&inode,logical_block_no,1);
        if(blk_no==0){
            break;
        }
        if(block_offset!=0 || bytes_to_copy<FS_BLOCK_SIZE){
            fs_read_block(blk_no,data_block_buf);
        }
        memcpy(data_block_buf+block_offset,write_stage_buf,(uint32_t)bytes_to_copy);
        fs_write_block(blk_no,data_block_buf);

        bytes_written+=(uint32_t)bytes_to_copy;
        fdesc->w_pos+=bytes_to_copy;
    }

    if(bytes_written==0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    if(fdesc->w_pos>inode.size){
        inode.size=fdesc->w_pos;
    }
    inode.mtime=get_ticks();
    write_inode(inode.ino, &inode);

    if(vm_file_ino!=0 && inode.ino==vm_file_ino){
        load_vm_config_locked();
    }
    spin_lock_release(&fs_lock);
    return (int)bytes_written;
}

int do_close(int fd){
    if(fd<0 || fd>=NUM_FDESCS){
        return -1;
    }

    spin_lock_acquire(&fs_lock);
    fdesc_t *fdesc=&fdesc_table[fd];
    if(fdesc->valid==0){
        spin_lock_release(&fs_lock);
        return -1;
    }
    fdesc->valid=0;
    spin_lock_release(&fs_lock);
    return 0;
}

int do_cat(char *path){
    if(path==NULL){
        return -1;
    }
    char kpath[MAX_PATH_LEN];
    if(copy_user_string(kpath, path, MAX_PATH_LEN)!=0){
        return -1;
    }

    if(kpath[0]=='\0'){
        return -1;
    }

    spin_lock_acquire(&fs_lock);
    uint32_t target_ino;
    if(resolve_path(kpath, &target_ino)!=0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    inode_t target_inode;
    read_inode(target_ino, &target_inode);
    if(target_inode.type!=INODE_TYPE_FILE){
        spin_lock_release(&fs_lock);
        return -1;
    }

    uint32_t num_blocks=(target_inode.size+FS_BLOCK_SIZE-1)/FS_BLOCK_SIZE;
    for(uint32_t i=0;i<num_blocks;i++){
        uint32_t blk_no=bmap(&target_inode, i, 0);
        if(blk_no==0){
            continue;
        }
        fs_read_block(blk_no, data_block_buf);
        uint64_t bytes_to_print=target_inode.size-i*FS_BLOCK_SIZE;
        if(bytes_to_print>FS_BLOCK_SIZE){
            bytes_to_print=FS_BLOCK_SIZE;
        }
        for(uint64_t j=0; j<bytes_to_print;j++) 
        printk("%c", data_block_buf[j]);
    }
    spin_lock_release(&fs_lock);
    return 0;
}

int do_ln(char *src_path,char *dst_path){
    if(src_path==NULL || dst_path==NULL){
        return -1;
    }
    char ksrc_path[MAX_PATH_LEN];
    char kdst_path[MAX_PATH_LEN];
    if(copy_user_string(ksrc_path, src_path, MAX_PATH_LEN)!=0){
        return -1;
    }
    if(copy_user_string(kdst_path, dst_path, MAX_PATH_LEN)!=0){
        return -1;
    }

    if(ksrc_path[0]=='\0' || kdst_path[0]=='\0'){
        return -1;
    }

    spin_lock_acquire(&fs_lock);
    uint32_t src_ino;
    if(resolve_path(ksrc_path, &src_ino)!=0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    inode_t src_inode;
    read_inode(src_ino, &src_inode);
    if(src_inode.type!=INODE_TYPE_FILE){
        spin_lock_release(&fs_lock);
        return -1;
    }

    uint32_t dst_ino;
    char leaf_name[MAX_NAME_LEN];
    if(resolve_parent_path(kdst_path, &dst_ino, leaf_name)!=0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    if(strcmp(leaf_name, ".")==0||strcmp(leaf_name, "..")==0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    inode_t parent_inode;
    read_inode(dst_ino, &parent_inode);
    if(parent_inode.type!=INODE_TYPE_DIR){
        spin_lock_release(&fs_lock);
        return -1;
    }

    if(dir_lookup(&parent_inode, leaf_name, NULL)==0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    parent_inode.mtime=get_ticks();

    if(dir_add_entry(&parent_inode, leaf_name, src_ino, INODE_TYPE_FILE)){
        spin_lock_release(&fs_lock);
        return -1;
    }

    src_inode.nlinks++;
    src_inode.ctime=get_ticks();
    write_inode(src_ino, &src_inode);
    spin_lock_release(&fs_lock);
    return 0;

}

int do_rm(char *path){
    if(path==NULL){
        return -1;
    }
    char kpath[MAX_PATH_LEN];
    if(copy_user_string(kpath, path, MAX_PATH_LEN)!=0){
        return -1;
    }

    if(kpath[0]=='\0'){
        return -1;
    }

    spin_lock_acquire(&fs_lock);
    uint32_t parent_ino;
    char leaf_name[MAX_NAME_LEN];
    if(resolve_parent_path(kpath, &parent_ino, leaf_name)!=0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    inode_t parent_inode;
    read_inode(parent_ino, &parent_inode);
    if(parent_inode.type!=INODE_TYPE_DIR){
        spin_lock_release(&fs_lock);
        return -1;
    }
    dentry_t de;
    if(dir_lookup(&parent_inode, leaf_name, &de)!=0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    inode_t target_inode;
    read_inode(de.ino, &target_inode);
    if(target_inode.type!=INODE_TYPE_FILE){
        spin_lock_release(&fs_lock);
        return -1;
    }

    dir_remove_entry(&parent_inode, leaf_name);
    parent_inode.mtime=get_ticks();
    write_inode(parent_ino, &parent_inode);

    if(target_inode.nlinks>0)
    target_inode.nlinks--;
    target_inode.ctime=get_ticks();
    write_inode(target_inode.ino, &target_inode);

    if(target_inode.nlinks==0){
        free_inode_blocks(&target_inode);
        free_inode(target_inode.ino);
        for(int i=0;i<NUM_FDESCS;i++){
            if(fdesc_table[i].valid && fdesc_table[i].ino==target_inode.ino){
                fdesc_table[i].valid=0;
            }
        }
    }
    
    spin_lock_release(&fs_lock);
    return 0;
}

int do_lseek(int fd,int offset,int whence){
    if(fd<0 || fd>=NUM_FDESCS){
        return -1;
    }

    spin_lock_acquire(&fs_lock);
    fdesc_t *fdesc=&fdesc_table[fd];
    if(fdesc->valid==0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    inode_t inode;
    read_inode(fdesc->ino, &inode);
    if(inode.type!=INODE_TYPE_FILE){
        spin_lock_release(&fs_lock);
        return -1;
    }

    int64_t new_pos;
    switch(whence){
        case SEEK_SET:
            new_pos=offset;
            break;
        case SEEK_CUR:
            new_pos = (int64_t)((fdesc->mode == O_RDONLY)?fdesc->r_pos : 
                                                            fdesc->w_pos) + (int64_t)offset;
            break;
        case SEEK_END:
            new_pos=(int64_t)inode.size+offset;
            break;
        default:
            spin_lock_release(&fs_lock);
            return -1;
    }

    if(new_pos<0 || new_pos>(int64_t)0x7fffffff || (uint64_t)new_pos>(uint64_t)FS_TOTAL_BLOCKS*FS_BLOCK_SIZE){
        spin_lock_release(&fs_lock);
        return -1;
    }

    fdesc->r_pos=(uint64_t)new_pos;
    fdesc->w_pos=(uint64_t)new_pos;

    spin_lock_release(&fs_lock);
    return (int)new_pos;
}

void fs_cache_timer_tick(void){
    if(!fs_initialized){
        return;
    }
    if(!fs_cache_need_flush()){
        return;
    }
    if(atomic_swap(LOCKED, (ptr_t)&fs_lock.status)==UNLOCKED){
        fs_cache_flush_all();
        spin_lock_release(&fs_lock);
    }
}

int do_fs_sync(int cmd){
    spin_lock_acquire(&fs_lock);
    if(cmd==0){
        fs_cache_flush_all();
        load_vm_config_locked();
    }else if(cmd==1){
        fs_cache_set_enabled(1);
    }else if(cmd==2){
        fs_cache_flush_all();
        fs_cache_set_enabled(0);
    }else if(cmd==3){
        fs_cache_flush_all();
        fs_cache_invalidate_all();
    }else{
        spin_lock_release(&fs_lock);
        return -1;
    }
    spin_lock_release(&fs_lock);
    return 0;
}


static int dir_find_name_by_ino(inode_t *dir, uint32_t target_ino, char *name_out){
    uint32_t num_blocks=(dir->size+FS_BLOCK_SIZE-1)/FS_BLOCK_SIZE;
    for(uint32_t i=0;i<num_blocks;i++){
        uint32_t blk_no=bmap(dir, i, 0);
        if(blk_no==0){
            continue;
        }
        fs_read_block(blk_no, data_block_buf);
        dentry_t *entries=(dentry_t *)data_block_buf;
        for(uint32_t j=0;j<DENTRIES_PER_BLOCK;j++){
            if(entries[j].ino==target_ino){
                if(strcmp(entries[j].name, ".")==0 || strcmp(entries[j].name, "..")==0){
                    continue;
                }
                strcpy(name_out, entries[j].name);
                return 0;
            }
        }
    }
    return -1;
}

static int dir_update_dotdot(inode_t *dir, uint32_t new_parent_ino){
    uint32_t num_blocks=(dir->size+FS_BLOCK_SIZE-1)/FS_BLOCK_SIZE;
    for(uint32_t i=0;i<num_blocks;i++){
        uint32_t blk_no=bmap(dir, i, 0);
        if(blk_no==0){
            continue;
        }
        fs_read_block(blk_no, data_block_buf);
        dentry_t *entries=(dentry_t *)data_block_buf;
        for(uint32_t j=0;j<DENTRIES_PER_BLOCK;j++){
            if(entries[j].ino!=0 && strcmp(entries[j].name, "..")==0){
                entries[j].ino=new_parent_ino;
                fs_write_block(blk_no, data_block_buf);
                dentry_cache_insert(dir->ino, "..", new_parent_ino, INODE_TYPE_DIR);
                dir->mtime=get_ticks();
                write_inode(dir->ino, dir);
                return 0;
            }
        }
    }
    return -1;
}

static int is_ancestor_dir(uint32_t ancestor_ino, uint32_t node_ino){
    uint32_t cur=node_ino;
    for(int depth=0;depth<PWD_MAX_DEPTH;depth++){
        if(cur==ancestor_ino){
            return 1;
        }
        if(cur==ROOT_INO){
            return 0;
        }
        inode_t cur_inode;
        read_inode(cur, &cur_inode);
        if(cur_inode.type!=INODE_TYPE_DIR){
            return 0;
        }
        dentry_t de;
        if(dir_lookup(&cur_inode, "..", &de)!=0){
            return 0;
        }
        if(de.ino==cur){
            return 0;
        }
        cur=de.ino;
    }
    return 1;
}

static int is_protected_system_ino(uint32_t ino){
    if(ino==ROOT_INO || (vm_file_ino!=0 && ino==vm_file_ino)){
        return 1;
    }
    uint32_t proc_ino=0, sys_ino=0;
    if(resolve_path("/proc", &proc_ino)==0 && ino==proc_ino){
        return 1;
    }
    if(resolve_path("/proc/sys", &sys_ino)==0 && ino==sys_ino){
        return 1;
    }
    return 0;
}

int do_pwd(char *buf, int size){
    if(buf!=NULL && size<=0){
        return -1;
    }

    spin_lock_acquire(&fs_lock);
    char kpath[MAX_PATH_LEN];
    if(current_dir_ino==ROOT_INO){
        strcpy(kpath, "/");
    }else{
        int depth=0;
        uint32_t cur_ino=current_dir_ino;
        while(cur_ino!=ROOT_INO){
            if(depth>=PWD_MAX_DEPTH){
                spin_lock_release(&fs_lock);
                return -1;
            }
            inode_t cur_inode;
            read_inode(cur_ino, &cur_inode);
            if(cur_inode.type!=INODE_TYPE_DIR){
                spin_lock_release(&fs_lock);
                return -1;
            }
            dentry_t parent_de;
            if(dir_lookup(&cur_inode, "..", &parent_de)!=0){
                spin_lock_release(&fs_lock);
                return -1;
            }
            inode_t parent_inode;
            read_inode(parent_de.ino, &parent_inode);
            if(dir_find_name_by_ino(&parent_inode, cur_ino, pwd_parts[depth])!=0){
                spin_lock_release(&fs_lock);
                return -1;
            }
            depth++;
            cur_ino=parent_de.ino;
        }

        uint32_t pos=0;
        for(int i=depth-1;i>=0;i--){
            uint32_t plen=(uint32_t)strlen(pwd_parts[i]);
            if(pos+1+plen>=MAX_PATH_LEN){
                spin_lock_release(&fs_lock);
                return -1;
            }
            kpath[pos++]='/';
            memcpy((uint8_t *)(kpath+pos), (const uint8_t *)pwd_parts[i], plen);
            pos+=plen;
        }
        kpath[pos]='\0';
    }

    if(buf==NULL){
        printk("%s\n", kpath);
        spin_lock_release(&fs_lock);
        return 0;
    }

    uint32_t out_len=(uint32_t)strlen(kpath)+1;
    if((int)out_len>size){
        spin_lock_release(&fs_lock);
        return -1;
    }
    if(copy_to_user(buf, kpath, out_len)!=0){
        spin_lock_release(&fs_lock);
        return -1;
    }
    spin_lock_release(&fs_lock);
    return 0;
}

int do_mv(char *src_path, char *dst_path){
    if(src_path==NULL || dst_path==NULL){
        return -1;
    }
    char ksrc[MAX_PATH_LEN];
    char kdst[MAX_PATH_LEN];
    if(copy_user_string(ksrc, src_path, MAX_PATH_LEN)!=0 ||
       copy_user_string(kdst, dst_path, MAX_PATH_LEN)!=0){
        return -1;
    }
    if(ksrc[0]=='\0' || kdst[0]=='\0'){
        return -1;
    }

    spin_lock_acquire(&fs_lock);

    /* 1. Resolve source parent & entry */
    uint32_t src_parent_ino;
    char src_name[MAX_NAME_LEN];
    if(resolve_parent_path(ksrc, &src_parent_ino, src_name)!=0){
        spin_lock_release(&fs_lock);
        return -1;
    }
    if(strcmp(src_name, ".")==0 || strcmp(src_name, "..")==0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    inode_t src_parent;
    read_inode(src_parent_ino, &src_parent);
    if(src_parent.type!=INODE_TYPE_DIR){
        spin_lock_release(&fs_lock);
        return -1;
    }

    dentry_t src_de;
    if(dir_lookup(&src_parent, src_name, &src_de)!=0){
        spin_lock_release(&fs_lock);
        return -1;
    }
    uint32_t src_ino=src_de.ino;
    if(is_protected_system_ino(src_ino)){
        spin_lock_release(&fs_lock);
        return -1;
    }

    inode_t src_inode;
    read_inode(src_ino, &src_inode);
    if(src_inode.type!=INODE_TYPE_FILE && src_inode.type!=INODE_TYPE_DIR){
        spin_lock_release(&fs_lock);
        return -1;
    }

    /* 2. Determine destination parent & leaf name:
     *    - If dst exists and is a directory, move into it using src_name.
     *    - If dst exists and is same inode/path (no-op), return 0.
     *    - If dst exists and is another file, refuse overwrite (-1).
     *    - Otherwise resolve dst parent + leaf name.
     */
    uint32_t dst_parent_ino;
    char dst_name[MAX_NAME_LEN];
    uint32_t existing_dst_ino=0;

    if(resolve_path(kdst, &existing_dst_ino)==0){
        inode_t existing_dst;
        read_inode(existing_dst_ino, &existing_dst);
        if(existing_dst.type==INODE_TYPE_DIR){
            if(existing_dst_ino==src_ino){
                spin_lock_release(&fs_lock);
                return 0;
            }
            dst_parent_ino=existing_dst_ino;
            strcpy(dst_name, src_name);
        }else{
            /* Refuse overwriting an existing file; same exact path is a no-op */
            uint32_t tmp_p;
            char tmp_n[MAX_NAME_LEN];
            if(resolve_parent_path(kdst, &tmp_p, tmp_n)==0 &&
               tmp_p==src_parent_ino && strcmp(tmp_n, src_name)==0){
                spin_lock_release(&fs_lock);
                return 0;
            }
            spin_lock_release(&fs_lock);
            return -1;
        }
    }else{
        if(resolve_parent_path(kdst, &dst_parent_ino, dst_name)!=0){
            spin_lock_release(&fs_lock);
            return -1;
        }
        if(strcmp(dst_name, ".")==0 || strcmp(dst_name, "..")==0){
            spin_lock_release(&fs_lock);
            return -1;
        }
    }

    /* No-op if moving to exact same parent and same name */
    if(dst_parent_ino==src_parent_ino && strcmp(dst_name, src_name)==0){
        spin_lock_release(&fs_lock);
        return 0;
    }

    inode_t dst_parent;
    read_inode(dst_parent_ino, &dst_parent);
    if(dst_parent.type!=INODE_TYPE_DIR){
        spin_lock_release(&fs_lock);
        return -1;
    }

    /* Check destination name collision */
    if(dir_lookup(&dst_parent, dst_name, NULL)==0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    /* Prevent moving a directory into itself or any of its descendants */
    if(src_inode.type==INODE_TYPE_DIR && is_ancestor_dir(src_ino, dst_parent_ino)){
        spin_lock_release(&fs_lock);
        return -1;
    }

    /* 3. Add new dentry first (atomic against out-of-space), then remove old dentry */
    if(dir_add_entry(&dst_parent, dst_name, src_ino, src_inode.type)!=0){
        spin_lock_release(&fs_lock);
        return -1;
    }

    if(dst_parent_ino==src_parent_ino){
        /* Re-read same parent so size/mtime updates from dir_add_entry are preserved */
        read_inode(src_parent_ino, &src_parent);
    }
    dir_remove_entry(&src_parent, src_name);

    /* 4. If moving a directory across different parents, update ".." and parent nlinks */
    if(src_inode.type==INODE_TYPE_DIR && dst_parent_ino!=src_parent_ino){
        dir_update_dotdot(&src_inode, dst_parent_ino);
        read_inode(src_parent_ino, &src_parent);
        if(src_parent.nlinks>0){
            src_parent.nlinks--;
        }
        src_parent.mtime=get_ticks();
        write_inode(src_parent_ino, &src_parent);

        read_inode(dst_parent_ino, &dst_parent);
        dst_parent.nlinks++;
        dst_parent.mtime=get_ticks();
        write_inode(dst_parent_ino, &dst_parent);
    }

    src_inode.ctime=get_ticks();
    write_inode(src_ino, &src_inode);

    spin_lock_release(&fs_lock);
    return 0;
}

int do_vm_apply(void){
    spin_lock_acquire(&fs_lock);
    int ret=load_vm_config_locked();
    spin_lock_release(&fs_lock);
    return ret;
}
