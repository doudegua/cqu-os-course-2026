#include <stddef.h>

/* GCC may lower aggregate initialization to memset even in freestanding mode. */
void *memset(void *dest, int value, size_t len)
{
    unsigned char *p = dest;
    while (len--) *p++ = (unsigned char)value;
    return dest;
}
