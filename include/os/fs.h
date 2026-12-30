#ifndef __FS_H__
#define __FS_H__

#include <type.h>

    
/* 磁盘与块基础参数 */
#define FS_SIZE_MB               512            // 文件系统大小 (MiB)
#define FS_START_SECTOR          1048576        // 512 MiB 处起始物理扇区
#define FS_SECTOR_SIZE           512            // 硬件物理扇区大小 (bytes)
#define FS_BLOCK_SIZE            4096           // 文件系统逻辑块大小 (bytes)
#define SECTORS_PER_BLOCK        (FS_BLOCK_SIZE / FS_SECTOR_SIZE) // 8

#define FS_TOTAL_BLOCKS          131072         // 512 MiB / 4 KiB
#define FS_TOTAL_SECTORS         (FS_TOTAL_BLOCKS * SECTORS_PER_BLOCK) // 1048576

/* 各区域块偏移与块数（单位：4KB 逻辑块） */
#define SUPERBLOCK_OFFSET        0
#define INODE_BITMAP_OFFSET      1
#define INODE_BITMAP_BLOCKS      1
#define BLOCK_BITMAP_OFFSET      2
#define BLOCK_BITMAP_BLOCKS      4
#define INODE_TABLE_OFFSET       6
#define INODE_TABLE_BLOCKS       256
#define DATA_BLOCK_OFFSET        262
#define SUPERBLOCK_BACKUP_OFFSET 131071

/* Inode / Dentry / 间接索引派生常量 */
#define FS_INODE_NUM             8192           // 256 块 * 32 个/块
#define INODE_SIZE               128            // sizeof(inode_t)
#define DENTRY_SIZE              64             // sizeof(dentry_t)
#define INODES_PER_BLOCK         (FS_BLOCK_SIZE / INODE_SIZE)   // 32
#define DENTRIES_PER_BLOCK       (FS_BLOCK_SIZE / DENTRY_SIZE)  // 64
#define PTRS_PER_BLOCK           (FS_BLOCK_SIZE / sizeof(uint32_t)) // 1024

#define ROOT_INO                 1              // 根目录 inode 号，0 保留表示无效
#define MAGIC_NUMBER             0x20060225

#define INODE_TYPE_NONE          0
#define INODE_TYPE_FILE          1
#define INODE_TYPE_DIR           2

#define NDIRECT                  12
#define MAX_NAME_LEN             56
#define MAX_PATH_LEN             256


#define O_RDONLY   1
#define O_WRONLY   2
#define O_RDWR     3

#define SEEK_SET   0
#define SEEK_CUR   1
#define SEEK_END   2

#define NUM_FDESCS 64

typedef struct fdesc {
    uint32_t ino;
    uint32_t mode;
    uint64_t r_pos;
    uint64_t w_pos;
    uint8_t  valid;
} fdesc_t;

typedef struct superblock {
    uint32_t magic;
    uint32_t fs_size;
    uint32_t fs_start_sector;
    uint32_t inode_bitmap_offset;
    uint32_t block_bitmap_offset;
    uint32_t inode_table_offset;
    uint32_t data_block_offset;
    uint32_t superblock_backup_offset;
    uint32_t used_inode_count;
    uint32_t used_block_count;
    uint32_t inode_size;
    uint32_t dentry_size;
    uint32_t inode_count;
    uint32_t block_count;
    
} superblock_t;

typedef struct inode {
    uint32_t ino;
    uint16_t type;
    uint16_t mode;
    uint32_t nlinks;
    uint32_t reserved;
    uint64_t size;
    uint64_t atime;
    uint64_t mtime;
    uint64_t ctime;
    uint32_t direct[NDIRECT];
    uint32_t indirect_1;
    uint32_t indirect_2;
    uint32_t padding[6];
} inode_t;

typedef struct dentry {
    uint32_t ino;
    uint32_t type;
    char name[MAX_NAME_LEN];
} dentry_t;

void init_fs(void);

int do_mkfs(void);
int do_statfs(void);
int do_cd(char *path);
int do_mkdir(char *path);
int do_rmdir(char *path);
int do_ls(char *path, int option);


int do_touch(char *path);
int do_cat(char *path);
int do_open(char *path, int mode);
int do_read(int fd, char *buff, int length);
int do_write(int fd, char *buff, int length);
int do_close(int fd);
int do_ln(char *target_path, char *link_path);
int do_rm(char *path);
int do_lseek(int fd, int offset, int whence);

void fs_cache_timer_tick(void);
int do_fs_sync(int cmd);
int do_pwd(char *buf, int size);
int do_mv(char *src_path, char *dst_path);
int do_vm_apply(void);


#endif // __FS_H__