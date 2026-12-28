// What a native host's differ (purr/embed_view.h) says of text in containers, structs and arrays: a row is another where
// it says another thing, and only there.

#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/embed_game.h"
#include "purr/embed_view.h"
#include "purr/run.h"
#include "purr_test.h"

static char program[] = "embed";

PURR_TEST(embed_held_text_is_compared_by_what_it_says)
{
    static const struct { uint32_t tick; const char *type; } said[] = {
        {10, "Tallies"}, {11, "Lines"}, {12, "Groups"}, {13, "Slots"}, {14, "Tags"}, {15, "Two"}, {16, "Two"}, {17, "Pair"},
        {18, "Pair"}, {19, "Numbers"}, {20, "Cells"}, {21, "Tallies"}, {22, "Pair"}, {24, "Longer"}, {26, "Longer"}};
    static const char *const types[] = {"Longer", "Tallies", "Lines", "Groups", "Slots", "Tags", "Two", "Pair", "Numbers", "Cells"};
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv});
    PURR_REQUIRE(e != NULL);
    uint32_t size = 0;
    char error[200] = "";
    const char *json = purr_embed_schema(e, &size);
    purr_view_schema *schema = purr_view_schema_parse(json, size, error, sizeof error);
    PURR_REQUIRE(schema != NULL);
    purr_view_diff *diff = purr_view_diff_create(schema);
    PURR_REQUIRE(diff != NULL);

    uint32_t tick = 0, seen = 0;
    for (int frame = 0; frame < 400 && tick < 28u; frame++) {
        purr_embed_frame(e, 1.0f / 90.0f, NULL, 800.0f, 600.0f);
        const uint8_t *bytes = purr_embed_view(e, &size);
        purr_view_packet packet;
        PURR_REQUIRE(bytes && purr_view_diff_open(diff, &packet, bytes, size, error, sizeof error));
        PURR_REQUIRE(purr_view_diff_update(diff, &packet));
        const uint32_t now = packet.tick ? packet.tick - 1u : 0u; // The last one that ran
        for (size_t i = 0; i < sizeof types / sizeof types[0]; i++) {
            const purr_view_type *type = purr_view_schema_find_type(schema, types[i]);
            PURR_REQUIRE(type && type->has_strings);
            bool other = false, expected = false;
            for (size_t k = 0; k < sizeof said / sizeof said[0]; k++)
                expected = expected || (now != tick && said[k].tick > tick && said[k].tick <= now && strcmp(said[k].type, types[i]) == 0);
            purr_view_row_iter each;
            purr_view_diff_rows_begin(&each, diff, PURR_PACKET_COMPONENT, type->id);
            for (purr_view_row_delta row; purr_view_diff_rows_next(&each, &row);) other = true;
            if (tick < 9u) continue; // Still coming
            if (other != expected) printf("tick %u, %s: %s\n", now, types[i], other ? "another, and says the same" : "the same, and says another");
            PURR_CHECK(other == expected);
            seen += expected;
        }
        tick = now;
    }
    PURR_CHECK(seen == sizeof said / sizeof said[0]);
    purr_view_diff_free(diff);
    purr_view_schema_free(schema);
    purr_embed_destroy(e);
}
