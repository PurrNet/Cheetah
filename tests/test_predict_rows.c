#include <string.h>

#include "purr/predict_rows.h"
#include "purr_test.h"

// Which bytes of a row are set, or aren't: the same as asking each, however many it looks at together
PURR_TEST(predict_rows_bytes_select)
{
    uint8_t bytes[96];
    uint32_t random = 7u;
    for (uint32_t round = 0; round < 40000u; round++) {
        random = random * 1664525u + 1013904223u;
        const uint32_t n = (random >> 8) % 73u, from = (random >> 16) % 9u, rare = (random >> 20) % 5u;
        for (uint32_t i = 0; i < sizeof bytes; i++) {
            random = random * 1664525u + 1013904223u;
            // None, all, few, few that aren't, or as it comes, of any value
            const bool few = (random >> 9) % 40u == 0u;
            const bool set = rare == 0u ? false : rare == 1u ? true : rare == 2u ? few : rare == 3u ? !few : (random >> 12 & 1u) != 0u;
            bytes[i] = set ? (uint8_t)((random >> 24) % 3u == 0u ? 0x80u : (random >> 24) | 1u) : 0u;
        }
        const uint8_t *const at = bytes + from;
        for (uint32_t which = 0; which < 2u; which++) {
            uint16_t expected[80], out[80];
            uint32_t count = 0;
            for (uint32_t i = 0; i < n; i++) if ((at[i] != 0u) == (which != 0u)) expected[count++] = (uint16_t)i;
            PURR_CHECK(purr_bytes_select(at, n, which, NULL, 0u) == count);
            PURR_CHECK(purr_bytes_select(at, n, which, NULL, 1u) == (count ? 1u : 0u));
            const uint32_t cap = round % 80u;
            memset(out, 0xff, sizeof out);
            PURR_CHECK(purr_bytes_select(at, n, which, out, cap) == count);
            const uint32_t given = count < cap ? count : cap;
            PURR_CHECK(memcmp(out, expected, given * sizeof *out) == 0);
            for (uint32_t i = given; i < 80u; i++) PURR_CHECK(out[i] == UINT16_MAX);
        }
        PURR_CHECK(purr_bytes_all_nonzero(at, n) == (memchr(at, 0, n) == NULL));
    }
}
