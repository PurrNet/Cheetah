// Two changes to one text made one (purr/text_merge.h)

#include "purr/text_merge.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "purr_test.h"

static void merges(const char *base, const char *mine, const char *theirs, const char *to, const bool is_clean)
{
    size_t size;
    bool clean;
    uint8_t *got = purr_text_merge((const uint8_t *)base, strlen(base), (const uint8_t *)mine, strlen(mine), (const uint8_t *)theirs,
                                   strlen(theirs), &size, &clean);
    PURR_CHECK(got != NULL);
    PURR_CHECK(size == strlen(to) && memcmp(got, to, size) == 0);
    PURR_CHECK(clean == is_clean);
    free(got);
}

static const char BASE[] =
    "component Gun { int fired; }\n"
    "void Fire(mut Gun gun)\n{\n    gun.fired += 1;\n}\n\n"
    "void Reload(mut Gun gun)\n{\n    gun.fired = 0;\n}\n";

PURR_TEST(text_merge_has_both_players_methods)
{
    merges(BASE,
        "component Gun { int fired; }\n"
        "void Fire(mut Gun gun)\n{\n    gun.fired += 2;\n    gun.fired %= 100;\n}\n\n"
        "void Reload(mut Gun gun)\n{\n    gun.fired = 0;\n}\n",
        "component Gun { int fired; }\n"
        "void Fire(mut Gun gun)\n{\n    gun.fired += 1;\n}\n\n"
        "void Reload(mut Gun gun)\n{\n    if (gun.fired > 3) gun.fired = 1;\n}\n",
        "component Gun { int fired; }\n"
        "void Fire(mut Gun gun)\n{\n    gun.fired += 2;\n    gun.fired %= 100;\n}\n\n"
        "void Reload(mut Gun gun)\n{\n    if (gun.fired > 3) gun.fired = 1;\n}\n", true);
}

PURR_TEST(text_merge_of_one_change_is_that_change)
{
    merges("a\nb\nc\n", "a\nx\nc\n", "a\nb\nc\n", "a\nx\nc\n", true);
    merges("a\nb\nc\n", "a\nb\nc\n", "b\nc\nd", "b\nc\nd", true);
    merges("a\nb\nc\n", "a\nx\nc\n", "a\nx\nc\n", "a\nx\nc\n", true);
    merges("", "a\n", "", "a\n", true);
    merges("a\n", "", "a\n", "", true);
    merges("", "", "", "", true);
}

PURR_TEST(text_merge_undoes_what_was_put_back)
{
    // Mine is back as it was before my own change, and theirs has that change and another
    merges("a\nmine\nc\nd\ne\n", "a\nb\nc\nd\ne\n", "a\nmine\nc\nd\ntheirs\n", "a\nb\nc\nd\ntheirs\n", true);
}

PURR_TEST(text_merge_has_mine_where_both_changed_a_line)
{
    merges("a\nb\nc\nd\n", "a\nmine\nc\nd\n", "a\ntheirs\nc\nD\n", "a\nmine\nc\nD\n", false);
}

PURR_TEST(text_merge_of_repeated_lines_and_moves)
{
    merges("{\n}\n{\n}\n{\n}\n", "{\nx\n}\n{\n}\n{\n}\n", "{\n}\n{\n}\n{\ny\n}\n", "{\nx\n}\n{\n}\n{\ny\n}\n", true);
    merges("1\n2\n3\n4\n5\n6\n", "4\n5\n1\n2\n3\n6\n", "1\n2\n3\n4\n5\n6\n7\n", "4\n5\n1\n2\n3\n6\n7\n", true);
}

// Many lines, each side with changes of its own in lines the other leaves: nothing of either is lost
PURR_TEST(text_merge_of_many_changes)
{
    enum { LINES = 6000 };
    char *texts[4];
    size_t at[4] = {0};
    for (int i = 0; i < 4; i++) texts[i] = malloc(LINES * 32u);
    for (uint32_t line = 0; line < LINES; line++) {
        const bool mine = line % 14u == 3u, theirs = line % 14u == 9u, brace = line % 5u == 0;
        for (int i = 0; i < 4; i++) {
            const char *of = mine && (i == 1 || i == 3) ? "mine" : theirs && i >= 2 ? "theirs" : "line";
            if (brace && !mine && !theirs) at[i] += (size_t)snprintf(texts[i] + at[i], 32, "}\n");
            else at[i] += (size_t)snprintf(texts[i] + at[i], 32, "%s %u\n", of, (unsigned)line);
        }
    }
    merges(texts[0], texts[1], texts[2], texts[3], true);
    for (int i = 0; i < 4; i++) free(texts[i]);
}
