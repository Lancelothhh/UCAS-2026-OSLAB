#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#define BLK_SZ      4096
#define WRITE_BLKS  128   /* 512 KiB */

static char wbuf[BLK_SZ];

static int set_vm_policy(const char *policy, const char *freq)
{
    int fd = sys_open("/proc/sys/vm", O_RDWR);
    if (fd < 0) return -1;
    char cfg[80];
    strcpy(cfg, "page_cache_policy = ");
    strcat(cfg, policy);
    strcat(cfg, "\nwrite_back_freq = ");
    strcat(cfg, freq);
    strcat(cfg, "\n");
    int len = strlen(cfg);
    while (len < 64) cfg[len++] = ' ';
    cfg[len - 1] = '\n';
    cfg[len] = '\0';
    sys_lseek(fd, 0, SEEK_SET);
    int n = sys_write(fd, cfg, len);
    sys_close(fd);
    return (n == len) ? 0 : -1;
}

static uint64_t bench_write_file(const char *name)
{
    sys_rm((char *)name);
    if (sys_touch((char *)name) != 0) return 0;
    int fd = sys_open((char *)name, O_RDWR);
    if (fd < 0) return 0;
    memset(wbuf, 'W', BLK_SZ);
    long t0 = sys_get_tick();
    for (int i = 0; i < WRITE_BLKS; i++) {
        sys_write(fd, wbuf, BLK_SZ);
    }
    long t1 = sys_get_tick();
    sys_close(fd);
    return (uint64_t)(t1 - t0);
}

int main(int argc, char *argv[])
{
    long tb = sys_get_timebase();

    if (argc >= 2 && strcmp(argv[1], "wb_crash") == 0) {
        set_vm_policy("write back", "30");
        sys_rm("crash_wb.txt");
        sys_touch("crash_wb.txt");
        int fd = sys_open("crash_wb.txt", O_RDWR);
        sys_write(fd, "WB_UNFLUSHED_DATA\n", 18);
        sys_close(fd);
        sys_clear(); sys_move_cursor(0, 0);
        printf("[WB Crash Test] Wrote crash_wb.txt in write-back (30s).\n");
        printf("Power off NOW, reboot, then run: cat crash_wb.txt\n");
        sys_reflush();
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "wt_crash") == 0) {
        set_vm_policy("write through", "30");
        sys_rm("crash_wt.txt");
        sys_touch("crash_wt.txt");
        int fd = sys_open("crash_wt.txt", O_RDWR);
        sys_write(fd, "WT_DURABLE_DATA\n", 16);
        sys_close(fd);
        sys_clear(); sys_move_cursor(0, 0);
        printf("[WT Crash Test] Wrote crash_wt.txt in write-through.\n");
        printf("Power off NOW, reboot, then run: cat crash_wt.txt\n");
        sys_reflush();
        return 0;
    }

    sys_fs_sync(1);
    set_vm_policy("write back", "30");
    uint64_t wb_ticks = bench_write_file("bench_wb.bin");

    set_vm_policy("write through", "30");
    uint64_t wt_ticks = bench_write_file("bench_wt.bin");

    set_vm_policy("write back", "30");
    sys_rm("bench_wb.bin");
    sys_rm("bench_wt.bin");
    sys_fs_sync(0);

    sys_clear();
    sys_move_cursor(0, 0);
    printf("=== [Eval 3] Write Policy Benchmark (512 KiB) ===\n");
    printf("Write-back    : %lu ticks (%lu ms)\n",
           wb_ticks, (tb > 0) ? (wb_ticks * 1000 / (uint64_t)tb) : 0);
    printf("Write-through : %lu ticks (%lu ms)\n",
           wt_ticks, (tb > 0) ? (wt_ticks * 1000 / (uint64_t)tb) : 0);
    if (wb_ticks > 0) {
        printf("Write-back speedup: %lu.%lux\n", wt_ticks / wb_ticks,
               ((wt_ticks % wb_ticks) * 10) / wb_ticks);
    }
    printf("Crash test: exec bench_write wb_crash | wt_crash\n");
    sys_reflush();
    return 0;
}
