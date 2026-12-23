#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static char cwd[256];
static char rbuf[64];

static int g_pass = 0;
static int g_fail = 0;
static char fail_msg[128];

#define CHECK(cond, msg) do {     if (!(cond)) {         strcpy(fail_msg, msg);         g_fail++;         return -1;     } } while (0)

#define EXPECT_ERR(expr, msg) do {     if ((expr) >= 0) {         strcpy(fail_msg, msg);         g_fail++;         return -1;     } } while (0)

static int test_1_pwd_basic(void)
{
    CHECK(sys_cd("/") == 0, "cd /");
    CHECK(sys_pwd(cwd, sizeof(cwd)) == 0 && strcmp(cwd, "/") == 0, "pwd at root");
    EXPECT_ERR(sys_pwd(cwd, 1), "pwd buffer too small must fail");

    CHECK(sys_mkdir("p_a") == 0, "mkdir p_a");
    CHECK(sys_mkdir("p_a/p_b") == 0, "mkdir p_a/p_b");
    CHECK(sys_mkdir("p_a/p_b/p_c") == 0, "mkdir p_a/p_b/p_c");

    CHECK(sys_cd("p_a/p_b/p_c") == 0, "cd p_a/p_b/p_c");
    CHECK(sys_pwd(cwd, sizeof(cwd)) == 0 && strcmp(cwd, "/p_a/p_b/p_c") == 0, "pwd deep path");

    CHECK(sys_cd("..") == 0, "cd ..");
    CHECK(sys_pwd(cwd, sizeof(cwd)) == 0 && strcmp(cwd, "/p_a/p_b") == 0, "pwd after cd ..");

    CHECK(sys_cd("/") == 0, "cd back /");
    g_pass++;
    return 0;
}

static int test_2_mv_file_and_hardlink(void)
{
    CHECK(sys_touch("mv_f1.txt") == 0, "touch mv_f1.txt");
    int fd = sys_open("mv_f1.txt", O_RDWR);
    CHECK(fd >= 0 && sys_write(fd, "MV_DATA_OK", 10) == 10, "write mv_f1.txt");
    CHECK(sys_close(fd) == 0, "close mv_f1.txt");

    /* Hardlink before mv */
    CHECK(sys_ln("mv_f1.txt", "mv_hl.txt") == 0, "ln mv_hl.txt");

    /* Same-dir rename */
    CHECK(sys_mv("mv_f1.txt", "mv_f2.txt") == 0, "same-dir mv file");
    EXPECT_ERR(sys_open("mv_f1.txt", O_RDONLY), "old name must not exist");

    /* Move into existing directory */
    CHECK(sys_mv("mv_f2.txt", "p_a") == 0, "mv file into existing dir p_a");
    EXPECT_ERR(sys_open("mv_f2.txt", O_RDONLY), "mv_f2.txt moved out");

    /* Cross-dir move with rename */
    CHECK(sys_mv("p_a/mv_f2.txt", "p_a/p_b/mv_f3.txt") == 0, "cross-dir mv + rename");

    /* Verify content & hardlink still intact */
    fd = sys_open("p_a/p_b/mv_f3.txt", O_RDONLY);
    CHECK(fd >= 0, "open mv_f3.txt");
    memset(rbuf, 0, sizeof(rbuf));
    CHECK(sys_read(fd, rbuf, 10) == 10 && strcmp(rbuf, "MV_DATA_OK") == 0, "mv_f3 content");
    CHECK(sys_close(fd) == 0, "close mv_f3");

    /* Modify via moved file, verify hardlink reflects change (same inode) */
    fd = sys_open("p_a/p_b/mv_f3.txt", O_RDWR);
    CHECK(fd >= 0 && sys_lseek(fd, 0, SEEK_SET) == 0 && sys_write(fd, "LINK_SYNC!", 10) == 10, "modify mv_f3");
    CHECK(sys_close(fd) == 0, "close mv_f3");

    fd = sys_open("mv_hl.txt", O_RDONLY);
    CHECK(fd >= 0, "open mv_hl.txt");
    memset(rbuf, 0, sizeof(rbuf));
    CHECK(sys_read(fd, rbuf, 10) == 10 && strcmp(rbuf, "LINK_SYNC!") == 0, "hardlink sync after mv");
    CHECK(sys_close(fd) == 0, "close mv_hl");

    CHECK(sys_rm("mv_hl.txt") == 0 && sys_rm("p_a/p_b/mv_f3.txt") == 0, "cleanup files");
    g_pass++;
    return 0;
}

static int test_3_mv_dir_and_cache_coherence(void)
{
    /* Enter /p_a/p_b/p_c, then rename ancestor /p_a -> /p_a_new and verify pwd updates! */
    CHECK(sys_cd("/p_a/p_b/p_c") == 0, "cd /p_a/p_b/p_c");
    CHECK(sys_mv("/p_a", "/p_a_new") == 0, "rename ancestor dir /p_a -> /p_a_new");
    CHECK(sys_pwd(cwd, sizeof(cwd)) == 0 && strcmp(cwd, "/p_a_new/p_b/p_c") == 0,
          "pwd must reflect renamed ancestor");

    /* Cross-parent move of /p_a_new/p_b/p_c -> /p_c_root; verify dotdot cache & cd ..! */
    CHECK(sys_mv("/p_a_new/p_b/p_c", "/p_c_root") == 0, "cross-parent mv dir to /p_c_root");
    CHECK(sys_pwd(cwd, sizeof(cwd)) == 0 && strcmp(cwd, "/p_c_root") == 0,
          "pwd must be /p_c_root after cross-parent mv");
    CHECK(sys_cd("..") == 0, "cd .. after cross-parent mv");
    CHECK(sys_pwd(cwd, sizeof(cwd)) == 0 && strcmp(cwd, "/") == 0,
          "cd .. must hit updated dotdot cache and land in /");

    /* Move /p_c_root into /p_a_new (existing dir) */
    CHECK(sys_mv("/p_c_root", "/p_a_new") == 0, "mv /p_c_root into /p_a_new");
    CHECK(sys_cd("/p_a_new/p_c_root") == 0, "cd /p_a_new/p_c_root");
    CHECK(sys_pwd(cwd, sizeof(cwd)) == 0 && strcmp(cwd, "/p_a_new/p_c_root") == 0, "pwd in moved dir");
    CHECK(sys_cd("..") == 0 && sys_pwd(cwd, sizeof(cwd)) == 0 && strcmp(cwd, "/p_a_new") == 0,
          "cd .. lands in /p_a_new");
    CHECK(sys_cd("/") == 0, "cd /");
    g_pass++;
    return 0;
}

static int test_4_mv_exceptions_and_guards(void)
{
    /* Cycle prevention: cannot move dir into itself or descendant */
    EXPECT_ERR(sys_mv("/p_a_new", "/p_a_new/p_b/cycle"), "mv dir into descendant must fail");

    /* Protected system paths & invalid args */
    EXPECT_ERR(sys_mv("/", "/root_copy"), "mv / must fail");
    EXPECT_ERR(sys_mv(".", "/dot_copy"), "mv . must fail");
    EXPECT_ERR(sys_mv("..", "/dotdot_copy"), "mv .. must fail");
    EXPECT_ERR(sys_mv("/proc", "/proc_moved"), "mv /proc must fail");
    EXPECT_ERR(sys_mv("/proc/sys/vm", "/vm_moved"), "mv /proc/sys/vm must fail");
    EXPECT_ERR(sys_mv("no_such_src", "dst"), "mv non-existent src must fail");
    EXPECT_ERR(sys_mv(NULL, "dst"), "mv NULL src must fail");
    EXPECT_ERR(sys_mv("/p_a_new", NULL), "mv NULL dst must fail");

    /* Overwrite refusal & no-op self move */
    CHECK(sys_touch("mv_e1") == 0 && sys_touch("mv_e2") == 0, "touch mv_e1 & mv_e2");
    EXPECT_ERR(sys_mv("mv_e1", "mv_e2"), "mv overwrite existing file must fail");
    CHECK(sys_mv("mv_e1", "mv_e1") == 0, "mv file to itself is no-op");
    CHECK(sys_rm("mv_e1") == 0 && sys_rm("mv_e2") == 0, "cleanup mv_e1/e2");

    /* Full cleanup of test directories */
    CHECK(sys_rmdir("/p_a_new/p_c_root") == 0, "rmdir p_c_root");
    CHECK(sys_rmdir("/p_a_new/p_b") == 0, "rmdir p_b");
    CHECK(sys_rmdir("/p_a_new") == 0, "rmdir p_a_new");
    g_pass++;
    return 0;
}

int main(void)
{
    fail_msg[0] = '\0';
    int r1 = test_1_pwd_basic();
    int r2 = test_2_mv_file_and_hardlink();
    int r3 = test_3_mv_dir_and_cache_coherence();
    int r4 = test_4_mv_exceptions_and_guards();
    sys_fs_sync(0);

    sys_clear();
    sys_move_cursor(0, 0);
    printf("=== [C-core Extra] pwd & mv Verification ===\n");
    printf("[%s] 1/4 pwd root, deep path & cd ..\n", r1 == 0 ? "PASS" : "FAIL");
    printf("[%s] 2/4 mv file (rename, cross-dir, hardlink)\n", r2 == 0 ? "PASS" : "FAIL");
    printf("[%s] 3/4 mv dir + ancestor pwd + dotdot cache\n", r3 == 0 ? "PASS" : "FAIL");
    printf("[%s] 4/4 mv cycle guard, /proc guard & cleanup\n", r4 == 0 ? "PASS" : "FAIL");
    if (fail_msg[0] != '\0') {
        printf("First failure: %s\n", fail_msg);
    }
    printf("=== RESULT: %d PASSED, %d FAILED ===\n", g_pass, g_fail);
    printf("(Run 'statfs' in shell to verify 0 leaks)\n");
    sys_reflush();
    return g_fail == 0 ? 0 : -1;
}
