#include "prt_typedef.h"
#include "prt_tick.h"
#include "prt_task.h"
#include "prt_sem.h"
#include "cpu_config.h"
#include "prt_gic_external.h"

extern U32 PRT_Printf(const char *format, ...);
extern U32 PRT_UartInit(void);
extern void CoreTimerInit(void);
extern U32 OsHwiInit(void);
extern U32 OsActivate(void);
extern U32 OsTskInit(void);
extern U32 OsSemInit(void);


static SemHandle sem_sync;


void Test1TaskEntry()
{
    PRT_Printf("task1run ...\n");
    PRT_SemPost(sem_sync);
    U32 cnt = 5;
    while (cnt > 0) {
        // PRT_TaskDelay(200);
        PRT_Printf("task 1 run ...\n");
        cnt--;
    }
}

void Test2TaskEntry()
{
    PRT_Printf("task2runrun\n");

    PRT_SemPend(sem_sync, OS_WAIT_FOREVER);
    U32 cnt = 5;
    while (cnt > 0) {
        // PRT_TaskDelay(100);
        PRT_Printf("task 2 run ...\n");
        cnt--;
    }
}

S32 main(void)
{

    unsigned long sctlr, table, tcr, mair;
    asm volatile("mrs %0,sctlr_el1; mrs %1,ttbr0_el1; mrs %2,tcr_el1; mrs %3,mair_el1"
                 : "=r"(sctlr), "=r"(table), "=r"(tcr), "=r"(mair));
    PRT_Printf("SCTLR=%lx TTBR0=%lx TCR=%lx MAIR=%lx\n", sctlr, table, tcr, mair);
    const unsigned long test[] = {(unsigned long)main, MMU_GIC_ADDR, MMU_UART_ADDR, MMU_UART_ADDR + 4096};
    for (unsigned i = 0; i < 4; ++i) {
        unsigned long par;
        asm volatile("at s1e1r,%1; isb; mrs %0,par_el1" : "=r"(par) : "r"(test[i]) : "memory");
        PRT_Printf("VA=%lx PAR=%lx ", test[i], par);
        if (par & 1) PRT_Printf("fault\n");
        else PRT_Printf("PA=%lx\n", (par & 0xfffffffff000UL) | (test[i] & 4095));
    }

    // 初始化GIC
    OsGicConfigRegister((uintptr_t)OS_GIC_BASE_ADDR, (uintptr_t)OS_GICR_OFFSET, (uintptr_t)OS_GICR_STRIDE);
    OsHwiInit();

    // OsGicClearInt(TEST_CLK_INT); // 清除中断
    OsGicEnableInt(TEST_CLK_INT);

    // 启用Timer
    CoreTimerInit();
    // 任务系统初始化
    OsTskInit();
    OsSemInit(); // 参见demos/ascend310b/config/prt_config.c 系统初始化注册表

    PRT_UartInit();

    PRT_Printf("            _       _ _____      _             _             _   _ _   _ _   _           \n");
    PRT_Printf("  _ __ ___ (_)_ __ (_) ____|   _| | ___ _ __  | |__  _   _  | | | | \\ | | | | | ___ _ __ \n");
    PRT_Printf(" | '_ ` _ \\| | '_ \\| |  _|| | | | |/ _ \\ '__| | '_ \\| | | | | |_| |  \\| | | | |/ _ \\ '__|\n");
    PRT_Printf(" | | | | | | | | | | | |__| |_| | |  __/ |    | |_) | |_| | |  _  | |\\  | |_| |  __/ |   \n");
    PRT_Printf(" |_| |_| |_|_|_| |_|_|_____\\__,_|_|\\___|_|    |_.__/ \\__, | |_| |_|_| \\_|\\___/ \\___|_|   \n");
    PRT_Printf("                                                     |___/                               \n");

    // PRT_Printf("ctr-a h: print help of qemu emulator. ctr-a x: quit emulator.\n\n");

    U32 ret;
    ret = PRT_SemCreate(0, &sem_sync);
    if (ret != OS_OK) {
        PRT_Printf("failed to create synchronization sem\n");
        return 1;
    }

    struct TskInitParam param = {0};

    // task 1
    param.stackAddr = 0;
    param.taskEntry = (TskEntryFunc)Test1TaskEntry;
    param.taskPrio = 35;
    // param.name = "Test1Task";
    param.stackSize = 0x1000; //固定4096，参见prt_task_init.c的OsMemAllocAlign

    TskHandle tskHandle1;
    ret = PRT_TaskCreate(&tskHandle1, &param);
    if (ret) {
        return ret;
    }

    ret = PRT_TaskResume(tskHandle1);
    if (ret) {
        return ret;
    }

    PRT_Printf("Test1Task\n");

    // task 2
    param.stackAddr = 0;
    param.taskEntry = (TskEntryFunc)Test2TaskEntry;
    param.taskPrio = 30;
    // param.name = "Test2Task";
    param.stackSize = 0x1000; //固定4096，参见prt_task_init.c的OsMemAllocAlign

    TskHandle tskHandle2;
    ret = PRT_TaskCreate(&tskHandle2, &param);
    if (ret) {
        return ret;
    }

    ret = PRT_TaskResume(tskHandle2);
    if (ret) {
        return ret;
    }

    // 启动调度
    OsActivate();

    // while(1);
    return 0;

}