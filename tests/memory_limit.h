#ifndef PURR_TESTS_MEMORY_LIMIT_H
#define PURR_TESTS_MEMORY_LIMIT_H

#include <stdbool.h>
#include <stddef.h>

// For a test of code nobody has read, like a random game: from here on this program gets no more memory than `bytes`, and
// ends where it asks for more, so one that grows without end can't take the machine's. macOS and the web have no such limit
// to set, and a sanitizer's own memory is far over any: nothing changes there. False where the limit was set and doesn't hold.
bool purr_test_limit_memory(size_t bytes);

#endif
