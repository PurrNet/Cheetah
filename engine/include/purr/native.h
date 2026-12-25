#pragma once

#include <stdint.h>
#include <stddef.h>

// Host-owned storage, valid only during the call. A scalar has count -1. A buffer
// may have address zero only when empty. Same offsets in wasm32 and on 64-bit hosts.
typedef struct purr_native_arg {
    uint64_t address;
    int32_t count;
    uint32_t stride;
    uint32_t shape;
    uint32_t reserved;
} purr_native_arg;

// Slot zero is the result (zeroed for void), then the inputs in declaration order.
// Returns 1 on success, 0 for an unknown method and -1 for a mismatched call.
typedef int32_t (*purr_native_fn)(uint32_t id, const purr_native_arg *args, uint32_t count);

static inline int purr_native_valid(const purr_native_arg a, const size_t size, const size_t align,
                                    const uint32_t shape, const int buffer)
{
    if (a.stride != size || a.shape != shape || (buffer ? a.count < 0 : a.count != -1)) return 0;
    if (!a.count) return 1;
    const uint64_t bytes = (a.count < 0 ? 1u : (uint32_t)a.count) * (uint64_t)size;
    return a.address && a.address % align == 0 && bytes <= SIZE_MAX && a.address <= UINTPTR_MAX - bytes;
}

#if defined(__wasm__)
#define PURR_NATIVE_EXPORT __attribute__((export_name("purr_native_call")))
#elif defined(_WIN32)
#define PURR_NATIVE_EXPORT __declspec(dllexport)
#else
#define PURR_NATIVE_EXPORT __attribute__((visibility("default"), used))
#endif
