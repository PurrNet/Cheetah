#include <stdint.h>

int32_t Leak(void);
int32_t Leak(void)
{
    static int32_t asked; // Nothing of the match's
    return ++asked;
}
