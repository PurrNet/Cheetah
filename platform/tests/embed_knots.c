// Objects that hold each other in any way (embed_knots.purr), in the packet another program has of them. What's read there is
// what the match has: a walk by their fields comes by the same objects, and each of them is there once. And a field is another
// than it was (purr/embed_view.h) where what it comes to is, or holds itself in another way.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/embed_game.h"
#include "purr/embed_view.h"
#include "purr/run.h"
#include "purr_test.h"

static char program[] = "embed";

typedef struct plain_two { purr_list p, q; } plain_two;
typedef struct plain_knot { int32_t kind, id; purr_list a, b; plain_two two; purr_list many; purr_map named; purr_list rope; } plain_knot;
typedef struct plain_rope { int32_t id, pad; purr_list next, end; } plain_rope;
typedef struct plain_tangle { purr_list knots, first, second; plain_two two; purr_list rope, lists; purr_map named; purr_list told; int32_t ticks, ids, seed, pad; } plain_tangle;

enum { MOST = 512, FIELDS = 7 }; // (told and what follows it are numbers)

// A packet's Tangle and what it holds
typedef struct packet_tangle {
    plain_tangle tangle;
    uint32_t count;
    const uint8_t *entries;
} packet_tangle;

static uint32_t place(const purr_handle handle) { return (uint32_t)handle & ~PURR_PACKET_AGAIN; }

static const uint8_t *held(const packet_tangle *p, const purr_handle handle, uint32_t *size)
{
    uint32_t entry[2] = {0};
    *size = 0;
    if (!place(handle)) return NULL;
    PURR_CHECK(place(handle) <= p->count);
    if (place(handle) > p->count) return NULL;
    memcpy(entry, p->entries + (place(handle) - 1u) * 8u, sizeof entry);
    *size = entry[1];
    return p->entries + p->count * 8u + entry[0];
}

static plain_knot knot_of(const packet_tangle *p, const purr_handle handle)
{
    plain_knot knot = {0};
    uint32_t size;
    const uint8_t *const at = held(p, handle, &size);
    PURR_CHECK(!at || size == sizeof knot);
    if (at && size == sizeof knot) memcpy(&knot, at, sizeof knot);
    return knot;
}

static plain_rope rope_of(const packet_tangle *p, const purr_handle handle)
{
    plain_rope rope = {0};
    uint32_t size;
    const uint8_t *const at = held(p, handle, &size);
    PURR_CHECK(!at || size == sizeof rope);
    if (at && size == sizeof rope) memcpy(&rope, at, sizeof rope);
    return rope;
}

static purr_handle item_of(const packet_tangle *p, const purr_handle list, const uint32_t i, uint32_t *count)
{
    purr_handle item = 0;
    uint32_t size;
    const uint8_t *const at = held(p, list, &size);
    *count = size / (uint32_t)sizeof item;
    if (i < *count) memcpy(&item, at + i * sizeof item, sizeof item);
    return item;
}

// What a map of whole numbers has under 1: {its count, 0}, the key, and then what it has
static purr_handle one_of(const packet_tangle *p, const purr_handle map)
{
    purr_handle value = 0;
    uint32_t size;
    const uint8_t *const at = held(p, map, &size);
    PURR_CHECK(!at || !size || size == 8u || size == 24u);
    if (at && size == 24u) memcpy(&value, at + 16, sizeof value);
    return value;
}

static int32_t walk(const packet_tangle *p, const int32_t start, purr_handle from)
{
    int32_t sum = 0, way = start;
    for (int step = 0; step < 8 && place(from); step++) {
        const plain_knot at = knot_of(p, from);
        uint32_t count;
        sum = (sum * 31 + at.id) % 1000003;
        way = (way * 1103 + 12345) % 1048573;
        switch (way / 7 % 7) {
        case 0: from = at.a.at; break;
        case 1: from = at.b.at; break;
        case 2: from = at.two.p.at; break;
        case 3: item_of(p, at.many.at, 0u, &count); from = count ? item_of(p, at.many.at, count - 1u, &count) : 0; break;
        case 4: from = one_of(p, at.named.entries.at); break;
        case 5: from = rope_of(p, at.rope.at).end.at; break;
        default: from = rope_of(p, rope_of(p, at.rope.at).next.at).end.at; break;
        }
    }
    return sum;
}

// What a value comes to, in the order of its fields, each thing of it by a number from where it's first there: two values are
// the same where this is
typedef struct form {
    uint32_t order[MOST];
    uint32_t count, n;
    int32_t at[MOST * 16];
    int32_t ids[MOST]; // The object at each place
} form;

static void say(form *f, const int32_t value)
{
    PURR_CHECK(f->n < MOST * 16);
    if (f->n < MOST * 16) f->at[f->n++] = value;
}

static bool again(form *f, const purr_handle handle)
{
    for (uint32_t i = 0; i < f->count; i++) {
        if (f->order[i] != place(handle)) continue;
        say(f, (int32_t)i + 1);
        return true;
    }
    say(f, place(handle) ? -1 : 0);
    PURR_CHECK(f->count < MOST);
    if (!place(handle) || f->count == MOST) return true;
    f->order[f->count++] = place(handle);
    return false;
}

static void rope_form(const packet_tangle *p, form *f, purr_handle handle);

static void knot_form(const packet_tangle *p, form *f, const purr_handle handle)
{
    if (again(f, handle)) return;
    f->ids[f->count - 1u] = knot_of(p, handle).id;
    const plain_knot knot = knot_of(p, handle);
    uint32_t count = 0;
    say(f, knot.id);
    knot_form(p, f, knot.a.at);
    knot_form(p, f, knot.b.at);
    knot_form(p, f, knot.two.p.at);
    rope_form(p, f, knot.two.q.at);
    if (!again(f, knot.many.at)) {
        item_of(p, knot.many.at, 0u, &count);
        say(f, (int32_t)count);
        for (uint32_t i = 0; i < count; i++) knot_form(p, f, item_of(p, knot.many.at, i, &count));
    }
    if (!again(f, knot.named.entries.at)) {
        uint32_t size;
        held(p, knot.named.entries.at, &size);
        say(f, (int32_t)size);
        knot_form(p, f, one_of(p, knot.named.entries.at));
    }
    rope_form(p, f, knot.rope.at);
}

static void rope_form(const packet_tangle *p, form *f, const purr_handle handle)
{
    if (again(f, handle)) return;
    const plain_rope rope = rope_of(p, handle);
    f->ids[f->count - 1u] = rope.id;
    say(f, rope.id);
    rope_form(p, f, rope.next.at);
    knot_form(p, f, rope.end.at);
}

static void field_form(const packet_tangle *p, form *f, const uint32_t field)
{
    const plain_tangle *const tangle = &p->tangle;
    uint32_t count = 0, all = 0;
    if (field == 0u && !again(f, tangle->knots.at)) {
        item_of(p, tangle->knots.at, 0u, &count);
        say(f, (int32_t)count);
        for (uint32_t i = 0; i < count; i++) knot_form(p, f, item_of(p, tangle->knots.at, i, &count));
    }
    if (field == 1u) knot_form(p, f, tangle->first.at);
    if (field == 2u) knot_form(p, f, tangle->second.at);
    if (field == 3u) { knot_form(p, f, tangle->two.p.at); rope_form(p, f, tangle->two.q.at); }
    if (field == 4u) rope_form(p, f, tangle->rope.at);
    if (field == 5u && !again(f, tangle->lists.at)) {
        item_of(p, tangle->lists.at, 0u, &all);
        say(f, (int32_t)all);
        for (uint32_t i = 0; i < all; i++) {
            const purr_handle list = item_of(p, tangle->lists.at, i, &all);
            if (again(f, list)) continue;
            item_of(p, list, 0u, &count);
            say(f, (int32_t)count);
            for (uint32_t k = 0; k < count; k++) knot_form(p, f, item_of(p, list, k, &count));
        }
    }
    if (field == 6u && !again(f, tangle->named.entries.at)) {
        held(p, tangle->named.entries.at, &count);
        say(f, (int32_t)count);
        knot_form(p, f, one_of(p, tangle->named.entries.at));
    }
}

static int by_id(const void *a, const void *b) { return (*(const int32_t *)a > *(const int32_t *)b) - (*(const int32_t *)a < *(const int32_t *)b); }

// Whether each object that the Tangle comes to is in the packet once: no two of its places have one id
static void check_once(const packet_tangle *p)
{
    static form f;
    f.count = f.n = 0;
    memset(f.ids, 0, sizeof f.ids);
    for (uint32_t i = 0; i < FIELDS; i++) field_form(p, &f, i);
    qsort(f.ids, f.count, sizeof f.ids[0], by_id);
    for (uint32_t i = 1; i < f.count; i++) PURR_CHECK(!f.ids[i] || f.ids[i] != f.ids[i - 1u]); // (A list and a map have none)
}

static void check_walks(const packet_tangle *p)
{
    uint32_t size, count;
    const uint8_t *const told = held(p, p->tangle.told.at, &size);
    int32_t of[MOST] = {0};
    PURR_REQUIRE(told && size <= sizeof of);
    memcpy(of, told, size);
    uint32_t n = 0;
    item_of(p, p->tangle.knots.at, 0u, &count);
    for (uint32_t i = 0; i < count; i++) {
        for (int32_t k = 0; k < 3; k++) PURR_CHECK(walk(p, (int32_t)i * 3 + k, item_of(p, p->tangle.knots.at, i, &count)) == of[n++]);
    }
    PURR_CHECK(walk(p, 91, p->tangle.first.at) == of[n++]);
    PURR_CHECK(walk(p, 92, p->tangle.second.at) == of[n++]);
    PURR_CHECK(walk(p, 93, p->tangle.two.p.at) == of[n++]);
    PURR_CHECK(walk(p, 94, one_of(p, p->tangle.named.entries.at)) == of[n++]);
    PURR_CHECK(n * sizeof of[0] == size);
}

static bool open_tangle(packet_tangle *p, const uint8_t *bytes, const uint32_t size, const uint32_t type)
{
    uint32_t entities;
    memcpy(&entities, bytes + 36, sizeof entities);
    bool found = false;
    for (uint32_t at = 48u + entities * 32u; (at = (at + 7u) & ~7u) + 24u <= size;) {
        uint32_t head[6];
        memcpy(head, bytes + at, sizeof head);
        if (head[0] == PURR_PACKET_SINGLETON && head[1] == type && head[3] == sizeof p->tangle) {
            memcpy(&p->tangle, bytes + at + 24, sizeof p->tangle);
            found = true;
        } else if (head[0] == PURR_PACKET_STRINGS) {
            p->count = head[2];
            p->entries = bytes + at + 24;
        }
        at += 24u + head[4];
    }
    return found;
}

PURR_TEST(embed_knots_are_what_the_match_has)
{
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
    const purr_view_type *const type = purr_view_schema_find_type(schema, "Tangle");
    PURR_REQUIRE(type && type->field_count == FIELDS + 4u);
    uint8_t *kept = NULL;
    packet_tangle now = {0}, was = {0};
    uint32_t seen = 0, same = 0;
    int32_t ticks = 0;
    for (int frame = 0; frame < 4000 && ticks < 1200; frame++) {
        purr_embed_frame(e, 1.0f / 30.0f, NULL, 800.0f, 600.0f);
        const uint8_t *bytes = purr_embed_view(e, &size);
        purr_view_packet packet;
        PURR_REQUIRE(bytes && purr_view_diff_open(diff, &packet, bytes, size, error, sizeof error));
        PURR_REQUIRE(purr_view_diff_update(diff, &packet));
        if (!open_tangle(&now, bytes, size, type->id) || now.tangle.ticks == ticks) continue; // (None before the match's first tick)
        check_walks(&now);
        check_once(&now);
        const uint8_t *value = NULL;
        uint32_t length = 0;
        if (kept && purr_view_diff_singleton_changed(diff, PURR_PACKET_SINGLETON, type->id, &value, &length)) {
            const uint8_t *const before = purr_view_diff_singleton_before(diff, PURR_PACKET_SINGLETON, type->id, length);
            for (uint32_t i = 0; before && i < FIELDS; i++) {
                static form a, b;
                a.count = a.n = b.count = b.n = 0;
                field_form(&was, &a, i);
                field_form(&now, &b, i);
                const bool other = a.n != b.n || memcmp(a.at, b.at, a.n * sizeof a.at[0]) != 0;
                if (other != purr_view_diff_field_changed(diff, type->id, i, value, before, length)) printf("%s, %d to %d: %d\n", type->fields[i].name, ticks, now.tangle.ticks, other);
                PURR_CHECK(other == purr_view_diff_field_changed(diff, type->id, i, value, before, length));
                seen += other;
                same += !other;
            }
        }
        ticks = now.tangle.ticks;
        kept = realloc(kept, size);
        PURR_REQUIRE(kept != NULL);
        memcpy(kept, bytes, size);
        open_tangle(&was, kept, size, type->id);
    }
    printf("%d ticks, %u fields others and %u the same\n", ticks, seen, same);
    PURR_CHECK(ticks >= 1200 && seen > 1000u && same > 1000u);
    free(kept);
    purr_view_diff_free(diff);
    purr_view_schema_free(schema);
    purr_embed_destroy(e);
}
