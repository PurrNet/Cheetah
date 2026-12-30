#include "memory_limit.h"

#include <stdlib.h>

#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
#define SANITIZED 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
#define SANITIZED 1
#endif
#endif

#if defined(_WIN32) && !defined(SANITIZED)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define LIMITED 1

static bool limit(const size_t bytes)
{
    const HANDLE job = CreateJobObjectA(NULL, NULL); // Never closed: it's this program's while it runs
    if (!job) return false;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {0};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_PROCESS_MEMORY;
    limits.ProcessMemoryLimit = bytes;
    return SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits)
        && AssignProcessToJobObject(job, GetCurrentProcess());
}

#elif defined(__linux__) && !defined(SANITIZED)
#include <sys/resource.h>
#define LIMITED 1

static bool limit(const size_t bytes)
{
    struct rlimit most;
    if (getrlimit(RLIMIT_DATA, &most) != 0) return false;
    if (most.rlim_max == RLIM_INFINITY || most.rlim_max > bytes) most.rlim_cur = bytes;
    return setrlimit(RLIMIT_DATA, &most) == 0;
}
#endif

bool purr_test_limit_memory(const size_t bytes)
{
#ifdef LIMITED
    if (!limit(bytes)) return false;
    void *volatile all = malloc(bytes); // With what the program has already, more than it may
    const bool holds = !all;
    free(all);
    return holds;
#else
    (void)bytes;
    return true;
#endif
}
