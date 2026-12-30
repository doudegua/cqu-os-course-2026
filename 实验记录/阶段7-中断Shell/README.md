# 阶段 7　中断驱动的串口 Shell（lab10、lab10c）

> 完成日期：2026-12-30　执行：AI（WSL）　验收：本组同学

## 一、做了什么

1. 构建并通过 `python3 tools/check.py 10 10c`，保存主用例与满载对照的原始串口、输入序列。
2. 读取 `main.c`、`bsp/pl011.c`、`bsp/prt_exc.c`、`kernel/shell/shmsg.c`、`kernel/task/prt_task.c`，还原整条链路：PL011 RX 中断（IRQ 33）→ `OsUartRxHandle` 排空 FIFO → 272 格环形队列 → 每字符 `PRT_SemPost(sem_uart_rx)` → `ShellTask`（prio 9）`PRT_SemPend` 取字符 → 行编辑/命令分发。
3. 逐项核对指导书 4.8 的测试输入：`top`/`tick`/`topxxx`、空行 CR/LF/CRLF、退格编辑、271/272 边界、`tick\rtop\rtick\r` 连续发送、以及 10c 的 300 字节满载丢包与恢复。
4. 按指导书 5.1，用 **02 移植对照版** 构建 lab10 并发送 `topxxx`，与 03 对比前缀误匹配（02 显示任务表，03 提示 `unknown command`）。
5. 用 GDB 断在 `ShellTask` 核对 SCTLR 与 UART 中断屏蔽寄存器。

## 二、执行步骤

```bash
cd ~/os-course/03-qemu-labs

# 1) 主用例与满载对照
python3 tools/check.py 10 10c
cat out/results.txt

# 2) 查看关键输出
tr -d '\r' < out/lab10/serial.uart  | tail -40
tr -d '\r' < out/lab10c/serial.uart | tail -8
cat out/lab10/input.txt       # 自动测试实际发送的字节序列

# 3) 断点
bash tools/debug.sh >/dev/null 2>&1 || true
cat out/lab10/gdb.txt
# 手工：bash tools/qemu.sh out/lab10/miniEuler.elf 见 miniEuler # 后输入 top / tick / topxxx

# 4) 02 对照版
cd ~/os-course/02-qemu-port
cmake -S lab10/src -B out/old
cmake --build out/old --parallel 4
bash tools/qemu.sh out/old/miniEuler.elf
# 出现提示符后输入 topxxx 回车（CR），观察输出了任务表；Ctrl+C 结束
```

## 三、结果

### 主用例 lab10

- `results_10_10c.txt`：

```text
PASS lab10  13 prompts; CR/LF/CRLF, editing, 0/1/271/272, burst
PASS lab10c  300 bytes: 271 queued, 29 dropped; top recovered
```

- 自动测试输入序列（`out/lab10/input.txt`）：`top\r`、`tick\r\n`、`tick\n`、`topxxx\r`、`\r`、`x\n`、`tox\x08p\r`、271 个 `a`+`\r`、272 个 `a`+`\r`、`tick\rtop\rtick\r`。串口共 **13 个** `miniEuler # ` 提示符，`unknown command` 3 次（`topxxx`、`x`、271 个 `a`），`line too long` 1 次（272 个 `a`），`Total 2 tasks` 3 次，`Current Tick:` 4 次，无 `RX error`。

- 串口关键片段（`out/lab10/serial.uart`，去 `\r`）：

```text
miniEuler # top
PID		Priority	Stack Size
1		63		4096
0		9		4096
Total 2 tasks
miniEuler # tick
Current Tick: 4
miniEuler # tick
Current Tick: 209
miniEuler # topxxx
unknown command
miniEuler #
miniEuler # x
unknown command
miniEuler # tox p        ← 输入 tox + 退格 + p，退格回显 "\b \b"
PID		Priority	Stack Size
1		63		4096
0		9		4096
Total 2 tasks
miniEuler # aaaa…(271 个)
unknown command
miniEuler # aaaa…(272 个)
line too long
miniEuler # tick
Current Tick: 1192
miniEuler # top
Total 2 tasks
miniEuler # tick
Current Tick: 1192
```

| 测试输入 | 03 实测结果 | 说明 |
|---|---|---|
| `top` | 任务表：PID 1/Priority 63/Stack 4096（Idle，wfi 死循环，不打印）、PID 0/Priority 9/Stack 4096（Shell） | 遍历 `g_runQueue`（`OsDisplayTasksInfo`），仅就绪队列，不代表 CPU 占用率 |
| `tick` | `Current Tick: 4 / 209 / 1192` 等 | 读 `g_uniTicks`；间隔约 250 ms 的两次不同（4→209），紧邻连续输入可相同（1192→1192） |
| `topxxx`、`x` | `unknown command` | 仅长度恰为 3 的 `top` 或 4 的 `tick` 被识别（`shmsg.c` 逐字符长度比较），无前缀误匹配 |
| 空行 / 单独 CR / LF / CRLF | 只恢复提示符；`afterCR` 抑制 CR 后的单个 LF，CRLF 只结束一次 | 13 个提示符计数包含初始提示符 |
| `tox` + 退格 + `p` + CR | 显示任务表 | `\b`(0x08) 或 127 回退 `n` 并回显 `"\b \b"` |
| 271 个 `a` + CR | `unknown command` | 行缓冲 `cmd[272]`，`n < sizeof(cmd)-1` 最多存 271 字符 |
| 272 个 `a` + CR | `line too long` | 第 272 个字符置 `overflow=1`，整行拒绝 |
| `tick\rtop\rtick\r` 一次写入 | 三次响应完整 | 环形队列缓存，Shell 依次消费不丢 |
| 10c：暂停消费，发送 300 个 `z`，再发 CR、`top` | 入队 271、丢 29；CR 得到 `RX error; dropped=29`；随后 `top` 正常 | 272 格队列留一格判满；`discard` 标记丢弃残行并在下一个可入队换行处发布错误标记 |

- 10c 串口片段：`...zzzz(271 个)…` → `RX error; dropped=29` → `miniEuler # top` → `Total 2 tasks`；共 3 个提示符。

### 02 对照版（前缀误匹配）

`02_topxxx_serial.uart`（02 构建日志 `build_02.log`）：提示符后输入 `topxxx`，02 **直接打印了任务表**：

```text
miniEuler # IDLE
topxxx
PID		Priority	Stack Size
1		63		4096
0		9		4096
Total 2 tasks
miniEuler # tick
Current Tick: 3518
miniEuler # 
```

原因：02 的命令匹配是“输入前缀等于命令名即命中”（`top` 匹配 `topxxx` 前 3 字节）；03 改为按整行长度+逐字符精确比较，并且修复了行缓冲/环形队列满检测、回显与 RX 错误处理。另外 02 的 Idle 会打印 `IDLE`，03 的 Idle 改为 `while(TRUE) wfi;` 不打印。

### 链路与代码要点

- `main.c`：`OsGicConfigRegister → OsHwiInit → OsGicEnableInt(30) → CoreTimerInit → OsTskInit → OsSemInit → PRT_UartInit → ShellTaskInit → PRT_UartInterruptInit → OsActivate`。注意顺序：先创建 Shell 任务、后使能 UART 中断（修复了“先开中断后建信号量”的竞态）。
- `pl011.c`：`PRT_UartInterruptInit` 建 `sem_uart_rx`(初值 0)、设 `UART_INT_NUM=33` 优先级并 `OsGicEnableInt`、写 `UART_IMSC = RXRIS | RTRIS`（RXIM bit4 + RTRIM bit6 = **0x50**）。`OsUartRxHandle` 在 `FR.RXFE==0` 时循环读 `DR`；入队条件 `next=(pos+1)%272; next==read → 满`，满则 `dropped++`、`discard=1`；丢弃状态下非换行字符全部计数丢弃，直到遇到 `\r`/`\n` 就把一个 `c=0` 的“错误标记”入队，并 `PRT_SemPost(sem_uart_rx)` 唤醒 Shell。Post 失败（计数上限）会回滚写指针并 `discard=1`。
- `prt_exc.c`：`OsHwiDispatch` 读 `OsHwiNumGet()`，`OsHwiHandleActive` 中 `case 30 → OsTickDispatcher`，`case UART_INT_NUM(33) → OsUartRxHandle`，随后 `OsHwiClear`。
- `shmsg.c`：`ShellTask` 循环 `PRT_SemPend(sem_uart_rx, OS_WAIT_FOREVER)`，在 `PRT_HwiLock/Restore` 保护下取队头字符（出队后 `shellBufReadOffset=(+1)%272`）；`afterCR` 吃掉 CR 后的 LF；收到 `\r`/`\n`/`0` 时：`c==0` 打印 `RX error; dropped=%u`，`overflow` 打印 `line too long`，长度为 3 的 `top` 调 `OsDisplayTasksInfo`，长度为 4 的 `tick` 调 `OsDisplayCurTick`，其他非空行 `unknown command`，非空则打印提示符；普通字符存 `cmd` 并回显；`\b/127` 退格；满 271 后置 `overflow` 不再存。
- `prt_task.c`：`OsDisplayTasksInfo` 遍历 `g_runQueue` 打印 PID/Priority/StackSize 和 `Total N tasks`。
- 断点（`out/lab10/gdb.txt`）：断在 `ShellTask`（`pc=0x402036cc`，`sp=0x4022b7e0` 在 `stackMem` 内），`SCTLR=0xc50838` —— **M 位(bit0)=0，lab10 未开启 MMU**（`start.S` 中 `// BL mmu_init` 被注释，虽然链接进了 `mmu.c/cache_asm.S`）；`0x09000038`(UART_IMSC)=`0x50`=RXIM(0x10)|RTRIM(0x40)，与串口只有 RX 中断使能一致。

## 四、你该如何验收

```bash
cd ~/os-course/03-qemu-labs

# 验收 1：两个用例 PASS
python3 tools/check.py 10 10c
cat out/results.txt

# 验收 2：主用例 13 个提示符、无 RX error
python3 - <<'PY'
s=open('out/lab10/serial.uart','rb').read().decode().replace('\r','')
print('prompts', s.count('miniEuler # '), 'unknown', s.count('unknown command'),
      'toolong', s.count('line too long'), 'top', s.count('Total 2 tasks'),
      'tick', s.count('Current Tick:'), 'rxerr', s.count('RX error'))
PY
# 期望 prompts 13，unknown 3，toolong 1，top 3，tick 4，rxerr 0

# 验收 3：10c 满载恢复
tr -d '\r' < out/lab10c/serial.uart | tail -8
# 期望：RX error; dropped=29 → miniEuler # top → Total 2 tasks

# 验收 4：自己交互一次（看到 miniEuler # 后输入；Ctrl+C 退出）
bash tools/qemu.sh out/lab10/miniEuler.elf
#   输入：top 回车；tick 回车；topxxx 回车；退格编辑；长行…
#   期望：top 显示 2 个任务（1/63/4096 与 0/9/4096）；topxxx 为 unknown command

# 验收 5：02 对照（可选）
cd ~/os-course/02-qemu-port && bash tools/qemu.sh out/old/miniEuler.elf
#   输入 topxxx 回车 → 02 会显示任务表（前缀误匹配），与 03 不同
```

本目录证据：`results_10_10c.txt`、`check_10_10c.log`、`out/lab10/`、`out/lab10c/`、`02_topxxx_serial.uart`、`build_02.log`、`debug_all.log`。
