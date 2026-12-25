// Every host's text of a core diagnostic takes Purr's printf arguments, or their first few, so one call says any of
// them (host_words.c); and every message has Purr's own text.
#include <stdio.h>
#include <string.h>

#include "host_words.h"
#include "purr_test.h"

PURR_TEST(host_words_take_purrs_arguments)
{
    const char *mismatch = host_words_mismatch();
    if (mismatch) fprintf(stderr, "host_words.c: text %s (message/column) takes other arguments than Purr's\n", mismatch);
    PURR_CHECK(mismatch == NULL);
    for (int w = 0; w < HW_COUNT; w++) PURR_CHECK(host_text_of(DIAG_HOST_PURR, (host_word)w) != NULL);
}
