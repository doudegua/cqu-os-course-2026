#include "prt_typedef.h"

extern U32 PRT_Printf(const char *format, ...);
extern U32 PRT_UartInit(void);

static volatile char sample[600];
static const int lens[] = {0, 1, 509, 510, 511, 512, 513};

static void fill(int len)
{
    for (int i = 0; i < len; ++i) sample[i] = 'A';
    sample[len] = '\0';
}

S32 main(void)
{
    PRT_UartInit();
    PRT_Printf("[boundary test]\n");
    for (unsigned i = 0; i < sizeof(lens) / sizeof(lens[0]); ++i) {
        int len = lens[i];
        fill(len);
        PRT_Printf("L%u>", (unsigned)len);
        U32 rc = PRT_Printf("%s", (char *)sample);
        PRT_Printf("<%u rc=%u\n", (unsigned)len, (unsigned)rc);
    }
    PRT_Printf("formats2: %c %X %o %b %%\n", 'Z', 0x2aU, 8U, 5U);
    return 0;
}
