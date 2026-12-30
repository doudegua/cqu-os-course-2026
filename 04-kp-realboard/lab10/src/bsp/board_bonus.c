#include "prt_typedef.h"
#include "prt_tick.h"
#include "cpu_config.h"
#include "os_cpu_armv8.h"

extern U32 UartPrintf(const char *format, ...);
extern U64 g_timerFrequency;

/* Controlled by 'wdg bite' so OsTickDispatcher stops refreshing the hardware watchdog */
volatile U32 g_wdgBiteActive = 0;

/* 64 KiB BSS scratch buffer for bare-metal memory benchmark (stays inside IMU_SRAM) */
static U64 g_benchBuf[8192];

static inline U64 ReadCntPct(void)
{
    U64 v;
    OS_EMBED_ASM("ISB\nMRS %0, CNTPCT_EL0" : "=r"(v) :: "memory");
    return v;
}

static inline S64 PsciSmc(U64 fid, U64 a1, U64 a2, U64 a3)
{
    register U64 x0 asm("x0") = fid;
    register U64 x1 asm("x1") = a1;
    register U64 x2 asm("x2") = a2;
    register U64 x3 asm("x3") = a3;
    asm volatile("smc #0"
                 : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3)
                 :
                 : "memory");
    return (S64)x0;
}

static const char *PsciAffStateName(S64 st)
{
    if (st == 0) return "ON";
    if (st == 1) return "OFF";
    if (st == 2) return "ON_PENDING";
    return "N/A";
}

void OsBoardHelp(void)
{
    UartPrintf("\nCommands:\n");
    UartPrintf("  top       - list kernel tasks (lab10 core)\n");
    UartPrintf("  tick      - show 1000 Hz OS tick counter (lab10 core)\n");
    UartPrintf("  hwinfo    - inspect real Ascend 310B silicon, GICv3 & EL3 PSCI firmware\n");
    UartPrintf("  bench     - bare-metal ALU / RAM / timer benchmark (compare vs QEMU)\n");
    UartPrintf("  wdg       - inspect real SBSA Generic Watchdog registers\n");
    UartPrintf("  wdg bite  - arm 3s hardware watchdog reset demo (no software feed)\n");
    UartPrintf("  reboot    - hardware reset via ARM Trusted Firmware BL31 PSCI\n");
    UartPrintf("  help      - show this list");
}

void OsBoardHwInfo(void)
{
    U64 midr = 0, mpidr = 0, curEl = 0, pfr0 = 0, sctlr = 0, vbar = 0;
    OS_EMBED_ASM("MRS %0, MIDR_EL1" : "=r"(midr));
    OS_EMBED_ASM("MRS %0, MPIDR_EL1" : "=r"(mpidr));
    OS_EMBED_ASM("MRS %0, CurrentEL" : "=r"(curEl));
    OS_EMBED_ASM("MRS %0, ID_AA64PFR0_EL1" : "=r"(pfr0));
    OS_EMBED_ASM("MRS %0, SCTLR_EL1" : "=r"(sctlr));
    OS_EMBED_ASM("MRS %0, VBAR_EL1" : "=r"(vbar));

    U32 impl = (U32)((midr >> 24) & 0xFFU);
    U32 var  = (U32)((midr >> 20) & 0xFU);
    U32 part = (U32)((midr >> 4) & 0xFFFU);
    U32 rev  = (U32)(midr & 0xFU);
    U32 hasSve = (U32)((pfr0 >> 32) & 0xFU);

    const char *cpuTag = "Unknown AArch64";
    if (impl == 0x41U && part == 0xD03U) {
        cpuTag = "ARM Cortex-A53 (likely QEMU)";
    } else if (part == 0xD02U) {
        cpuTag = "HiSilicon TaishanV200M (Ascend 310B / KunPeng Pro)";
    }

    U32 gicTyper = *(volatile U32 *)(uintptr_t)(OS_GIC_BASE_ADDR + 0x0004ULL);
    U32 gicIidr  = *(volatile U32 *)(uintptr_t)(OS_GIC_BASE_ADDR + 0x0008ULL);
    U32 maxIrqs  = ((gicTyper & 0x1FU) + 1U) * 32U;

    U64 cnt = ReadCntPct();
    U64 uptimeMs = (g_timerFrequency != 0) ? (cnt / (g_timerFrequency / 1000ULL)) : 0ULL;

    UartPrintf("\n=== Real Silicon Hardware Info ===\n");
    UartPrintf("CPU        : %s\n", cpuTag);
    UartPrintf("MIDR_EL1   : 0x%08lx (impl=0x%02x var=r%u part=0x%03x rev=p%u)\n",
               (unsigned long)midr, impl, var, part, rev);
    UartPrintf("MPIDR_EL1  : 0x%016lx  CurrentEL=EL%lu  SVE=%s\n",
               (unsigned long)mpidr, (unsigned long)((curEl >> 2) & 3ULL),
               hasSve ? "YES" : "NO");
    UartPrintf("SCTLR_EL1  : 0x%08lx (MMU=%s)  VBAR_EL1=0x%08lx\n",
               (unsigned long)sctlr, (sctlr & 1ULL) ? "ON" : "OFF", (unsigned long)vbar);
    UartPrintf("Timer      : CNTFRQ=%lu Hz  CNTPCT=%lu  SoC uptime=%lu ms\n",
               (unsigned long)g_timerFrequency, (unsigned long)cnt, (unsigned long)uptimeMs);
    UartPrintf("GICv3      : TYPER=0x%08x (%u IRQs)  IIDR=0x%08x\n",
               gicTyper, maxIrqs, gicIidr);

    /* Query EL3 ARM Trusted Firmware BL31 via PSCI SMC */
    S64 psciVer = PsciSmc(0x84000000ULL, 0, 0, 0);
    if (psciVer >= 0) {
        U32 major = (U32)(((U64)psciVer >> 16) & 0xFFFFU);
        U32 minor = (U32)((U64)psciVer & 0xFFFFU);
        UartPrintf("BL31 PSCI  : v%u.%u (via EL3 SMC #0)\n", major, minor);

        /* Probe physical core affinity encoding (Aff1 stride 0x100 vs Aff0 stride 0x1) */
        S64 probe100 = PsciSmc(0xC4000004ULL, 0x100ULL, 0, 0);
        U64 stride = (probe100 >= 0) ? 0x100ULL : 1ULL;
        UartPrintf("CPU Cores  :");
        for (U64 c = 0; c < 4; ++c) {
            S64 st = PsciSmc(0xC4000004ULL, c * stride, 0, 0);
            UartPrintf(" CPU%lu=%s", (unsigned long)c, PsciAffStateName(st));
        }
    } else {
        UartPrintf("BL31 PSCI  : unavailable (rc=%ld)", (long)psciVer);
    }
}

void OsBoardBench(void)
{
    U64 freq = g_timerFrequency;
    if (freq == 0) freq = 48000000ULL;

    UartPrintf("\n=== Bare-Metal Micro-Benchmark (CNTPCT @ %lu Hz) ===\n", (unsigned long)freq);

    /* 1. ALU integer throughput: 5,000,000 rounds */
    const U32 aluRounds = 5000000U;
    volatile U64 sink = 0x123456789ABCDEF0ULL;
    U64 acc = sink;
    U64 t0 = ReadCntPct();
    for (U32 i = 0; i < aluRounds; ++i) {
        acc = acc * 6364136223846793005ULL + 1442695040888963407ULL;
        acc ^= (acc >> 17);
    }
    U64 t1 = ReadCntPct();
    sink = acc;
    U64 dtAluUs = ((t1 - t0) * 1000000ULL) / freq;
    if (dtAluUs == 0) dtAluUs = 1;
    U64 mops = ((U64)aluRounds) / dtAluUs; /* rounds/us == Mops/s */
    UartPrintf("[1] ALU 5M rounds   : %lu us  (~%lu Mops/s, chk=0x%08x)\n",
               (unsigned long)dtAluUs, (unsigned long)mops, (U32)(sink & 0xFFFFFFFFU));

    /* 2. RAM sequential write+read: 64 KiB x 64 passes = 4 MiB write + 4 MiB read */
    U64 t2 = ReadCntPct();
    U64 checksum = 0;
    for (U32 pass = 0; pass < 64U; ++pass) {
        for (U32 i = 0; i < 8192U; ++i) {
            g_benchBuf[i] = (U64)i ^ ((U64)pass << 16);
        }
        for (U32 i = 0; i < 8192U; ++i) {
            checksum += g_benchBuf[i];
        }
    }
    U64 t3 = ReadCntPct();
    U64 dtMemUs = ((t3 - t2) * 1000000ULL) / freq;
    if (dtMemUs == 0) dtMemUs = 1;
    /* 8 MiB total transfer (4 MiB write + 4 MiB read) */
    U64 mbps = (8ULL * 1000000ULL) / dtMemUs;
    UartPrintf("[2] RAM 8 MiB R/W   : %lu us  (~%lu MiB/s, sum=0x%08x)\n",
               (unsigned long)dtMemUs, (unsigned long)mbps, (U32)(checksum & 0xFFFFFFFFU));

    /* 3. Timer tick accuracy: observe 100 OS ticks against real hardware CNTPCT */
    U64 tickStart = PRT_TickGetCount();
    while (PRT_TickGetCount() == tickStart) {
        asm volatile("wfi");
    }
    tickStart = PRT_TickGetCount();
    U64 t4 = ReadCntPct();
    while (PRT_TickGetCount() < tickStart + 100ULL) {
        asm volatile("wfi");
    }
    U64 t5 = ReadCntPct();
    U64 dtTickUs = ((t5 - t4) * 1000000ULL) / freq;
    UartPrintf("[3] 100 OS Ticks    : %lu us  (expected 100000 us @ 1000 Hz)",
               (unsigned long)dtTickUs);
}

void OsBoardWatchdogInfo(void)
{
    U32 wcs = *(volatile U32 *)(uintptr_t)(WDG_CTRL_BASE + 0x00ULL);
    U32 wor = *(volatile U32 *)(uintptr_t)(WDG_CTRL_BASE + 0x08ULL);
    U32 wcvLo = *(volatile U32 *)(uintptr_t)(WDG_CTRL_BASE + 0x10ULL);
    U32 wcvHi = *(volatile U32 *)(uintptr_t)(WDG_CTRL_BASE + 0x14ULL);
    U64 wcv = ((U64)wcvHi << 32) | (U64)wcvLo;
    U64 worMs = (g_timerFrequency != 0) ? ((U64)wor / (g_timerFrequency / 1000ULL)) : 0ULL;

    UartPrintf("\n=== SBSA Generic Watchdog (0x%lx) ===\n", (unsigned long)WDG_CTRL_BASE);
    UartPrintf("WCS = 0x%08x (EN=%u, WS0=%u, WS1=%u)\n",
               wcs, wcs & 1U, (wcs >> 1) & 1U, (wcs >> 2) & 1U);
    UartPrintf("WOR = 0x%08x (~%lu ms per stage; hard reset at 2x stage)\n",
               wor, (unsigned long)worMs);
    UartPrintf("WCV = 0x%016lx\n", (unsigned long)wcv);
    UartPrintf("Tip: run 'wdg bite' to arm a 3s hardware watchdog reset demo.");
}

void OsBoardWatchdogBite(void)
{
    U64 freq = g_timerFrequency;
    if (freq == 0) freq = 48000000ULL;

    /* 1.5s per stage => WS0 at 1.5s, hardware reset (WS1) at ~3.0s */
    U32 stageTicks = (U32)((freq * 3ULL) / 2ULL);

    UartPrintf("\n[WDG] Stopping OS watchdog feed, arming SBSA GWDT for ~3s hardware reset...\n");
    g_wdgBiteActive = 1;
    *(volatile U32 *)(uintptr_t)(WDG_CTRL_BASE + 0x00ULL) = 0U;
    *(volatile U32 *)(uintptr_t)(WDG_CTRL_BASE + 0x08ULL) = stageTicks;
    *(volatile U32 *)(uintptr_t)(WDG_CTRL_BASE + 0x00ULL) = 1U;
    PRT_DSB();

    /* Simulate a frozen OS while printing elapsed ms until hardware reset fires */
    U64 start = ReadCntPct();
    U64 nextPrint = start;
    for (;;) {
        U64 now = ReadCntPct();
        if (now >= nextPrint) {
            U64 ms = ((now - start) * 1000ULL) / freq;
            U32 wcs = *(volatile U32 *)(uintptr_t)(WDG_CTRL_BASE + 0x00ULL);
            UartPrintf("  t=%lu ms  WCS=0x%x (WS0=%u)\n",
                       (unsigned long)ms, wcs, (wcs >> 1) & 1U);
            nextPrint += freq / 2ULL;
        }
    }
}

void OsBoardReboot(void)
{
    UartPrintf("\nRebooting SoC via BL31 PSCI SYSTEM_RESET...\n");
    (void)PsciSmc(0x84000009ULL, 0, 0, 0);
    for (;;) {
        asm volatile("wfi");
    }
}
