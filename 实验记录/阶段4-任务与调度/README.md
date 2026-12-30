# 阶段 4　任务与调度（lab6、lab6c）

> 完成日期：2026-12-30　执行：AI（WSL）　验收：本组同学

## 一、做了什么

1. 构建并运行 lab6（任务 1 prio 30，任务 2 prio 35）与 lab6c（`-DCONTROL=ON`/`SWAP_PRIORITY`，两者交换为 35/30）。
2. 分析 `main.c`、`kernel/task/prt_task_init.c`、`kernel/task/prt_task.c`、`kernel/sched/prt_sched_single.c`、`include/prt_task_external.h` 中的创建、就绪、选中、切换、退出路径。
3. 提取两个用例的任务事件序列，核对与优先级规则（数值越小优先级越高）一致。

## 二、执行步骤

```bash
cd ~/os-course/03-qemu-labs

# 1) 主用例与对照（日志见 check_6_6c.log / results_6_6c.txt）
python3 tools/check.py 6 6c

# 2) 查看两组事件序列
tr -d '\r' < out/lab6/serial.uart  | grep -nE 'task|exit|IDLE|Test1Task'
tr -d '\r' < out/lab6c/serial.uart | grep -nE 'task|exit|IDLE|Test1Task'

# 3) 只统计任务事件（排除启动时的 Test1Task 提示）
python3 - <<'PY'
import re
for n in ('lab6','lab6c'):
    s = open(f'out/{n}/serial.uart','rb').read().decode().replace('\r','')
    print(n, ''.join(re.findall(r'task ([12]) run', s)), 'exits', s.count('exit'), 'IDLE', s.count('IDLE'))
PY
```

## 三、结果

- `results_6_6c.txt`：`PASS lab6 serial checks`、`PASS lab6c serial checks`。
- 事件序列（`out/lab6|lab6c/serial.uart`）：

| 用例 | 优先级（task1/task2） | 序列 | exit 次数 | IDLE |
|---|---|---|---|---|
| lab6 | 30 / 35 | `1×10` → `2×10` | 2 | 1（之后死循环） |
| lab6c | 35 / 30 | `2×10` → `1×10` | 2 | 1（之后死循环） |

  `Test1Task` 是 `main` 里 `PRT_TaskResume(tskHandle1)` 之后、`OsActivate()` 之前打印的，由 main 主线程输出，不算任务事件。

- 代码路径与观察点：
  - **创建（Create 后、Resume 前）**：`PRT_TaskCreate → OsTaskCreateOnly`：从 `g_tskCbFreeList` 取 TCB；`OsTskMemAlloc → OsMemAllocAlign` 从 `stackMem[20][4096]` 分配 4 KiB 栈（仅支持 `size==4096`、对齐 ≤256 字节）；`OsTskContextInit` 在栈顶构造“假现场”——`x0..x29` 填 `0x01010101…` 特征值、`x30 = elr = OsTskEntry`、`spsr = 0x305`（EL1h、屏蔽 D/A/I/F）、`sp=topStack-1*sizeof(TskContext)`；TCB 状态 `OS_TSK_SUSPEND | OS_TSK_INUSE`，**此时还不在就绪队列**。
  - **Resume**：`PRT_TaskResume` 清挂起状态 → `OsMoveTaskToReady → OsTskReadyAdd`：置 `OS_TSK_READY`、`OS_TSK_EN_QUE(g_runQueue)` 入就绪队列、`OsTskHighestSet()` 重新选最高优先级；但此时 `OS_FLG_BGD_ACTIVE` 未置位，不会立刻切换。
  - **启动调度**：`OsActivate` 先用最低优先级（63，`OS_TSK_PRIORITY_LOWEST`）创建并 Resume Idle 任务（入口 `OsTskIdleBgd`，先打印 `IDLE` 然后死循环），再置 `OS_FLG_BGD_ACTIVE | OS_FLG_TSK_REQ`，调用 `OsFirstTimeSwitch`：`OsTskHighestSet` 遍历 `g_runQueue` 选 `priority` 最小者（`prt_task_external.h:220` 循环比较 `taskCb->priority < savedTaskCb->priority`），赋给 `g_highestTask`/`RUNNING_TASK`，`OsTskContextLoad` 恢复刚才伪造的现场进入任务入口 `OsTskEntry → taskEntry`。
  - **任务返回**：`OsTskEntry` 调 `taskEntry`，返回后关中断、调 `OsTaskExit`（`prt_task.c`）：`OsTskReadyDel` 移出就绪队列 → `PRT_Printf("exit\n")` → `OsTskSchedule` 选下一个最高优先级任务切换。任务 1 退出后 task2 运行，task2 退出后 Idle 运行并打印 `IDLE`，之后 `while(TRUE)` 不再返回。
  - **本用例为什么看不到时间片**：两个任务优先级不同、且都不主动阻塞/让出（`PRT_TaskDelay` 被注释且只有声明），所以各自一口气跑完 10 次；`OsTskSchedule` 只做“选最高优先级”，`OsTickDispatcher` 中没有递减时间片或轮转逻辑。该对照只能说明**抢占式优先级选择与退出调度**，不能证明同优先级时间片轮转。
  - **资源上限**：TCB 数组占 1 个 4 KiB 块（`g_tskMaxNum = 4096/sizeof(TskCb) - 2`），任务栈每任务 1 个 4 KiB 块，与 TCB、Idle 等共用 `stackMem[20]`，所以用户任务数远小于 20；退出只移出队列，未回收栈/TCB 的 `stackMemUsed` 标记。

## 四、你该如何验收

```bash
cd ~/os-course/03-qemu-labs

# 验收 1：两组均 PASS
python3 tools/check.py 6 6c
cat out/results.txt

# 验收 2：lab6 恰好是 10 个 "task 1 run" 后接 10 个 "task 2 run"
tr -d '\r' < out/lab6/serial.uart | grep -o 'task [12] run' | sort | uniq -c
# 期望：10 task 1 run，10 task 2 run；且 1 在前
tr -d '\r' < out/lab6/serial.uart  | grep -nE 'task [12] run|exit|IDLE' | head -25

# 验收 3：lab6c 顺序相反（2 在前，1 在后），两者各有 2 次 exit 和 1 次 IDLE
tr -d '\r' < out/lab6c/serial.uart | grep -o 'task [12] run' | head -3
```

本目录证据：`results_6_6c.txt`、`check_6_6c.log`、`out/lab6/`、`out/lab6c/`（`serial.uart`、`asm.txt`、`elf.txt`、`miniEuler.map`、`SHA256SUMS`）。
