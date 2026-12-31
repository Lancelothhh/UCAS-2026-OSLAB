# UCAS-2026-OSLAB

中国科学院大学 2026 年操作系统研讨课实验代码。实验平台为 RISC-V，各阶段的源码、测试程序和提交记录保存在对应分支中。

## 实验分支

| 分支 | 实验内容 |
| --- | --- |
| [`P0-task1`](https://github.com/Lancelothhh/UCAS-2026-OSLAB/tree/P0-task1)、[`P0-task2`](https://github.com/Lancelothhh/UCAS-2026-OSLAB/tree/P0-task2) | Project 0 的两项预备实验 |
| [`Project1`](https://github.com/Lancelothhh/UCAS-2026-OSLAB/tree/Project1) | Bootloader、内核镜像构建与用户程序加载 |
| [`Project2`](https://github.com/Lancelothhh/UCAS-2026-OSLAB/tree/Project2) | 任务调度、时钟中断与锁 |
| [`Project3`](https://github.com/Lancelothhh/UCAS-2026-OSLAB/tree/Project3) | 进程管理、多核调度、同步原语与邮箱通信 |
| [`Project3_c_core`](https://github.com/Lancelothhh/UCAS-2026-OSLAB/tree/Project3_c_core) | Project 3 的 C-core 分支，包含细粒度锁和生产者–消费者测试 |
| [`Project4`](https://github.com/Lancelothhh/UCAS-2026-OSLAB/tree/Project4) | Sv39 虚拟内存、页表、缺页处理与页面换出 |
| [`Project5`](https://github.com/Lancelothhh/UCAS-2026-OSLAB/tree/Project5) | e1000 网卡驱动与网络收发 |
| [`Project6`](https://github.com/Lancelothhh/UCAS-2026-OSLAB/tree/Project6) | 文件系统、缓存和 Shell 文件操作 |

## 编译与运行

在课程实验虚拟机中运行。编译依赖 GNU Make、宿主机 GCC 和 `riscv64-unknown-linux-gnu-` 交叉工具链。QEMU 和 U-Boot 的路径由各分支的 `Makefile` 配置，默认从 `~/OSLab-RISC-V` 下查找。

以下以 Project 4 为例：

```bash
git clone -b Project4 https://github.com/Lancelothhh/UCAS-2026-OSLAB.git
cd UCAS-2026-OSLAB
make all
make run-smp
```

进入 U-Boot 命令行后输入 `loadbootm` 启动内核。Project 1 和 Project 2 使用 `make run`，Project 5 和 Project 6 可用 `make run-net` 启动带 e1000 网卡的 QEMU。

各阶段的测试源码位于对应分支的 `test/test_projectN/`。Project 6 的测试命令、缓存基准和持久化测试步骤见[文件系统测试手册](https://github.com/Lancelothhh/UCAS-2026-OSLAB/blob/Project6/FS_TEST_MANUAL.md)。
