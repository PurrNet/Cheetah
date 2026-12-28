// What a match came to (Purr's [MatchResult]) is in the view packets after it, for a winner screen another engine draws,
// till another match begins; nothing else of the match is.

#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/embed_game.h"
#include "purr/embed_view.h"
#include "purr/run.h"
#include "purr_test.h"

static char program[] = "embed";

static bool is(const purr_view_str *text, const char *expected)
{
    return text->size == strlen(expected) && memcmp(text->data, expected, text->size) == 0;
}

typedef struct seen {
    bool in_match, there;
    bool weather; // Another singleton of the match's
    uint32_t entities;
    int32_t laps;
    bool harbour, last; // Its track, and with the last tick's the two that were placed
} seen;

static seen read(const purr_view_schema *schema, const uint8_t *bytes, const uint32_t size)
{
    seen s = {0};
    purr_view_packet packet;
    char error[200] = "";
    PURR_CHECK(bytes && purr_view_packet_open(&packet, bytes, size, error, sizeof error));
    if (!bytes || error[0]) return s;
    s.in_match = packet.in_match;
    s.entities = packet.entity_count;
    const purr_view_type *race = purr_view_schema_find_type(schema, "Race"), *one = purr_view_schema_find_type(schema, "RaceResult"),
                         *placement = purr_view_schema_find_type(schema, "Placement"), *weather = purr_view_schema_find_type(schema, "Weather");
    PURR_CHECK(race && one && placement && weather);
    purr_view_section section;
    if (!race || !one || !placement || !weather) return s;
    s.weather = purr_view_packet_singleton(&packet, weather->id, &section);
    if (!purr_view_packet_singleton(&packet, race->id, &section)) return s;
    uint32_t value_size = 0;
    const uint8_t *value = purr_view_section_singleton_value(&section, &value_size);
    const uint32_t at = purr_view_type_find_field(race, "result", NULL)->offset;
    s.there = purr_view_read_i32(value, value_size, at + purr_view_type_find_field(one, "laps", NULL)->offset, &s.laps);
    purr_view_str track;
    PURR_CHECK(purr_view_read_string(&packet, value, value_size, at + purr_view_type_find_field(one, "track", NULL)->offset, &track));
    s.harbour = is(&track, "Harbour");
    purr_view_list placed;
    PURR_CHECK(purr_view_read_list(&packet, value, value_size, at + purr_view_type_find_field(one, "placed", NULL)->offset, placement->size, &placed));
    s.last = is(&track, "The last tick's, longer than text that is kept in place") && placed.count == 2u;
    for (uint32_t i = 0; s.last && i < placed.count; i++) {
        const uint8_t *row = purr_view_list_at(&placed, i);
        int32_t place = 0;
        purr_view_str name;
        s.last = purr_view_read_i32(row, placement->size, purr_view_type_find_field(placement, "place", NULL)->offset, &place)
            && purr_view_read_string(&packet, row, placement->size, purr_view_type_find_field(placement, "name", NULL)->offset, &name)
            && place == (int32_t)i + 1 && is(&name, i ? "Bo" : "Ann");
    }
    return s;
}

PURR_TEST(embed_result_stays_in_the_packets_after_its_match)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv});
    PURR_REQUIRE(e != NULL);
    uint32_t size = 0;
    char error[200] = "";
    const char *json = purr_embed_schema(e, &size);
    purr_view_schema *schema = purr_view_schema_parse(json, size, error, sizeof error);
    PURR_REQUIRE(schema != NULL);
    const purr_view_type *race = purr_view_schema_find_type(schema, "Race");
    PURR_REQUIRE(race != NULL);

    for (int round = 0; round < 2; round++) { // The next match's is its own
        seen s = {0};
        int frames = 0, played = 0;
        do {
            purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
            const uint8_t *packet = purr_embed_view(e, &size);
            s = read(schema, packet, size);
            if (s.in_match) {
                played++;
                PURR_CHECK(s.there && s.laps <= 31 && (s.laps == 31 ? s.last : s.harbour) && s.weather);
            }
        } while (++frames < 200 && (s.in_match || !played));
        PURR_CHECK(played > 20 && !s.in_match);
        for (int i = 0; i < 20; i++) {
            PURR_CHECK(!s.in_match && s.there && s.last && s.laps == 31 && s.entities == 0u && !s.weather);
            purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
            const uint8_t *packet = purr_embed_view(e, &size);
            s = read(schema, packet, size);
        }
        // Written again, and of the types that are asked for alone
        PURR_CHECK(purr_embed_view_again(e));
        const uint8_t *packet = purr_embed_view(e, &size);
        PURR_CHECK(read(schema, packet, size).last);
        uint64_t bits[16] = {0};
        PURR_REQUIRE(race->id < 16u * 64u);
        bits[race->id / 64u] |= 1ull << race->id % 64u;
        purr_embed_view_want(e, bits, 16u, NULL, NULL, 0u);
        purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
        packet = purr_embed_view(e, &size);
        PURR_CHECK(read(schema, packet, size).last);
        bits[race->id / 64u] = 0; // Read by nothing: it isn't there
        purr_embed_view_want(e, bits, 16u, NULL, NULL, 0u);
        purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
        packet = purr_embed_view(e, &size);
        PURR_CHECK(!read(schema, packet, size).there);
        purr_embed_view_want(e, NULL, 0u, NULL, NULL, 0u);
        PURR_CHECK(purr_embed_request(e, PURR_REQUEST_START, NULL, 0u));
    }
    purr_view_schema_free(schema);
    purr_embed_destroy(e);
}
