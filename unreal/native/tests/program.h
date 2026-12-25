#pragma once

// What the programs that drive the bridge share: its library loaded, what they check, and the clock.

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "purr_unreal.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#include <time.h>
#endif

static int failed;

static void check(const bool ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) failed++;
}

static const purr_unreal_api *load_bridge(const char *file)
{
    void (*found)(void) = NULL;
#ifdef _WIN32
    HMODULE library = LoadLibraryA(file);
    if (library) found = (void (*)(void))GetProcAddress(library, "purr_unreal");
#else
    void *library = dlopen(file, RTLD_NOW);
    void *symbol = library ? dlsym(library, "purr_unreal") : NULL;
    memcpy(&found, &symbol, sizeof symbol);
#endif
    const purr_unreal_api *(*entry)(void) = NULL;
    memcpy(&entry, &found, sizeof found);
    const purr_unreal_api *purr = entry ? entry() : NULL;
    const bool gives = purr && purr->version == PURR_UNREAL_VERSION;
    check(gives, "the library gives its functions");
    return gives ? purr : NULL;
}

static inline double micros(void)
{
#ifdef _WIN32
    LARGE_INTEGER at, rate;
    QueryPerformanceCounter(&at);
    QueryPerformanceFrequency(&rate);
    return (double)at.QuadPart * 1e6 / (double)rate.QuadPart;
#else
    struct timespec at;
    clock_gettime(CLOCK_MONOTONIC, &at);
    return (double)at.tv_sec * 1e6 + (double)at.tv_nsec * 1e-3;
#endif
}

static inline int compare_times(const void *left, const void *right)
{
    const double a = *(const double *)left, b = *(const double *)right;
    return (a > b) - (a < b);
}
