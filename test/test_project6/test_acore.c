#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define BIG_OFFSET (128 * 1024 * 1024)
#define CROSS_LEN  5000

static char wbuf[CROSS_LEN];
static char rbuf[CROSS_LEN];

static void clear_top(void)
{
    static const char blank[] =
        "                                                                              ";
    for (int y = 0; y < 19; y++) {
        sys_move_cursor(0, y);
        printf("%s", blank);
    }
    sys_move_cursor(0, 0);
}

int main(void)
{
    clear_top();
    printf("=== [A-core Test] Start ===\n");

    // 1. Cross-block & unaligned read/write
    printf("[1] Cross-block & unaligned R/W...\n");
    if (sys_touch("cross.bin") != 0) {
        printf("FAIL: touch cross.bin\n");
        return -1;
    }
    int fd = sys_open("cross.bin", O_RDWR);
    if (fd < 0) {
        printf("FAIL: open cross.bin\n");
        return -1;
    }
    for (int i = 0; i < CROSS_LEN; i++) {
        wbuf[i] = (char)('A' + (i % 26));
    }
    if (sys_lseek(fd, 123, SEEK_SET) != 123) {
        printf("FAIL: lseek 123\n");
        return -1;
    }
    if (sys_write(fd, wbuf, CROSS_LEN) != CROSS_LEN) {
        printf("FAIL: write cross.bin\n");
        return -1;
    }
    if (sys_lseek(fd, 123, SEEK_SET) != 123) {
        printf("FAIL: lseek back 123\n");
        return -1;
    }
    memset(rbuf, 0, CROSS_LEN);
    if (sys_read(fd, rbuf, CROSS_LEN) != CROSS_LEN) {
        printf("FAIL: read cross.bin\n");
        return -1;
    }
    for (int i = 0; i < CROSS_LEN; i++) {
        if (rbuf[i] != wbuf[i]) {
            printf("FAIL: cross mismatch at %d\n", i);
            return -1;
        }
    }
    sys_close(fd);
    sys_rm("cross.bin");
    printf("PASS [1]\n");

    // 2. Hard link & refcount
    printf("[2] Hard link & rm...\n");
    if (sys_touch("orig.txt") != 0) { printf("FAIL: touch orig.txt\n"); return -1; }
    fd = sys_open("orig.txt", O_RDWR);
    sys_write(fd, "hardlink_ok!", 12);
    sys_close(fd);

    if (sys_ln("orig.txt", "link1.txt") != 0) { printf("FAIL: ln link1\n"); return -1; }
    if (sys_ln("orig.txt", "link2.txt") != 0) { printf("FAIL: ln link2\n"); return -1; }
    if (sys_rm("orig.txt") != 0) { printf("FAIL: rm orig\n"); return -1; }

    fd = sys_open("link1.txt", O_RDONLY);
    if (fd < 0) { printf("FAIL: open link1 after rm orig\n"); return -1; }
    memset(rbuf, 0, 32);
    sys_read(fd, rbuf, 12);
    sys_close(fd);
    if (strcmp(rbuf, "hardlink_ok!") != 0) {
        printf("FAIL: link1 content mismatch: %s\n", rbuf);
        return -1;
    }
    sys_rm("link1.txt");
    sys_rm("link2.txt");
    if (sys_open("link2.txt", O_RDONLY) >= 0) {
        printf("FAIL: link2 should not exist\n");
        return -1;
    }
    printf("PASS [2]\n");

    // 3. 128MB sparse large file + indirect blocks + rm reclaim
    printf("[3] 128MB sparse file (lseek + indirect + rm)...\n");
    if (sys_touch("big.bin") != 0) { printf("FAIL: touch big.bin\n"); return -1; }
    fd = sys_open("big.bin", O_RDWR);
    if (fd < 0) { printf("FAIL: open big.bin\n"); return -1; }

    // Write at offset 0 (direct block)
    sys_write(fd, "HEAD_OK", 7);

    // Seek to 128MB (double indirect block) and write
    int pos = sys_lseek(fd, BIG_OFFSET, SEEK_SET);
    if (pos != BIG_OFFSET) {
        printf("FAIL: lseek 128MB returned %d\n", pos);
        return -1;
    }
    if (sys_write(fd, "TAIL_128MB_OK", 13) != 13) {
        printf("FAIL: write at 128MB\n");
        return -1;
    }

    // Verify hole reads as zero
    sys_lseek(fd, 4096 * 20, SEEK_SET);
    memset(rbuf, 0x5a, 32);
    if (sys_read(fd, rbuf, 32) != 32) { printf("FAIL: read hole\n"); return -1; }
    for (int i = 0; i < 32; i++) {
        if (rbuf[i] != 0) { printf("FAIL: hole not zero at %d\n", i); return -1; }
    }

    // Verify 128MB tail content
    sys_lseek(fd, BIG_OFFSET, SEEK_SET);
    memset(rbuf, 0, 32);
    if (sys_read(fd, rbuf, 13) != 13 || strcmp(rbuf, "TAIL_128MB_OK") != 0) {
        printf("FAIL: tail mismatch: %s\n", rbuf);
        return -1;
    }
    sys_close(fd);

    if (sys_rm("big.bin") != 0) { printf("FAIL: rm big.bin\n"); return -1; }
    printf("PASS [3]\n");

    printf("=== [A-core Test] ALL PASSED! Run statfs to verify 0 leaks ===\n");
    return 0;
}
