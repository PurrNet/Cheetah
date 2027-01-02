#include <stdlib.h>
#include <time.h>

static double now_ms(void)
{
    struct timespec t;
    timespec_get(&t, TIME_UTC);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec * 1e-6;
}

void BurnTick(void)
{
    static double ms = -1.0;
    if (ms < 0.0) {
        const char *said = getenv("PURR_TEST_BURN");
        ms = said ? atof(said) : 0.0;
    }
    if (ms <= 0.0) return;
    for (const double from = now_ms(), to = from + ms; now_ms() < to && now_ms() >= from;) {
    }
}
