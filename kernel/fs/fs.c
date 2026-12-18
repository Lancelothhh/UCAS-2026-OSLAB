#include <os/fs.h>
#include <pgtable.h>
#include <kernel.h>
#include <string.h>
#include <os/lock.h>

uint8_t sb_buf[FS_BLOCK_SIZE];
uint8_t inode_bitmap_buf[FS_BLOCK_SIZE];
uint8_t block_bitmap_buf[FS_BLOCK_SIZE*BLOCK_BITMAP_BLOCKS];
uint8_t inode_block_buf[FS_BLOCK_SIZE];
uint8_t data_block_buf[FS_BLOCK_SIZE];
uint8_t inode_buf[INODE_SIZE];
uint8_t ino1_buf[INODE_SIZE];
uint8_t ino2_buf[INODE_SIZE];
uint8_t zero_buf[FS_BLOCK_SIZE];

superblock_t superblock;
spin_lock_t fs_lock;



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