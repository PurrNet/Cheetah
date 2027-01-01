// What a frame's view packet costs to write with a crowd in it (platform/tests/embed_crowd.purr): some 10,000
// entities, each with a Transform, a tenth of them under a parent, standing and then walking. A measurement, printed
// as a [measured] line: nothing is held to a number, which is this machine's and this build's (meaningful in an
// optimized one: `cmake --preset release`, `cmake --build --preset release --target purr_platform_embed_crowd`, then
// run it by itself). What is checked is that the packet measured is the crowd's, whole: every entity's rows at its own
// place and every rider under its horse, with holes in the tables. The line ends with a hash of each packet's bytes,
// which a writer that was changed for speed must leave as they were.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/embed_game.h"
#include "purr/embed_view.h"
#include "purr/run.h"
#include "purr/time.h"
#include "purr_test.h"

static char program[] = "embed";

#define MEMBERS 9429u // The crowd's 10,000 and a thousand horses, less the one in seven that goes at tick 5
#define WRITES 300

static uint32_t u32_at(const uint8_t *p, const uint32_t at)
{
    uint32_t v;
    memcpy(&v, p + at, sizeof v);
    return v;
}

static int32_t type_named(const char *name)
{
    for (uint32_t i = 0; i < purr_game_layout.type_count; i++) {
        if (strcmp(purr_game_layout.types[i].name, name) == 0) return (int32_t)i;
    }
    return -1;
}

// The section payload starts with row indices for components and the value for singletons.
static const uint8_t *section(const uint8_t *p, const uint32_t size, const uint32_t kind, const int32_t type, uint32_t *count)
{
    const uint32_t entities = u32_at(p, 36), sections = u32_at(p, 40);
    uint32_t at = PURR_PACKET_HEADER + entities * PURR_PACKET_ENTITY;
    for (uint32_t s = 0; s < sections; s++) {
        at = (at + 7u) & ~7u;
        if (at + PURR_PACKET_SECTION > size) return NULL;
        if (u32_at(p, at) == kind && (type < 0 || (int32_t)u32_at(p, at + 4) == type)) {
            *count = u32_at(p, at + 8);
            return p + at + PURR_PACKET_SECTION;
        }
        at += PURR_PACKET_SECTION + u32_at(p, at + 16);
    }
    return NULL;
}

// Whether the packet is the crowd's, whole: every entity has a Transform's row at its own place, but Main's scene;
// each rider's entity is under an entity that is a member (its horse), and no member is under anything
static bool packet_whole(const uint8_t *p, const uint32_t size, uint32_t *riders)
{
    const uint32_t entities = u32_at(p, 36);
    uint32_t members = 0, transforms = 0;
    *riders = 0;
    const uint8_t *member_rows = section(p, size, PURR_PACKET_COMPONENT, type_named("Member"), &members);
    const uint8_t *rider_rows = section(p, size, PURR_PACKET_COMPONENT, type_named("Rider"), riders);
    const uint8_t *transform_rows = section(p, size, PURR_PACKET_COMPONENT, type_named("Transform"), &transforms);
    if (!member_rows || !rider_rows || !transform_rows) return false;
    bool ok = members == MEMBERS && *riders > 0 && entities == members + *riders + 1u && transforms == members + *riders;
    uint8_t *kind = calloc(entities ? entities : 1u, 1); // 1: a member, 2: a rider, +4: has a Transform's row
    if (!kind) return false;
    for (uint32_t k = 0; ok && k < members; k++) {
        const uint32_t at = u32_at(member_rows, k * 4u);
        ok = at < entities && kind[at] == 0;
        if (ok) kind[at] = 1;
    }
    for (uint32_t k = 0; ok && k < *riders; k++) {
        const uint32_t at = u32_at(rider_rows, k * 4u);
        ok = at < entities && kind[at] == 0;
        if (ok) kind[at] = 2;
    }
    for (uint32_t k = 0; ok && k < transforms; k++) {
        const uint32_t at = u32_at(transform_rows, k * 4u);
        ok = at < entities && (kind[at] == 1 || kind[at] == 2);
        if (ok) kind[at] |= 4;
    }
    for (uint32_t i = 0; ok && i < entities; i++) {
        const uint32_t parent = u32_at(p, PURR_PACKET_HEADER + i * PURR_PACKET_ENTITY + 24u);
        if (kind[i] == 6) ok = parent < entities && kind[parent] == 5; // A rider, on its horse
        else ok = parent == PURR_PACKET_NONE && (kind[i] == 5 || kind[i] == 0);
    }
    free(kind);
    return ok;
}

// The section after the one at `at`, or the first (`at` 0): where its header is, and 0 past the last
static uint32_t section_next(const uint8_t *p, const uint32_t size, uint32_t at)
{
    at = at ? at + PURR_PACKET_SECTION + u32_at(p, at + 16) : PURR_PACKET_HEADER + u32_at(p, 36) * PURR_PACKET_ENTITY;
    at = (at + 7u) & ~7u;
    return at + PURR_PACKET_SECTION <= size ? at : 0u;
}

// The packet's bytes as one number, for one writer's packet to be held against another's: all but the build's number
// in its header, and the stamps (purr/embed_game.h, Kept parts), which count what was written before
static uint64_t packet_hash(const uint8_t *p, const uint32_t size)
{
    uint64_t h = 0xCBF29CE484222325ull;
    uint32_t stamp = 44u, next = section_next(p, size, 0);
    for (uint32_t i = 0; i < size; i++) {
        if (i >= 8u && i < 16u) continue; // (The build's own number, which every change to the compiler changes)
        const bool stamped = i >= stamp && i < stamp + 4u;
        if (i == stamp + 4u && next) {
            stamp = next + 20u;
            next = section_next(p, size, next);
        }
        h = (h ^ (stamped ? 0u : p[i])) * 0x100000001B3ull;
    }
    return h;
}

static int by_size(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}

// The median microseconds of writing the last frame's packet again, and of a frame in which no tick is due (its
// views, with nothing to run, and the packet)
static void cost(purr_embed *e, double *written, double *frame)
{
    static uint64_t took[WRITES];
    for (int i = 0; i < WRITES; i++) {
        const uint64_t from = purr_time_now_ns();
        const bool again = purr_embed_view_again(e);
        took[i] = purr_time_now_ns() - from;
        PURR_CHECK(again);
    }
    qsort(took, WRITES, sizeof took[0], by_size);
    *written = (double)took[WRITES / 2] / 1000.0;
    for (int i = 0; i < WRITES; i++) {
        const uint64_t from = purr_time_now_ns();
        purr_embed_frame(e, 0.0f, NULL, 800.0f, 600.0f);
        took[i] = purr_time_now_ns() - from;
    }
    qsort(took, WRITES, sizeof took[0], by_size);
    *frame = (double)took[WRITES / 2] / 1000.0;
}

// Wrap the generated callback only in this test, leaving the shipping pass untouched.
static bool unblended, compare_blends;
static void test_view(const void *world, const void *previous, float alpha, const void *local, uint32_t verified,
                      purr_packet *out)
{
    purr_game_embed.view(world, unblended ? NULL : previous, alpha, local, verified, out);
    if (!compare_blends) return;
    // Force the general lookup path with identical input. Changing and restoring one
    // snap counter makes a private slot page in an otherwise identical previous world.
    PURR_REQUIRE(previous && out->slot_page_count && !memchr(out->slot_page_same, 0, out->slot_page_count));
    purr_world copy = {0};
    purr_world_copy(&copy, previous);
    purr_entity first;
    memcpy(&first, out->bytes + PURR_PACKET_HEADER, sizeof first);
    const uint32_t snaps = purr_entity_snaps(&copy.entities, first);
    purr_entity_set_snaps(&copy.entities, first, snaps ^ 1u);
    purr_entity_set_snaps(&copy.entities, first, snaps);
    purr_packet fast = {.wanted = out->wanted, .wanted_types = out->wanted_types, .unheard = true};
    purr_packet general = fast;
    const float blends[] = {0.0f, 0.125f, alpha, 0.75f, 1.0f};
    for (unsigned i = 0; i < sizeof blends / sizeof blends[0]; i++) {
        purr_game_embed.view(world, previous, blends[i], local, verified, &fast);
        purr_game_embed.view(world, &copy, blends[i], local, verified, &general);
        PURR_CHECK(memchr(general.slot_page_same, 0, general.slot_page_count) != NULL);
        PURR_CHECK(fast.size == general.size && !memcmp(fast.bytes, general.bytes, fast.size));
    }
    purr_packet_free(&fast);
    purr_packet_free(&general);
    purr_world_free(&copy);
}

static uint64_t callback_ns;
static void timed_pass(const void *world, const void *previous, float alpha, const void *verified,
                       const void *before, float blend, void *local, struct purr_views *views, uint32_t pass)
{
    const uint64_t start = purr_time_now_ns();
    purr_game_embed.pass(world, previous, alpha, verified, before, blend, local, views, pass);
    callback_ns = purr_time_now_ns() - start;
}

static void pass_cost(purr_embed *e, uint32_t pass, uint32_t rows)
{
    uint64_t callback[WRITES], rest[WRITES];
    uint32_t size = 0;
    uint32_t count = 0;
    const int32_t visits = type_named("Visits");
    const uint8_t *initial = purr_embed_view(e, &size);
    const uint8_t *value = section(initial, size, PURR_PACKET_SINGLETON, visits, &count);
    PURR_REQUIRE(value && count == 1);
    const uint32_t before = u32_at(value, 0);
    for (int i = 0; i < WRITES; i++) {
        const uint64_t start = purr_time_now_ns();
        const bool ran = purr_embed_view_pass(e, pass);
        rest[i] = purr_time_now_ns() - start - callback_ns;
        callback[i] = callback_ns;
        PURR_REQUIRE(ran);
    }
    const uint8_t *bytes = purr_embed_view(e, &size);
    value = section(bytes, size, PURR_PACKET_SINGLETON, visits, &count);
    PURR_REQUIRE(value && count == 1);
    PURR_CHECK(u32_at(value, 0) == before + rows * WRITES);
    uint8_t *copy = malloc(size);
    PURR_REQUIRE(copy && bytes);
    memcpy(copy, bytes, size);
    PURR_CHECK(purr_embed_view_again(e));
    uint32_t next = 0;
    bytes = purr_embed_view(e, &next);
    PURR_CHECK(bytes && next == size && memcmp(copy, bytes, size) == 0);
    free(copy);
    qsort(callback, WRITES, sizeof callback[0], by_size);
    qsort(rest, WRITES, sizeof rest[0], by_size);
    printf("[measured] %u rows: callback %.2f us, rewrite including dispatch %.2f us (median of %d)\n",
           (unsigned)rows, callback[WRITES / 2] / 1000.0, rest[WRITES / 2] / 1000.0, WRITES);
}

// Shared entity pages alone are insufficient: a predicted Transform can still
// have an outstanding correction, while a verified packet must ignore it.
PURR_TEST(embed_shared_transform_pages_keep_prediction_error)
{
    purr_local local = {0};
    purr_world before = {0}, after = {0};
    purr_packet packet = {0};
    purr_local_init(&local);
    purr_world_init(&before, 1.0f / 60.0f);
    const purr_entity member = purr_entity_in_slot(&before.entities, 1);
    Transform moved = purr_get_Transform(&before, member);
    const float original = moved.localPosition.x;
    moved.localPosition.x += 3.0f;
    purr_world_copy(&after, &before);
    PURR_REQUIRE(purr_set_Transform(&after, member, moved));
    const purr_view_correction correction = {.before = &before, .before_previous = &before, .after = &after,
        .after_previous = &after, .alpha = 0.5f};
    purr_local_correct(&local, &correction);
    for (int i = 0; i < 3; i++) {
        packet.verified = i == 1;
        purr_game_embed.view(&after, &before, 1.0f, &local, 0, &packet);
        PURR_REQUIRE(packet.slot_page_count && !memchr(packet.slot_page_same, 0, packet.slot_page_count));
        uint32_t count = 0;
        const uint8_t *rows = section(packet.bytes, packet.size, PURR_PACKET_COMPONENT, type_named("Transform"), &count);
        PURR_REQUIRE(rows && count);
        const uint32_t place = purr_packet_slot_place(&packet, 1);
        uint32_t k = 0;
        while (k < count && u32_at(rows, k * 4u) != place) k++;
        PURR_REQUIRE(k < count);
        Transform shown;
        memcpy(&shown, rows + ((count * 4u + 7u) & ~7u) + k * sizeof shown, sizeof shown);
        PURR_CHECK(shown.localPosition.x == (packet.verified ? moved.localPosition.x : original));
    }
    purr_packet_free(&packet);
    purr_world_free(&after);
    purr_world_free(&before);
    purr_local_free(&local);
}

// Whether two packets are the same bytes but for their stamps
static bool same_but_stamps(const purr_packet *a, const purr_packet *b)
{
    if (a->size != b->size || memcmp(a->bytes, b->bytes, 44u) != 0) return false;
    uint32_t from = 48u;
    for (uint32_t at = section_next(a->bytes, a->size, 0); at; at = section_next(a->bytes, a->size, at)) {
        if (memcmp(a->bytes + from, b->bytes + from, at + 20u - from) != 0) return false;
        from = at + 24u;
    }
    return memcmp(a->bytes + from, b->bytes + from, a->size - from) == 0;
}

// A few entities a correction is being eased out of, in a crowd that stands: theirs are the rows that are written, each
// frame, and none once nothing is left of the corrections.
PURR_TEST(embed_corrected_rows_are_written)
{
    purr_local local = {0};
    purr_world before = {0}, was = {0}, after = {0};
    purr_packet kept = {.unheard = true}, fresh = {.unheard = true};
    purr_local_init(&local);
    purr_world_init(&before, 1.0f / 60.0f);
    purr_world_copy(&was, &before);
    for (uint32_t slot = 1; slot < 6000u; slot += 977u) {
        const purr_entity member = purr_entity_in_slot(&was.entities, slot);
        Transform moved = purr_get_Transform(&was, member);
        moved.localPosition.x += 3.0f;
        purr_set_Transform(&was, member, moved);
    }
    purr_world_copy(&after, &was);
    // (A world the match runs is hashed each tick: what names a page is its hash)
    (void)purr_world_hash(&was);
    (void)purr_world_hash(&after);
    const purr_view_correction correction = {.before = &before, .before_previous = &before, .after = &after,
        .after_previous = &was, .alpha = 0.5f};
    uint32_t standing = 0u;
    for (int i = 0; i < 160; i++) {
        if (i == 4) purr_local_correct(&local, &correction);
        const float alpha = (float)(i % 5) / 5.0f;
        kept.verified = fresh.verified = i % 9 == 8;
        fresh.build = 0;
        purr_game_embed.view(&after, &was, alpha, &local, 0, &kept);
        purr_game_embed.view(&after, &was, alpha, &local, 0, &fresh);
        PURR_CHECK(same_but_stamps(&kept, &fresh));
        uint32_t count = 0;
        const uint8_t *rows = section(kept.bytes, kept.size, PURR_PACKET_COMPONENT, type_named("Transform"), &count);
        PURR_REQUIRE(rows);
        const uint32_t stamp = u32_at(rows - PURR_PACKET_SECTION, 20);
        if (i == 3 || i > 150) PURR_CHECK(stamp == standing);
        standing = stamp;
        purr_local_age_views(&local, 1.0f / 60.0f, 0.075f);
    }
    purr_packet_free(&kept);
    purr_packet_free(&fresh);
    purr_world_free(&after);
    purr_world_free(&was);
    purr_world_free(&before);
    purr_local_free(&local);
}

// Before the single Other retires, its local value is part of the component
// sections. A pass cannot reuse those bytes, even on a second call in one frame.
PURR_TEST(embed_pass_updates_live_component_fields)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv});
    PURR_REQUIRE(e);
    uint32_t size = 0, count = 0;
    for (int i = 0; i < 3; i++) purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
    for (uint32_t expected = 0; expected < 3; expected++) {
        if (expected) PURR_REQUIRE(purr_embed_view_pass(e, 1));
        const uint8_t *p = purr_embed_view(e, &size);
        PURR_REQUIRE(p && size >= PURR_PACKET_HEADER);
        const uint8_t *rows = section(p, size, PURR_PACKET_COMPONENT_LOCAL, -1, &count);
        PURR_REQUIRE(rows && count == 1);
        PURR_CHECK(u32_at(rows, 8) == expected); // One index padded to eight bytes, then Other.seen.
    }
    purr_embed_destroy(e);
}

// What the last packet said, by which one that says the same stamp is held to it
static struct {
    uint8_t *bytes;
    uint32_t size, capacity;
    uint32_t stamps, kept; // The sections that said one, and those that said the last packet's
} last;

static bool stamps_hold(const purr_packet *p)
{
    bool ok = true;
    const uint32_t entities = u32_at(p->bytes, 36), stamp = u32_at(p->bytes, 44);
    PURR_CHECK(stamp != 0u);
    if (last.size && u32_at(last.bytes, 44) == stamp) {
        ok = u32_at(last.bytes, 36) == entities
             && memcmp(last.bytes + PURR_PACKET_HEADER, p->bytes + PURR_PACKET_HEADER, (size_t)entities * PURR_PACKET_ENTITY) == 0;
    }
    uint32_t was = last.size ? section_next(last.bytes, last.size, 0) : 0u;
    for (uint32_t at = section_next(p->bytes, p->size, 0); at; at = section_next(p->bytes, p->size, at)) {
        const uint32_t said = u32_at(p->bytes, at + 20u);
        last.stamps += said != 0u;
        if (was && said && u32_at(last.bytes, was + 20u) == said) {
            last.kept++;
            ok = ok && was == at && memcmp(last.bytes + was, p->bytes + at, PURR_PACKET_SECTION + u32_at(p->bytes, at + 16u)) == 0;
        }
        if (was) was = section_next(last.bytes, last.size, was);
    }
    if (p->size > last.capacity) {
        free(last.bytes);
        last.capacity = p->size + p->size / 2u;
        last.bytes = malloc(last.capacity);
        if (!last.bytes) return false;
    }
    memcpy(last.bytes, p->bytes, p->size);
    last.size = p->size;
    return ok;
}

// Each packet of a match written twice, over the last one and whole, and how long each took
#define FRAMES 4000
static purr_packet whole;
static uint64_t kept_ns, whole_ns;
static uint32_t others, stamps_wrong;
static void view_both(const void *world, const void *previous, float alpha, const void *local, uint32_t verified, purr_packet *out)
{
    if (out->unheard) { // The embed's own check of it (PURR_PACKET_CHECKS)
        purr_game_embed.view(world, previous, alpha, local, verified, out);
        return;
    }
    const uint64_t from = purr_time_now_ns();
    purr_game_embed.view(world, previous, alpha, local, verified, out);
    kept_ns = purr_time_now_ns() - from;
    if (!world) return;
    whole.wanted = out->wanted;
    whole.wanted_types = out->wanted_types;
    whole.unheard = true;
    whole.build = 0; // Nothing of the last one is kept
    const uint64_t again = purr_time_now_ns();
    purr_game_embed.view(world, previous, alpha, local, verified, &whole);
    whole_ns = purr_time_now_ns() - again;
    others += !same_but_stamps(out, &whole);
    stamps_wrong += !stamps_hold(out);
}

// What a native host's reader takes for a packet (purr/embed_view.h): opened, held against the last one, and the rows of
// each component that are others gone through. `sum` is of those rows.
static double read_packet(purr_view_diff *diff, const uint8_t *bytes, const uint32_t size, uint64_t *sum)
{
    const uint64_t from = purr_time_now_ns();
    purr_view_packet packet;
    if (!purr_view_diff_open(diff, &packet, bytes, size, NULL, 0) || !purr_view_diff_update(diff, &packet)) return -1.0;
    for (uint32_t type = 0; type < purr_game_layout.type_count; type++) {
        purr_view_row_iter it;
        purr_view_row_delta row;
        purr_view_diff_rows_begin(&it, diff, PURR_PACKET_COMPONENT, type);
        while (purr_view_diff_rows_next(&it, &row)) {
            *sum = *sum * 31u + ((uint64_t)row.change << 60 ^ (uint64_t)type << 40 ^ row.entity_row);
        }
    }
    return (double)(purr_time_now_ns() - from) / 1000.0;
}

static int by_double(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

// What the packets of a match cost where the frames are more than the ticks, as a screen's are: written over the last
// one, and whole. And that the two are the same bytes, whatever changes: values in every row and in a few, entities
// that come and go, components, parents, jumps, and what the other program reads.
PURR_TEST(embed_crowd_frames)
{
    char *argv[] = {program, (char *)"--start"};
    purr_host_game game = purr_host_game_api;
    purr_embed_game embed = purr_game_embed;
    embed.view = view_both;
    game.embed = &embed;
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &game, .argc = 2, .argv = argv});
    PURR_REQUIRE(e != NULL);
    static const struct { const char *name; uint32_t from, to; } scenes[] = {
        {"standing", 40, 100}, {"every one walking", 130, 175}, {"every one turning", 190, 230}, {"one in a hundred walking", 245, 295},
        {"the same, with one coming and one going a tick", 305, 350}, {"the same, with components, parents and jumps", 365, 420}};
    const int32_t transform = type_named("Transform"), member = type_named("Member"), rider = type_named("Rider"),
                  visits = type_named("Visits");
    PURR_REQUIRE(transform >= 0 && transform < 64 && member >= 0 && member < 64 && rider >= 0 && rider < 64);
    const uint64_t most = UINT64_C(1) << transform | UINT64_C(1) << member | UINT64_C(1) << rider | UINT64_C(1) << visits;
    const uint64_t fewer = most & ~(UINT64_C(1) << member);
    others = stamps_wrong = 0;
    last.size = 0;
    // One reads the packets and one the whole ones, whose stamps never say anything is the same
    purr_view_diff *diff = purr_view_diff_create(NULL), *whole_diff = purr_view_diff_create(NULL);
    PURR_REQUIRE(diff && whole_diff);
    uint32_t read_otherwise = 0u;
    uint32_t tick = 0, size = 0;
    for (size_t scene = 0; scene < sizeof scenes / sizeof scenes[0]; scene++) {
        static uint64_t took[4][FRAMES]; // Kept and whole, of a frame a tick ran in and of one none did
        static double read[4][FRAMES];   // ...and each read by a native host
        uint32_t counts[2] = {0, 0}, frame = 0;
        purr_embed_view_want(e, &most, 64, NULL, NULL, 0);
        while (tick < scenes[scene].to && frame < FRAMES) {
            const bool in = tick >= scenes[scene].from;
            // Past what's measured of the last scene, frames of other lengths, and other things read
            const bool mixed = tick >= 395u;
            if (mixed) purr_embed_view_want(e, frame % 11u < 3u ? &fewer : &most, 64, NULL, NULL, 0);
            purr_embed_frame(e, mixed && frame % 7u == 0u ? 1.0f / 25.0f : 1.0f / 144.0f, NULL, 800.0f, 600.0f);
            const uint8_t *p = purr_embed_view(e, &size);
            PURR_REQUIRE(p && size >= PURR_PACKET_HEADER);
            const uint32_t now = u32_at(p, 24), ran = now != tick ? 0u : 1u;
            tick = now;
            if (!(u32_at(p, 20) & 1u)) continue; // Before the match
            uint64_t changed[2] = {0, 0};
            const double reads[2] = {read_packet(diff, p, size, &changed[0]), read_packet(whole_diff, whole.bytes, whole.size, &changed[1])};
            read_otherwise += reads[0] < 0.0 || reads[1] < 0.0 || changed[0] != changed[1];
            if (in && !mixed) {
                read[ran][counts[ran]] = reads[0];
                read[2u + ran][counts[ran]] = reads[1];
                took[ran][counts[ran]] = kept_ns;
                took[2u + ran][counts[ran]++] = whole_ns;
            }
            if (in && !frame++) last.stamps = last.kept = 0; // From the scene's second packet on
        }
        for (int i = 0; i < 4; i++) {
            qsort(took[i], counts[i & 1], sizeof took[i][0], by_size);
            qsort(read[i], counts[i & 1], sizeof read[i][0], by_double);
        }
        PURR_CHECK(counts[0] && counts[1]);
        printf("[measured] %s: a packet over the last one %.1f us where a tick ran and %.1f where none did; whole, %.1f and %.1f "
               "(medians of %u and %u; %u of %u sections kept their stamp)\n",
               scenes[scene].name, (double)took[0][counts[0] / 2] / 1000.0, (double)took[1][counts[1] / 2] / 1000.0,
               (double)took[2][counts[0] / 2] / 1000.0, (double)took[3][counts[1] / 2] / 1000.0, (unsigned)counts[0], (unsigned)counts[1],
               (unsigned)last.kept, (unsigned)last.stamps);
        printf("[measured]   read by a native host: %.1f us and %.1f; the whole one, %.1f and %.1f\n", read[0][counts[0] / 2],
               read[1][counts[1] / 2], read[2][counts[0] / 2], read[3][counts[1] / 2]);
        if (scene == 0) PURR_CHECK(last.stamps && last.kept == last.stamps); // Where nobody moves, no section is another
    }
    PURR_CHECK(others == 0u);
    PURR_CHECK(stamps_wrong == 0u);
    PURR_CHECK(read_otherwise == 0u);
    purr_view_diff_free(diff);
    purr_view_diff_free(whole_diff);
    purr_embed_destroy(e);
    purr_packet_free(&whole);
    free(last.bytes);
    memset(&last, 0, sizeof last);
}

PURR_TEST(embed_crowd_packet_cost)
{
    char *argv[] = {program, (char *)"--start"};
    purr_host_game game = purr_host_game_api;
    purr_embed_game embed = purr_game_embed;
    embed.pass = timed_pass;
    embed.view = test_view;
    game.embed = &embed;
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &game, .argc = 2, .argv = argv});
    PURR_REQUIRE(e != NULL);
    uint32_t size = 0;
    const uint8_t *p = NULL;
    // Standing: some ticks in, between two ticks
    for (int i = 0; i < 40; i++) purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
    purr_embed_frame(e, 1.0f / 120.0f, NULL, 800.0f, 600.0f);
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL && size >= PURR_PACKET_HEADER);
    uint32_t riders = 0, riders_walking = 0;
    PURR_CHECK(packet_whole(p, size, &riders));
    PURR_CHECK(u32_at(p, 24) > 10u && u32_at(p, 24) < 120u); // (Its tick)
    const uint64_t standing_hash = packet_hash(p, size);
    const uint32_t entities = u32_at(p, 36);
    double standing = 0.0, standing_frame = 0.0, walking = 0.0, walking_frame = 0.0;
    cost(e, &standing, &standing_frame);
    const uint32_t standing_size = size;
    // Walking: past tick 120, between two ticks whose Transforms differ
    for (int i = 0; i < 400 && u32_at(purr_embed_view(e, &size), 24) < 150u; i++) purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
    purr_embed_frame(e, 1.0f / 120.0f, NULL, 800.0f, 600.0f);
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL && size >= PURR_PACKET_HEADER);
    PURR_CHECK(packet_whole(p, size, &riders_walking) && riders_walking == riders);
    PURR_CHECK(u32_at(p, 24) >= 150u);
    PURR_CHECK(size == standing_size); // The same entities and rows, other values
    const uint64_t walking_hash = packet_hash(p, size);
    cost(e, &walking, &walking_frame);
    printf("[measured] a view packet of %u entities with a Transform each, %u bytes, the median microseconds of %d: standing, "
           "written again %.0f and a frame with no tick %.0f; walking, written again %.0f and a frame with no tick %.0f "
           "(the two packets' bytes hash to %016llx and %016llx)\n",
           (unsigned)entities, (unsigned)size, WRITES, standing, standing_frame, walking, walking_frame,
           (unsigned long long)standing_hash, (unsigned long long)walking_hash);
    pass_cost(e, 1, 0);
    pass_cost(e, 2, 1);
    pass_cost(e, 3, MEMBERS);
    // A host asks only for the data it displays. Change the selection on both
    // sides of a pass, without an intervening frame or explicit rewrite.
    const int32_t transform = type_named("Transform"), visits = type_named("Visits");
    PURR_REQUIRE(transform >= 0 && transform < 64 && visits >= 0 && visits < 64);
    uint64_t wanted = UINT64_C(1) << visits;
    purr_embed_view_want(e, &wanted, 64, NULL, NULL, 0);
    PURR_REQUIRE(purr_embed_view_pass(e, 1));
    p = purr_embed_view(e, &size);
    uint32_t count = 0;
    PURR_CHECK(!section(p, size, PURR_PACKET_COMPONENT, transform, &count));
    double entities_only, entities_frame;
    cost(e, &entities_only, &entities_frame);
    printf("[measured] entities and Visits only, rewrite %.2f us, frame %.2f us\n", entities_only, entities_frame);
    wanted |= UINT64_C(1) << transform;
    purr_embed_view_want(e, &wanted, 64, NULL, NULL, 0);
    PURR_REQUIRE(purr_embed_view_pass(e, 1));
    p = purr_embed_view(e, &size);
    PURR_CHECK(section(p, size, PURR_PACKET_COMPONENT, transform, &count) && count == MEMBERS + riders);
    double filtered = 0.0, filtered_frame = 0.0;
    cost(e, &filtered, &filtered_frame);
    printf("[measured] Transform and Visits only, %u bytes, full rewrite %.2f us, frame %.2f us\n",
           (unsigned)size, filtered, filtered_frame);
    pass_cost(e, 2, 1);
    unblended = true;
    cost(e, &filtered, &filtered_frame);
    unblended = false;
    printf("[measured] unblended Transform and Visits, rewrite %.2f us, frame %.2f us\n", filtered, filtered_frame);
    for (int i = 0; i < 100 && u32_at(purr_embed_view(e, &size), 24) < 190u; i++)
        purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
    purr_embed_frame(e, 1.0f / 120.0f, NULL, 800.0f, 600.0f);
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(u32_at(p, 24) >= 190u);
    const uint64_t turning = packet_hash(p, size);
    compare_blends = true;
    PURR_CHECK(purr_embed_view_again(e));
    compare_blends = false;
    cost(e, &filtered, &filtered_frame);
    printf("[measured] turning and scaling, rewrite %.2f us, frame %.2f us, hash %016llx\n",
           filtered, filtered_frame, (unsigned long long)turning);
    purr_embed_destroy(e);
}
