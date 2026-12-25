// A game's library for a test of what purr unity does with a build's schema (unity_schema_test.mjs): it exports what
// a real one does for it, purr_unity_schema (build.c, write_unity_library), and gives the text of the file
// PURR_TEST_UNITY_SCHEMA names. It has no game: the controlled compiler links it in a game's place.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "sys.h"

#ifdef _WIN32
#define SCHEMA_EXPORT __declspec(dllexport)
#else
#define SCHEMA_EXPORT __attribute__((visibility("default")))
#endif

// The schema's size, and what fits of it in `out` with its ending zero, as a game's own gives it
SCHEMA_EXPORT uint32_t purr_unity_schema(char *out, uint32_t capacity);

uint32_t purr_unity_schema(char *out, const uint32_t capacity)
{
    const char *path = sys_env("PURR_TEST_UNITY_SCHEMA");
    size_t size = 0;
    char *text = path ? sys_read_file(path, &size) : NULL;
    if (!text) return 0;
    if (out && capacity) {
        const size_t n = size < capacity - 1u ? size : capacity - 1u;
        memcpy(out, text, n);
        out[n] = '\0';
    }
    free(text);
    return (uint32_t)size;
}
