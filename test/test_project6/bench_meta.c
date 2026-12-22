#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define FILE_COUNT 5000
#define PROBE_NUM  5

static void make_file_path(char *dst, int idx)
{
    char num[16];
    strcpy(dst, "meta5000/f_");
    itoa(idx, num, sizeof(num), 10);
    strcat(dst, num);
}

int main(void)
{
    long tb = sys_get_timebase();
    char path[48];
    int probes[PROBE_NUM] = {4999, 4521, 4100, 3777, 3456};

    sys_fs_sync(1);
    sys_mkdir("meta5000");

    long c0 = sys_get_tick();
    for (int i = 0; i < FILE_COUNT; i++) {
        make_file_path(path, i);
        if (sys_touch(path) != 0) {
            sys_clear(); sys_move_cursor(0, 0);
            printf("FAIL: touch %s at %d\n", path, i);
            sys_reflush();
            return -1;
        }
    }
    long c1 = sys_get_tick();
    uint64_t create_ms = (tb > 0) ? ((uint64_t)(c1 - c0) * 1000 / (uint64_t)tb) : 0;

    /* 1. Cached random ls -l */
    long t0 = sys_get_tick();
    for (int i = 0; i < PROBE_NUM; i++) {
        make_file_path(path, probes[i]);
        sys_ls(path, 1);
    }
    long t1 = sys_get_tick();
    uint64_t cached_ticks = (uint64_t)(t1 - t0);

    /* 2. Uncached random ls -l */
    sys_fs_sync(2);
    long t2 = sys_get_tick();
    for (int i = 0; i < PROBE_NUM; i++) {
        make_file_path(path, probes[i]);
        sys_ls(path, 1);
    }
    long t3 = sys_get_tick();
    uint64_t uncached_ticks = (uint64_t)(t3 - t2);

    /* Re-enable cache and finish ALL cleanup SD I/O before final clear & print */
    sys_fs_sync(1);
    for (int i = 0; i < FILE_COUNT; i++) {
        make_file_path(path, i);
        sys_rm(path);
    }
    sys_rmdir("meta5000");
    sys_fs_sync(0);

    sys_clear();
    sys_move_cursor(0, 0);
    printf("=== [Eval 2] Metadata Read Cache (5000 files) ===\n");
    printf("Created & cleaned %d files (create: %lu ms)\n", FILE_COUNT, create_ms);
    printf("Random ls -l (%d lookups):\n", PROBE_NUM);
    printf("  WITH    cache: %lu ticks (%lu ms)\n",
           cached_ticks, (tb > 0) ? (cached_ticks * 1000 / (uint64_t)tb) : 0);
    printf("  WITHOUT cache: %lu ticks (%lu ms)\n",
           uncached_ticks, (tb > 0) ? (uncached_ticks * 1000 / (uint64_t)tb) : 0);
    if (cached_ticks > 0) {
        printf("  Speedup: %lu.%lux\n", uncached_ticks / cached_ticks,
               ((uncached_ticks % cached_ticks) * 10) / cached_ticks);
    }
    sys_reflush();
    return 0;
}
