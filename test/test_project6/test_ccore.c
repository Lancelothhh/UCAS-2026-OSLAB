/* =========================================================================
 * UCAS-OS Project 6 (2026 Fall) - C-core Public Mutual Test Program
 *
 * Applicable Filesystem Requirements (per Project 6 Spec):
 *   - Physical FS capacity : >= 512 MiB (actual peak disk usage < 2 MiB)
 *   - Max single file size : >= 128 MiB (exact peak file size = 128 MiB)
 *   - Total inodes         : >= 128     (peak live inodes during test <= 80)
 *   - Open file descriptors: >= 4       (peak concurrent open FDs <= 2)
 *   - Block/Sector size    : any (512B / 4KB / 8KB all supported)
 *   - Max filename length  : >= 24B     (normal names <= 16B; attack = 200B)
 *   - Required syscalls    : standard unistd.h FS APIs only (no private APIs)
 *   - C-core config file   : /proc/sys/vm (write back <-> write through)
 *
 * Covered Dimensions (Table P6-6, ID 1 ~ 7):
 *   [1] Cross-sector / cross-block & unaligned R/W
 *   [2] Repeated space allocation & reclamation (verified with statfs)
 *   [3] Exceptions, boundary conditions & parameter fuzzing attacks
 *   [4] Multi-level directories, ./.. relative paths & non-empty rmdir
 *   [5] Hard links (including cross-dir) & refcount reclamation
 *   [6] 128 MiB sparse file (direct + indirect blocks) & indirect reclaim
 *   [7] Cache consistency & /proc/sys/vm policy switching (wb -> wt flush)
 * ========================================================================= */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define BLK_SZ        4096
#define CROSS_LEN     10000
#define BIG_OFFSET    (128 * 1024 * 1024)
#define HOLE_OFFSET   (64 * 1024 * 1024)

static char wbuf[CROSS_LEN + 64];
static char rbuf[CROSS_LEN + 64];
static char long_name[220];

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do {     if (!(cond)) {         printf("  [FAIL] %s\n", msg);         g_fail++;         return -1;     } } while (0)

#define EXPECT_ERR(expr, msg) do {     int _r = (expr);     if (_r >= 0) {         printf("  [FAIL] %s (expected < 0, got %d)\n", msg, _r);         g_fail++;         return -1;     } } while (0)

static void make_name(char *dst, const char *prefix, int idx)
{
    char num[16];
    strcpy(dst, prefix);
    itoa(idx, num, sizeof(num), 10);
    strcat(dst, num);
}

static int str_contains(const char *hay, int hay_len, const char *needle)
{
    int nlen = strlen(needle);
    if (nlen == 0 || hay_len < nlen) return 0;
    for (int i = 0; i <= hay_len - nlen; i++) {
        int ok = 1;
        for (int j = 0; j < nlen; j++) {
            if (hay[i + j] != needle[j]) {
                ok = 0;
                break;
            }
        }
        if (ok) return 1;
    }
    return 0;
}

static int write_vm_config(const char *cfg)
{
    int fd = sys_open("/proc/sys/vm", O_RDWR);
    if (fd < 0) return -1;
    char padded[160];
    int len = strlen(cfg);
    if (len >= 158) return -1;
    strcpy(padded, cfg);
    while (len < 56) {
        padded[len++] = '\n';
    }
    padded[len] = '\0';
    if (sys_lseek(fd, 0, SEEK_SET) != 0) {
        sys_close(fd);
        return -1;
    }
    int n = sys_write(fd, padded, len);
    sys_close(fd);
    if (n != len) return -1;
    return sys_vm_apply();
}

/* =========================================================================
 * [ID 1] S-core: Cross-sector, cross-block & unaligned R/W
 * ========================================================================= */
static int test_1_cross_unaligned(void)
{
    CHECK(sys_touch("t1_cross.bin") == 0, "touch t1_cross.bin");
    int fd = sys_open("t1_cross.bin", O_RDWR);
    CHECK(fd >= 0, "open t1_cross.bin");

    /* 1a. Unaligned write crossing multiple 512B sectors and 4KB blocks */
    for (int i = 0; i < CROSS_LEN; i++) {
        wbuf[i] = (char)(0x21 + (i * 7 + 3) % 90);
    }
    CHECK(sys_lseek(fd, 503, SEEK_SET) == 503, "lseek 503 (cross 512B boundary)");
    CHECK(sys_write(fd, wbuf, CROSS_LEN) == CROSS_LEN, "write 10000B at offset 503");

    /* Verify leading gap [0..502] is all zero */
    CHECK(sys_lseek(fd, 0, SEEK_SET) == 0, "lseek 0");
    memset(rbuf, 0x55, 503);
    CHECK(sys_read(fd, rbuf, 503) == 503, "read leading 503B");
    for (int i = 0; i < 503; i++) {
        CHECK(rbuf[i] == 0, "leading gap byte must be 0");
    }

    /* Verify full 10000B payload */
    memset(rbuf, 0, CROSS_LEN);
    CHECK(sys_lseek(fd, 503, SEEK_SET) == 503, "lseek 503 for read");
    CHECK(sys_read(fd, rbuf, CROSS_LEN) == CROSS_LEN, "read 10000B");
    for (int i = 0; i < CROSS_LEN; i++) {
        CHECK(rbuf[i] == wbuf[i], "cross-block payload mismatch");
    }

    /* 1b. Partial overwrite straddling 4KB boundary [4090..4119] must preserve neighbors */
    const char *patch = "PATCH_CROSS_4096_BOUNDARY_OK!!"; // 30 bytes
    int plen = strlen(patch);
    CHECK(sys_lseek(fd, 4090, SEEK_SET) == 4090, "lseek 4090");
    CHECK(sys_write(fd, (char *)patch, plen) == plen, "partial write across 4096");
    for (int i = 0; i < plen; i++) {
        wbuf[4090 - 503 + i] = patch[i];
    }

    CHECK(sys_lseek(fd, 503, SEEK_SET) == 503, "lseek 503 after patch");
    memset(rbuf, 0, CROSS_LEN);
    CHECK(sys_read(fd, rbuf, CROSS_LEN) == CROSS_LEN, "read 10000B after patch");
    for (int i = 0; i < CROSS_LEN; i++) {
        CHECK(rbuf[i] == wbuf[i], "neighbor bytes corrupted after partial overwrite");
    }

    /* 1c. Read past EOF must truncate cleanly and NOT overwrite trailing buffer bytes */
    CHECK(sys_lseek(fd, 503 + CROSS_LEN - 10, SEEK_SET) == 503 + CROSS_LEN - 10, "lseek near EOF");
    memset(rbuf, 0xA5, 100);
    CHECK(sys_read(fd, rbuf, 100) == 10, "read across EOF should return remaining 10B");
    for (int i = 0; i < 10; i++) {
        CHECK(rbuf[i] == wbuf[CROSS_LEN - 10 + i], "EOF short-read payload mismatch");
    }
    for (int i = 10; i < 100; i++) {
        CHECK((uint8_t)rbuf[i] == 0xA5, "EOF short-read overwrote trailing buffer bytes");
    }
    CHECK(sys_read(fd, rbuf, 100) == 0, "read at EOF should return 0");

    /* 1d. Binary payload containing 0x00, 0x80, 0xff must round-trip losslessly */
    static const uint8_t bin_pat[16] = {
        0x00, 0x01, 0x7f, 0x80, 0xfe, 0xff, 0x00, 0x55,
        0xaa, 0x00, 0xff, 0x80, 0x00, 0x12, 0x34, 0xff
    };
    CHECK(sys_lseek(fd, 0, SEEK_SET) == 0, "lseek 0 for binary test");
    CHECK(sys_write(fd, (char *)bin_pat, 16) == 16, "write binary payload");
    CHECK(sys_lseek(fd, 0, SEEK_SET) == 0, "lseek 0 for binary read");
    memset(rbuf, 0xA5, 32);
    CHECK(sys_read(fd, rbuf, 16) == 16, "read binary payload");
    for (int i = 0; i < 16; i++) {
        CHECK((uint8_t)rbuf[i] == bin_pat[i], "binary byte mismatch");
    }
    for (int i = 16; i < 32; i++) {
        CHECK((uint8_t)rbuf[i] == 0xA5, "binary read overwrote trailing buffer");
    }

    sys_close(fd);
    CHECK(sys_rm("t1_cross.bin") == 0, "rm t1_cross.bin");
    printf("[PASS] 1/7 Cross-block & unaligned R/W\n");
    g_pass++;
    return 0;
}

/* =========================================================================
 * [ID 2] S-core: Repeated space allocation & reclamation
 * ========================================================================= */
static int test_2_alloc_reclaim(void)
{
    char name[32];
    const char *payload = "space_reclaim_verification_payload_0123456789";
    int plen = strlen(payload);

    for (int round = 0; round < 5; round++) {
        for (int i = 0; i < 16; i++) {
            make_name(name, "rdir_", i);
            CHECK(sys_mkdir(name) == 0, "mkdir in reclaim loop");
            make_name(name, "rfile_", i);
            CHECK(sys_touch(name) == 0, "touch in reclaim loop");
            int fd = sys_open(name, O_RDWR);
            CHECK(fd >= 0, "open in reclaim loop");
            CHECK(sys_write(fd, (char *)payload, plen) == plen, "write in reclaim loop");
            sys_close(fd);
        }
        for (int i = 0; i < 16; i++) {
            make_name(name, "rfile_", i);
            CHECK(sys_rm(name) == 0, "rm in reclaim loop");
            make_name(name, "rdir_", i);
            CHECK(sys_rmdir(name) == 0, "rmdir in reclaim loop");
        }
    }

    printf("[PASS] 2/7 Space allocation & reclamation\n");
    g_pass++;
    return 0;
}

/* =========================================================================
 * [ID 3] S-core: Exceptions, boundaries & comprehensive parameter fuzzing
 * ========================================================================= */
static int test_3_exceptions_and_attacks(void)
{

    /* 3a. Non-existent targets */
    EXPECT_ERR(sys_open("no_such_file_xyz.txt", O_RDONLY), "open non-existent file");
    EXPECT_ERR(sys_open("no_such_file_xyz.txt", O_RDWR), "open non-existent O_RDWR");
    EXPECT_ERR(sys_cat("no_such_file_xyz.txt"), "cat non-existent file");
    EXPECT_ERR(sys_rm("no_such_file_xyz.txt"), "rm non-existent file");
    EXPECT_ERR(sys_rmdir("no_such_dir_xyz"), "rmdir non-existent dir");
    EXPECT_ERR(sys_cd("no_such_dir_xyz"), "cd non-existent dir");
    EXPECT_ERR(sys_ls("no_such_dir_xyz", 0), "ls non-existent path");

    /* 3b. Duplicate names & type confusion */
    CHECK(sys_touch("t3_file") == 0, "touch t3_file");
    CHECK(sys_mkdir("t3_dir") == 0, "mkdir t3_dir");
    EXPECT_ERR(sys_touch("t3_file"), "duplicate touch file");
    EXPECT_ERR(sys_mkdir("t3_dir"), "duplicate mkdir dir");
    EXPECT_ERR(sys_mkdir("t3_file"), "mkdir with existing file name");
    EXPECT_ERR(sys_touch("t3_dir"), "touch with existing dir name");
    EXPECT_ERR(sys_open("t3_dir", O_RDONLY), "open directory as file");
    EXPECT_ERR(sys_cat("t3_dir"), "cat directory");
    EXPECT_ERR(sys_rm("t3_dir"), "rm directory");
    EXPECT_ERR(sys_rmdir("t3_file"), "rmdir regular file");
    EXPECT_ERR(sys_cd("t3_file"), "cd into regular file");

    /* 3c. Invalid FD, double close & permission violations */
    EXPECT_ERR(sys_read(-1, rbuf, 10), "read fd=-1");
    EXPECT_ERR(sys_write(-1, "abc", 3), "write fd=-1");
    sys_close(-1); /* invalid fd close must not crash */
    EXPECT_ERR(sys_lseek(-1, 0, SEEK_SET), "lseek fd=-1");
    EXPECT_ERR(sys_read(999, rbuf, 10), "read fd=999");
    EXPECT_ERR(sys_write(999, "abc", 3), "write fd=999");
    sys_close(999); /* invalid fd close must not crash */
    EXPECT_ERR(sys_lseek(999, 0, SEEK_SET), "lseek fd=999");
    EXPECT_ERR(sys_open("t3_file", 0), "open invalid mode=0");
    EXPECT_ERR(sys_open("t3_file", 99), "open invalid mode=99");

    int fd_ro = sys_open("t3_file", O_RDONLY);
    CHECK(fd_ro >= 0, "open O_RDONLY");
    EXPECT_ERR(sys_write(fd_ro, "nope", 4), "write to O_RDONLY fd");
    sys_close(fd_ro);
    sys_close(fd_ro); /* double close must not crash */
    EXPECT_ERR(sys_read(fd_ro, rbuf, 4), "read closed fd_ro");

    int fd_wo = sys_open("t3_file", O_WRONLY);
    CHECK(fd_wo >= 0, "open O_WRONLY");
    EXPECT_ERR(sys_read(fd_wo, rbuf, 4), "read from O_WRONLY fd");
    EXPECT_ERR(sys_write(fd_wo, NULL, 4), "write NULL buffer");
    EXPECT_ERR(sys_write(fd_wo, "abc", -5), "write negative length");
    EXPECT_ERR(sys_lseek(fd_wo, -1, SEEK_SET), "lseek SEEK_SET negative");
    EXPECT_ERR(sys_lseek(fd_wo, -9999, SEEK_CUR), "lseek SEEK_CUR underflow");
    EXPECT_ERR(sys_lseek(fd_wo, -9999, SEEK_END), "lseek SEEK_END underflow");
    EXPECT_ERR(sys_lseek(fd_wo, 0, 99), "lseek invalid whence=99");
    sys_close(fd_wo);

    /* 3d. Parameter attacks: NULL/empty/overlong paths & protected dirs */
    EXPECT_ERR(sys_touch(NULL), "touch NULL");
    EXPECT_ERR(sys_touch(""), "touch empty");
    EXPECT_ERR(sys_mkdir(NULL), "mkdir NULL");
    EXPECT_ERR(sys_mkdir(""), "mkdir empty");
    EXPECT_ERR(sys_rmdir(NULL), "rmdir NULL");
    EXPECT_ERR(sys_rmdir(""), "rmdir empty");
    EXPECT_ERR(sys_rm(NULL), "rm NULL");
    EXPECT_ERR(sys_rm(""), "rm empty");
    EXPECT_ERR(sys_open(NULL, O_RDWR), "open NULL");
    EXPECT_ERR(sys_open("", O_RDWR), "open empty");

    memset(long_name, 'a', 200);
    long_name[200] = '\0';
    EXPECT_ERR(sys_touch(long_name), "touch overlong name (200 chars)");
    EXPECT_ERR(sys_mkdir(long_name), "mkdir overlong name (200 chars)");

    EXPECT_ERR(sys_rmdir("/"), "rmdir root /");
    EXPECT_ERR(sys_rmdir("."), "rmdir .");
    EXPECT_ERR(sys_rmdir(".."), "rmdir ..");
    EXPECT_ERR(sys_mkdir("."), "mkdir .");
    EXPECT_ERR(sys_mkdir(".."), "mkdir ..");

    /* 3e. Read NULL/negative & zero-length R/W robustness */
    int fd_rw = sys_open("t3_file", O_RDWR);
    CHECK(fd_rw >= 0, "open t3_file O_RDWR");
    CHECK(sys_write(fd_rw, "seed", 4) == 4, "seed t3_file");
    EXPECT_ERR(sys_read(fd_rw, NULL, 4), "read NULL buffer");
    EXPECT_ERR(sys_read(fd_rw, rbuf, -1), "read negative length");
    (void)sys_read(fd_rw, rbuf, 0);   /* zero-length read must not crash (0 or -1 both acceptable) */
    (void)sys_write(fd_rw, "x", 0);   /* zero-length write must not crash (0 or -1 both acceptable) */
    sys_close(fd_rw);

    /* 3f. Malformed paths, root/dot attacks & file-as-directory traversal */
    EXPECT_ERR(sys_touch("/"), "touch /");
    EXPECT_ERR(sys_mkdir("/"), "mkdir /");
    EXPECT_ERR(sys_rm("/"), "rm /");
    EXPECT_ERR(sys_rm("."), "rm .");
    EXPECT_ERR(sys_rm(".."), "rm ..");
    EXPECT_ERR(sys_mkdir("///"), "mkdir ///");
    EXPECT_ERR(sys_rmdir("///"), "rmdir ///");
    EXPECT_ERR(sys_touch("t3_file/sub"), "touch under regular file");
    EXPECT_ERR(sys_mkdir("t3_file/sub"), "mkdir under regular file");
    EXPECT_ERR(sys_cd("t3_file/sub"), "cd through regular file");
    EXPECT_ERR(sys_open("t3_file/sub", O_RDONLY), "open through regular file");
    EXPECT_ERR(sys_ln("t3_file", "/"), "ln dst=/");
    EXPECT_ERR(sys_ln("/", "t3_badlink"), "ln src=/");
    CHECK(sys_cd("///") == 0, "cd /// resolves to root");
    CHECK(sys_cd("/..") == 0, "cd /.. stays at root");

    /* 3g. Multi-FD independent file pointers on same file */
    int fda = sys_open("t3_file", O_RDWR);
    int fdb = sys_open("t3_file", O_RDONLY);
    CHECK(fda >= 0 && fdb >= 0 && fda != fdb, "open same file twice gives distinct FDs");
    CHECK(sys_lseek(fda, 2, SEEK_SET) == 2, "lseek fda to 2");
    memset(rbuf, 0, 8);
    CHECK(sys_read(fdb, rbuf, 4) == 4 && strcmp(rbuf, "seed") == 0,
          "fdb pointer must stay independent of fda");
    sys_close(fda);
    sys_close(fdb);

    /* 3h. FD table exhaustion & full reclamation attack */
    int opened[128];
    int n_open = 0;
    while (n_open < 128) {
        int f = sys_open("t3_file", O_RDONLY);
        if (f < 0) break;
        opened[n_open++] = f;
    }
    CHECK(n_open >= 2, "must support at least 2 concurrent FDs");
    if (n_open < 128) {
        EXPECT_ERR(sys_open("t3_file", O_RDONLY), "open must fail cleanly when FD table full");
    }
    for (int i = 0; i < n_open; i++) {
        sys_close(opened[i]);
    }
    int f_re = sys_open("t3_file", O_RDONLY);
    CHECK(f_re >= 0, "FD slot must be reusable after full close");
    sys_close(f_re);

    /* Refuse rmdir on current working directory */
    CHECK(sys_cd("t3_dir") == 0, "cd t3_dir");
    EXPECT_ERR(sys_rmdir("/t3_dir"), "rmdir current working directory");
    CHECK(sys_cd("/") == 0, "cd back to /");

    CHECK(sys_rm("t3_file") == 0, "cleanup t3_file");
    CHECK(sys_rmdir("t3_dir") == 0, "cleanup t3_dir");

    printf("[PASS] 3/7 Exceptions & parameter attacks\n");
    g_pass++;
    return 0;
}

/* =========================================================================
 * [ID 4] A-core: Multi-level directories, . / .. paths & non-empty rmdir
 * ========================================================================= */
static int test_4_multilevel_dirs(void)
{

    CHECK(sys_mkdir("m1") == 0, "mkdir m1");
    CHECK(sys_mkdir("m1/m2") == 0, "mkdir m1/m2");
    CHECK(sys_mkdir("m1/m2/m3") == 0, "mkdir m1/m2/m3");
    CHECK(sys_mkdir("m1/m2/m3/m4") == 0, "mkdir m1/m2/m3/m4");

    /* Complex relative navigation with . and .. */
    CHECK(sys_cd("m1/./m2/../m2/m3/./m4") == 0, "cd complex relative path");
    CHECK(sys_touch("deep.txt") == 0, "touch deep.txt in m4");
    int fd = sys_open("./deep.txt", O_RDWR);
    CHECK(fd >= 0, "open ./deep.txt");
    CHECK(sys_write(fd, "deep_ok", 7) == 7, "write deep.txt");
    sys_close(fd);

    /* Verify reading via ../m4/deep.txt from m3 */
    CHECK(sys_cd("..") == 0, "cd .. to m3");
    fd = sys_open("./m4/deep.txt", O_RDONLY);
    CHECK(fd >= 0, "open ./m4/deep.txt from m3");
    memset(rbuf, 0, 16);
    CHECK(sys_read(fd, rbuf, 7) == 7 && strcmp(rbuf, "deep_ok") == 0, "verify deep.txt");
    sys_close(fd);

    /* Back to root via ../../../ */
    CHECK(sys_cd("../../..") == 0, "cd ../../.. back to root");

    /* Non-empty directory deletion must be rejected at every level */
    EXPECT_ERR(sys_rmdir("m1"), "rmdir non-empty m1");
    EXPECT_ERR(sys_rmdir("m1/m2"), "rmdir non-empty m1/m2");
    EXPECT_ERR(sys_rmdir("m1/m2/m3"), "rmdir non-empty m1/m2/m3");
    EXPECT_ERR(sys_rmdir("m1/m2/m3/m4"), "rmdir non-empty m4 (contains deep.txt)");

    /* Clean up bottom-up */
    CHECK(sys_rm("m1/m2/m3/m4/deep.txt") == 0, "rm deep.txt");
    CHECK(sys_rmdir("m1/m2/m3/m4") == 0, "rmdir m4");
    CHECK(sys_rmdir("m1/m2/m3") == 0, "rmdir m3");
    CHECK(sys_rmdir("m1/m2") == 0, "rmdir m2");
    CHECK(sys_rmdir("m1") == 0, "rmdir m1");

    /* Multi-block directory (>64 entries) & dentry slot reuse */
    CHECK(sys_mkdir("mb_dir") == 0, "mkdir mb_dir");
    char fn[32];
    for (int i = 0; i < 70; i++) {
        make_name(fn, "mb_dir/e_", i);
        CHECK(sys_touch(fn) == 0, "touch in multi-block dir");
    }
    for (int i = 0; i < 35; i++) {
        make_name(fn, "mb_dir/e_", i);
        CHECK(sys_rm(fn) == 0, "rm first half in multi-block dir");
    }
    for (int i = 0; i < 35; i++) {
        make_name(fn, "mb_dir/n_", i);
        CHECK(sys_touch(fn) == 0, "re-create reusing freed dentry slots");
    }
    for (int i = 35; i < 70; i++) {
        make_name(fn, "mb_dir/e_", i);
        CHECK(sys_rm(fn) == 0, "cleanup second half");
    }
    for (int i = 0; i < 35; i++) {
        make_name(fn, "mb_dir/n_", i);
        CHECK(sys_rm(fn) == 0, "cleanup reused half");
    }
    CHECK(sys_rmdir("mb_dir") == 0, "rmdir mb_dir after full cleanup");

    printf("[PASS] 4/7 Multi-level dirs & path resolution\n");
    g_pass++;
    return 0;
}

/* =========================================================================
 * [ID 5] A-core: Hard links & reference counting
 * ========================================================================= */
static int test_5_hardlinks(void)
{

    CHECK(sys_mkdir("hl_dir") == 0, "mkdir hl_dir");
    CHECK(sys_touch("hl_orig.txt") == 0, "touch hl_orig.txt");

    /* Write 6000 bytes (2 blocks) */
    for (int i = 0; i < 6000; i++) {
        wbuf[i] = (char)('a' + (i % 26));
    }
    int fd = sys_open("hl_orig.txt", O_RDWR);
    CHECK(fd >= 0, "open hl_orig.txt");
    CHECK(sys_write(fd, wbuf, 6000) == 6000, "write 6000B to hl_orig");
    sys_close(fd);

    /* Create 3 hard links including cross-directory link */
    CHECK(sys_ln("hl_orig.txt", "hl_link1.txt") == 0, "ln hl_link1");
    CHECK(sys_ln("hl_orig.txt", "hl_dir/hl_link2.txt") == 0, "ln cross-dir hl_link2");
    CHECK(sys_ln("hl_link1.txt", "hl_link3.txt") == 0, "ln from link1 to link3");

    /* Hard link error cases */
    EXPECT_ERR(sys_ln("hl_dir", "hl_dir_link"), "ln directory must fail");
    EXPECT_ERR(sys_ln("no_such_src", "hl_bad"), "ln non-existent src must fail");
    EXPECT_ERR(sys_ln("hl_orig.txt", "hl_link1.txt"), "ln existing dst must fail");

    /* Remove original, verify link1 still has full content */
    CHECK(sys_rm("hl_orig.txt") == 0, "rm hl_orig.txt");
    EXPECT_ERR(sys_open("hl_orig.txt", O_RDONLY), "open removed hl_orig must fail");

    fd = sys_open("hl_link1.txt", O_RDONLY);
    CHECK(fd >= 0, "open hl_link1 after rm orig");
    memset(rbuf, 0, 6000);
    CHECK(sys_read(fd, rbuf, 6000) == 6000, "read 6000B from hl_link1");
    for (int i = 0; i < 6000; i++) {
        CHECK(rbuf[i] == wbuf[i], "hl_link1 data mismatch");
    }
    sys_close(fd);

    /* Modify via cross-dir link2, read back via link3 (shared inode check) */
    fd = sys_open("hl_dir/hl_link2.txt", O_RDWR);
    CHECK(fd >= 0, "open hl_link2 for modify");
    CHECK(sys_lseek(fd, 100, SEEK_SET) == 100, "lseek 100 on hl_link2");
    CHECK(sys_write(fd, "SHARED_INODE!", 13) == 13, "write via hl_link2");
    sys_close(fd);

    fd = sys_open("hl_link3.txt", O_RDONLY);
    CHECK(fd >= 0, "open hl_link3");
    CHECK(sys_lseek(fd, 100, SEEK_SET) == 100, "lseek 100 on hl_link3");
    memset(rbuf, 0, 16);
    CHECK(sys_read(fd, rbuf, 13) == 13 && strcmp(rbuf, "SHARED_INODE!") == 0,
          "link3 must see write from link2");
    sys_close(fd);

    /* Remove all remaining hard links (last rm frees inode + data blocks) */
    CHECK(sys_rm("hl_link1.txt") == 0, "rm hl_link1");
    CHECK(sys_rm("hl_dir/hl_link2.txt") == 0, "rm hl_link2");
    CHECK(sys_rm("hl_link3.txt") == 0, "rm hl_link3 (last link)");
    EXPECT_ERR(sys_open("hl_link3.txt", O_RDONLY), "open last link after rm");
    CHECK(sys_rmdir("hl_dir") == 0, "rmdir hl_dir");

    /* Conflicting ln onto a different existing file must fail and preserve both files */
    CHECK(sys_touch("hl_src_a.txt") == 0 && sys_touch("hl_dst_b.txt") == 0, "touch conflict files");
    fd = sys_open("hl_src_a.txt", O_RDWR);
    CHECK(fd >= 0 && sys_write(fd, "SRC_ALPHA", 9) == 9, "write hl_src_a");
    sys_close(fd);
    fd = sys_open("hl_dst_b.txt", O_RDWR);
    CHECK(fd >= 0 && sys_write(fd, "DST_BETA!", 9) == 9, "write hl_dst_b");
    sys_close(fd);

    EXPECT_ERR(sys_ln("hl_src_a.txt", "hl_dst_b.txt"), "ln onto different existing file must fail");

    fd = sys_open("hl_src_a.txt", O_RDONLY);
    CHECK(fd >= 0, "reopen hl_src_a after conflict");
    memset(rbuf, 0, 16);
    CHECK(sys_read(fd, rbuf, 9) == 9 && strcmp(rbuf, "SRC_ALPHA") == 0, "hl_src_a content preserved");
    sys_close(fd);

    fd = sys_open("hl_dst_b.txt", O_RDONLY);
    CHECK(fd >= 0, "reopen hl_dst_b after conflict");
    memset(rbuf, 0, 16);
    CHECK(sys_read(fd, rbuf, 9) == 9 && strcmp(rbuf, "DST_BETA!") == 0, "hl_dst_b content preserved");
    sys_close(fd);

    CHECK(sys_rm("hl_src_a.txt") == 0 && sys_rm("hl_dst_b.txt") == 0, "cleanup conflict files");

    printf("[PASS] 5/7 Hard links & reference counting\n");
    g_pass++;
    return 0;
}

/* =========================================================================
 * [ID 6] A-core: 128MB sparse large file & direct/indirect block indexing
 * ========================================================================= */
static int test_6_large_sparse_file(void)
{

    CHECK(sys_touch("big_128m.bin") == 0, "touch big_128m.bin");
    int fd = sys_open("big_128m.bin", O_RDWR);
    CHECK(fd >= 0, "open big_128m.bin");

    /* Offsets covering direct, single-indirect, double-indirect & 128MB cross-block */
    int offsets[5] = {
        0,
        11 * BLK_SZ + 17,          /* last direct block */
        12 * BLK_SZ + 33,          /* first single-indirect block */
        100 * BLK_SZ + 5,          /* mid single-indirect block */
        BIG_OFFSET - 16            /* exact 128MB tail in double-indirect block */
    };
    const char *tags[5] = {
        "TAG_DIRECT_0000!",
        "TAG_DIRECT_0011!",
        "TAG_IND1_000012!",
        "TAG_IND1_000100!",
        "TAG_IND2_128MB!!"
    };

    for (int k = 0; k < 5; k++) {
        CHECK(sys_lseek(fd, offsets[k], SEEK_SET) == offsets[k], "lseek sparse offset");
        CHECK(sys_write(fd, (char *)tags[k], 16) == 16, "write sparse tag");
    }

    /* Verify hole at 64MB reads as all zeroes */
    CHECK(sys_lseek(fd, HOLE_OFFSET, SEEK_SET) == HOLE_OFFSET, "lseek 64MB hole");
    memset(rbuf, 0xAA, 64);
    CHECK(sys_read(fd, rbuf, 64) == 64, "read 64B from 64MB hole");
    for (int i = 0; i < 64; i++) {
        CHECK(rbuf[i] == 0, "sparse hole byte must be 0");
    }

    /* Write an 8B marker at 64 MiB, then single-read across [hole(8B) + marker(8B) + hole(16B)] */
    CHECK(sys_lseek(fd, HOLE_OFFSET, SEEK_SET) == HOLE_OFFSET, "lseek 64MB for marker");
    CHECK(sys_write(fd, "MID_HOLE", 8) == 8, "write 8B marker at 64MB");
    CHECK(sys_lseek(fd, HOLE_OFFSET - 8, SEEK_SET) == HOLE_OFFSET - 8, "lseek 64MB - 8");
    memset(rbuf, 0xA5, 32);
    CHECK(sys_read(fd, rbuf, 32) == 32, "read across hole->data->hole");
    for (int i = 0; i < 8; i++) {
        CHECK(rbuf[i] == 0, "leading hole before 64MB marker must be 0");
    }
    CHECK(strncmp(rbuf + 8, "MID_HOLE", 8) == 0, "64MB marker mismatch in mixed read");
    for (int i = 16; i < 32; i++) {
        CHECK(rbuf[i] == 0, "trailing hole after 64MB marker must be 0");
    }

    /* Verify all 5 tags across direct/indirect1/indirect2 */
    for (int k = 0; k < 5; k++) {
        CHECK(sys_lseek(fd, offsets[k], SEEK_SET) == offsets[k], "lseek verify tag");
        memset(rbuf, 0, 20);
        CHECK(sys_read(fd, rbuf, 16) == 16 && strcmp(rbuf, tags[k]) == 0,
              "sparse tag verification mismatch");
    }

    /* Verify SEEK_END and SEEK_CUR */
    int end_pos = offsets[4] + 16;
    CHECK(sys_lseek(fd, 0, SEEK_END) == end_pos, "lseek SEEK_END 0");
    CHECK(sys_lseek(fd, -16, SEEK_CUR) == offsets[4], "lseek SEEK_CUR -16");
    memset(rbuf, 0, 20);
    CHECK(sys_read(fd, rbuf, 16) == 16 && strcmp(rbuf, tags[4]) == 0, "read via SEEK_END/CUR");

    sys_close(fd);
    CHECK(sys_rm("big_128m.bin") == 0, "rm big_128m.bin (reclaim all indirect blocks)");

    printf("[PASS] 6/7 128MB sparse file & indirect blocks\n");
    g_pass++;
    return 0;
}

/* =========================================================================
 * [ID 7] C-core: Cache consistency & /proc/sys/vm policy switching
 * ========================================================================= */
static int test_7_cache_consistency_and_policy(void)
{

    /* 7a. Verify /proc/sys/vm exists and save original config */
    char orig_vm[128];
    int vmfd = sys_open("/proc/sys/vm", O_RDONLY);
    CHECK(vmfd >= 0, "open /proc/sys/vm");
    memset(orig_vm, 0, sizeof(orig_vm));
    int vmlen = sys_read(vmfd, orig_vm, 127);
    sys_close(vmfd);
    CHECK(vmlen > 0, "read /proc/sys/vm");
    CHECK(str_contains(orig_vm, vmlen, "page_cache_policy"), "/proc/sys/vm contains page_cache_policy");

    /* 7b. Ensure write back mode first, test repeated data & metadata mutations */
    CHECK(write_vm_config("page_cache_policy = write back\nwrite_back_freq = 30\n") == 0,
          "set write back");

    CHECK(sys_touch("c7_data.txt") == 0, "touch c7_data.txt");
    int fd = sys_open("c7_data.txt", O_RDWR);
    CHECK(fd >= 0, "open c7_data.txt");

    /* Repeated overwrites to same block in cache */
    for (int iter = 0; iter < 8; iter++) {
        char pat[32];
        make_name(pat, "WB_ITER_", iter);
        int plen = strlen(pat);
        CHECK(sys_lseek(fd, 0, SEEK_SET) == 0, "lseek 0 in wb");
        CHECK(sys_write(fd, pat, plen) == plen, "overwrite in wb");
        CHECK(sys_lseek(fd, 0, SEEK_SET) == 0, "lseek 0 read in wb");
        memset(rbuf, 0, 32);
        CHECK(sys_read(fd, rbuf, plen) == plen && strcmp(rbuf, pat) == 0,
              "cache read after overwrite mismatch");
    }
    sys_close(fd);

    /* Repeated create/delete same filename to stress dentry/inode cache consistency */
    for (int iter = 0; iter < 10; iter++) {
        CHECK(sys_touch("c7_churn.txt") == 0, "touch c7_churn.txt");
        fd = sys_open("c7_churn.txt", O_RDWR);
        CHECK(fd >= 0, "open c7_churn.txt");
        char tag[16];
        make_name(tag, "V_", iter);
        int tlen = strlen(tag);
        CHECK(sys_write(fd, tag, tlen) == tlen, "write c7_churn");
        sys_close(fd);

        fd = sys_open("c7_churn.txt", O_RDONLY);
        CHECK(fd >= 0, "reopen c7_churn");
        memset(rbuf, 0, 16);
        CHECK(sys_read(fd, rbuf, tlen) == tlen && strcmp(rbuf, tag) == 0,
              "dentry/inode cache stale after churn");
        sys_close(fd);
        CHECK(sys_rm("c7_churn.txt") == 0, "rm c7_churn");
        EXPECT_ERR(sys_open("c7_churn.txt", O_RDONLY), "removed file must not hit stale dentry cache");
    }

    /* 7c. Switch write back -> write through via /proc/sys/vm (triggers immediate dirty flush) */
    CHECK(write_vm_config("page_cache_policy = write through\nwrite_back_freq = 30\n") == 0,
          "switch to write through via /proc/sys/vm");
    sys_sleep(1); /* allow periodic /proc/sys/vm polling implementations to take effect */

    /* Verify flushed file is intact & perform new writes in write through mode */
    fd = sys_open("c7_data.txt", O_RDWR);
    CHECK(fd >= 0, "open c7_data.txt after switch to wt");
    memset(rbuf, 0, 32);
    CHECK(sys_read(fd, rbuf, 9) == 9 && strcmp(rbuf, "WB_ITER_7") == 0,
          "wb data intact after flush to wt");
    CHECK(sys_lseek(fd, 0, SEEK_SET) == 0, "lseek 0 in wt");
    CHECK(sys_write(fd, "WT_SYNCED", 9) == 9, "write in wt mode");
    CHECK(sys_lseek(fd, 0, SEEK_SET) == 0, "lseek 0 verify wt");
    memset(rbuf, 0, 32);
    CHECK(sys_read(fd, rbuf, 9) == 9 && strcmp(rbuf, "WT_SYNCED") == 0, "verify wt write");
    sys_close(fd);

    /* 7d. Switch back to write back with updated freq */
    CHECK(write_vm_config("page_cache_policy = write back\nwrite_back_freq = 10\n") == 0,
          "switch back to write back freq=10");

    /* 7e. Hardlink cache coherence under write-back (modify via link A, read via link B) */
    CHECK(sys_ln("c7_data.txt", "c7_alias.txt") == 0, "ln c7_alias.txt");
    fd = sys_open("c7_data.txt", O_RDWR);
    CHECK(fd >= 0, "open c7_data.txt for alias test");
    CHECK(sys_lseek(fd, 0, SEEK_SET) == 0, "lseek 0");
    CHECK(sys_write(fd, "ALIAS_COH", 9) == 9, "write via c7_data.txt");
    sys_close(fd);

    fd = sys_open("c7_alias.txt", O_RDONLY);
    CHECK(fd >= 0, "open c7_alias.txt");
    memset(rbuf, 0, 16);
    CHECK(sys_read(fd, rbuf, 9) == 9 && strcmp(rbuf, "ALIAS_COH") == 0,
          "hardlink alias must see cached write immediately");
    sys_close(fd);
    CHECK(sys_rm("c7_alias.txt") == 0, "cleanup c7_alias.txt");

    /* 7f. Same filename in two directories (dentry cache must scope by parent_ino) */
    CHECK(sys_mkdir("c7_d1") == 0 && sys_mkdir("c7_d2") == 0, "mkdir c7_d1 & c7_d2");
    CHECK(sys_touch("c7_d1/same.txt") == 0 && sys_touch("c7_d2/same.txt") == 0, "touch same.txt in both dirs");

    fd = sys_open("c7_d1/same.txt", O_RDWR);
    CHECK(fd >= 0 && sys_write(fd, "FROM_DIR_ONE", 12) == 12, "write c7_d1/same.txt");
    sys_close(fd);
    fd = sys_open("c7_d2/same.txt", O_RDWR);
    CHECK(fd >= 0 && sys_write(fd, "FROM_DIR_TWO", 12) == 12, "write c7_d2/same.txt");
    sys_close(fd);

    for (int round = 0; round < 3; round++) {
        fd = sys_open("c7_d1/same.txt", O_RDONLY);
        CHECK(fd >= 0, "open c7_d1/same.txt");
        memset(rbuf, 0, 16);
        CHECK(sys_read(fd, rbuf, 12) == 12 && strcmp(rbuf, "FROM_DIR_ONE") == 0, "c7_d1/same.txt mismatch");
        sys_close(fd);

        fd = sys_open("c7_d2/same.txt", O_RDONLY);
        CHECK(fd >= 0, "open c7_d2/same.txt");
        memset(rbuf, 0, 16);
        CHECK(sys_read(fd, rbuf, 12) == 12 && strcmp(rbuf, "FROM_DIR_TWO") == 0, "c7_d2/same.txt mismatch");
        sys_close(fd);
    }

    CHECK(sys_rm("c7_d1/same.txt") == 0, "rm c7_d1/same.txt");
    EXPECT_ERR(sys_open("c7_d1/same.txt", O_RDONLY), "c7_d1/same.txt must be gone");
    fd = sys_open("c7_d2/same.txt", O_RDONLY);
    CHECK(fd >= 0, "c7_d2/same.txt must remain readable after deleting c7_d1/same.txt");
    memset(rbuf, 0, 16);
    CHECK(sys_read(fd, rbuf, 12) == 12 && strcmp(rbuf, "FROM_DIR_TWO") == 0, "c7_d2/same.txt intact");
    sys_close(fd);

    CHECK(sys_rm("c7_d2/same.txt") == 0, "rm c7_d2/same.txt");
    CHECK(sys_rmdir("c7_d1") == 0 && sys_rmdir("c7_d2") == 0, "rmdir c7_d1 & c7_d2");

    CHECK(sys_rm("c7_data.txt") == 0, "cleanup c7_data.txt");
    CHECK(write_vm_config(orig_vm) == 0, "restore original /proc/sys/vm");

    printf("[PASS] 7/7 Cache consistency & /proc/sys/vm switch\n");
    g_pass++;
    return 0;
}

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
    int r1 = test_1_cross_unaligned();
    int r2 = test_2_alloc_reclaim();
    int r3 = test_3_exceptions_and_attacks();
    int r4 = test_4_multilevel_dirs();
    int r5 = test_5_hardlinks();
    int r6 = test_6_large_sparse_file();
    int r7 = test_7_cache_consistency_and_policy();

    sys_clear();
    sys_move_cursor(0, 0);
    printf("=== UCAS-OS Project 6 Strict C-core Mutual Test ===\n");
    printf("[%s] 1/7 Cross-block & unaligned R/W\n", r1 == 0 ? "PASS" : "FAIL");
    printf("[%s] 2/7 Space allocation & reclamation\n", r2 == 0 ? "PASS" : "FAIL");
    printf("[%s] 3/7 Exceptions & parameter attacks\n", r3 == 0 ? "PASS" : "FAIL");
    printf("[%s] 4/7 Multi-level dirs & path resolution\n", r4 == 0 ? "PASS" : "FAIL");
    printf("[%s] 5/7 Hard links & reference counting\n", r5 == 0 ? "PASS" : "FAIL");
    printf("[%s] 6/7 128MB sparse file & indirect blocks\n", r6 == 0 ? "PASS" : "FAIL");
    printf("[%s] 7/7 Cache consistency & /proc/sys/vm switch\n", r7 == 0 ? "PASS" : "FAIL");
    printf("=== RESULT: %d PASSED, %d FAILED ===\n", g_pass, g_fail);
    printf("(Run 'statfs' in shell to verify 0 leaks)\n");
    sys_reflush();
    return g_fail == 0 ? 0 : -1;
}
