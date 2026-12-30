# 阶段 2　异常与系统调用（lab4）

> 完成日期：2026-12-30　执行：AI（WSL）　验收：本组同学

## 一、做了什么

1. 构建并通过 `python3 tools/check.py 4`。
2. 读取并解释 `main.c` 中内嵌汇编：在 EL1 写 `SPSR_EL1=0`（EL0t）、`ELR_EL1=EL0Entry`，`eret` 降到 EL0，依次执行 `x8=1` 与 `x8=99` 两次 `svc #0`。
3. 在 `asm.txt` 中定位两处 `svc`、各自的返回地址（`ELR`）以及 `EL0Entry` 之后的下一条指令。
4. 解释 `VBAR_EL1=OsVectorTable=0x40204000`，说明 `svc` 为何落到 `VBAR+0x400`（低 EL、AArch64、同步）这一槽，以及向量表 16 槽 × `0x80` 字节的布局。
5. 追踪 `prt_vector.S` 的保存/恢复现场顺序（x30→x0，`x8` 位于下标 22、`x0` 位于下标 30，与 `prt_exc.c` 的 `xregs[(XREGS_NUM-1)-8]` / `xregs[(XREGS_NUM-1)-0]` 对应）与 ESR 解码 `EC=(esr>>26)&0x3f`。
6. 用 GDB 断在 `OsExcHandleFromLowElEntry` 复核 ESR、x8、x0 指针，并与串口输出对照。

## 二、执行步骤

```bash
cd ~/os-course/03-qemu-labs

# 1) 主实验
python3 tools/check.py 4
cat out/results.txt
cat out/lab4/serial.uart

# 2) 反汇编与符号核对
grep -n "svc\|eret\|EL0Entry\|VBAR" out/lab4/asm.txt
grep -E "OsVectorTable|EL0Entry|Test_SVC_str|OsExcHandleFromLowElEntry" out/lab4/elf.txt

# 3) 断点（脚本见阶段 0；本阶段重跑后留存在本目录 out/lab4/gdb.txt）
bash tools/debug.sh

# 4) 手工 GDB（指导书 3.2，可选）
#   终端 A: bash tools/qemu.sh out/lab4/miniEuler.elf -S -gdb tcp:127.0.0.1:12349
#   终端 B: gdb-multiarch -q out/lab4/miniEuler.elf
#           (gdb) target remote 127.0.0.1:12349
#           (gdb) b OsExcHandleFromLowElEntry
#           (gdb) c
#           (gdb) p/x excRegs->esr ; p/x excRegs->xregs[22] ; x/s excRegs->xregs[30]
```

## 三、结果

- `results_4.txt`：`PASS lab4 serial checks`。
- 串口关键输出（`out/lab4/serial.uart`，去掉 `\r` 后）：

```text
Catch a SVC call. ESR=56000000 EC=15 ELR=40200174 SPSR=0
syscall number: 1, param 0: 0x402047c8
Hello, my first system call!
Catch a SVC call. ESR=56000000 EC=15 ELR=4020017c SPSR=0
syscall number: 99, param 0: 0x402047c8
Unimplemented syscall.
```

- `main`（`0x402000f8`）在 EL1 的动作（`asm.txt`）：
  - 打印 banner 后，`mov x1,#0; msr spsr_el1,x1`（SPSR=0 → 目标 EL0t，DAIF 全开）；`adr x1, EL0Entry(0x40200168); msr elr_el1,x1; eret`。
  - `EL0Entry`：`mov x0,x2`（x2 在前一条 `adrp/add` 中取到了 `Test_SVC_str=0x402047c8`）；`mov x8,#1; svc #0`；**`0x40200174: mov x8,#99`**；`svc #0`；**`0x4020017c: b .`**。
- 两次 `svc #0` 的现场：
  - `ESR=0x56000000`：`EC = (0x56000000>>26)&0x3f = 0x15`（SVC from AArch64），`IL` 位等其余字段为 0；
  - `ELR` 分别是 `0x40200174` 与 `0x4020017c`，即 SVC 之后的下一条指令地址；
  - 两次 `SPSR=0`（来自 EL0 且当时 DAIF 全开）；`param 0` 两次都还是 x0 里的 `0x402047c8`，第二次 `x8=99` 并未改 x0，所以打印同一个指针值。
- 分发路径（`asm.txt`）：
  - `OsVectorTable=0x40204000`，`OsEnterMain` 里 `msr vbar_el1, x0`。
  - 16 个槽每个 `0x80` 字节：偏移 `0x000`（EL1t 同步）… `0x400`（**低异常级 AArch64 同步**，`0x40204400`）… `0x480` 为低 EL IRQ 等。`0x40204400` 的指令序列先保存 x0..x30（`stp x1,x0…stp xzr,x30`），`mov x1,#0x0`（excType=0 槽号），`b OsExcDispatchFromLowEl(0x40202b90)`。
  - `OsExcDispatchFromLowEl`：`mrs x5,esr_el1; mrs x4,far_el1; mrs x3,spsr_el1; mrs x2,elr_el1;` 压栈后 `mov x0,x1(x1=excType→x0); mov x1,sp` 调 `OsExcHandleFromLowElEntry(0x40202a84)`；返回后 `ldp` 恢复 SPSR/ELR、恢复通用寄存器、`eret`。
  - `OsExcHandleFromLowElEntry` 里 `lsr w2,w1,#26; cmp #0x15; b.ne` 即 EC 判断；`ldr x20,[x19,#216]` 取 `xregs[22]`=x8，`ldr x19,[x19,#280]` 取 `xregs[30]`=x0；`cmp w20,#1` 分派到 `MyFirstSyscall`，其余 `Unimplemented syscall.`。
- GDB（`out/lab4/gdb.txt`）：断在 `OsExcHandleFromLowElEntry`（`pc=0x40202a84`），`excRegs=0x40224b60`、`$1 = 0x56000000`（esr）、`$2 = 0x1`（x8）、`x/s excRegs->xregs[30]` → `"Hello, my first system call!"`（`0x402047c8`，符号 `Test_SVC_str`）。
- 适用范围：源码没有用户栈、没有指针合法性检查、无进程隔离，`x0` 直接当字符串指针用；第二处返回后原地 `b .`。

## 四、你该如何验收

```bash
cd ~/os-course/03-qemu-labs

# 验收 1：用例通过
python3 tools/check.py 4                 # 期望 "PASS lab4  serial checks"

# 验收 2：串口两次 SVC 现场完整
grep -a -E "Catch a SVC|syscall number|Hello|Unimplemented" out/lab4/serial.uart
# 期望：ESR=56000000 EC=15 ELR=40200174 / 4020017c，number 1 与 99，Hello... 与 Unimplemented syscall.

# 验收 3：断点（4 台虚拟机会依次跑 lab1/4/8/10，约 20 秒）
bash tools/debug.sh
grep -A6 "Breakpoint 1, OsExcHandleFromLowElEntry" out/lab4/gdb.txt
# 期望：$1 = 0x56000000  $2 = 0x1  0x402047c8 <Test_SVC_str>: "Hello, my first system call!"
```

本目录证据：`results_4.txt`、`check_4.log`、`out/lab4/{serial.uart,asm.txt,elf.txt,gdb.txt,miniEuler.map,SHA256SUMS}`。
