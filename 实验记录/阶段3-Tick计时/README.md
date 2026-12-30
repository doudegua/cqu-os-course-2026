# 阶段 3　Tick 计时（lab5、lab5c）

> 完成日期：2026-12-30　执行：AI（WSL）　验收：本组同学

## 一、做了什么

1. 构建并运行主用例 lab5（`OS_TICK_PER_SECOND=1000`）与对照 lab5c（500 Hz），保存两组串口输出。
2. 读取 `timer.c / hwi_init.c / prt_exc.c / prt_tick.c / cpu_config.h`，说明 GIC 初始化（`OsGicConfigRegister → OsHwiInit → OsGicEnableInt(30)`）、`CoreTimerInit` 写 `CNTP_TVAL_EL0 = CNTFRQ/OS_TICK_PER_SECOND` 并 `DAIFClr #2` 开 IRQ，以及 IRQ 入口 `OsHwiDispatch → OsHwiNumGet → OsHwiHandleActive(30) → OsTickDispatcher → OsHwiClear` 的调用链。
3. 按 `ΔTick × CNTFRQ / ΔCNTPCT` 复算观测频率，与理想 1000/500 Hz 对照，给出偏差来源的定量分析。

## 二、执行步骤

```bash
cd ~/os-course/03-qemu-labs

# 1) 主用例与对照（日志见 check_5_5c.log / results_5_5c.txt）
python3 tools/check.py 5 5c

# 2) 查看两组串口
tr -d '\r' < out/lab5/serial.uart  | grep -E 'rate=|sample='
tr -d '\r' < out/lab5c/serial.uart | grep -E 'rate=|sample='

# 3) 复算（也可手算）
python3 - <<'PY'
import re
for n in ('lab5','lab5c'):
    s = open(f'out/{n}/serial.uart','rb').read().decode().replace('\r','')
    freq = int(re.search(r'freq=(\d+)', s)[1])
    rows = [tuple(map(int,r)) for r in re.findall(r'sample=(\d+) cycles=(\d+) ticks=(\d+)', s)]
    last = rows[-1]
    print(n, 'freq', freq, 'ticks', last[2], 'cycles', last[1],
          'observed', round(last[2]*freq/last[1], 2), 'ticks/s',
          'cycles_per_tick', round(last[1]/last[2], 1))
PY
```

`main.c` 中的采样方式：`for i in 1..10` 忙等 `counter() - start >= i*CNTFRQ/20`，即每约 50 ms 读一次累计 `PRT_TickGetCount()`；`counter()` 读 `CNTPCT_EL0`（`isb` 后 `mrs`）。

## 三、结果

- `results_5_5c.txt`（本轮实测）：

```text
PASS lab5  1000 Hz, observed 853.74 ticks/s
PASS lab5c  500 Hz, observed 448.00 ticks/s
```

- 串口输出 `rate=1000 freq=62500000` / `rate=500 freq=62500000`，即 `CNTFRQ_EL0 = 62,500,000 Hz`。

**lab5（1000 Hz，理想重装周期 `62500000/1000 = 62500` 计数）**

| sample | cycles | ticks（累计） | 折合频率 ticks/s |
|---:|---:|---:|---:|
| 1 | 3,131,770 | 44 | 878.10 |
| 2 | 6,250,012 | 88 | 880.00 |
| 3 | 9,375,016 | 132 | 880.00 |
| 4 | 12,500,015 | 174 | 870.00 |
| 5 | 15,626,450 | 218 | 871.92 |
| 6 | 18,750,014 | 260 | 866.67 |
| 7 | 21,875,014 | 303 | 865.71 |
| 8 | 25,002,646 | 347 | 867.41 |
| 9 | 28,125,040 | 389 | 864.44 |
| 10 | 31,259,389 | 427 | **853.74** |

**lab5c（500 Hz，理想重装周期 `125000` 计数）**

| sample | cycles | ticks（累计） | 折合频率 ticks/s |
|---:|---:|---:|---:|
| 1 | 3,131,950 | 23 | 458.98 |
| 2 | 6,250,016 | 46 | 460.00 |
| 3 | 9,375,019 | 68 | 453.33 |
| 4 | 12,500,013 | 91 | 455.00 |
| 5 | 15,625,017 | 113 | 452.00 |
| 6 | 18,750,022 | 135 | 450.00 |
| 7 | 21,875,011 | 157 | 448.57 |
| 8 | 25,000,014 | 179 | 447.50 |
| 9 | 28,125,520 | 202 | 448.88 |
| 10 | 31,250,013 | 224 | **448.00** |

**计算与分析**

- 观测频率 = 末次累计 `ticks × 62500000 / cycles`。两组累计样本均单调增长，末次覆盖约 0.5 s（31.25M 计数），未出现回退。
- 偏差：1000 Hz 实际约 853.74（-14.6%）；500 Hz 实际约 448.00（-10.4%）。
- 换算成每个 tick 的实际周期：lab5 约 `31259389 / 427 ≈ 73,207` 计数，比理想 62,500 多约 10,700 计数（≈171 µs）；lab5c 约 `31250013 / 224 ≈ 139,509` 计数，比理想 125,000 多约 14,500 计数（≈232 µs）。
- 原因：`OsTickDispatcher` 每次都在中断处理里用 `CNTP_TVAL_EL0` **相对重装**一个新周期，重装时刻已经晚于定时器到期时刻（中断响应、保存现场、打印/调度等模拟开销），这部分延迟逐次累积，所以实际周期 = 重装值 + 处理开销；QEMU 的模拟定时与宿主机调度也会叠加抖动。1000 Hz 周期更短，同样的固定开销占比更大，所以 1000 Hz 的相对偏差更大。
- 注意：累加的 ticks 是 10 个采样点的累计值，不能把 10 行相加；`CNTFRQ` 与 `CNTPCT` 只反映模拟器的计时基准，不能当作真实墙钟。
- 这正是指导书第 6 节建议的自选改进方向之一（把相对 `TVAL` 重装改为基于 `CNTPCT`/`CNTP_CVAL` 的绝对到期补偿，比较改动前后的观测频率）。

## 四、你该如何验收

```bash
cd ~/os-course/03-qemu-labs

# 验收 1：两组都 PASS，频率档位为 1000 与 500
python3 tools/check.py 5 5c
cat out/results.txt

# 验收 2：两组串口各有 10 行 sample，且 ticks 单调递增
tr -d '\r' < out/lab5/serial.uart  | grep -c '^sample='
tr -d '\r' < out/lab5c/serial.uart | grep -c '^sample='
tr -d '\r' < out/lab5/serial.uart  | grep '^sample='
tr -d '\r' < out/lab5c/serial.uart | grep '^sample='

# 验收 3：自己算一遍末行
#   观测频率 = ticks * freq / cycles；例如 lab5 的 PASS 行应约为 850~920 之间
```

本目录证据：`results_5_5c.txt`、`check_5_5c.log`、`out/lab5/`、`out/lab5c/`（`serial.uart` 为原始字节，含 `\r`）。

> 说明：观测频率每次运行会有波动（本次 853.74/448.00；阶段 0 为 820.00/452.00；指导书参考 915.92/474.00），报告引用时以本组某一次完整运行的三元组（`results.txt` + 对应 `serial.uart`）为准，并注明版本与环境。
