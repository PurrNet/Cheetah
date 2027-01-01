// objects_given.purr built for another program (EMBED), and that program's part: it reads the frame's packet, where every
// object is a value, and writes this machine's state and the match's as values again (purr_embed_game.write_local,
// write_local_field, read_local_field, write_match_field)
#include "game.h"
#include "purr/embed_game.h"
#include "purr/layout.h"
#include "purr_test.h"

#include <stddef.h>
#include <string.h>

extern const purr_embed_game purr_game_embed;
extern const purr_layout purr_game_layout;

#define KEEP 0xFFFFFFFFu

// The types as that program has them
typedef struct plain_row { int32_t count, pad; purr_text name; purr_list marks; } plain_row;
typedef struct plain_may { plain_row value; bool ok; uint8_t pad[7]; } plain_may;
typedef struct plain_slot { int32_t at, pad; plain_may row; purr_text tag; purr_list more; } plain_slot;
typedef struct plain_may_slot { plain_slot value; bool ok; uint8_t pad[7]; } plain_may_slot;
typedef struct plain_unit { int32_t hp, pad; plain_row row; int32_t shield, mark; bool up; uint8_t pad1[7]; } plain_unit;
typedef struct plain_mine { plain_row mine; plain_may pick; } plain_mine;
typedef struct plain_bag { int32_t ticks, pad; purr_list rows; plain_may best; purr_map named; purr_list road; int32_t left; bool shut; uint8_t pad1[3]; } plain_bag;
typedef struct plain_seen {
    int32_t n, pad;
    plain_row last, twin;
    plain_may pick, none;
    purr_list kept;
    plain_may alias;
    purr_map named;
    plain_slot slot;
    plain_may_slot maybe;
    purr_list slots;
    plain_row pair[2];
    purr_list path, nums;
    purr_text text;
    bool ready;
    uint8_t pad1[7];
    plain_may gone;
} plain_seen;

static purr_world w;
static purr_local l;
static purr_views views;
static purr_packet packet;

// What follows a value: the bytes of its text and containers, each an entry
typedef struct tail {
    uint32_t count, size;
    uint32_t entries[64][2];
    uint8_t bytes[4096];
} tail;

static tail strings; // The packet's

static uint32_t type_named(const char *name)
{
    for (uint32_t i = 0; i < purr_game_layout.type_count; i++) if (strcmp(purr_game_layout.types[i].name, name) == 0) return i;
    return UINT32_MAX;
}

static uint32_t add(tail *t, const void *bytes, const uint32_t size)
{
    if (!size) return 0;
    t->size = (t->size + 7u) & ~7u;
    t->entries[t->count][0] = t->size;
    t->entries[t->count][1] = size;
    memcpy(t->bytes + t->size, bytes, size);
    t->size += size;
    return ++t->count;
}

static const void *entry(const tail *t, const uint32_t handle, uint32_t *size)
{
    *size = handle ? t->entries[handle - 1][1] : 0u;
    return handle ? t->bytes + t->entries[handle - 1][0] : NULL;
}

// The packet's section of `kind` and the type `name`: its one value, or the first row's, into `out`; and what its handles are of
static bool section(const uint32_t kind, const char *name, void *out, const uint32_t size)
{
    uint32_t entities, all;
    memcpy(&all, packet.bytes + 24, sizeof all);
    memcpy(&entities, packet.bytes + 36, sizeof entities);
    const uint32_t type = type_named(name);
    bool found = false;
    memset(&strings, 0, sizeof strings);
    for (uint32_t at = 48u + entities * 32u; (at = (at + 7u) & ~7u) + 24u <= packet.size;) {
        uint32_t head[6];
        memcpy(head, packet.bytes + at, sizeof head);
        const uint8_t *const in = packet.bytes + at + 24;
        if (head[0] == kind && head[1] == type && head[2]) {
            const uint32_t rows = kind == PURR_PACKET_COMPONENT || kind == PURR_PACKET_COMPONENT_LOCAL ? (head[2] * 4u + 7u) & ~7u : 0u;
            PURR_CHECK(head[3] == size);
            if (head[3] != size) return false;
            memcpy(out, in + rows, size);
            found = true;
        } else if (head[0] == PURR_PACKET_STRINGS) {
            strings.count = head[2];
            memcpy(strings.entries, in, head[2] * 8u);
            strings.size = head[4] - head[2] * 8u;
            memcpy(strings.bytes, in + head[2] * 8u, strings.size);
        }
        at += 24u + head[4];
    }
    return found;
}

static void frame(void)
{
    purr_frame(&w, NULL, 1.0f, NULL, NULL, 1.0f, &l, &views);
    purr_game_embed.view(&w, NULL, 1.0f, &l, 0u, &packet);
}

static uint32_t message(uint8_t *to, const void *value, const uint32_t size, const tail *t)
{
    memcpy(to, value, size);
    memcpy(to + size, &t->count, 4);
    memcpy(to + size + 4, t->entries, t->count * 8u);
    memcpy(to + size + 4 + t->count * 8u, t->bytes, t->size);
    return size + 4u + t->count * 8u + t->size;
}

static uint8_t said[sizeof(plain_seen) + sizeof(tail)];

static bool write_seen(const plain_seen *v, const tail *t)
{
    const uint32_t size = message(said, v, sizeof *v, t);
    purr_game_embed.beside(&w, NULL);
    const bool ok = purr_game_embed.write_local(&l, (int32_t)type_named("Seen"), 0, 0, said, size);
    frame();
    return ok;
}

static bool write_field(const uint32_t offset, const void *value, const uint32_t size, const tail *t)
{
    const uint32_t whole = message(said, value, size, t);
    purr_game_embed.beside(&w, NULL);
    const bool ok = purr_game_embed.write_local_field(&l, (int32_t)type_named("Seen"), offset, 0, 0, said, whole);
    frame();
    return ok;
}

static bool is_text(const purr_text at, const char *text)
{
    uint32_t size;
    const void *const bytes = entry(&strings, (uint32_t)at.at, &size);
    return size == strlen(text) && (!size || memcmp(bytes, text, size) == 0);
}

static bool is_ints(const purr_list at, const int32_t *ints, const uint32_t count)
{
    uint32_t size;
    const void *const bytes = entry(&strings, (uint32_t)at.at, &size);
    return size == count * 4u && (!size || memcmp(bytes, ints, size) == 0);
}

// The element or value at `offset` of what `handle` is of
static plain_row row_at(const uint64_t handle, const uint32_t offset)
{
    uint32_t size;
    plain_row row = {0};
    const uint8_t *const bytes = entry(&strings, (uint32_t)handle, &size);
    if (offset + sizeof row <= size) memcpy(&row, bytes + offset, sizeof row);
    return row;
}

static void change_row(tail *t, const uint64_t handle, const uint32_t offset, const int32_t count)
{
    memcpy(t->bytes + t->entries[(uint32_t)handle - 1][0] + offset, &count, sizeof count);
}

static void start(void)
{
    purr_world_init(&w, 1.0f);
    purr_local_init(&l);
    purr_world_tick(&w);
    frame();
    frame();
}

static void end(void)
{
    purr_packet_free(&packet);
    memset(&packet, 0, sizeof packet);
    purr_local_free(&l);
    purr_world_free(&w);
}

// A place's object, as this machine's state has it
#define OBJECT(field) (l.Seen.field.id)
#define MAY(field) (l.Seen.field.value.id)

PURR_TEST(objects_given_the_packet_has_their_values)
{
    start();
    plain_seen seen;
    PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Seen", &seen, sizeof seen));
    PURR_CHECK(seen.last.count == 10 && is_text(seen.last.name, "last of its own") && is_ints(seen.last.marks, (const int32_t[]){7, 8}, 2));
    PURR_CHECK(seen.twin.count == 10 && is_text(seen.twin.name, "last of its own"));
    PURR_CHECK(seen.pick.ok && seen.pick.value.count == 1 && is_text(seen.pick.value.name, "first of the rows"));
    PURR_CHECK(is_ints(seen.pick.value.marks, (const int32_t[]){1}, 1) && !seen.none.ok && seen.gone.ok && seen.gone.value.count == 3);
    PURR_CHECK(row_at(seen.kept.at, 0).count == 20 && row_at(seen.kept.at, 24).count == 21 && row_at(seen.kept.at, 48).count == 22);
    PURR_CHECK(row_at(seen.kept.at, 72).count == 2 && is_text(row_at(seen.kept.at, 72).name, "second"));
    PURR_CHECK(row_at(seen.named.entries.at, 8 + 16).count == 21 && row_at(seen.named.entries.at, 8 + 16 + 24).count == 23);
    PURR_CHECK(seen.slot.at == 1 && seen.slot.row.ok && seen.slot.row.value.count == 22 && row_at(seen.slots.at, 8).count == 20);
    PURR_CHECK(seen.pair[0].count == 20 && seen.pair[1].count == 0 && is_ints(seen.path, (const int32_t[]){1, 2, 3}, 3));
    PURR_CHECK(is_ints(seen.nums, (const int32_t[]){4, 5}, 2) && is_text(seen.text, "a text longer than what is kept in place"));
    plain_bag bag;
    PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Bag", &bag, sizeof bag));
    PURR_CHECK(bag.best.ok && bag.best.value.count == 1 && row_at(bag.rows.at, 24).count == 2);
    plain_mine mine;
    PURR_REQUIRE(section(PURR_PACKET_COMPONENT_LOCAL, "Unit local", &mine, sizeof mine));
    PURR_CHECK(mine.mine.count == 0 && mine.pick.ok && mine.pick.value.count == 1);
    end();
}

// Every type's fields have shapes of their own types, whichever types before it have objects in a store
PURR_TEST(objects_given_each_field_has_its_shape)
{
    const purr_layout *const layout = &purr_game_layout;
    int seen = 0;
    for (uint32_t i = 0; i < layout->type_count; i++) {
        const purr_layout_type *const t = &layout->types[i];
        const uint16_t *const of = purr_shapes_of(&purr_game_embed.shapes, layout, (int32_t)i);
        for (uint32_t k = 0; k < t->field_count; k++, seen++) {
            const purr_embed_shape *const s = purr_shape_at(&purr_game_embed.shapes, of[k]);
            PURR_REQUIRE(s);
            PURR_CHECK(strncmp(t->fields[k].type, s->type, strlen(s->type)) == 0); // (`Row#object` is a `Row`)
            PURR_CHECK(s->kind != PURR_SHAPE_STRUCT || s->ref >= 0);
        }
    }
    PURR_CHECK(seen > 20);
}

// As it was read, with one number that's another: nothing else is, and every place has the object it had
PURR_TEST(objects_given_back_as_they_were_stay)
{
    start();
    plain_seen seen;
    const uint32_t last = OBJECT(last), pick = MAY(pick), alias = MAY(alias), kept = OBJECT(kept), path = OBJECT(path), gone = MAY(gone);
    PURR_CHECK(last == OBJECT(twin) && !(pick & PURR_STORE_LOCAL) && last & PURR_STORE_LOCAL);
    for (int kept_as = 0; kept_as < 2; kept_as++) {
        PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Seen", &seen, sizeof seen));
        seen.n = 5 + kept_as;
        if (kept_as) seen.kept.at = seen.named.entries.at = seen.slots.at = seen.path.at = seen.nums.at = seen.text.at = seen.last.name.at = seen.pick.value.marks.at = seen.slot.tag.at = seen.slot.more.at =
                         seen.maybe.value.tag.at = seen.maybe.value.more.at = seen.maybe.value.row.value.name.at = KEEP;
        PURR_CHECK(write_seen(&seen, &strings));
        PURR_CHECK(l.Seen.n == 5 + kept_as && last == OBJECT(last) && last == OBJECT(twin) && pick == MAY(pick) && alias == MAY(alias));
        PURR_CHECK(kept == OBJECT(kept) && path == OBJECT(path) && gone == MAY(gone) && !l.Seen.none.ok);
        PURR_CHECK(l.Found.last == 1002 && l.Found.twin == 1002 && l.Found.kept == 20212202 && l.Found.named == 2123 && l.Found.slots == 220);
        PURR_CHECK(l.Found.path == 3 && l.Found.fixed == 3 && l.Found.pair == 2000);
        PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Seen", &seen, sizeof seen));
        PURR_CHECK(is_text(seen.text, "a text longer than what is kept in place") && is_text(seen.last.name, "last of its own"));
        PURR_CHECK(seen.slot.at == 1 && is_text(seen.slot.tag, "a tag that is longer than in place") && is_ints(seen.slot.more, (const int32_t[]){6, 7}, 2));
        PURR_CHECK(seen.maybe.ok && is_text(seen.maybe.value.tag, "another tag that is longer than that") && is_ints(seen.maybe.value.more, (const int32_t[]){8}, 1));
        PURR_CHECK(seen.maybe.value.row.value.count == 21 && is_text(seen.maybe.value.row.value.name, "b"));
    }
    end();
}

// What's changed of an object is, wherever it is. The other places say it as it was read, and that's no change
PURR_TEST(objects_given_one_change_is_everywhere)
{
    start();
    plain_seen seen;
    PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Seen", &seen, sizeof seen));
    seen.last.count = 40;
    seen.last.name.at = add(&strings, "renamed, with a name that is longer", 35);
    seen.last.marks.at = add(&strings, (const int32_t[]){1, 2, 3}, 12);
    seen.alias.value.count = 41;
    PURR_CHECK(write_seen(&seen, &strings));
    PURR_CHECK(l.Found.last == 4003 && l.Found.twin == 4003 && OBJECT(last) == OBJECT(twin));
    PURR_CHECK(l.Found.alias == 41 && l.Found.kept == 20412202 && l.Found.named == 4123);
    PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Seen", &seen, sizeof seen));
    PURR_CHECK(is_text(seen.twin.name, "renamed, with a name that is longer") && is_ints(seen.twin.marks, (const int32_t[]){1, 2, 3}, 3));

    // By its place in a list, by its key in a map and inside another, each of a value given whole
    change_row(&strings, seen.kept.at, 0, 50);
    change_row(&strings, seen.named.entries.at, 8 + 16 + 24, 53);
    seen.slot.row.value.count = 52;
    PURR_CHECK(write_seen(&seen, &strings));
    PURR_CHECK(l.Found.kept == 50415202 && l.Found.named == 4153 && l.Found.slots == 250 && l.Found.pair == 5000);
    end();
}

// A list with one taken out, one that's new, one changed and two that changed places
PURR_TEST(objects_given_a_list_keeps_its_objects)
{
    start();
    plain_seen seen;
    PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Seen", &seen, sizeof seen));
    plain_row rows[5];
    for (uint32_t i = 0; i < 4; i++) rows[i] = row_at(seen.kept.at, i * 24);
    rows[2].count = 32; // The first goes, and the third is changed
    seen.kept.at = add(&strings, rows + 1, 3 * sizeof *rows);
    PURR_CHECK(write_seen(&seen, &strings));
    PURR_CHECK(l.Found.kept == 213202 && l.Found.slots == 220);
    PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Seen", &seen, sizeof seen));
    PURR_CHECK(seen.slot.row.value.count == 32 && seen.alias.value.count == 21); // As its other places have them

    plain_row again[4] = {row_at(seen.kept.at, 24), {.count = 60}, row_at(seen.kept.at, 0), row_at(seen.kept.at, 48)};
    const uint32_t list = add(&strings, again, sizeof again);
    purr_list kept = {0};
    memcpy(&kept.at, &list, sizeof list);
    PURR_CHECK(write_field((uint32_t)offsetof(plain_seen, kept), &kept, sizeof kept, &strings));
    PURR_CHECK(l.Found.kept == 32602102);
    PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Seen", &seen, sizeof seen));
    seen.alias.value.count = 71;
    seen.slot.row.value.count = 72;
    PURR_CHECK(write_seen(&seen, &strings));
    PURR_CHECK(l.Found.kept == 72607102);
    // None
    kept.at = 0;
    PURR_CHECK(write_field((uint32_t)offsetof(plain_seen, kept), &kept, sizeof kept, &strings));
    PURR_CHECK(l.Found.kept == 0 && l.Found.alias == 71);
    end();
}

// One of the match's, and a constant's, isn't this machine's to change: what's said is an object of its own from then on
PURR_TEST(objects_given_the_match_keeps_its_own)
{
    start();
    const uint64_t hash = purr_world_hash(&w);
    plain_seen seen;
    PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Seen", &seen, sizeof seen));
    seen.pick.value.count = 90;
    seen.path.at = add(&strings, (const int32_t[]){9, 9, 9, 9}, 16);
    change_row(&strings, seen.kept.at, 72, 92);
    PURR_CHECK(write_seen(&seen, &strings));
    PURR_CHECK(MAY(pick) & PURR_STORE_LOCAL && l.Found.best == 101 && purr_world_hash(&w) == hash);
    PURR_CHECK(l.Found.path == 4 && l.Found.fixed == 3 && l.Found.kept == 20212292);
    PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Seen", &seen, sizeof seen));
    PURR_CHECK(seen.pick.value.count == 90 && is_text(seen.pick.value.name, "first of the rows") && is_ints(seen.pick.value.marks, (const int32_t[]){1}, 1));

    // A place that has none has one, and none again
    seen.none = seen.pick;
    seen.none.value.count = 93;
    seen.pick = (plain_may){0};
    PURR_CHECK(write_seen(&seen, &strings));
    PURR_CHECK(l.Seen.none.ok && MAY(none) & PURR_STORE_LOCAL && !l.Seen.pick.ok);
    PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Seen", &seen, sizeof seen));
    PURR_CHECK(seen.none.value.count == 93 && !seen.pick.ok);
    // What isn't whole changes nothing
    seen.last.count = 94;
    seen.text.at = 60;
    PURR_CHECK(!write_seen(&seen, &strings));
    PURR_CHECK(l.Found.last == 1002);
    end();
}

// One the match has no more is empty, and what's said there is this machine's own
PURR_TEST(objects_given_one_that_is_gone)
{
    start();
    purr_text_use(&w.heap, NULL);
    purr_stores_use(w.purr_stores);
    const uint32_t gone = MAY(gone);
    plain_bag bag;
    PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Bag", &bag, sizeof bag));
    plain_row rows[2] = {row_at(bag.rows.at, 0), row_at(bag.rows.at, 24)};
    const uint32_t list = add(&strings, rows, sizeof rows);
    purr_list two = {0};
    memcpy(&two.at, &list, sizeof list);
    const uint32_t size = message(said, &two, sizeof two, &strings);
    PURR_CHECK(purr_game_embed.write_match_field(&w, (int32_t)type_named("Bag"), (uint32_t)offsetof(plain_bag, rows), 0, 0, said, size));
    plain_seen seen;
    PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Seen", &seen, sizeof seen));
    seen.n = 6; // Before a frame has said it's gone: what it had goes with it
    PURR_CHECK(write_seen(&seen, &strings));
    PURR_CHECK(MAY(gone) != gone && MAY(gone) & PURR_STORE_LOCAL);
    PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Seen", &seen, sizeof seen));
    PURR_CHECK(seen.gone.ok && seen.gone.value.count == 3 && is_text(seen.gone.value.name, "third"));
    end();
}

// A number, a bool or a letter that comes after what's an object in the match, whose place there is another than the one shown
PURR_TEST(objects_given_plain_fields)
{
    start();
    const purr_entity e = *(const purr_entity *)purr_table_column(&w.arch0_Unit, &purr_columns_arch0_Unit, 0, 0);
    plain_unit unit;
    plain_bag bag;
    PURR_CHECK(sizeof unit != sizeof(Unit) && sizeof bag != sizeof(Bag));
    const struct { const char *type; uint32_t offset, size; int32_t value; } given[] = {
        {"Unit", (uint32_t)offsetof(plain_unit, shield), 4u, 30}, {"Unit", (uint32_t)offsetof(plain_unit, mark), 4u, 'x'},
        {"Unit", (uint32_t)offsetof(plain_unit, up), 1u, 1}, {"Unit", (uint32_t)offsetof(plain_unit, hp), 4u, 6},
        {"Bag", (uint32_t)offsetof(plain_bag, left), 4u, 40}, {"Bag", (uint32_t)offsetof(plain_bag, shut), 1u, 1},
    };
    for (size_t i = 0; i < sizeof given / sizeof *given; i++) {
        const bool of_unit = given[i].type[0] == 'U';
        PURR_CHECK(purr_game_embed.write_match_field(&w, (int32_t)type_named(given[i].type), given[i].offset, of_unit ? e.birth : 0u,
                                                     of_unit ? e.lineage : 0u, &given[i].value, given[i].size));
    }
    frame();
    PURR_REQUIRE(section(PURR_PACKET_COMPONENT, "Unit", &unit, sizeof unit));
    PURR_CHECK(unit.hp == 6 && unit.shield == 30 && unit.mark == 'x' && unit.up && unit.row.count == 1);
    PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Bag", &bag, sizeof bag));
    PURR_CHECK(bag.left == 40 && bag.shut && bag.ticks > 0 && bag.best.value.count == 1 && bag.rows.at);
    end();
}

// A field of the match's, as a debugger changes one: every place that has the object has it so
PURR_TEST(objects_given_to_the_match)
{
    start();
    plain_bag bag;
    PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Bag", &bag, sizeof bag));
    bag.best.value.count = 80;
    bag.best.value.marks.at = add(&strings, (const int32_t[]){1, 1, 1}, 12);
    uint32_t size = message(said, &bag.best, sizeof bag.best, &strings);
    PURR_CHECK(purr_game_embed.write_match_field(&w, (int32_t)type_named("Bag"), (uint32_t)offsetof(plain_bag, best), 0, 0, said, size));
    frame();
    PURR_CHECK(l.Found.best == 8003);
    PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Bag", &bag, sizeof bag));
    PURR_CHECK(row_at(bag.rows.at, 0).count == 80 && row_at(bag.named.entries.at, 8 + 8).count == 80);
    plain_seen seen;
    PURR_REQUIRE(section(PURR_PACKET_SINGLETON, "Seen", &seen, sizeof seen));
    PURR_CHECK(seen.pick.value.count == 80);
    plain_unit unit;
    PURR_REQUIRE(section(PURR_PACKET_COMPONENT, "Unit", &unit, sizeof unit));
    PURR_CHECK(unit.hp == 5 && unit.row.count == 80);
    purr_world_tick(&w);
    frame();
    PURR_CHECK(l.Found.best == 8003);
    end();
}

// One field read by itself: text, a list of numbers, and one that's a list the match's code can have elsewhere
PURR_TEST(objects_given_a_field_is_read)
{
    start();
    const int32_t type = (int32_t)type_named("Seen");
    purr_packet one = {0};
    purr_game_embed.beside(&w, NULL);
    PURR_CHECK(purr_game_embed.read_local_field(&l, type, (uint32_t)offsetof(plain_seen, nums), 0, 0, &one));
    PURR_CHECK(one.size == 8 && memcmp(one.bytes, (const int32_t[]){4, 5}, 8) == 0);
    purr_game_embed.beside(&w, NULL);
    PURR_CHECK(purr_game_embed.read_local_field(&l, type, (uint32_t)offsetof(plain_seen, path), 0, 0, &one));
    PURR_CHECK(one.size == 12 && memcmp(one.bytes, (const int32_t[]){1, 2, 3}, 12) == 0);
    PURR_CHECK(purr_game_embed.read_local_field(&l, type, (uint32_t)offsetof(plain_seen, path), 0, 0, &one) && one.size == 0); // With no match
    PURR_CHECK(purr_game_embed.read_local_field(&l, type, (uint32_t)offsetof(plain_seen, text), 0, 0, &one) && one.size == 40);
    PURR_CHECK(!purr_game_embed.read_local_field(&l, type, (uint32_t)offsetof(plain_seen, last), 0, 0, &one)); // It has text
    const int32_t n = 12;
    PURR_CHECK(write_field((uint32_t)offsetof(plain_seen, n), &n, sizeof n, &(tail){0}) && l.Seen.n == 12);
    purr_packet_free(&one);
    end();
}
