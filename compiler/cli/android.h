#pragma once

// Android for purr: Google's NDK, which a Unity Android player's game builds
// against (purr unity --android). It is found where Android's own tools put it,
// or else fetched once from Google, after asking, into <root>/android: only
// what purr needs of it.

#include <stdbool.h>

#define ANDROID_ABIS 2
#define ANDROID_API "29" // Android 10, the oldest games run on (cmake/android-toolchain.cmake says why)

extern const char *const android_abis[ANDROID_ABIS];   // "arm64-v8a", "x86_64": as Android names them
extern const char *const android_arches[ANDROID_ABIS]; // "aarch64", "x86_64": as clang does

typedef struct android_ndk {
    char *sysroot;                // Android's headers and libraries
    char *builtins[ANDROID_ABIS]; // The compiler runtime, for each
} android_ndk;

// Finds the NDK, or fetches it. False after saying why it can't.
bool android_find_ndk(const char *root, android_ndk *ndk);
