// e2e/expected_shards.purr on the engine's orchestrator: two regions split at x = 0. The left's payer reads and pays
// the right's bank through Expected, which the left doesn't own (its reads come from the world drawn that owns it,
// its change waits on the border): none of that is missing. What it does through a reference to nothing is, and is
// said once a site, as an error, however many shards and runs of a tick miss it.

#include <string.h>

#include "game.h"
#include "purr/debug.h"
#include "purr/shards.h"
#include "purr_test.h"

static purr_shards *shards;
static double now;

static int heard_count, heard_wrong, heard_across;
static const char *heard_text[16];

static void hear(const int kind, const char *text, const char *file, const int line)
{
    if (kind != PURR_DEBUG_ERROR || !file || !strstr(file, "expected_shards.purr") || line <= 0) heard_wrong++;
    if (strncmp(text, "to:", 3) == 0) heard_across++;
    if (heard_count < 16) heard_text[heard_count] = text;
    heard_count++;
}

static bool heard(const char *text)
{
    int times = 0;
    for (int i = 0; i < heard_count && i < 16; i++) times += strcmp(heard_text[i], text) == 0;
    return times == 1;
}

static const purr_shards_desc split_desc = {
    .game = &purr_game_api,
    .tick_rate = 60,
    .world = {{-40.0, -10.0, 0.0}, {40.0, 10.0, 0.0}},
    .split = {2, 1, 1},
};

PURR_TEST(expected_in_shards_says_only_what_names_nothing_once)
{
    purr_debug_log_to(hear);
    now = 0;
    shards = purr_shards_create(&split_desc, now);
    PURR_REQUIRE(shards != NULL);
    for (int i = 0; i < 600; i++) {
        now += 1.0 / 60.0;
        purr_shards_update(shards, now);
    }
    // The payer and the right's bank, as the shards that own them have them
    int found = 0, seen = -1, none = -1, paid = -1, received = -1;
    for (uint32_t s = 0; s < purr_shards_count(shards); s++) {
        const purr_world *w = purr_shards_world(shards, s);
        if (!w) continue;
        for (uint32_t i = 0; i < w->entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&w->entities, i);
            if (!purr_entity_alive(&w->entities, e) || purr_has_purr_ghost(w, e) || !purr_has_Bank(w, e)) continue;
            if (purr_has_Payer(w, e)) {
                const Payer p = purr_get_Payer(w, e);
                found++;
                seen = p.seen;
                none = p.none;
                paid = p.paid;
            } else {
                received = purr_get_Bank(w, e).coins - 100;
            }
        }
    }
    PURR_CHECK(found == 1);
    PURR_CHECK(paid == 6 && received == 6); // Across the border, as an unmarked change
    (void)seen; // The right's bank, out of this shard's reach, reads as an unmarked read gives it: no miss
    PURR_CHECK(none == 0);
    PURR_CHECK(heard_across == 0); // The other shard's bank is there
    PURR_CHECK(heard_wrong == 0);
    PURR_CHECK(heard_count == 3);
    PURR_CHECK(heard("nobody: no Bank to read"));
    PURR_CHECK(heard("nobody: no Bank to pay"));
    PURR_CHECK(heard("nobody: no Bank to set"));
    purr_shards_destroy(shards);
    shards = NULL;
    purr_debug_log_to(NULL);
}
