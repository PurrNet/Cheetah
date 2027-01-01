#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/checkpoint.h"
#include "purr/debug.h"
#include "purr/intake.h"
#include "purr/migrate.h"
#include "purr/session.h"
#include "purr/timeline.h"
#include "purr_test.h"

extern const purr_layout purr_game_layout;

// The game's layout as a build has it that said something else of the constants `named`, had them by other names or had none:
// a constant's name in it says what the build says of that one. "*": one with no such constants at all
static bool build_before(purr_layout *old, purr_layout_type *types, purr_layout_field *fields, const uint32_t room, const char *const *named)
{
    const uint32_t all = purr_layout_types_all(&purr_game_layout);
    memcpy(types, purr_game_layout.types, all * sizeof *types);
    *old = purr_game_layout;
    old->types = types;
    uint32_t left = 0u, found = 0u;
    for (uint32_t i = 0; named[i]; i++) left++;
    for (uint32_t t = 0; t < all; t++) {
        if (strcmp(types[t].name, "PurrConstantObjects#object") != 0) continue;
        if (left == 1u && strcmp(named[0], "*") == 0) {
            types[t].name = "Other#object";
            found++;
            continue;
        }
        if (types[t].field_count > room) return false;
        memcpy(fields, types[t].fields, types[t].field_count * sizeof *fields);
        for (uint32_t f = 0; f < types[t].field_count; f++) {
            for (uint32_t i = 0; named[i]; i++) {
                const size_t n = strlen(named[i]);
                if (strncmp(fields[f].name, named[i], n) != 0 || fields[f].name[n] != '#') continue;
                fields[f].name = "RUBY#0000000000000000";
                found++;
            }
        }
        types[t].fields = fields;
    }
    return found == left;
}

// Each place that names an object is counted by it
static bool every_name_counts(const purr_world *w)
{
    purr_intake_counts counts;
    return purr_world_intake(w, &counts) && counts.out == counts.named + counts.waiting;
}

// The ways a match comes from another build
typedef enum { RELOADED, SAVED, REPLAYED, WAYS } way;

static bool reloaded(purr_world *to, const purr_world *from, const purr_layout *old)
{
    const uint32_t size = purr_world_pack(from, NULL, 0);
    uint8_t *bytes = malloc(size);
    if (!bytes || purr_world_pack(from, bytes, size) != size) return false;
    void *made = NULL;
    uint32_t made_size = 0;
    purr_migration m = {0};
    const bool ok = purr_migrate_world(old, &old->match, bytes, size, &purr_game_layout, &purr_game_layout.match, &made, &made_size, &m);
    if (!ok) printf("    %s\n", m.failed);
    const bool there = ok && purr_world_unpack(to, made, made_size);
    free(made);
    free(bytes);
    return there;
}

// `world`, as this build has it, into `to`
static bool taken(purr_world *to, const void *world)
{
    const uint32_t size = world ? purr_world_pack(world, NULL, 0) : 0u;
    uint8_t *bytes = size ? malloc(size) : NULL;
    const bool ok = bytes && purr_world_pack(world, bytes, size) == size && purr_world_unpack(to, bytes, size);
    free(bytes);
    return ok;
}

static bool saved(purr_world *to, const purr_world *from, const purr_layout *old, const purr_game *then)
{
    uint32_t size = 0;
    uint8_t *bytes = purr_checkpoint_pack(old, then, from, 0, 4u, &size);
    void *world = NULL;
    int32_t player = -1;
    purr_checkpoint_loaded loaded = {0};
    const bool ok = bytes && purr_checkpoint_unpack(bytes, size, "the save", &purr_game_layout, &purr_game_api, false, &world, &player, &loaded)
                 && !loaded.same && taken(to, world);
    if (!ok) printf("    %s\n", loaded.carried.failed);
    if (world) purr_world_free(world);
    free(world);
    free(bytes);
    return ok;
}

static bool replayed(purr_world *to, const purr_world *from, const purr_layout *old, const purr_game *then)
{
    purr_timeline *t = purr_timeline_create(&(purr_timeline_desc){.game = then, .layout = old});
    if (!t) return false;
    purr_timeline_begin(t, from, 4u);
    uint32_t size = 0;
    uint8_t *bytes = purr_timeline_save(t, 60u, 0, &size);
    purr_timeline_destroy(t);
    purr_timeline_about about = {0};
    char why[240] = "";
    t = bytes ? purr_timeline_load(&(purr_timeline_desc){.game = &purr_game_api, .layout = &purr_game_layout}, bytes, size, &about, why, sizeof why) : NULL;
    const bool ok = t && about.other_layout && taken(to, purr_timeline_world(t, purr_timeline_first(t)));
    if (!ok) printf("    %s\n", why);
    if (t) purr_timeline_destroy(t);
    free(bytes);
    return ok;
}

// The build before this one, which said something else of the constants `named`
static bool built_before(purr_layout *old, purr_game *then, const char *const *named)
{
    static purr_layout_type types[256];
    static purr_layout_field fields[32];
    if (purr_layout_types_all(&purr_game_layout) > 256u || !build_before(old, types, fields, 32u, named)) return false;
    *then = purr_game_api;
    then->hash ^= 1u;
    return true;
}

static bool carried(const way by, purr_world *to, const purr_world *from, const char *const *named)
{
    purr_layout old;
    purr_game then;
    if (!built_before(&old, &then, named)) return false;
    purr_world_free(to);
    purr_world_init(to, 1.0f / 60.0f);
    return (by == RELOADED ? reloaded(to, from, &old) : by == SAVED ? saved(to, from, &old, &then) : replayed(to, from, &old, &then))
        && every_name_counts(to);
}

// What the bag's own places have
static bool has(const purr_world *w, const Has is)
{
    const Has *const h = &w->Has;
    const bool same = memcmp(h, &is, sizeof is) == 0;
    if (!same) printf("    the bag: ruby %d jade %d right %d spare %d chest %d all %d drops %d\n", h->ruby, h->jade, h->right, h->spare, h->chest, h->all, h->drops);
    return same;
}

static bool says(const purr_world *w, const Says is)
{
    const Says *const s = &w->Says;
    const bool same = memcmp(s, &is, sizeof is) == 0;
    if (!same) printf("    ruby %d jade %d both %d chest %d all %d drops %d spare %d sword %d\n", s->ruby, s->jade, s->both, s->chest, s->all, s->drops, s->spare, s->sword);
    return same;
}

// ...once every place of the bag's has changed what it has
static bool poked(purr_world *w, const Says is)
{
    w->Bag.poke = true;
    purr_world_tick(w);
    return says(w, is) && every_name_counts(w);
}

static const Says before = {.ruby = 3003, .jade = 20020, .both = 20005, .chest = 2, .all = 1, .drops = 230, .spare = 9, .sword = 3};
static const Says after = {.ruby = 103103, .jade = 120120, .both = 120105, .chest = 3, .all = 2, .drops = 330, .spare = 109, .sword = 103};
static const Has held = {.ruby = 3, .jade = 20, .right = 5, .spare = 9, .chest = 2, .all = 1, .drops = 2};
static const Has held_after = {.ruby = 103, .jade = 120, .right = 105, .spare = 109, .chest = 3, .all = 2, .drops = 3};

// A place that had a constant's object has it still, whatever else of the game changed
PURR_TEST(constants_are_who_they_were)
{
    static purr_world w, to;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    PURR_CHECK(says(&w, before) && has(&w, held));
    for (way by = RELOADED; by < WAYS; by++) {
        PURR_REQUIRE(carried(by, &to, &w, (const char *const[]){NULL}));
        purr_world_tick(&to);
        PURR_CHECK(says(&to, before) && has(&to, held));
        PURR_CHECK(poked(&to, after) && has(&to, held_after));
    }
}

enum { GOES_ON = 60 };

// By an edit that changes nothing the match reads, it goes on as one that no build changed: the same world tick for tick
PURR_TEST(a_match_goes_on_as_if_no_build_had_changed)
{
    static purr_world w, never, to;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    for (way by = RELOADED; by <= SAVED; by++) {
        PURR_REQUIRE(carried(by, &to, &w, (const char *const[]){NULL}));
        purr_world_free(&never);
        purr_world_init(&never, 1.0f / 60.0f);
        PURR_REQUIRE(taken(&never, &w));
        for (int i = 0; i <= GOES_ON; i++) {
            if (purr_world_hash(&to) != purr_world_hash(&never)) printf("    %s: another world after %d ticks\n", by == SAVED ? "saved" : "reloaded", i);
            PURR_REQUIRE(purr_world_hash(&to) == purr_world_hash(&never));
            purr_world_tick(&to);
            purr_world_tick(&never);
        }
        PURR_CHECK(never.Says.jade != before.jade && never.Says.ruby != before.ruby && never.Has.all > 5);
    }
}

typedef struct { purr_timeline *timeline; purr_server *server; uint64_t hashes[256]; } recording;

static void recorded(void *user, const uint32_t tick, const uint8_t *record, const uint32_t size)
{
    recording *const r = user;
    const void *world = purr_server_world(r->server);
    purr_timeline_tick(r->timeline, tick, record, size, world);
    if (tick + 1u < 256u) r->hashes[tick + 1u] = purr_world_hash(world);
}

// ...and so does the replay of it, whose ticks this build runs
PURR_TEST(a_replay_plays_as_the_build_that_recorded_it)
{
    static purr_world w;
    static recording r;
    purr_layout old;
    purr_game then;
    PURR_REQUIRE(built_before(&old, &then, (const char *const[]){NULL}));
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    r.timeline = purr_timeline_create(&(purr_timeline_desc){.game = &then, .layout = &old});
    r.server = purr_server_create(&(purr_server_desc){.game = &then, .tick_rate = 60u, .world = &w, .journal_user = &r, .journal = recorded}, 0.0);
    PURR_REQUIRE(r.timeline && r.server);
    const uint32_t first = purr_server_tick(r.server);
    r.hashes[first] = purr_world_hash(purr_server_world(r.server));
    purr_timeline_begin(r.timeline, purr_server_world(r.server), first);
    for (int i = 1; i <= GOES_ON; i++) purr_server_update(r.server, i / 60.0 + 0.001);
    uint32_t size = 0;
    uint8_t *bytes = purr_timeline_save(r.timeline, 60u, 0, &size);
    purr_timeline_destroy(r.timeline);
    purr_server_destroy(r.server);
    purr_timeline_about about = {0};
    char why[240] = "";
    purr_timeline *t = purr_timeline_load(&(purr_timeline_desc){.game = &purr_game_api, .layout = &purr_game_layout}, bytes, size, &about, why, sizeof why);
    PURR_REQUIRE(t && about.other_layout);
    PURR_CHECK(purr_timeline_first(t) == first && purr_timeline_last(t) >= first + GOES_ON - 1u);
    for (uint32_t tick = first; tick <= purr_timeline_last(t); tick++) {
        const purr_world *const now = purr_timeline_world(t, tick);
        PURR_REQUIRE(now != NULL);
        if (purr_world_hash(now) != r.hashes[tick]) printf("    another world after %u ticks\n", tick - first);
        PURR_REQUIRE(purr_world_hash(now) == r.hashes[tick]);
        if (tick == purr_timeline_last(t)) PURR_CHECK(now->Says.jade != before.jade && now->Says.ruby != before.ruby && now->Has.all > 5);
    }
    purr_timeline_destroy(t);
    free(bytes);
}

// The new build says something else of some, or has them by another name: they're the new build's, with nothing of what the
// match did to the ones before, which stay with the places that had them. So does one that the new build has no more. The
// others are as they were
PURR_TEST(changed_constants_are_new)
{
    static purr_world w, to;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    PURR_CHECK(poked(&w, after) && has(&w, held_after));
    for (way by = RELOADED; by < WAYS; by++) {
        PURR_REQUIRE(carried(by, &to, &w, (const char *const[]){"RUBY", "CASE", "Item.gem", "Item.drops", NULL}));
        purr_world_tick(&to);
        PURR_CHECK(says(&to, (Says){.ruby = 3003, .jade = 120120, .both = 120105, .chest = 2, .all = 2, .drops = 230, .spare = 9, .sword = 3}));
        PURR_CHECK(has(&to, held_after));
        PURR_CHECK(poked(&to, (Says){.ruby = 3003, .jade = 220220, .both = 220205, .chest = 2, .all = 3, .drops = 230, .spare = 9, .sword = 3}));
        PURR_CHECK(has(&to, (Has){.ruby = 203, .jade = 220, .right = 205, .spare = 209, .chest = 4, .all = 3, .drops = 4}));
    }
}

// From a build that had none of them, by their names or at all: all of them are made, as a match that starts makes them
PURR_TEST(constants_of_none_are_all_new)
{
    static const char *const none_of_them[] = {"RUBY", "JADE", "CASE", "ALL", "BOTH", "Item.gem", "Item.drops", NULL}, *const none_at_all[] = {"*", NULL};
    static purr_world w, to;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    for (int i = 0; i < 2 * WAYS; i++) {
        PURR_REQUIRE(carried((way)(i / 2), &to, &w, i % 2 ? none_at_all : none_of_them));
        purr_world_tick(&to);
        PURR_CHECK(says(&to, (Says){.ruby = 3003, .jade = 20020, .both = 20005, .chest = 2, .all = 0, .drops = 230, .spare = 9, .sword = 3}));
        PURR_CHECK(has(&to, held));
    }
}

static int errors;

static void heard(const int kind, const char *text, const char *file, const int line)
{
    if (kind == PURR_DEBUG_ERROR) printf("    %s (%s:%d)\n", text, file ? file : "", line);
    errors += kind == PURR_DEBUG_ERROR;
}

static bool linked(const purr_local *l)
{
    return l->Hud.ruby.id && l->Hud.ruby.id == l->Hud.sword.id;
}

// This machine's own, which it makes with no match: one object by all of its names there too, after a reload as before, and
// nothing that says otherwise
PURR_TEST(own_constants_hold_each_other)
{
    static purr_world w;
    static purr_local local, again;
    static purr_views views;
    errors = 0;
    purr_debug_log_to(heard);
    purr_world_init(&w, 1.0f / 60.0f);
    purr_local_init(&local);
    PURR_CHECK(linked(&local));
    purr_world_tick(&w);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.Hud.seen == 3332);
    const uint32_t size = purr_local_pack(&local, NULL, 0), match_size = purr_world_pack(&w, NULL, 0);
    uint8_t *bytes = malloc(size), *match = malloc(match_size);
    PURR_REQUIRE(bytes && match && purr_local_pack(&local, bytes, size) == size && purr_world_pack(&w, match, match_size) == match_size);
    void *made = NULL;
    uint32_t made_size = 0;
    purr_migration m = {0};
    PURR_REQUIRE(purr_migrate_local(&purr_game_layout, bytes, size, match, match_size, &purr_game_layout, &made, &made_size, &m));
    PURR_REQUIRE(purr_local_unpack(&again, made, made_size));
    PURR_CHECK(linked(&again) && again.Hud.ruby.id == local.Hud.ruby.id);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &again, &views);
    PURR_CHECK(again.Hud.seen == 3332);
    PURR_CHECK(errors == 0);
    purr_debug_log_to(NULL);
    free(made);
    free(match);
    free(bytes);
}
