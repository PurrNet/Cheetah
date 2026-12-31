// One match right after another: what this machine kept of the first one's objects is gone, though the next one's are made by
// the same code in the same tick, at the same places. The frame between them, with no match, is what says so.

#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/embed_game.h"
#include "purr/embed_view.h"
#include "purr/run.h"
#include "purr_test.h"

static char program[] = "embed";

static Seen frame(purr_embed *e, const uint32_t type)
{
    Seen seen = {0};
    purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
    uint32_t size = 0, bytes = 0;
    char error[200] = "";
    const uint8_t *data = purr_embed_view(e, &size), *value = NULL;
    purr_view_packet packet;
    purr_view_section section;
    if (data && purr_view_packet_open(&packet, data, size, error, sizeof error) && purr_view_packet_singleton(&packet, type, &section)) {
        value = purr_view_section_singleton_value(&section, &bytes);
    }
    PURR_CHECK(value && bytes >= sizeof seen);
    if (value && bytes >= sizeof seen) memcpy(&seen, value, sizeof seen);
    return seen;
}

PURR_TEST(embed_next_match_has_none_of_the_last_ones_objects)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv});
    PURR_REQUIRE(e != NULL);
    uint32_t size = 0;
    char error[200] = "";
    const char *json = purr_embed_schema(e, &size);
    purr_view_schema *schema = purr_view_schema_parse(json, size, error, sizeof error);
    PURR_REQUIRE(schema != NULL);
    const purr_view_type *type = purr_view_schema_find_type(schema, "Seen");
    PURR_REQUIRE(type != NULL);

    Seen seen = {0};
    for (int i = 0; i < 200 && seen.tick < 5; i++) seen = frame(e, type->id);
    PURR_CHECK(seen.tick >= 5 && seen.hp == 7 && seen.same && seen.score == 5);

    for (int round = 0; round < 6; round++) {
        if (round % 2) PURR_CHECK(purr_embed_request(e, PURR_REQUEST_START, NULL, 0u));
        else while (seen.tick < 40) seen = frame(e, type->id); // The game's own code does
        const int before = seen.tick;
        int played = 0, without = 0;
        for (int i = 0; i < 200 && played < 20; i++) {
            const int had = seen.frames;
            seen = frame(e, type->id);
            without += seen.frames == had;
            if (!played && seen.tick >= before) continue; // Still the last one
            played++;
            PURR_CHECK(seen.hp == 0 && !seen.same && seen.score == 0);
        }
        PURR_CHECK(played == 20 && without > 0);
    }
    purr_view_schema_free(schema);
    purr_embed_destroy(e);
}
