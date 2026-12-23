# UCAS-OS Project 6 文件系统测试手册（含新增功能 `pwd` 与 `mv`）

---

## 1. 系统与文件系统规格概览

| 项目 | 规格说明 |
| :--- | :--- |
| 磁盘布局 | `0 ~ start_sector`: Boot + Kernel + App；`start_sector ~ +64 MiB`: Swap 区；`512 MiB ~ 1024 MiB`（起始扇区 `1048576`）: 物理文件系统区 |
| 文件系统容量 | 512 MiB（`131072` 个 4 KB 数据块），末尾块 `131071` 为备份 Superblock |
| 块大小 / Inode / Dentry | 逻辑块 `4096 B`（8 扇区）；总 Inode 数 `8192`（`128 B`/项）；Dentry `64 B`/项（`MAX_NAME_LEN = 56`） |
| 大文件支持 | 直接块（12）+ 一级间接块（1024）+ 二级间接块（1024×1024），支持空洞文件与 ≥ 128 MiB 单文件 |
| 缓存模块（C-core） | Page Cache（2048 块 = 8 MiB，哈希索引）+ Dentry Hash Cache（8192 桶，O(1) 查找）+ Inode Cache（8192 项）；支持 `/proc/sys/vm` 动态切换 `write back` / `write through` |
| **C-core 新增功能** | **`pwd`**（查看当前工作目录绝对路径）与 **`mv`**（文件/目录移动与重命名） |

---

## 2. 编译与运行方式

### 2.1 编译镜像
```bash
cd /home/stu/OSLab-RISC-V/lab1
make all
```
编译产物包含内核 `build/main`、用户态 `build/shell` 及全部测试程序（`rwfile`、`test_acore`、`test_ccore`、`test_pwd_mv`、`bench_data`、`bench_meta`、`bench_write`），并在 `build/image` 生成 1 GiB 稀疏镜像。

### 2.2 启动运行
- **QEMU 运行**：
  ```bash
  make run-smp     # 若 init/main.c 已注释 e1000_init()
  # 或
  make run-net     # 挂载 e1000 网卡启动
  ```
- **开发板上板运行**：
  ```bash
  make floppy      # 仅烧写内核与 app 到 SD 卡开头，不破坏 512 MiB 处的文件系统
  make minicom     # 打开串口终端
  ```

> **注意**：测试**重启持久化**或**断电可靠性**时，退出 QEMU / 重启开发板后直接运行 `make run-smp`（或 `make run-net`），**不要重新执行 `make all`**（否则会重建空白 `build/image`）。

---

## 3. 新增功能（`pwd` 与 `mv`）规格与边界约定

### 3.1 系统调用与 Shell 命令

| 功能 | 系统调用号 | 用户态接口（`tiny_libc/include/unistd.h`） | Shell 命令 |
| :--- | :---: | :--- | :--- |
| 查看当前路径 | `SYSCALL_FS_PWD = 82` | `int sys_pwd(char *buf, int size);` | `pwd` |
| 移动 / 重命名 | `SYSCALL_FS_MV = 83` | `int sys_mv(char *src_path, char *dst_path);` | `mv <src> <dst>` |

### 3.2 `pwd` 行为约定
- 从当前工作目录 `current_dir_ino` 沿 `".."` 逐级回溯至根目录 `ROOT_INO`，实时拼接绝对路径返回：
  - 根目录返回 `"/"`；多级目录返回如 `"/a/b/c"`。
  - 若中途通过 `mv` 重命名或移动了当前目录或其祖先目录，`pwd` 会实时反映最新路径。
  - 若 `buf != NULL` 且 `size` 不足以容纳路径（含 `'\0'`），返回 `-1`；若 `buf == NULL`，内核直接打印路径。

### 3.3 `mv` 行为约定与边界处理
- **支持的操作**：
  1. **同目录重命名**（文件或目录）：`mv a.txt b.txt`、`mv dir1 dir2`。
  2. **跨目录移动并改名**（文件或目录）：`mv a.txt d1/b.txt`、`mv d1/sub d2/newsub`。
  3. **移入已存在目录**：当 `<dst>` 是已存在目录时，自动移入该目录并保留原文件名（`mv a.txt dir1` 等价于 `mv a.txt dir1/a.txt`）。
  4. **原地移动（no-op）**：`<src>` 与目标位置完全一致（如 `mv a.txt a.txt`）直接返回 `0`，不破坏数据。
  5. **硬链接保持**：移动普通文件为 O(1) 纯元数据操作，不复制数据块，原 inode 与硬链接引用计数 `nlinks` 保持不变。
  6. **缓存一致性**：跨父目录移动目录时，同步更新被移目录内 `".."` 目录项、源/目标父目录 `nlinks`，并同步刷新 Dentry Hash Cache 中的 `".."` 缓存项，确保后续 `cd ..` 与 `pwd` 一致。
- **拒绝并返回 `-1` 的异常场景**：
  1. 参数为 `NULL`、空串 `""`、源文件/目录不存在或目标父目录不存在。
  2. **拒绝覆盖已有目标**：若目标路径已存在同名普通文件，或目标目录中已存在同名项，返回 `-1`（不隐式覆盖）。
  3. **防目录成环**：禁止将目录移动到自身或其任意子目录下（如 `mv d1 d1/sub/x`）。
  4. **保护系统路径**：禁止移动根目录 `/`、`.`、`..`，以及系统配置路径 `/proc`、`/proc/sys`、`/proc/sys/vm`。

---

## 4. 新增功能测试用例（`pwd` & `mv`）

### 4.1 自动化测试程序（推荐首测）
在 Shell 中依次执行：
```bash
statfs
exec test_pwd_mv
statfs
```
**预期结果**：
1. 屏幕清空后打印：
   ```text
   === [C-core Extra] pwd & mv Verification ===
   [PASS] 1/4 pwd root, deep path & cd ..
   [PASS] 2/4 mv file (rename, cross-dir, hardlink)
   [PASS] 3/4 mv dir + ancestor pwd + dotdot cache
   [PASS] 4/4 mv cycle guard, /proc guard & cleanup
   === RESULT: 4 PASSED, 0 FAILED ===
   ```
2. 前后两次 `statfs` 的 `used inode count` 与 `used block count` **完全一致**（无任何资源泄漏）。

### 4.2 手动交互测试步骤与预期输出

#### 用例 A：`pwd` 基础与多级目录
```bash
cd /
pwd                     # 预期输出: /
mkdir d1
mkdir d1/d2
cd d1/d2
pwd                     # 预期输出: /d1/d2
cd ..
pwd                     # 预期输出: /d1
cd /
```

#### 用例 B：`mv` 文件重命名、跨目录移动与硬链接保持
```bash
touch a.txt
exec rwfile             # （可选）或使用现有含内容文件
ln a.txt a_link.txt
ls -l a.txt             # 预期: nlinks=2
mv a.txt b.txt          # 同目录重命名，预期成功
ls b.txt                # 预期: b.txt 存在；ls a.txt 报错不存在
mv b.txt d1             # 移入已存在目录 d1，等价于 d1/b.txt
ls -l d1/b.txt          # 预期: ino 与 a_link.txt 相同，nlinks=2
mv d1/b.txt d1/d2/c.txt # 跨目录移动并改名
rm d1/d2/c.txt
rm a_link.txt
```

#### 用例 C：`mv` 目录跨父目录移动 + `pwd` 与 `cd ..` 缓存一致性
```bash
cd /d1/d2
pwd                     # 预期输出: /d1/d2
mv /d1 /d1_renamed      # 重命名祖先目录
pwd                     # 预期输出: /d1_renamed/d2（实时更新）
mv /d1_renamed/d2 /d2_top   # 跨父目录移动到根目录
pwd                     # 预期输出: /d2_top
cd ..
pwd                     # 预期输出: /（验证 ".." 缓存与磁盘均已更新）
rmdir /d2_top
rmdir /d1_renamed
```

#### 用例 D：`mv` 异常边界拦截
```bash
mkdir x
mkdir x/y
mv x x/y/z              # 预期失败: mv: cannot move 'x' to 'x/y/z'（防成环）
mv / /bad               # 预期失败（保护根目录）
mv /proc/sys/vm /bad    # 预期失败（保护系统配置文件）
touch f1
touch f2
mv f1 f2                # 预期失败（拒绝覆盖已有文件）
mv f1 f1                # 预期成功（原地 no-op）
rm f1
rm f2
rmdir x/y
rmdir x
```

#### 用例 E：`mv` 持久化验证（配合 Cache 策略）
```bash
mkdir pdir
touch pdir/pfile.txt
mv pdir/pfile.txt pdir/renamed.txt
cache wt                # 切换 write through 立即刷盘（或执行 cache sync）
# 退出 QEMU / 重启开发板（不要 make all），重启后执行：
ls pdir                 # 预期看到 renamed.txt（无 pfile.txt）
rm pdir/renamed.txt
rmdir pdir
cache wb 30
```

---

## 5. 原有核心与 C-core 功能回归测试命令

| 测试项 | Shell 命令 | 验收标准 |
| :--- | :--- | :--- |
| Task 2 文件读写 | `touch 1.txt` → `exec rwfile` → `cat 1.txt` | 输出 10 句 `hello world!`，重启后 `cat 1.txt` 仍一致 |
| A-core 综合测试 | `statfs` → `exec test_acore` → `statfs` | `[1][2][3]` 全 PASS，128 MiB 稀疏文件与硬链接 0 泄漏 |
| C-core 公共互测（表 P6-6 1~7 项） | `statfs` → `exec test_ccore` → `statfs` | `RESULT: 7 PASSED, 0 FAILED`，前后 `statfs` 一致 |
| C-core 评测 1（数据读缓存） | `exec bench_data` | `Checksum: MATCH (PASS)`，热读显著快于冷读 |
| C-core 评测 2（5000 文件元数据缓存） | `exec bench_meta` | 有缓存随机 `ls -l` 显著快于无缓存 |
| C-core 评测 3（写策略与断电对比） | `exec bench_write` / `wb_crash` / `wt_crash` | `write back` 快于 `write through`；断电后 `crash_wt.txt` 完整保留、`crash_wb.txt` 丢失 |
| Cache 策略交互命令 | `cache` / `cache wt` / `cache wb 10` / `cache sync` | 正确读写 `/proc/sys/vm` 并生效 |

---

## 6. AI 辅助开发记录（提交附表）

- **使用模型**：Gemini Neon（Antigravity Agent）
- **新增功能**：`pwd`（基于 `..` 实时回溯的当前目录绝对路径查询）与 `mv`（支持同目录/跨目录文件与目录移动重命名、防目录成环、系统路径保护及 Dentry/Inode/Page 三层缓存一致性维护）
- **核心设计 Prompt 摘要**：
  > “现在我们来完成任务书的最后一部分，我打算实现 pwd 与 mv 功能。请你依据现有代码，规划新功能的结构，确保接入改动面较小且能与现有的 cache 机制适配。先规划功能，输出预期改动，待我审阅后完成。”

