// embed_library.purr as a library, with what its test asks of it: whether its code sees what the host set

#include "embed_work_library.c"

#include "purr/time.h"

// Until the test lets go, and never for long: a preparation that can't hear it was cancelled ends all the same
#define HELD_MOST UINT64_C(20000000000)
static uint64_t held_since;

PURR_HOST_EXPORT void library_hold(const bool hold)
{
    __atomic_store_n(&held_since, hold ? purr_time_now_ns() : 0u, __ATOMIC_SEQ_CST);
}

bool Holding(void)
{
    const uint64_t since = __atomic_load_n(&held_since, __ATOMIC_SEQ_CST);
    return since && purr_time_now_ns() - since < HELD_MOST;
}

bool HasPool(void)
{
    const purr_jobs *pool = purr_loops_enter(NULL); // Gives the one there is, which is put back
    purr_loops_leave(pool);
    return pool != NULL;
}

PURR_HOST_EXPORT int library_steps(const void *world)
{
    return ((const purr_world *)world)->Kept.steps;
}
