#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#define BLK_SZ      4096
#define TEST_BLOCKS 256   /* 1 MiB */

static char buf[BLK_SZ];

static uint64_t read_file_full(const char *path, uint64_t *checksum_out)
{
    int fd = sys_open((char *)path, O_RDONLY);
    if (fd < 0) return 0;
    uint64_t sum = 0;
    long t0 = sys_get_tick();
    for (int i = 0; i < TEST_BLOCKS; i++) {
        int n = sys_read(fd, buf, BLK_SZ);
        if (n != BLK_SZ) {
            sys_close(fd);
            return 0;
        }
        sum += (uint8_t)buf[0] + (uint8_t)buf[BLK_SZ - 1];
    }
    long t1 = sys_get_tick();
    sys_close(fd);
    *checksum_out = sum;
    return (uint64_t)(t1 - t0);
}

int main(void)
{
    long tb = sys_get_timebase();

    sys_rm("bench_data.bin");
    if (sys_touch("bench_data.bin") != 0) {
        sys_clear(); sys_move_cursor(0, 0);
        printf("FAIL: touch bench_data.bin\n");
        sys_reflush();
        return -1;
    }
    int fd = sys_open("bench_data.bin", O_RDWR);
    if (fd < 0) {
        sys_clear(); sys_move_cursor(0, 0);
        printf("FAIL: open bench_data.bin\n");
        sys_reflush();
        return -1;
    }
    for (int i = 0; i < TEST_BLOCKS; i++) {
        memset(buf, (uint8_t)(i & 0xff), BLK_SZ);
        if (sys_write(fd, buf, BLK_SZ) != BLK_SZ) {
            sys_close(fd);
            sys_clear(); sys_move_cursor(0, 0);
            printf("FAIL: write block %d\n", i);
            sys_reflush();
            return -1;
        }
    }
    sys_close(fd);

    /* Flush and invalidate cache so first read is cold (from SD card) */
    sys_fs_sync(3);

    uint64_t sum_cold = 0, sum_hot = 0;
    uint64_t cold_ticks = read_file_full("bench_data.bin", &sum_cold);
    uint64_t hot_ticks  = read_file_full("bench_data.bin", &sum_hot);

    /* Finish ALL SD I/O BEFORE clearing screen & printing final results */
    sys_rm("bench_data.bin");
    sys_fs_sync(0);

    sys_clear();
    sys_move_cursor(0, 0);
    printf("=== [Eval 1] Data Read Cache Benchmark (1 MiB) ===\n");
    printf("Cold read (uncached): %lu ticks (%lu ms), checksum=%lu\n",
           cold_ticks, (tb > 0) ? (cold_ticks * 1000 / (uint64_t)tb) : 0, sum_cold);
    printf("Hot  read (cached)  : %lu ticks (%lu ms), checksum=%lu\n",
           hot_ticks, (tb > 0) ? (hot_ticks * 1000 / (uint64_t)tb) : 0, sum_hot);
    if (hot_ticks > 0) {
        printf("Speedup: %lu.%lux\n", cold_ticks / hot_ticks,
               ((cold_ticks % hot_ticks) * 10) / hot_ticks);
    }
    if (sum_cold != sum_hot) {
        printf("FAIL: checksum mismatch!\n");
    } else {
        printf("Checksum: MATCH (PASS)\n");
    }
    sys_reflush();
    return 0;
}
