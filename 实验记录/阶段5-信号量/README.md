# 阶段 5　信号量（lab7、lab7c）

> 完成日期：2026-12-30　执行：AI（WSL）　验收：本组同学

## 一、做了什么

1. 构建并运行 lab7（`sem_sync` 初值 0）与 lab7c（`-DCONTROL=ON` → `INITIAL_COUNT=1`）。
2. 读取 `main.c`、`kernel/sem/prt_sem.c`、`kernel/sem/prt_sem_init.c`、`include/prt_sem.h`，追踪 `PRT_SemPend → OsSemPendNotNeedSche / OsSemPendParaCheck / OsSemPendListPut` 与 `PRT_SemPost → OsSemPostSchePre → OsSemPendListGet → OsTskScheduleFastPs`。
3. 画出两组的 P/V 时间线（任务 2 prio 30，任务 1 prio 35），解释为什么 V 的“进入”和“返回”之间会发生调度。
4. 解析 `probe` 的三个错误码（`OS_ERRNO_BUILD_ERROR(OS_MID_SEM=7, errno)` = `0x02000700 | errno`）以及 `probe reuse OK`。

## 二、执行步骤

```bash
cd ~/os-course/03-qemu-labs

# 1) 主用例与对照
python3 tools/check.py 7 7c
cat out/results.txt

# 2) 查看事件顺序
tr -d '\r' < out/lab7/serial.uart  | grep -nE 'task[12]run|probe|P enter|P return|V enter|V return|task [12] run|exit|IDLE'
tr -d '\r' < out/lab7c/serial.uart | grep -nE 'task[12]run|probe|P enter|P return|V enter|V return|task [12] run|exit|IDLE'

# 3) 统计 P/V 事件与任务序列
python3 - <<'PY'
import re
for n in ('lab7','lab7c'):
    s = open(f'out/{n}/serial.uart','rb').read().decode().replace('\r','')
    print(n, re.findall(r'[PV] (?:enter|return=\w+)', s))
    print('  ', re.findall(r'probe [^\n]*', s))
    print('  ', ''.join(re.findall(r'task ([12]) run', s)))
PY
```

## 三、结果

- `results_7_7c.txt`：`PASS lab7 serial checks`、`PASS lab7c serial checks`。
- 两组完整关键事件（去 `\r` 后）：

**lab7（初值 0）**

```text
task2runrun
probe empty=2000705 finite=2000712 invalid=2000702
probe reuse OK
P enter count=0
task1run ...
V enter
P return=0
task 2 run ...          ×5
exit
V return=0
task 1 run ...          ×5
exit
IDLE
```

**lab7c（初值 1）**

```text
task2runrun
probe empty=2000705 finite=2000712 invalid=2000702
probe reuse OK
P enter count=1
P return=0
task 2 run ...          ×5
exit
task1run ...
V enter
V return=0
task 1 run ...          ×5
exit
IDLE
```

| 用例 | P/V 事件顺序 | 任务输出序列 |
|---|---|---|
| lab7（初值 0） | `P enter → V enter → P return=0 → V return=0` | `2×5 → 1×5` |
| lab7c（初值 1） | `P enter → P return=0 → V enter → V return=0` | `2×5 → 1×5` |

**时间线解释**

- **初值 0（lab7）**：task2（prio 30）先运行，打印 `P enter count=0`，调 `PRT_SemPend(sem_sync, OS_WAIT_FOREVER)`。`OsSemPendNotNeedSche` 发现 `semCount==0` 返回 FALSE；`OsSemPendParaCheck` 通过（`timeout != 0`）；`OsSemPendListPut` 把 task2 从就绪队列 `OS_TSK_READY` 移除、置 `OS_TSK_PEND`、按优先级/FIFO 挂到 `semList`，`OsTskScheduleFastPs` 切换。此时只有 task1（prio 35）就绪，于是 task1 运行：打印 `V enter`，调 `PRT_SemPost`。`OsSemPostErrorCheck`/`OsSemPostIsInvalid` 通过后，`semList` 非空 → `OsSemPostSchePre` 取首个等待者 task2、置 owner；**`OsTskScheduleFastPs` 立即按优先级抢占**：task2 比 task1 优先级高，所以 task2 在 P 中返回（打印 `P return=0`），接着跑完 5 次循环并 `exit`。task2 退出后调度回 task1，`PRT_SemPost` 才返回到用户代码打印 `V return=0`，然后 task1 跑 5 次循环、`exit`，最后 IDLE。**这就是“V 进入与 V 返回之间被调度打断”的原因**。
- **初值 1（lab7c）**：task2 的 `P` 直接走 `OsSemPendNotNeedSche`：`semCount>0` → 减 1 并记 owner，不需要调度，立刻打印 `P return=0`；task2 跑完 5 次退出后 task1 才首次运行，打印 `V enter`，此时无等待者，`PRT_SemPost` 走 `else` 分支 `semCount++` 后直接返回 `V return=0`，task1 再跑 5 次。
- **probe（task2 内，独立空信号量 `probe`）**：
  - `PRT_SemPend(probe, 0)`：`OsSemPendParaCheck` 中 `timeout==0` → `OS_ERRNO_SEM_UNAVAILABLE` = `0x02000705`；
  - `PRT_SemPend(probe, 5)`：`timeout != OS_WAIT_FOREVER` → `OS_ERRNO_SEM_FUNC_NOT_SUPPORT` = `0x02000712`（有限等待未实现）；
  - `PRT_SemPend((SemHandle)-1, 0)`：`semHandle >= g_maxSem` → `OS_ERRNO_SEM_INVALID` = `0x02000702`；
  - 随后 `PRT_SemPost(probe)` 使计数 1，`PRT_SemPend(probe, 0)` 成功消费，打印 `probe reuse OK`——验证错误检查不会留下残留等待状态。
- 代码要点：`PRT_SemCreate` 只创建计数型信号量（`SEM_TYPE_COUNT`、`SEM_MODE_FIFO`），控制块从 `OsSemInit` 分配的 4 KiB 池（`g_allSem`）里取；`PRT_SemPend` 在 `OS_INT_ACTIVE` 时返回 `OS_ERRNO_SEM_PEND_INTERR`；`PrT_SemPost` 对二值信号量有 `SEM_TYPE_BIN` 溢出判断，对计数信号量有 `OS_SEM_COUNT_MAX` 溢出判断（`OS_ERRNO_SEM_OVERFLOW`）。
- 限制：有限等待/超时唤醒未实现（`0x02000712`），该计数信号量未验证互斥锁所有权或优先级继承。

## 四、你该如何验收

```bash
cd ~/os-course/03-qemu-labs

# 验收 1：两组均 PASS
python3 tools/check.py 7 7c
cat out/results.txt

# 验收 2：两组 probe 行与错误码一致
tr -d '\r' < out/lab7/serial.uart | grep -E 'probe'
# 期望：probe empty=2000705 finite=2000712 invalid=2000702
#       probe reuse OK

# 验收 3：P/V 时序（关键差异）
tr -d '\r' < out/lab7/serial.uart  | grep -nE 'P enter|P return|V enter|V return'
# 期望 lab7:  P enter(0) → V enter → P return=0 → V return=0
tr -d '\r' < out/lab7c/serial.uart | grep -nE 'P enter|P return|V enter|V return'
# 期望 lab7c: P enter(1) → P return=0 → V enter → V return=0

# 验收 4：任务输出均为 2×5 后 1×5，两次 exit、一次 IDLE
tr -d '\r' < out/lab7/serial.uart | grep -o 'task [12] run' | sort | uniq -c
```

本目录证据：`results_7_7c.txt`、`check_7_7c.log`、`out/lab7/`、`out/lab7c/`（`serial.uart`、`asm.txt`、`elf.txt`、`miniEuler.map`、`SHA256SUMS`）。
