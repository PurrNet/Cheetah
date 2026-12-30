// purr/embed_shown.h.

#include "purr/embed_shown.h"

#include <stdio.h>
#include <stdlib.h>

#define NONE PURR_PACKET_NONE

typedef struct followed {
    purr_shown_class is;
    purr_packet_kind kind; // Its section's
    char *name;            // By which another build's is the same one
    bool strings;          // Its values have texts or lists, in the packet's STRINGS
    bool fresh, whole;     // It wasn't followed before: all of it is said the next time, or this one
    uint32_t *rows, count, room; // The entities that had it, of a class that shows them
    uint32_t stamp;              // Its section's, of the same bytes as the last one's where they're the same (purr/embed_game.h)
    // What the kept packet has of it (keep_section): the stamp and count its section had, the entities it was kept for, the
    // rows that gave, the stamp that says it, and in which of those packets it was last, and where
    uint32_t from, of, kept, matches, said, packet, at;
    uint32_t next;   // The next class of its type and one, 0 for none
    uint32_t says;   // Of a part whose bytes say what shows an entity (`as_size`): the next such one and one, 0 for none
    uint32_t looked; // The asking its rows were last gone through in, and whether some entity had it no more
    bool lost;
} followed;

typedef struct state {
    bool used, active, held; // `active`: it has one of the classes now. `held`: the program has something to show it with
    bool leaving;            // In `gone`: its slot is another's after the next asking
    bool again, whole;       // Everything of it is said the next time, or this one
    bool whose;              // Its owner is another
    bool under;              // In `parented`
    uint32_t at;             // Its row, in the packet the differ was given
    uint32_t seen;           // The asking that was last known in
    uint32_t said, late;     // The asking it was first said to have come in; ...and that after which it was held, a later one
    uint32_t since, root_since; // Which giving of a slot was its own; ...and its root's, 0 for none
    uint32_t listed;            // purr_shown_first_of's: its place in the list it makes and one, 0 between them
} state;

// An entity with a class: its row, the last of those it has, and that one's value
typedef struct look {
    uint32_t row, class_index;
    const uint8_t *value;
} look;

struct purr_shown {
    purr_view_diff *diff;
    purr_view_index index; // Of the packet the differ has
    uint64_t hash;         // The build what's followed is of
    followed *classes;
    uint32_t class_count, flags;
    bool follows;                    // It was told what to follow, which may be no class at all
    uint32_t *of_type, of_types;     // By type, the first class of it and one, 0 for none
    uint32_t says;                   // The first part that says what shows an entity, and one, 0 for none
    uint32_t place, owner, owner_at; // The types Transform and Owner, and its player's place
    followed places, owners;         // ...as sections, where no class of the program's is those

    // By slot. Lists of slots have the same room
    purr_shown_entity *table;
    state *states;
    uint32_t *parents, *roots;
    uint8_t (*as)[PURR_SHOWN_AS];
    uint32_t *unused, *came, *gone, *moved, *owned, *whole, *parented, *value_slots;
    const uint8_t **values, **before;
    uint32_t given; // Slots, ever
    uint32_t slots, room, unused_count, came_count, gone_count, moved_count, owned_count, whole_count, parented_count;
    uint32_t *found; // A table of slots by which entity each has, `buckets` of them, each one and one
    uint32_t buckets, found_count;

    // By row, of the packet the differ has
    uint32_t *slot_of, *slot_was, *marked, *settled;
    uint32_t *look_of, *newly; // `look_of`: a place in `looks` and one, 0 for none. `newly`: those of which a slot is to be given
    look *looks;
    uint32_t rows, rows_room, turn;

    const purr_view_packet **more; // purr_shown_add's
    uint32_t more_count, more_room;

    // The entities that are shown and what those are under, in a packet of their own (keep_shown), where they are few
    purr_packet kept;
    uint64_t *keep;      // A bit for each row of the program's packet
    uint32_t *kept_rows; // The rows whose bits are set, in order
    uint32_t keep_words, kept_room, kept_count;
    uint32_t kept_packets, kept_entities, entities_from, entities_said, said;
    bool keeps, renumbered; // The differ's last packet is `kept`; ...and `kept_rows` may be others than for the one before

    bool afresh, all;        // Everything is said the next time, or this one
    bool again, waiting;     // Some slot is `again`; some came and isn't held
    bool nested;             // Some entity has a parent
    bool linking;            // Something was held a while after it came: what is under it can be put there now
    bool stirred, stirred_before; // Something came or went this time, or the last
    bool refollowed;         // Other classes are followed than those the entities were last looked at by
};

static bool fit(void *list, uint32_t *room, const uint32_t need, const size_t each)
{
    if (need <= *room) return true;
    const uint32_t grown = need + need / 2 + 64;
    void *had, *now;
    memcpy(&had, list, sizeof had);
    now = realloc(had, grown * each);
    if (!now) return false;
    memcpy(list, &now, sizeof now);
    *room = grown;
    return true;
}

// Each list of a length to the same room, which is theirs only once all have it
static bool fit_slots(purr_shown *s, const uint32_t need)
{
    if (need <= s->room) return true;
    uint32_t **const lists[] = {&s->parents, &s->roots, &s->unused, &s->came, &s->gone, &s->moved, &s->owned, &s->whole, &s->parented, &s->value_slots};
    uint32_t room = s->room;
    for (size_t i = 0; i < sizeof lists / sizeof *lists; i++) {
        room = s->room;
        if (!fit(lists[i], &room, need, sizeof **lists)) return false;
    }
    room = s->room;
    if (!fit(&s->table, &room, need, sizeof *s->table)) return false;
    room = s->room;
    if (!fit(&s->states, &room, need, sizeof *s->states)) return false;
    room = s->room;
    if (!fit(&s->as, &room, need, sizeof *s->as)) return false;
    room = s->room;
    if (!fit(&s->values, &room, need, sizeof *s->values)) return false;
    room = s->room;
    if (!fit(&s->before, &room, need, sizeof *s->before)) return false;
    s->room = room;
    return true;
}

static bool fit_rows(purr_shown *s, const uint32_t need)
{
    if (need <= s->rows_room) return true;
    const uint32_t had = s->rows_room;
    uint32_t **const lists[] = {&s->slot_of, &s->slot_was, &s->newly, &s->marked, &s->settled, &s->look_of};
    uint32_t room = had;
    for (size_t i = 0; i < sizeof lists / sizeof *lists; i++) {
        room = had;
        if (!fit(lists[i], &room, need, sizeof **lists)) return false;
    }
    room = had;
    if (!fit(&s->looks, &room, need, sizeof *s->looks)) return false;
    for (size_t i = 3; i < sizeof lists / sizeof *lists; i++) memset(*lists[i] + had, 0, (room - had) * sizeof **lists);
    s->rows_room = room;
    return true;
}

// ---------------------------------------------------------------------------
// The slot an entity has

static uint32_t bucket(const purr_shown *s, const uint64_t birth, const uint64_t lineage)
{
    const uint64_t h = (birth ^ lineage * UINT64_C(0xC2B2AE3D27D4EB4F)) * UINT64_C(0x9E3779B97F4A7C15);
    return (uint32_t)(h >> 32) & (s->buckets - 1);
}

// Where an entity's slot is in `found`, or the empty place where it goes
static uint32_t find(const purr_shown *s, const uint64_t birth, const uint64_t lineage, const bool local)
{
    uint32_t at = bucket(s, birth, lineage);
    for (; s->found[at]; at = (at + 1) & (s->buckets - 1)) {
        const purr_shown_entity *is = &s->table[s->found[at] - 1];
        if (is->birth == birth && is->lineage == lineage && (is->local != 0) == local) break;
    }
    return at;
}

static bool fit_found(purr_shown *s, const uint32_t more)
{
    uint32_t buckets = s->buckets ? s->buckets : 64;
    while (buckets / 2 < s->found_count + more) {
        if (buckets > UINT32_MAX / 4) return false;
        buckets *= 2;
    }
    if (buckets == s->buckets) return true;
    uint32_t *const had = s->found, count = s->buckets;
    uint32_t *found = calloc(buckets, sizeof *found);
    if (!found) return false;
    s->found = found;
    s->buckets = buckets;
    for (uint32_t i = 0; i < count; i++) {
        if (!had[i]) continue;
        const purr_shown_entity *is = &s->table[had[i] - 1];
        s->found[find(s, is->birth, is->lineage, is->local != 0)] = had[i];
    }
    free(had);
    return true;
}

// Its slot is this one from here on, whichever it was
static void put_found(purr_shown *s, const uint32_t slot)
{
    const purr_shown_entity *is = &s->table[slot];
    uint32_t *at = &s->found[find(s, is->birth, is->lineage, is->local != 0)];
    s->found_count += !*at;
    *at = slot + 1;
}

// A slot that is nobody's any more, unless the entity it was of has another by now
static void drop_found(purr_shown *s, const uint32_t slot)
{
    const purr_shown_entity *is = &s->table[slot];
    uint32_t hole = s->buckets ? find(s, is->birth, is->lineage, is->local != 0) : 0;
    if (!s->buckets || s->found[hole] != slot + 1) return;
    s->found[hole] = 0;
    s->found_count--;
    for (uint32_t at = (hole + 1) & (s->buckets - 1); s->found[at]; at = (at + 1) & (s->buckets - 1)) {
        const purr_shown_entity *of = &s->table[s->found[at] - 1];
        const uint32_t home = bucket(s, of->birth, of->lineage);
        if (((at - home) & (s->buckets - 1)) < ((at - hole) & (s->buckets - 1))) continue; // It's found from its own place on
        s->found[hole] = s->found[at];
        s->found[at] = 0;
        hole = at;
    }
}

uint32_t purr_shown_slot(const purr_shown *s, const uint64_t birth, const uint64_t lineage)
{
    if (!s || !s->buckets) return NONE;
    uint32_t slot = s->found[find(s, birth, lineage, false)];
    if (!slot && (s->flags & PURR_SHOWN_LOCAL)) slot = s->found[find(s, birth, lineage, true)];
    return slot ? slot - 1 : NONE;
}

static void free_slot(purr_shown *s, const uint32_t slot)
{
    drop_found(s, slot);
    s->states[slot] = (state){0};
    s->unused[s->unused_count++] = slot;
}

// What it showed goes, where the program has something that shows it
static void leave(purr_shown *s, const uint32_t slot)
{
    s->states[slot].active = false;
    if (!s->states[slot].held) {
        free_slot(s, slot);
        return;
    }
    s->table[slot].row = NONE;
    s->states[slot].leaving = true;
    s->gone[s->gone_count++] = slot;
}

// ---------------------------------------------------------------------------

purr_shown *purr_shown_new(void)
{
    purr_shown *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->diff = purr_view_diff_create(NULL);
    s->place = s->owner = NONE;
    if (s->diff) return s;
    free(s);
    return NULL;
}

static void forget_classes(followed *classes, const uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        free(classes[i].rows);
        free(classes[i].name);
    }
    free(classes);
}

void purr_shown_free(purr_shown *s)
{
    if (!s) return;
    forget_classes(s->classes, s->class_count);
    purr_view_diff_free(s->diff);
    purr_view_index_free(&s->index);
    purr_packet_free(&s->kept);
    void *const lists[] = {s->table, s->states, s->parents, s->roots, s->as, s->unused, s->came, s->gone, s->moved, s->owned, s->whole,
                           s->parented, s->value_slots, s->values, s->before, s->found, s->slot_of, s->slot_was, s->marked, s->settled, s->look_of,
                           s->newly, s->looks, s->more, s->keep, s->kept_rows, s->of_type};
    for (size_t i = 0; i < sizeof lists / sizeof *lists; i++) free(lists[i]);
    free(s);
}

bool purr_shown_open(const purr_shown *s, purr_view_packet *packet, const uint8_t *bytes, const uint32_t size, char *error,
                     const size_t error_size)
{
    return purr_view_diff_open(s ? s->diff : NULL, packet, bytes, size, error, error_size);
}

static followed follow_type(const purr_view_schema *schema, const purr_shown_class *is)
{
    const purr_view_type *type = purr_view_schema_type(schema, is->type);
    const purr_view_type *of = type && type->owner_type >= 0 ? purr_view_schema_type(schema, (uint32_t)type->owner_type) : type;
    const bool alone = of && of->kind == PURR_VIEW_TYPE_SINGLETON, own = type && type->kind == PURR_VIEW_TYPE_LOCAL;
    followed f = {.is = *is, .strings = type && type->has_strings, .matches = NONE};
    f.kind = alone ? (own ? PURR_PACKET_SINGLETON_LOCAL : PURR_PACKET_SINGLETON) : own ? PURR_PACKET_COMPONENT_LOCAL : PURR_PACKET_COMPONENT;
    if (f.is.as_size > PURR_SHOWN_AS) f.is.as_size = PURR_SHOWN_AS;
    if (!type || f.is.as_at > type->size || f.is.as_size > type->size - f.is.as_at) f.is.as_size = 0;
    if (!type || f.is.absent_at > type->size || sizeof(int32_t) > type->size - f.is.absent_at) f.is.absent = false;
    if (!type || f.is.root_at > type->size || sizeof(purr_entity) > type->size - f.is.root_at) f.is.rooted = false;
    return f;
}

bool purr_shown_follow(purr_shown *s, const purr_view_schema *schema, const purr_shown_class *classes, const uint32_t count,
                       const uint32_t flags)
{
    const bool anew = (flags & PURR_SHOWN_ANEW) != 0 || !s->follows, other = s->hash != schema->hash;
    followed *now = calloc(count ? count : 1, sizeof *now);
    uint32_t *of_type = calloc(schema->type_count ? schema->type_count : 1, sizeof *of_type);
    bool fits = now && of_type && purr_view_index_learn(&s->index, schema->type_count);
    for (uint32_t i = 0; fits && i < count; i++) {
        const purr_view_type *type = purr_view_schema_type(schema, classes[i].type);
        const size_t length = type ? strlen(type->name) + 1 : 1;
        now[i] = follow_type(schema, &classes[i]);
        now[i].name = malloc(length);
        if (now[i].name) memcpy(now[i].name, type ? type->name : "", length);
        fits = now[i].name != NULL;
        now[i].fresh = true;
        for (uint32_t k = 0; fits && !other && now[i].fresh && k < s->class_count; k++) now[i].fresh = strcmp(now[i].name, s->classes[k].name) != 0;
    }
    for (uint32_t i = count; fits && i-- > 0;) {
        if (classes[i].type >= schema->type_count) continue;
        now[i].next = of_type[classes[i].type];
        of_type[classes[i].type] = i + 1;
    }
    s->says = 0;
    for (uint32_t i = count; fits && i-- > 0;) {
        if (!now[i].is.part || !now[i].is.as_size) continue;
        now[i].says = s->says;
        s->says = i + 1;
    }
    // What is shown by a class is by the one of its name, wherever it's in the list now
    for (uint32_t slot = 0; fits && !anew && slot < s->slots; slot++) {
        const uint32_t was = s->table[slot].class_index;
        uint32_t is = 0;
        while (was < s->class_count && is < count && (now[is].is.part || strcmp(now[is].name, s->classes[was].name) != 0)) is++;
        s->table[slot].class_index = was < s->class_count && is < count ? is : NONE;
    }
    forget_classes(s->classes, s->class_count);
    s->classes = now;
    s->class_count = fits ? count : 0;
    s->follows = fits;
    free(s->of_type);
    s->of_type = of_type;
    s->of_types = fits ? schema->type_count : 0;
    s->entities_from = 0; // The kept packet was made for others
    s->flags = flags;
    s->hash = schema->hash;
    s->refollowed = true;
    s->afresh = s->afresh || anew || other || (flags & PURR_SHOWN_WHOLE);
    const purr_view_type *place = purr_view_schema_find_type_kind(schema, "Transform", PURR_VIEW_TYPE_COMPONENT);
    const purr_view_type *owner = purr_view_schema_find_type_kind(schema, "Owner", PURR_VIEW_TYPE_COMPONENT);
    const purr_view_field *player = owner ? purr_view_type_find_field(owner, "player", NULL) : NULL;
    s->place = place ? place->id : NONE;
    s->owner = player && player->size == sizeof(int32_t) && player->offset <= owner->size - sizeof(int32_t) ? owner->id : NONE;
    s->owner_at = player ? player->offset : 0;
    s->places = follow_type(schema, &(purr_shown_class){.type = s->place, .part = true});
    s->owners = follow_type(schema, &(purr_shown_class){.type = s->owner, .part = true});
    if (fits && !anew) return true;
    purr_view_diff_reset(s->diff);
    s->stirred = s->waiting = s->linking = false;
    s->slots = s->rows = s->unused_count = s->came_count = s->gone_count = s->moved_count = s->owned_count = s->whole_count = 0;
    s->parented_count = s->found_count = 0;
    if (s->found) memset(s->found, 0, s->buckets * sizeof *s->found);
    return fits;
}

void purr_shown_add(purr_shown *s, const purr_view_packet *packet)
{
    if (s && packet && fit(&s->more, &s->more_room, s->more_count + 1, sizeof *s->more)) s->more[s->more_count++] = packet;
}

// ---------------------------------------------------------------------------
// The entities that are shown, where they're less than a quarter of the match's, in a packet of their own with the types
// followed alone: comparing the rest with what they were would be most of the work. It is written over the last one, whose
// parts it leaves where nothing they were copied from has changed.

static followed *followed_as(const purr_shown *s, const uint32_t type)
{
    return type < s->of_types && s->of_type[type] ? &s->classes[s->of_type[type] - 1] : NULL;
}

// A stamp for bytes of the kept packet that none before had. They start far from the program's own, `from` one of them:
// both go to the one differ.
static uint32_t next_said(purr_shown *s, const uint32_t from)
{
    if (!s->said) s->said = from ^ 0x80000000u;
    if (!++s->said) s->said = 1u;
    return s->said;
}

static bool has_bit(const uint64_t *bits, const uint32_t row)
{
    return (bits[row / 64] >> row % 64 & 1) != 0;
}

static uint32_t stamp_of(const purr_view_packet *packet)
{
    uint32_t stamp;
    memcpy(&stamp, packet->bytes + PURR_PACKET_HEADER - sizeof stamp, sizeof stamp); // The header's last
    return stamp;
}

static uint32_t parent_of(const uint8_t *entities, const uint32_t row)
{
    uint32_t parent;
    memcpy(&parent, entities + (size_t)row * PURR_PACKET_ENTITY + 24, sizeof parent);
    return parent;
}

// The place of a row among the kept ones, NONE for one that isn't
static uint32_t place_in(const purr_shown *s, const uint32_t row)
{
    if (row == NONE || !has_bit(s->keep, row)) return NONE;
    uint32_t low = 0, high = s->kept_count;
    while (high - low > 1) {
        const uint32_t half = low + (high - low) / 2;
        if (s->kept_rows[half] <= row) low = half;
        else high = half;
    }
    return low;
}

// Which entities are kept, into `kept_rows`: `same` where they're the last ones, whose rows, parents and classes have the
// stamps they had, and nothing is read then
static bool keep_rows(purr_shown *s, const purr_view_packet *packet, bool *same)
{
    const uint32_t stamp = stamp_of(packet), words = packet->entity_count / 64 + 1;
    *same = stamp && stamp == s->entities_from;
    for (uint32_t i = 0; i < s->class_count && *same; i++) {
        const followed *f = &s->classes[i];
        const purr_view_section *section = f->is.part ? NULL : purr_view_index_section(&s->index, f->is.type);
        *same = f->is.part || (f->of == (section ? section->count : 0) && (!section || (section->stamp && section->stamp == f->from)));
    }
    if (*same) return true;
    s->entities_from = 0;
    if (!fit(&s->keep, &s->keep_words, words, sizeof *s->keep)) return false;
    memset(s->keep, 0, words * sizeof *s->keep);
    const uint8_t *entities = packet->bytes + PURR_PACKET_HEADER;
    uint32_t count = 0;
    for (uint32_t i = 0; i < s->class_count; i++) {
        followed *f = &s->classes[i];
        const purr_view_section *section = f->is.part ? NULL : purr_view_index_section(&s->index, f->is.type);
        for (uint32_t k = 0; section && k < section->count; k++) // ...and what it's under, up to the first that's kept
            for (uint32_t row = purr_view_row_at(section->rows, k); row != NONE && !has_bit(s->keep, row); row = parent_of(entities, row)) {
                s->keep[row / 64] |= UINT64_C(1) << row % 64;
                count++;
            }
    }
    if (!fit(&s->kept_rows, &s->kept_room, count, sizeof *s->kept_rows)) return false;
    s->kept_count = 0;
    for (uint32_t i = 0; s->kept_count < count; i++)
        for (uint64_t bits = s->keep[i]; bits; bits &= bits - 1) s->kept_rows[s->kept_count++] = i * 64 + (uint32_t)__builtin_ctzll(bits);
    s->entities_from = stamp;
    s->entities_said = stamp ? next_said(s, stamp) : 0;
    return true;
}

#ifdef PURR_PACKET_CHECKS
// Whatever the kept packet left of the last one is what copying it again gives, in the builds that check (the sanitizer
// builds, CMakeLists.txt of each library that has this)
static void wrongly_kept(const char *what)
{
    fprintf(stderr, "Purr: the packet of what is shown kept %s of the last one where they're others (keep_section)\n", what);
    abort();
}
#endif

static bool ascending(const purr_view_section *section)
{
    uint32_t wrong = 0, last = purr_view_row_at(section->rows, 0);
    for (uint32_t i = 1; i < section->count; i++) {
        const uint32_t row = purr_view_row_at(section->rows, i);
        wrong |= (uint32_t)(last >= row);
        last = row;
    }
    return !wrong;
}

// The kept entities' rows of a section, to `rows` and `values`: how many. With neither, that alone
static uint32_t copy_rows(const purr_shown *s, const purr_view_section *section, uint32_t *rows, uint8_t *values)
{
    uint32_t count = 0;
    const size_t stride = section->stride;
    if (section->count > 64 && s->kept_count < section->count / 32 && ascending(section)) { // A few of many: each looked for
        uint32_t from = 0;
        for (uint32_t i = 0; i < s->kept_count && from < section->count; i++) {
            uint32_t low = from, high = section->count;
            while (low < high) {
                const uint32_t half = low + (high - low) / 2;
                if (purr_view_row_at(section->rows, half) < s->kept_rows[i]) low = half + 1;
                else high = half;
            }
            from = low;
            if (from == section->count || purr_view_row_at(section->rows, from) != s->kept_rows[i]) continue;
            if (rows) {
                rows[count] = i;
                memcpy(values + count * stride, section->values + from * stride, stride);
            }
            count++;
        }
        return count;
    }
    uint32_t next = 0; // As most sections are in their entities' order, so is the place looked at first
    for (uint32_t k = 0; k < section->count; k++) {
        const uint32_t row = purr_view_row_at(section->rows, k);
        if (!has_bit(s->keep, row)) continue;
        if (rows) {
            while (next < s->kept_count && s->kept_rows[next] < row) next++;
            if (next == s->kept_count || s->kept_rows[next] != row) next = place_in(s, row);
            rows[count] = next;
            memcpy(values + count * stride, section->values + k * stride, stride);
        }
        count++;
    }
    return count;
}

static void keep_section(purr_shown *s, followed *f, const purr_view_section *section, bool *strings)
{
    if (!section || !section->count) {
        f->from = f->of = 0;
        f->matches = NONE;
        return;
    }
    if (f->kind == PURR_PACKET_SINGLETON || f->kind == PURR_PACKET_SINGLETON_LOCAL) {
        memcpy(purr_packet_section(&s->kept, f->kind, f->is.type, 1, section->stride, NULL), section->values, section->stride);
        *strings = *strings || f->strings;
        return;
    }
    // The section it was copied from is the same, and so are the entities it is copied for: what was copied still lies in
    // the packet, unless another section has moved it
    const uint32_t at = (s->kept.size + 7u) & ~7u;
    const bool same = section->stamp && section->stamp == f->from && f->kept == s->kept_entities && f->matches != NONE;
    const bool lies = same && f->packet == s->kept_packets - 1 && f->at == at;
    const uint32_t count = same ? f->matches : copy_rows(s, section, NULL, NULL);
#ifdef PURR_PACKET_CHECKS
    if (same && count != copy_rows(s, section, NULL, NULL)) wrongly_kept("rows");
#endif
    if (!same) f->said = section->stamp ? next_said(s, section->stamp) : 0;
    f->from = section->stamp;
    f->of = section->count;
    f->kept = s->kept_entities;
    f->matches = count;
    f->packet = s->kept_packets;
    f->at = at;
    if (!count) return;
    uint32_t *rows;
    uint8_t *values = purr_packet_section(&s->kept, f->kind, f->is.type, count, section->stride, &rows);
    memcpy(s->kept.bytes + at + 20, &f->said, sizeof f->said);
#ifdef PURR_PACKET_CHECKS
    uint32_t *check_rows = lies ? malloc(count * sizeof *check_rows) : NULL;
    uint8_t *check = lies ? malloc((size_t)count * section->stride + 1) : NULL;
    if (check_rows && check) {
        copy_rows(s, section, check_rows, check);
        if (memcmp(check_rows, rows, count * sizeof *rows) != 0 || memcmp(check, values, (size_t)count * section->stride) != 0) wrongly_kept(f->name ? f->name : "places");
    }
    free(check_rows);
    free(check);
#endif
    if (!lies) copy_rows(s, section, rows, values);
    *strings = *strings || f->strings;
}

// A singleton's section, which the index has none of
static const purr_view_section *section_in(const purr_shown *s, const purr_view_packet *packet, const followed *f, purr_view_section *room)
{
    if (f->is.type == NONE) return NULL;
    if (f->kind != PURR_PACKET_SINGLETON && f->kind != PURR_PACKET_SINGLETON_LOCAL) return purr_view_index_section(&s->index, f->is.type);
    return purr_view_packet_find_section(packet, f->kind, f->is.type, room) ? room : NULL;
}

// `packet`, or that of what is shown. NULL without memory
static const purr_view_packet *keep_shown(purr_shown *s, const purr_view_packet *packet, purr_view_packet *into)
{
    uint64_t most = 0;
    s->keeps = false;
    purr_view_index_open(&s->index, packet);
    for (uint32_t i = 0; i < s->class_count; i++) {
        const purr_view_section *section = s->classes[i].is.part ? NULL : purr_view_index_section(&s->index, s->classes[i].is.type);
        most += section ? section->count : 0;
    }
    if (s->more_count || packet->entity_count <= most * 4 || packet->size > UINT32_MAX / 2) return packet;
    bool same, strings = false;
    if (!keep_rows(s, packet, &same)) return packet;
    s->renumbered = !same;
    if (!same && !++s->kept_entities) s->kept_entities = 1;
    s->kept_packets++;
    purr_packet *kept = &s->kept;
    purr_packet_begin(kept);
    uint8_t *entities = purr_packet_entity_rows(kept, s->kept_count);
    const uint8_t *from = packet->bytes + PURR_PACKET_HEADER;
    for (uint32_t i = 0; !same && i < s->kept_count; i++) {
        uint8_t *to = entities + (size_t)i * PURR_PACKET_ENTITY;
        memcpy(to, from + (size_t)s->kept_rows[i] * PURR_PACKET_ENTITY, PURR_PACKET_ENTITY);
        const uint32_t parent = place_in(s, parent_of(entities, i));
        memcpy(to + 24, &parent, sizeof parent);
    }
#ifdef PURR_PACKET_CHECKS
    for (uint32_t i = 0; same && i < s->kept_count; i++) // ...but for its parent, by its place in either packet
        if (memcmp(entities + (size_t)i * PURR_PACKET_ENTITY, from + (size_t)s->kept_rows[i] * PURR_PACKET_ENTITY, 24) != 0) wrongly_kept("entities");
#endif
    purr_view_section room;
    for (uint32_t i = 0; i < s->class_count; i++) {
        followed *f = &s->classes[i];
        bool before = false;
        for (uint32_t k = 0; k < i; k++) before = before || s->classes[k].is.type == f->is.type; // One said twice is kept once
        if (!before) keep_section(s, f, section_in(s, packet, f, &room), &strings);
    }
    if (!followed_as(s, s->place) && (s->flags & PURR_SHOWN_PLACES)) keep_section(s, &s->places, section_in(s, packet, &s->places, &room), &strings);
    if (!followed_as(s, s->owner)) keep_section(s, &s->owners, section_in(s, packet, &s->owners, &room), &strings);
    // Handles keep their places among the packet's texts and lists: all of those, where some value has any
    if (strings && packet->has_strings) {
        const uint32_t size = PURR_PACKET_SECTION + packet->strings_bytes;
        memcpy(purr_packet_grow(kept, size, true), packet->bytes + packet->strings_body - PURR_PACKET_SECTION, size);
        kept->sections++;
    }
    purr_packet_end(kept, packet->game_hash, packet->in_match, packet->tick, packet->verified_tick, packet->alpha, s->kept_count);
    memcpy(kept->bytes + PURR_PACKET_HEADER - sizeof s->entities_said, &s->entities_said, sizeof s->entities_said);
    s->keeps = purr_view_diff_open(s->diff, into, kept->bytes, kept->size, NULL, 0);
    return s->keeps ? into : packet;
}

// ---------------------------------------------------------------------------

static void mark(purr_shown *s, const uint32_t row)
{
    s->marked[row] = s->turn;
}

static int32_t owner_of(const purr_shown *s, const uint32_t row)
{
    const uint32_t at = purr_view_index_place(&s->index, s->owner, row);
    if (at == NONE) return 0;
    const purr_view_section *section = purr_view_index_section(&s->index, s->owner);
    int32_t player;
    memcpy(&player, section->values + (size_t)at * section->stride + s->owner_at, sizeof player);
    return player;
}

// What the packet's row of an entity says of it
static void stands(purr_shown *s, const uint32_t slot, const purr_view_entity *e)
{
    const uint8_t mine = (e->flags & PURR_VIEW_ENTITY_OWNED_BY_ME) != 0;
    s->states[slot].seen = s->turn;
    s->states[slot].at = e->row;
    s->table[slot].row = s->keeps ? s->kept_rows[e->row] : e->row;
    if (s->table[slot].mine != mine) s->states[slot].whose = true;
    s->table[slot].mine = mine;
}

// Its row, of an entity no row of the last packet was: one that came, or that another build has
static uint32_t find_row(purr_shown *s, const purr_view_packet *packet, const purr_shown_entity *of)
{
    uint32_t count = 0;
    const uint32_t *rows = purr_view_diff_spawned(s->diff, &count);
    if (count > 64) return purr_view_diff_find_entity(s->diff, of->birth, of->lineage, of->local != 0);
    for (uint32_t i = 0; i < count; i++) {
        purr_view_entity e;
        purr_view_packet_entity(packet, rows[i], &e);
        if (e.birth == of->birth && e.lineage == of->lineage && ((e.flags & PURR_VIEW_ENTITY_LOCAL) != 0) == (of->local != 0)) return rows[i];
    }
    return NONE;
}

// Each slot to its entity's row in this packet, and what entities have none any more
static void carry(purr_shown *s, const purr_view_packet *packet)
{
    uint32_t *was = s->slot_of;
    s->slot_of = s->slot_was;
    s->slot_was = was;
    s->nested = false;
    for (uint32_t row = 0; row < packet->entity_count; row++) {
        purr_view_entity e;
        purr_view_packet_entity(packet, row, &e);
        const uint32_t before = purr_view_diff_prev_row(s->diff, row);
        const uint32_t slot = before < s->rows ? s->slot_was[before] : NONE;
        s->slot_of[row] = slot;
        s->nested = s->nested || e.parent != NONE;
        bool under = false;
        if (before != NONE) purr_view_diff_entity_changed(s->diff, row, &under, NULL);
        if (under) mark(s, row);
        if (slot != NONE) stands(s, slot, &e);
    }
    for (uint32_t slot = 0; slot < s->slots; slot++) {
        if (!s->states[slot].used || s->states[slot].leaving || s->states[slot].seen == s->turn) continue;
        const uint32_t row = find_row(s, packet, &s->table[slot]);
        if (row == NONE) {
            leave(s, slot);
            continue;
        }
        purr_view_entity e;
        purr_view_packet_entity(packet, row, &e);
        s->slot_of[row] = slot;
        stands(s, slot, &e);
        s->table[slot].owner = owner_of(s, row);
        s->states[slot].again = s->again = true;
    }
}

static int by_row(const void *left, const void *right)
{
    const uint32_t a = ((const look *)left)->row, b = ((const look *)right)->row;
    return (a > b) - (a < b);
}

// The slot of the entity that one is shown with, by its class's value. NONE for one that isn't shown
static uint32_t root_of(const purr_shown *s, const uint8_t *value, const purr_shown_class *is)
{
    purr_entity root;
    memcpy(&root, value + is->root_at, sizeof root);
    if (!s->buckets) return NONE;
    const uint32_t slot = s->found[find(s, root.birth, root.lineage, false)];
    return slot && s->states[slot - 1].active && !s->classes[s->table[slot - 1].class_index].is.rooted ? slot - 1 : NONE;
}

// What it is shown with is what it was shown with: one that has gone, or come since, isn't
static bool rooted_still(const purr_shown *s, const uint32_t slot, const uint8_t *value, const purr_shown_class *is)
{
    const uint32_t root = s->roots[slot];
    if (root == NONE) return root_of(s, value, is) == NONE;
    purr_entity of;
    memcpy(&of, value + is->root_at, sizeof of);
    return s->states[root].active && s->states[root].since == s->states[slot].root_since && s->table[root].birth == of.birth && s->table[root].lineage == of.lineage;
}

// What an entity is shown as: its class's bytes, then for each part that says it which one that is, and its bytes
static void shown_as(const purr_shown *s, const look *at, uint8_t as[PURR_SHOWN_AS])
{
    const purr_shown_class *is = &s->classes[at->class_index].is;
    uint32_t size = is->as_size;
    memset(as, 0, PURR_SHOWN_AS);
    memcpy(as, at->value + is->as_at, size);
    uint8_t which = 1;
    for (uint32_t i = s->says; i; i = s->classes[i - 1].says, which++) {
        const purr_shown_class *part = &s->classes[i - 1].is;
        const uint32_t place = purr_view_index_place(&s->index, part->type, at->row);
        if (place == NONE || size + 1u + part->as_size > PURR_SHOWN_AS) continue;
        const purr_view_section *section = purr_view_index_section(&s->index, part->type);
        as[size++] = which;
        memcpy(as + size, section->values + (size_t)place * section->stride + part->as_at, part->as_size);
        size += part->as_size;
    }
}

static bool as_it_was(const purr_shown *s, const uint32_t slot, const look *at)
{
    const purr_shown_class *is = &s->classes[at->class_index].is;
    if (!s->says) return memcmp(s->as[slot], at->value + is->as_at, is->as_size) == 0;
    uint8_t as[PURR_SHOWN_AS];
    shown_as(s, at, as);
    return memcmp(s->as[slot], as, sizeof as) == 0;
}

// Slots for the `count` entities that are shown otherwise than they were
static bool give_slots(purr_shown *s, const purr_view_packet *packet, const uint32_t count)
{
    const uint32_t fresh = count > s->unused_count ? count - s->unused_count : 0;
    if (!fit_slots(s, s->slots + fresh) || !fit_found(s, count)) return false;
    for (uint32_t i = 0; i < count; i++) {
        const look at = s->looks[s->newly[i]];
        const purr_shown_class *is = &s->classes[at.class_index].is;
        purr_view_entity e;
        purr_view_packet_entity(packet, at.row, &e);
        const bool local = (e.flags & PURR_VIEW_ENTITY_LOCAL) != 0;
        if (local && !(s->flags & PURR_SHOWN_LOCAL)) continue;
        const uint32_t slot = s->unused_count ? s->unused[--s->unused_count] : s->slots++;
        if (!++s->given) s->given = 1;
        s->slot_of[at.row] = slot;
        s->table[slot] = (purr_shown_entity){.birth = e.birth, .lineage = e.lineage, .class_index = at.class_index, .owner = owner_of(s, at.row), .local = local};
        s->states[slot] = (state){.used = true, .active = true, .since = s->given};
        s->parents[slot] = NONE;
        s->roots[slot] = is->rooted ? root_of(s, at.value, is) : NONE;
        if (s->roots[slot] != NONE) s->states[slot].root_since = s->states[s->roots[slot]].since;
        shown_as(s, &at, s->as[slot]);
        stands(s, slot, &e);
        s->states[slot].whose = false; // Said as it comes
        put_found(s, slot);
        s->waiting = true;
    }
    return true;
}

// Which entities have a class now, and by the last each has whether it's still shown as what it was: a slot for each that
// had none or was something else. Those shown with another come after all others, whose slots are known by then
static bool classify(purr_shown *s, const purr_view_packet *packet)
{
    uint32_t count = 0;
    bool ordered = true;
    for (uint32_t i = 0; i < s->class_count; i++) {
        const purr_shown_class *is = &s->classes[i].is;
        const purr_view_section *section = is->part ? NULL : purr_view_index_section(&s->index, is->type);
        for (uint32_t k = 0; section && k < section->count; k++) {
            const uint32_t row = purr_view_row_at(section->rows, k);
            const uint8_t *value = section->values + (size_t)k * section->stride;
            if (is->absent) {
                int32_t which;
                memcpy(&which, value + is->absent_at, sizeof which);
                if (which == -1) continue;
            }
            if (!s->look_of[row]) {
                ordered = ordered && (!count || row > s->looks[count - 1].row);
                s->look_of[row] = ++count;
            }
            s->looks[s->look_of[row] - 1] = (look){row, i, value};
        }
    }
    for (uint32_t i = 0; i < count; i++) s->look_of[s->looks[i].row] = 0;
    if (!ordered) qsort(s->looks, count, sizeof *s->looks, by_row);

    for (uint32_t slot = 0; slot < s->slots; slot++) s->states[slot].active = false;
    uint32_t rooted = 0;
    for (int with = 0; with <= (rooted ? 1 : 0); with++) {
        uint32_t differ = 0;
        for (uint32_t i = 0; i < count; i++) {
            const look at = s->looks[i];
            const purr_shown_class *is = &s->classes[at.class_index].is;
            rooted += !with && is->rooted;
            if (is->rooted != (with != 0)) continue;
            const uint32_t slot = s->slot_of[at.row];
            if (slot != NONE && s->table[slot].class_index == at.class_index && as_it_was(s, slot, &at)
                && (!is->rooted || rooted_still(s, slot, at.value, is))) s->states[slot].active = true;
            else s->newly[differ++] = i;
        }
        for (uint32_t slot = 0; slot < s->slots; slot++) {
            if (!s->states[slot].used || s->states[slot].active || s->states[slot].leaving) continue;
            const uint32_t row = s->states[slot].at, was = s->table[slot].class_index;
            if (!with && rooted && was != NONE && s->classes[was].is.rooted) continue; // Not looked at yet
            if (s->slot_of[row] == slot) s->slot_of[row] = NONE;
            mark(s, row); // What is under it isn't on what it was
            leave(s, slot);
        }
        if (!give_slots(s, packet, differ)) return false;
    }
    return true;
}

// Whether other entities have a class than had it, or a value of one says another thing. What they are now is kept
static bool others(purr_shown *s, bool *fits)
{
    bool differ = false;
    for (uint32_t i = 0; i < s->class_count; i++) {
        followed *f = &s->classes[i];
        if (f->is.part && !f->is.as_size) continue;
        const purr_view_section *section = purr_view_index_section(&s->index, f->is.type);
        const uint32_t count = section ? section->count : 0, stamp = section ? section->stamp : 0;
        const bool still = count == f->count && stamp && stamp == f->stamp;
        f->stamp = stamp;
        if (still || (!count && !f->count)) continue;
        if (count == f->count && memcmp(f->rows, section->rows, count * sizeof *f->rows) == 0) {
            purr_view_row_iter each;
            purr_view_row_delta row;
            if (!f->is.as_size && !f->is.absent) continue;
            purr_view_diff_rows_begin(&each, s->diff, f->kind, f->is.type);
            differ = differ || purr_view_diff_rows_next(&each, &row);
            continue;
        }
        differ = true;
        *fits = *fits && fit(&f->rows, &f->room, count, sizeof *f->rows);
        f->count = *fits ? count : 0;
        if (f->count) memcpy(f->rows, section->rows, count * sizeof *f->rows);
    }
    return differ;
}

// Whether something changed of a component many entities have, and of which
static bool changed(purr_shown *s, const uint32_t type, void (*of)(purr_shown *s, const purr_view_row_delta *row))
{
    bool any = false;
    if (type == NONE) return false;
    purr_view_row_iter each;
    purr_view_diff_rows_begin(&each, s->diff, PURR_PACKET_COMPONENT, type);
    for (purr_view_row_delta row; purr_view_diff_rows_next(&each, &row);) {
        if (row.entity_row == NONE) continue;
        any = true;
        of(s, &row);
    }
    return any;
}

static void place_changed(purr_shown *s, const purr_view_row_delta *row)
{
    mark(s, row->entity_row);
}

static void owner_changed(purr_shown *s, const purr_view_row_delta *row)
{
    const uint32_t slot = s->slot_of[row->entity_row];
    int32_t player = 0;
    if (slot == NONE) return;
    if (row->change != PURR_VIEW_ROW_REMOVED) memcpy(&player, row->value + s->owner_at, sizeof player);
    if (s->table[slot].owner != player) s->states[slot].whose = true;
    s->table[slot].owner = player;
}

// What's under an entity that moved moved with it. Each row is settled once, however deep it is
static void mark_children(purr_shown *s, const uint8_t *entities)
{
    for (uint32_t row = 0; row < s->rows; row++) {
        uint32_t up = row, left = s->rows;
        while (up != NONE && left-- && s->marked[up] != s->turn && s->settled[up] != s->turn) up = parent_of(entities, up);
        const bool moved = up != NONE && s->marked[up] == s->turn;
        left = s->rows;
        for (uint32_t at = row; at != up && at != NONE && left--; at = parent_of(entities, at)) *(moved ? &s->marked[at] : &s->settled[at]) = s->turn;
    }
}

static void next_turn(purr_shown *s)
{
    if (++s->turn) return;
    if (s->rows_room) {
        memset(s->marked, 0, s->rows_room * sizeof *s->marked);
        memset(s->settled, 0, s->rows_room * sizeof *s->settled);
    }
    for (uint32_t slot = 0; slot < s->slots; slot++) s->states[slot].seen = s->states[slot].late = 0;
    s->turn = 1;
}

// Each slot in its entity's order: what of it is said
static void say(purr_shown *s, const uint8_t *entities, const bool linked)
{
    s->again = s->waiting = s->linking = false;
    for (uint32_t row = 0; row < s->rows; row++) {
        const uint32_t slot = s->slot_of[row];
        if (slot == NONE) continue;
        state *is = &s->states[slot];
        bool under = false;
        if (linked) {
            const uint32_t up = parent_of(entities, row), parent = up == NONE ? NONE : s->slot_of[up];
            under = parent != s->parents[slot] || (parent != NONE && s->states[parent].late == s->turn - 1 && s->turn > 1);
            s->parents[slot] = parent;
        }
        if (!is->held) {
            if (!is->said) is->said = s->turn;
            s->waiting = true;
            s->came[s->came_count++] = slot;
            is->whose = false;
            continue;
        }
        is->whole = is->again || s->all;
        is->again = false;
        if (is->whole) s->whole[s->whole_count++] = slot;
        if (is->whole || is->whose) s->owned[s->owned_count++] = slot;
        if (is->whole || under || s->marked[row] == s->turn) s->moved[s->moved_count++] = slot;
        is->under = under;
        if (under) s->parented[s->parented_count++] = slot;
        is->whose = false;
    }
}

bool purr_shown_changes_of(purr_shown *s, const purr_view_schema *schema, const purr_view_packet *packet, purr_shown_changes *out)
{
    *out = (purr_shown_changes){0};
    if (!s->follows || s->hash != schema->hash) {
        s->more_count = 0;
        return false;
    }
    for (uint32_t i = 0; i < s->gone_count; i++) free_slot(s, s->gone[i]);
    for (uint32_t i = 0; i < s->whole_count; i++) s->states[s->whole[i]].whole = false;
    for (uint32_t i = 0; i < s->parented_count; i++) s->states[s->parented[i]].under = false;
    s->came_count = s->gone_count = s->moved_count = s->owned_count = s->whole_count = s->parented_count = 0;
    next_turn(s);

    purr_view_packet of_shown;
    const purr_view_packet *given = keep_shown(s, packet, &of_shown);
    purr_view_diff_set_schema(s->diff, schema);
    bool fits = purr_view_diff_update(s->diff, given) && fit_rows(s, given->entity_count);
    const purr_view_packet *now = purr_view_diff_packet(s->diff);
    if (fits) purr_view_index_open(&s->index, now);
    for (uint32_t i = 0; fits && i < s->more_count; i++) purr_view_index_add(&s->index, s->more[i]);
    s->more_count = 0;
    for (uint32_t i = 0; i < s->class_count; i++) s->classes[i].whole = s->classes[i].fresh;
    for (uint32_t i = 0; fits && i < s->class_count; i++) s->classes[i].fresh = false;

    const bool same = fits && purr_view_diff_same_entities(s->diff) && now->entity_count == s->rows;
    if (fits && !same) {
        carry(s, now);
        s->rows = now->entity_count;
    } else if (fits && s->keeps && s->renumbered) // The same are shown, and others may have come or gone before them
        for (uint32_t slot = 0; slot < s->slots; slot++)
            if (s->states[slot].used) s->table[slot].row = s->kept_rows[s->states[slot].at];
    s->all = s->afresh;
    bool classified = false;
    if (fits && (others(s, &fits) || !same || s->refollowed)) fits = fits && (classified = true, classify(s, now));
    if (!fits) { // Out of memory: the next asking says everything
        purr_view_diff_reset(s->diff);
        s->rows = 0;
        s->afresh = true;
        for (uint32_t slot = 0; slot < s->slots; slot++) // Who came wasn't said to, nor who went
            if (s->states[slot].used && !s->states[slot].held) free_slot(s, slot);
        while (s->gone_count) {
            const uint32_t slot = s->gone[--s->gone_count];
            s->states[slot].leaving = false;
            if (fit_found(s, 1)) put_found(s, slot);
        }
        s->whole_count = s->parented_count = 0;
        return false;
    }
    s->afresh = s->refollowed = false;
    s->stirred_before = s->stirred;
    s->stirred = s->gone_count > 0;

    const uint8_t *entities = now->bytes + PURR_PACKET_HEADER;
    const bool placed = (s->flags & PURR_SHOWN_PLACES) && changed(s, s->place, place_changed), whose = changed(s, s->owner, owner_changed);
    if (s->nested && (s->flags & PURR_SHOWN_PLACES) && (placed || !same || s->stirred)) mark_children(s, entities);
    const bool linked = !same || classified || s->linking;
    if (placed || whose || linked || s->again || s->waiting) say(s, entities, linked);
    *out = (purr_shown_changes){
        .shown = s->table, .parents = s->parents, .roots = s->roots, .as = (const uint8_t (*)[PURR_SHOWN_AS])s->as,
        .came = s->came, .gone = s->gone, .moved = s->moved, .owned = s->owned, .parented = s->parented,
        .came_count = s->came_count, .gone_count = s->gone_count, .moved_count = s->moved_count, .owned_count = s->owned_count,
        .parented_count = s->parented_count,
    };
    return true;
}

bool purr_shown_waits(const purr_shown *s, const uint64_t birth, const uint64_t lineage)
{
    const uint32_t slot = s && s->waiting ? purr_shown_slot(s, birth, lineage) : NONE;
    return slot != NONE && s->states[slot].active && !s->states[slot].held;
}

void purr_shown_hold(purr_shown *s, const uint32_t slot)
{
    if (!s || slot >= s->slots || !s->states[slot].used || s->states[slot].held) return;
    s->states[slot].held = true;
    if (s->states[slot].said != s->turn) {
        s->states[slot].late = s->turn;
        s->linking = true;
    }
    if (!s->states[slot].whole) s->whole[s->whole_count++] = slot;
    s->states[slot].whole = true;
    s->stirred = true;
}

void purr_shown_let_go(purr_shown *s, const uint32_t slot)
{
    if (!s || slot >= s->slots || !s->states[slot].used || !s->states[slot].held || s->states[slot].leaving) return;
    s->states[slot].held = false; // It was `said` long ago, so it's held late, and what's under it is told so
    s->waiting = true;
    for (uint32_t under = 0; under < s->slots; under++)
        if (s->states[under].used && s->parents[under] == slot) purr_shown_again(s, under);
}

static int by_first(const void *key, const void *pair)
{
    const int32_t a = *(const int32_t *)key, b = *(const int32_t *)pair;
    return (a > b) - (a < b);
}

void purr_shown_renumber(purr_shown *s, const uint32_t type, const int32_t (*pairs)[2], const uint32_t count)
{
    for (uint32_t slot = 0; s && count && slot < s->slots; slot++) {
        const uint32_t by = s->table[slot].class_index;
        if (!s->states[slot].used || s->states[slot].leaving || by == NONE) continue;
        const purr_shown_class *is = &s->classes[by].is;
        if (is->type != type || !is->absent || is->absent_at < is->as_at || is->absent_at - is->as_at + sizeof(int32_t) > is->as_size) continue;
        uint8_t *number = s->as[slot] + (is->absent_at - is->as_at);
        int32_t was;
        memcpy(&was, number, sizeof was);
        const int32_t *pair = bsearch(&was, pairs, count, sizeof *pairs, by_first);
        if (pair) memcpy(number, &pair[1], sizeof pair[1]);
    }
}

void purr_shown_again(purr_shown *s, const uint32_t slot)
{
    if (!s || slot >= s->slots || !s->states[slot].used) return;
    s->states[slot].again = s->again = true;
}

static void value(purr_shown *s, purr_shown_values *out, const uint32_t slot, const uint8_t *bytes, const uint8_t *was)
{
    if (slot == NONE || !s->states[slot].active || !s->states[slot].held) return;
    s->value_slots[out->count] = slot;
    s->before[out->count] = was;
    s->values[out->count++] = bytes;
}

static const uint8_t *value_at(const purr_shown *s, const uint32_t type, const uint32_t slot)
{
    const uint32_t at = purr_view_index_place(&s->index, type, s->states[slot].at);
    if (at == NONE) return NULL;
    const purr_view_section *section = purr_view_index_section(&s->index, type);
    return section->values + (size_t)at * section->stride;
}

void purr_shown_values_of(purr_shown *s, const uint32_t type, purr_shown_values *out)
{
    *out = (purr_shown_values){.slots = s->value_slots, .values = s->values, .before = s->before};
    const purr_view_section *section = purr_view_index_section(&s->index, type);
    followed *of = followed_as(s, type);
    if (!of || !section) return;
    bool whole = s->all;
    for (const followed *each = of; each && !whole; each = each->next ? &s->classes[each->next - 1] : NULL)
        whole = each->whole || (each->is.refers && (s->stirred || s->stirred_before));
    out->stride = section->stride;
    if (whole) {
        for (uint32_t k = 0; k < section->count; k++) value(s, out, s->slot_of[purr_view_row_at(section->rows, k)], section->values + (size_t)k * section->stride, NULL);
        return;
    }
    purr_view_row_iter each;
    purr_view_diff_rows_begin(&each, s->diff, of->kind, type);
    of->looked = s->turn;
    of->lost = false;
    for (purr_view_row_delta row; purr_view_diff_rows_next(&each, &row);) {
        of->lost = row.change == PURR_VIEW_ROW_REMOVED; // They come last
        if (of->lost) break;
        const uint32_t slot = s->slot_of[row.entity_row];
        if (slot != NONE && !s->states[slot].whole && !(type == s->place && s->states[slot].under)) value(s, out, slot, row.value, row.prev_value);
    }
    for (uint32_t i = 0; i < s->whole_count; i++) {
        const uint8_t *at = value_at(s, type, s->whole[i]);
        if (at) value(s, out, s->whole[i], at, NULL);
    }
    for (uint32_t i = 0; type == s->place && i < s->parented_count; i++) {
        const uint8_t *at = s->states[s->parented[i]].whole ? NULL : value_at(s, type, s->parented[i]);
        if (at) value(s, out, s->parented[i], at, NULL);
    }
}

// The next slot whose entity hasn't the component any more, of those that aren't said whole. `each` is begun by `lose`
static bool lose(purr_shown *s, const followed *of, purr_view_row_iter *each)
{
    if (!of || (of->looked == s->turn && !of->lost)) return false;
    purr_view_diff_rows_begin(each, s->diff, of->kind, of->is.type);
    return true;
}

static bool lost_next(const purr_shown *s, purr_view_row_iter *each, uint32_t *slot)
{
    for (purr_view_row_delta row; purr_view_diff_rows_next(each, &row);) {
        if (row.change != PURR_VIEW_ROW_REMOVED || row.entity_row == NONE) continue;
        *slot = s->slot_of[row.entity_row];
        if (*slot != NONE && s->states[*slot].active && s->states[*slot].held && !s->states[*slot].whole) return true;
    }
    return false;
}

static bool has_one(const purr_shown *s, const uint32_t *types, const uint32_t count, const uint32_t slot)
{
    for (uint32_t i = 0; i < count; i++)
        if (value_at(s, types[i], slot)) return true;
    return false;
}

void purr_shown_first_of(purr_shown *s, const uint32_t *types, const uint32_t which, purr_shown_values *out)
{
    purr_shown_values_of(s, types[which], out);
    uint32_t count = 0;
    for (uint32_t i = 0; which && i < out->count; i++) {
        if (has_one(s, types, which, s->value_slots[i])) continue;
        s->value_slots[count] = s->value_slots[i];
        s->values[count] = s->values[i];
        s->before[count++] = s->before[i];
    }
    if (which) out->count = count;
    // One that had another of them till now has this one's whole, which may be what it was
    bool listed = false;
    for (uint32_t k = 0; k < which; k++) {
        purr_view_row_iter each;
        if (!lose(s, followed_as(s, types[k]), &each)) continue;
        for (uint32_t slot; lost_next(s, &each, &slot);) {
            const uint8_t *at = has_one(s, types, which, slot) ? NULL : value_at(s, types[which], slot);
            if (!at) continue;
            for (uint32_t i = 0; !listed && i < out->count; i++) s->states[s->value_slots[i]].listed = i + 1;
            listed = true;
            if (s->states[slot].listed) s->before[s->states[slot].listed - 1] = NULL;
            else {
                value(s, out, slot, at, NULL);
                s->states[slot].listed = out->count;
            }
        }
    }
    for (uint32_t i = 0; listed && i < out->count; i++) s->states[s->value_slots[i]].listed = 0;
    if (out->count && !out->stride) out->stride = purr_view_index_section(&s->index, types[which])->stride;
}

uint32_t purr_shown_lost(purr_shown *s, const uint32_t type, const uint32_t **slots)
{
    uint32_t count = 0;
    *slots = s->value_slots;
    const followed *of = followed_as(s, type);
    purr_view_row_iter each;
    if (!of) return 0;
    if (lose(s, of, &each))
        for (uint32_t slot; lost_next(s, &each, &slot);) s->value_slots[count++] = slot;
    for (uint32_t i = 0; i < s->whole_count; i++)
        if (s->states[s->whole[i]].active && !value_at(s, type, s->whole[i])) s->value_slots[count++] = s->whole[i];
    return count;
}

const uint8_t *purr_shown_value(const purr_shown *s, const uint32_t type, const uint32_t slot)
{
    return slot < s->slots && s->states[slot].active ? value_at(s, type, slot) : NULL;
}

bool purr_shown_whole(const purr_shown *s, const uint32_t slot)
{
    return slot < s->slots && (s->all || s->states[slot].whole);
}

const uint8_t *purr_shown_singleton(const purr_shown *s, const uint32_t type, const uint8_t **before, uint32_t *size)
{
    const followed *of = followed_as(s, type);
    const uint8_t *value = NULL;
    purr_view_section section;
    *before = NULL;
    *size = 0;
    if (!of) return NULL;
    if (s->all || of->whole) {
        if (!purr_view_diff_section(s->diff, of->kind, type, &section)) return NULL;
        return purr_view_section_singleton_value(&section, size);
    }
    if (!purr_view_diff_singleton_changed(s->diff, of->kind, type, &value, size)) return NULL;
    *before = purr_view_diff_singleton_before(s->diff, of->kind, type, *size);
    return value;
}

bool purr_shown_field_changed(const purr_shown *s, const purr_view_schema *schema, const uint32_t type, const uint32_t field,
                              const uint8_t *value, const uint8_t *before, const uint32_t stride)
{
    purr_view_diff_set_schema(s->diff, schema);
    return purr_view_diff_field_changed(s->diff, type, field, value, before, stride);
}

const purr_view_packet *purr_shown_packet(const purr_shown *s)
{
    return s ? purr_view_diff_packet(s->diff) : NULL;
}
