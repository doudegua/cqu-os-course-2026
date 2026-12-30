# cqu-os-course-2026

重庆大学 2026 年操作系统课程大作业：从零开始构建操作系统（AArch64 裸机 + QEMU）。

## 仓库内容

| 目录 | 说明 |
|---|---|
| `03-qemu-labs/` | **主实验版**：lab1、lab2、lab4、lab5、lab6、lab7、lab8、lab10 及 `tools/check.py` 自动检查脚本、`samples/` 参考日志、`实验指导书.md` |
| `01-kp-source/` | 课程原版源码（面向鲲鹏平台，供阅读对比） |
| `02-qemu-port/` | QEMU 移植对照版（用于复现前缀误匹配等对照） |
| `04-kp-realboard/` | 真机上板（Ascend 310B）指南与打包工具 |
| `Overleaf报告模板/` | 大作业报告 LaTeX 模板 |
| `实验记录/` | AI 辅助完成的阶段 0~7 实验记录：每阶段 README（做了什么/步骤/结果/如何验收）与本组原始证据（串口、反汇编、GDB 日志等） |

## 快速开始

需要 Linux 环境（WSL2 / Ubuntu），安装依赖：

```bash
sudo apt-get update
sudo apt-get install -y cmake make python3 gcc-aarch64-linux-gnu \
  binutils-aarch64-linux-gnu libc6-dev-arm64-cross qemu-system-arm \
  gdb-multiarch device-tree-compiler
```

运行全套 12 个用例（8 个主实验 + 5c/6c/7c/10c 四个对照）：

```bash
cd 03-qemu-labs
python3 tools/check.py
cat out/results.txt        # 期望 12 行 PASS
bash tools/debug.sh        # lab1/4/8/10 的 GDB 断点现场
```

每个实验的详细说明、验收方法与结果见 [实验记录/README.md](实验记录/README.md)。
