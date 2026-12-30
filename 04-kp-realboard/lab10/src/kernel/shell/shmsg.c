#include "prt_typedef.h"
#include "prt_shell.h"
#include "os_attr_armv8_external.h"
#include "prt_task.h"
#include "prt_sem.h"

extern SemHandle sem_uart_rx;
extern U32 UartPrintf(const char *format, ...);
extern void OsDisplayTasksInfo(void);
extern void OsDisplayCurTick(void);
extern void OsBoardHelp(void);
extern void OsBoardHwInfo(void);
extern void OsBoardBench(void);
extern void OsBoardWatchdogInfo(void);
extern void OsBoardWatchdogBite(void);
extern void OsBoardReboot(void);

static int CmdEq(const char *buf, U32 len, const char *lit)
{
    U32 i = 0;
    while (lit[i] != '\0') {
        if (i >= len || buf[i] != lit[i]) return 0;
        ++i;
    }
    return i == len;
}


#include "os_cpu_armv8_external.h"

OS_SEC_TEXT void ShellTask(uintptr_t param1, uintptr_t param2, uintptr_t param3, uintptr_t param4)
{
    ShellCB *q = (ShellCB *)param1;
    char cmd[SHELL_SHOW_MAX_LEN];
    U32 n = 0, overflow = 0, afterCR = 0;
    UartPrintf("\nminiEuler # ");
#ifdef TEST_RX_FULL
    // Test-only barrier: allow IRQs to fill the ring before consuming.
    while (q->dropped < 29) asm volatile("wfi");
#endif
    for (;;) {
        if (PRT_SemPend(sem_uart_rx, OS_WAIT_FOREVER) != OS_OK) {
            UartPrintf("\nRX wait failed\n");
            return;
        }
        uintptr_t state = PRT_HwiLock();
        char c = q->shellBuf[q->shellBufReadOffset];
        q->shellBufReadOffset = (q->shellBufReadOffset + 1) % SHELL_SHOW_MAX_LEN;
        PRT_HwiRestore(state);
        if (afterCR && c == '\n') {
            afterCR = 0;
            continue;
        }
        afterCR = (c == '\r');
        if (c == '\r' || c == '\n' || !c) {
            if (!c) UartPrintf("\nRX error; dropped=%u", q->dropped);
            else if (overflow) UartPrintf("\nline too long");
            else if (CmdEq(cmd, n, "top"))
                OsDisplayTasksInfo();
            else if (CmdEq(cmd, n, "tick"))
                OsDisplayCurTick();
            else if (CmdEq(cmd, n, "hwinfo"))
                OsBoardHwInfo();
            else if (CmdEq(cmd, n, "bench"))
                OsBoardBench();
            else if (CmdEq(cmd, n, "wdg"))
                OsBoardWatchdogInfo();
            else if (CmdEq(cmd, n, "wdg bite"))
                OsBoardWatchdogBite();
            else if (CmdEq(cmd, n, "reboot"))
                OsBoardReboot();
            else if (CmdEq(cmd, n, "help"))
                OsBoardHelp();
            else if (n) UartPrintf("\nunknown command (try 'help')");
            n = overflow = 0;
            UartPrintf("\nminiEuler # ");
        } else if (!overflow) {
            if (c == '\b' || c == 127) {
                if (n) {
                    --n;
                    UartPrintf("\b \b");
                }
            } else if (n < sizeof(cmd) - 1) {
                cmd[n++] = c;
                UartPrintf("%c", (int)c);
            } else overflow = 1;
        }
    }
}

OS_SEC_TEXT U32 ShellTaskInit(ShellCB *shellCB)
{
    U32 ret = 0;
    struct TskInitParam param = {0};

    // task 1
    // param.stackAddr = 0;
    param.taskEntry = (TskEntryFunc)ShellTask;
    param.taskPrio = 9;
    // param.name = "Test1Task";
    param.stackSize = 0x1000; //固定4096，参见prt_task_init.c的OsMemAllocAlign
    param.args[0] = (uintptr_t)shellCB;

    TskHandle tskHandle1;
    ret = PRT_TaskCreate(&tskHandle1, &param);
    if (ret) {
        return ret;
    }

    ret = PRT_TaskResume(tskHandle1);
    if (ret) {
        return ret;
    }
    return OS_OK;
}
