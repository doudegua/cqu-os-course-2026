# 阶段 0　环境准备与基线验收

> 完成日期：2026-12-30　执行：AI（WSL Ubuntu-24.04）　验收：本组同学

## 一、做了什么

1. 在 WSL 的 Ubuntu-24.04 中检查并安装实验依赖：`cmake、make、python3、gcc-aarch64-linux-gnu、binutils-aarch64-linux-gnu、libc6-dev-arm64-cross、qemu-system-arm、gdb-multiarch、device-tree-compiler`。
2. 把三个源码 ZIP 解压到 Linux 家目录 `~/os-course/`，不覆盖 Windows 侧原资料：
   - `~/os-course/01-kp-source`
   - `~/os-course/02-qemu-port`
   - `~/os-course/03-qemu-labs`（本阶段和后续 1~7 阶段的主目录）
3. 在 `~/os-course/03-qemu-labs` 运行全套自动检查 `python3 tools/check.py`，确认 12 行 PASS。
4. 运行 `bash tools/debug.sh`，生成 lab1、lab4、lab8、lab10 四个断点的 GDB 记录。
5. 把本组本轮证据复制到本目录（`results.txt`、`check.log`、`debug.log`、`out/lab*/` 的文本记录），并把实际环境写入 `environment_actual.txt`。

## 二、执行步骤（可在 WSL 中原样重放）

```bash
# 1) 安装缺失依赖（首次一次即可）
sudo apt-get update
sudo apt-get install -y cmake make python3 gcc-aarch64-linux-gnu \
  binutils-aarch64-linux-gnu libc6-dev-arm64-cross qemu-system-arm \
  gdb-multiarch device-tree-compiler

# 2) 解压三个源码包到 Linux 家目录
mkdir -p "$HOME/os-course"
cd "/mnt/c/Users/37926/Desktop/project/计算机学习/操作系统/2026年重庆大学操作系统大作业-学生资料/重庆大学操作系统大作业-学生资料"
python3 -m zipfile -e 03-qemu-labs.zip "$HOME/os-course"
python3 -m zipfile -e 01-kp-source.zip "$HOME/os-course"
python3 -m zipfile -e 02-qemu-port.zip "$HOME/os-course"

# 3) 全套检查（约 1~2 分钟，输出 12 行 PASS）
cd "$HOME/os-course/03-qemu-labs"
python3 tools/check.py
cat out/results.txt

# 4) 断点调试（4 台独立虚拟机，依次停在 lab1/4/8/10）
bash tools/debug.sh
cat out/lab1/gdb.txt out/lab4/gdb.txt out/lab8/gdb.txt out/lab10/gdb.txt
```

实际环境记录见 `environment_actual.txt`，与指导书参考环境的差异：

| 项目 | 指导书参考 | 本机实际 |
|---|---|---|
| 系统 | Ubuntu 22.04.5 | Ubuntu 24.04.5 LTS（WSL2，内核 6.6） |
| CMake / Python | 3.22.1 / 3.10 | 3.28.3 / 3.12.3 |
| GCC / Binutils | 11.4.0 / 2.38 | 13.3.0 / 2.42 |
| QEMU / GDB / DTC | 6.2.0 / 12.1 / 1.6.1 | 8.2.2 / 15.1 / 1.7.0 |

版本较新但 12 个用例全部通过。三个 ZIP 的 SHA256 已记入 `environment_actual.txt`。

## 三、结果

`results.txt`（本机实测，2026-12-30）：

```text
PASS lab1  serial checks
PASS lab2  serial checks
PASS lab4  serial checks
PASS lab5  1000 Hz, observed 820.00 ticks/s
PASS lab5c  500 Hz, observed 452.00 ticks/s
PASS lab6  serial checks
PASS lab6c  serial checks
PASS lab7  serial checks
PASS lab7c  serial checks
PASS lab8  serial checks
PASS lab10  13 prompts; CR/LF/CRLF, editing, 0/1/271/272, burst
PASS lab10c  300 bytes: 271 queued, 29 dropped; top recovered
```

说明：lab5/lab5c 的观测频率随运行环境变化（参考记录为 915.92 / 474.00，本机为 820.00 / 452.00），
`check.py` 只要求频率档位正确（1000/500）、样本单调不回退、最后一项大于首项且覆盖一半以上时间窗口。
本组报告应使用本机这一组数据，不照抄参考值。

四个断点现场均与指导书预期一致：

| 实验 | 断点 | 关键读数 |
|---|---|---|
| lab1 | `main` | PC=`0x402000d8`，SP=`0x40220140`（= `__os_sys_sp_end`，低 4 位为 0），`out_str` 在 `0x40220148` |
| lab4 | `OsExcHandleFromLowElEntry` | `esr=0x56000000`（EC=0x15），`xregs[22](x8)=1`，`xregs[30](x0)` 指向 `Hello, my first system call!` |
| lab8 | `main` | `SCTLR=0xc5183d`（M/C/I 置位），`TTBR0_EL1=0x40a00000`，页表前两项 `0x40a02003 / 0x40a01003` |
| lab10 | `ShellTask` | `SCTLR=0xc50838`（M=0，未开 MMU），`UART IMSC(0x09000038)=0x50`（RXIM+RTRIM） |

## 四、你该如何验收

在 PowerShell 执行 `wsl -d Ubuntu-24.04` 进入 Linux，然后：

```bash
cd ~/os-course/03-qemu-labs

# 验收 1：12 个用例全部通过（应输出 12 行 PASS，退出码 0）
python3 tools/check.py; echo "exit=$?"

# 验收 2：逐项看汇总
cat out/results.txt

# 验收 3：断点脚本可复现（应打印 4 次 "Breakpoint 1, ..."）
bash tools/debug.sh | grep -n "Breakpoint 1,"

# 验收 4：查看本目录留存的证据（Windows 侧路径）
ls "/mnt/c/Users/37926/Desktop/project/计算机学习/操作系统/2026年重庆大学操作系统大作业-学生资料/实验记录/阶段0-环境与基线/"
```

（验收 4 也可直接在 Windows 资源管理器打开本目录查看。）

预期：`check.log` 与 `results.txt` 各有 12 行 PASS；`out/lab{1,4,8,10}/gdb.txt` 中四个断点的寄存器与上表一致。
若 lab5 的频率数值与上面不同但仍是 PASS，属正常环境波动。

## 五、本目录文件说明

| 文件 | 内容 |
|---|---|
| `README.md` | 本阶段说明（本文） |
| `results.txt` | `check.py` 生成的 12 行汇总 |
| `check.log` | `check.py` 完整终端输出 |
| `debug.log` | `debug.sh` 完整终端输出（含 4 个断点） |
| `environment_actual.txt` | 实际工具版本、工作目录、三个 ZIP 的 SHA256 |
| `out/lab*/` | 每例的 `serial.uart`、`input.txt`、`gdb.txt`、`elf.txt`、`asm.txt`、`miniEuler.map`、`SHA256SUMS`、`qemu.txt`（构建产物与日志） |
