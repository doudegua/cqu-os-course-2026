# 阶段 6　分页与地址转换（lab8）

> 完成日期：2026-12-30　执行：AI（WSL）　验收：本组同学

## 一、做了什么

1. 构建并通过 `python3 tools/check.py 8`。
2. 读取 `bsp/mmu.c`、`include/mmu.h`、`include/cpu_config.h`、`aarch64-kp.ld` 与 `start.S`：说明 `mmu_init → mmu_setup → mmu_setup_pgtables → mmu_add_map → mmu_find_pte/mmu_create_table/mmu_add_map_pte_process` 建立页表并设置 SCTLR（M/C/I）的过程。
3. 记录 `SCTLR/TTBR0/TCR/MAIR` 四个寄存器读数，验证三个地址区域（RAM、GIC、UART）的 `AT S1E1R` 转换结果以及越界页 `0x09001000` 的 fault。
4. 用 GDB 断在 `main` 导出 TTBR0 页表前两项，与串口输出交叉核对。

## 二、执行步骤

```bash
cd ~/os-course/03-qemu-labs

# 1) 主实验
python3 tools/check.py 8
cat out/results.txt
tr -d '\r' < out/lab8/serial.uart | grep -E 'SCTLR|VA='

# 2) 断点（debug.sh 依次跑 lab1/4/8/10；只关心 lab8 时看 out/lab8/gdb.txt）
bash tools/debug.sh
cat out/lab8/gdb.txt
#   手工 GDB 也可：x/2gx 0x40a00000 ; info registers SCTLR TTBR0_EL1

# 3) 看映射表定义与页表分配范围
sed -n 13,34p lab8/src/bsp/mmu.c
grep -n 'g_mmu_page_begin\|g_mmu_page_end\|0x8000' lab8/src/aarch64-kp.ld
```

## 三、结果

- `results_8.txt`：`PASS lab8 serial checks`。
- 串口（`out/lab8/serial.uart`，去 `\r` 后）：

```text
SCTLR=c5183d TTBR0=40a00000 TCR=80003520 MAIR=ff440c0400
VA=40200110 PAR=ff00000040200b80 PA=40200110
VA=8000000 PAR=8000b00 PA=8000000
VA=9000000 PAR=9000b00 PA=9000000
VA=9001000 PAR=80f fault
```

- GDB（`out/lab8/gdb.txt`）：断在 `main`（`pc=0x40200110`，在读取寄存器那条内联汇编处）：

```text
0x40a00000: 0x0000000040a02003  0x0000000040a01003
SCTLR     0xc5183d
TTBR0_EL1 0x40a00000
```

**寄存器解释**

| 寄存器 | 值 | 要点 |
|---|---|---|
| SCTLR_EL1 | `0xc5183d` | 掩码 `0x1005` 三位全置位：M(bit0)=1 开 MMU、C(bit2)=1 开 D-cache、I(bit12)=1 开 I-cache；其余为架构 RES1/默认位 |
| TTBR0_EL1 | `0x40a00000` | 页表基址落在 `MMU_MEM = [0x40a00000, 0x41200000)` 区域；前两项 `0x40a02003/0x40a01003` 低两位为 `0b11` → 指向下一级表（表地址 `0x40a02000` / `0x40a01000`），页表分配上限由链接脚本 `g_mmu_page_begin..g_mmu_page_end` 限定为 `0x8000` 字节（32 KiB），超限时 `mmu_create_table` 返回 NULL、`mmu_init` 失败 |
| TCR_EL1 | `0x80003520` | `T0SZ=0x20`（32 位 VA）、`TG0=0b00`（4 KiB 粒度）、`IRGN0/ORGN0=0b01`（WB-WA）、`SH0=0b11`（Inner Share）、`TG1=0b10`（4 KiB）；`IPS=0b000`（32 位 PA） |
| MAIR_EL1 | `0xff440c0400` | Attr0=`0x00` Device-nGnRnE、Attr1=`0x04` Device-nGnRE、Attr2=`0x0c` Device-GRE、Attr3=`0x44` Normal Non-cacheable、Attr4=`0xff` Normal WB-WA |

**映射表（`g_mem_map_info[]`，`bsp/mmu.c:13`）**

| 区域 | VA = PA | 大小 | 末级 | 属性 | 判据 |
|---|---|---:|---|---|---|
| RAM/镜像 | `0x40200000` | 16 MiB | L2 块（2 MiB） | `MMU_ATTR_CACHE_SHARE \| MMU_ACCESS_RWX`（普通可缓存、Inner Share、AF=1、AP=RW） | main 与栈、页表可用 |
| GIC | `0x08000000` | 16 MiB | L2 块 | `DEVICE_NGNRNE \| RWX` | 覆盖 GICD `0x08000000` 与 GICR `0x080a0000` |
| PL011 | `0x09000000` | 4 KiB | L3 页 | `DEVICE_NGNRNE \| RWX` | 仅一页，下一页未映射 |

**`AT S1E1R` 结果（`PAR_EL1`）**

| 探测 VA | PAR | 结论 |
|---|---|---|
| `0x40200110`（main 附近） | `0xff00000040200b80` | F=0，输出低位地址位含属性位；按掩码取 PA 后与 VA 同址（`PA=0x40200110`） |
| `0x08000000`（GIC） | `0x8000b00` | F=0，PA=`0x08000000` |
| `0x09000000`（PL011） | `0x9000b00` | F=0，PA=`0x09000000` |
| `0x09001000`（PL011 下一页） | `0x80f` | **F=1 fault**；`FST=(0x80f>>1)&0x3f=0x07` = translation fault, level 3（该 L3 表项为空） |

- 代码路径：`start.S` 在进 C 前 `BL mmu_init`；`mmu_init → mmu_setup`（用 `g_mmu_page_begin/end` 作页表池，4 KiB 粒度）→ `mmu_setup_pgtables`：按最大映射地址选 `TCR` 的 `IPS/T0SZ`，创建根表，对 3 个区域逐个 `mmu_add_map`（按 `max_level` 决定在 L2 填 block 还是在 L3 填 page，遇到空表项 `< max_level` 时 `mmu_create_table` 新建下一级表）→ `mmu_set_ttbr_tcr_mair` 写 `TTBR0/TTBR1/TCR/MAIR` → 清 D-cache/I-cache/TLB → `set_sctlr(get_sctlr() | CR_C | CR_M | CR_I)`。
- main 在打印前先用 `mrs` 读四个寄存器，再用 `at s1e1r, VA; isb; mrs par_el1` 探测 4 个地址；**只做转换探测，不解引用未映射地址**。
- 范围说明：`TTBR1_EL1` 被写成同一表基址，但没有验证高半区可用；本实验只证明 VA=PA 的恒等映射路径；`mmu_setup_pgtables` 返回非 0 时 `start.S` 走失败分支停在 `OsEnterReset`（`b .`），所以“串口有输出”本身不等于“MMU 已开”，必须看 SCTLR。

## 四、你该如何验收

```bash
cd ~/os-course/03-qemu-labs

# 验收 1：用例 PASS
python3 tools/check.py 8        # 期望 "PASS lab8  serial checks"

# 验收 2：寄存器与转换结果
tr -d '\r' < out/lab8/serial.uart | grep -E 'SCTLR|VA='
# 期望：
#   SCTLR=c5183d TTBR0=40a00000 TCR=80003520 MAIR=ff440c0400
#   VA=40200110 ... PA=40200110 / VA=8000000 ... PA=8000000 / VA=9000000 ... PA=9000000
#   VA=9001000 PAR=80f fault

# 验收 3：断点现场
bash tools/debug.sh >/dev/null 2>&1 || true
cat out/lab8/gdb.txt
# 期望：0x40a00000: 0x0000000040a02003 0x0000000040a01003
#       SCTLR 0xc5183d   TTBR0_EL1 0x40a00000

# 验收 4：自己验算 SCTLR 的 M/C/I 位
python3 -c "print(hex(0xc5183d & 0x1005))"    # 期望 0x1005
```

本目录证据：`results_8.txt`、`check_8.log`、`out/lab8/{serial.uart,asm.txt,elf.txt,gdb.txt,miniEuler.map,SHA256SUMS}`。
