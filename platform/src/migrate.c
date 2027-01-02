#include "purr/migrate.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/carry.h"
#include "purr/entity.h"
#include "purr/heap.h"
#include "purr/host.h"
#include "purr/net.h"
#include "purr/store.h"
#include "purr/table.h"

// See purr/migrate.h.

// A store of objects (purr/store.h), the match's or the local state's own, as its packed bytes have it (purr_objects_pack)
typedef struct old_store {
    const purr_layout_type *type; // What an object of it has: a column for each field
    uint32_t count, collect_at;
    uint64_t *alive;         // A bit for each number less one that an object has
    uint32_t *before;        // ...and by each 64 of those, how many objects have lower ones: where its values are in a column
    const uint8_t **columns; // Each field's, its objects' side by side
    const uint8_t *lent;     // Which of the match's objects of the type the local state's places have (purr_objects_lent_pack)
    uint32_t lent_count;
} old_store;

// A place that names a collection kept as an object, in the new build and in the old one, for what it says of the numbers
// in it (purr_layout_numbered_in). NULLs: none says anything
typedef struct placed {
    const purr_layout_field *to, *from;
} placed;

typedef struct placed_rooms {
    purr_layout_field to, from;
} placed_rooms;

// ...and one of the new build's: the old one's objects of the same type under the numbers they had, then those made here
typedef struct new_store {
    const purr_layout_type *type;
    const old_store *was; // NULL: the old build kept none of this type so
    uint32_t count, room;
    uint8_t *rows; // Each object's data, whole
    uint8_t *alive;
    bool numbered; // Collections some places of which say what their numbers are, which this build has otherwise
    placed *places; // ...and by an object's number less one, the first place that said so of it
    uint32_t place_room;
    // This machine's: which of the match's its places have only in this build, as an object of the match's that's a plain
    // value now had them, and those the old build's places had too, a bit for each by its number less one (lend_now)
    struct lent_now *more;
    uint32_t more_count, more_room;
    uint8_t *lent;
    uint32_t lent_bits;
    bool told; // The key of each that the old build's places had was said (tell_key)
    uint32_t more_told; // ...and of how many of `more`
} new_store;

typedef struct lent_now {
    uint32_t id;
    uint64_t key;
} lent_now;

// An object being copied out as a plain value, and those it's in: one that holds itself can't be one
typedef struct copied {
    const struct copied *in;
    const old_store *store;
    uint32_t id;
} copied;

// What a thing the old build numbered (purr_layout.numberings) is in the new one
typedef struct thing {
    int32_t to;            // Which of the new build's numbering's, or -1: it's gone
    const int32_t *places; // Of each of its parts, its place there, or -1
    uint32_t parts;
} thing;

// One of the old build's numberings of things
typedef struct numbers {
    int32_t to;   // The new build's of its name, or -1: its numbers stay as they are
    bool changed; // Something it numbers has another number now, or none
    const thing *things;
} numbers;

typedef struct carry {
    const purr_layout *from;
    const purr_layout *to;
    numbers *numbers; // For each of `from`'s numberings, with `things` and `places` behind them all
    thing *things;
    int32_t *places;
    purr_migration *m; // What is gone goes here
    int32_t *types; // For each of `to`'s types, `from`'s of the same name, or -1
    // What its fields' lists, maps and grids hold, for a world whose build can make them again (purr_layout_binding).
    // One whose elements are the same in both builds is carried as the block it's in, which is most of them
    bool *differs;  // For each of `to`'s types, those past its count too: whether a value of it isn't the same bytes in both
    const purr_layout_binding *binding;
    const uint8_t *heap;  // The old world's heaps, packed,
    uint32_t heap_size;
    purr_carry *heaps;    // ...and open, once something in them has to be made again
    uint32_t world;       // PURR_IN_MATCH or PURR_IN_LOCAL
    uint32_t where;       // The owner's of the field at hand (purr/text.h)
    bool failed;          // The old world's heaps aren't what its fields say
    // The world's objects. A place that names one in only one of the two builds is made from the other's: a plain value
    // becomes an object of its own, and an object a copy for each place that names it. Those are copies (`copying`), as
    // another place can need the same, for an owner in another heap (`there`)
    const old_store *old_stores;
    new_store *stores;
    uint32_t old_store_count, store_count;
    // The local state's own say so in their numbers (`own`, PURR_STORE_LOCAL). Another is one of the match's, which keeps its
    // number there: where the new build has a plain value, that's made from the match as it was, if it was given
    uint32_t own;
    const old_store *match_stores;
    uint32_t match_store_count;
    const uint8_t *match_heap;
    uint32_t match_heap_size;
    const old_store *after; // ...and as the new build has it: an object that isn't there goes no further than this
    uint32_t after_count;
    uint32_t now; // What the keys of the objects made here say of when (key_now): the match's clock
    bool copying;
    uint32_t there;
    // ...or for a place that has an object in both builds, but the new one's code has none there that can be the match's
    // (lends): an object of its own for each such one of the match's, once for all the places that named it
    uint32_t **own_of;             // By the match's store and the number there, or 0
    struct own_copy *own_copies;   // Those not yet given what the match's has (carry_own_copies)
    uint32_t own_copy_count, own_copy_room;
    const copied *chain;
    uint32_t cut;    // Places of the match's or of this machine's that lost an object which holds itself (purr_migration.fields_reset)
    uint32_t copies; // Made so far
    bool too_many;   // ...past COPIES_MOST
    struct whole **wholes; // The defaults of each of `to`'s types, made once one is asked for (whole_of)
} carry;

// Objects copied out as plain values, all told: objects that hold each other in many ways are each way's own copy then
enum { COPIES_MOST = 1 << 20 };

static int32_t find_type(const purr_layout *l, const char *name)
{
    for (uint32_t i = 0; i < l->type_count; i++) {
        if (strcmp(l->types[i].name, name) == 0) return (int32_t)i;
    }
    return -1;
}

static const purr_layout_field *find_field(const purr_layout_type *t, const char *name)
{
    for (uint32_t i = 0; i < t->field_count; i++) {
        if (strcmp(t->fields[i].name, name) == 0) return &t->fields[i];
    }
    return NULL;
}

// ---------------------------------------------------------------------------
// What the numbers of assets, scenes and what is in them stand for (purr_layout.numberings)

// A thing's `keys`, or a part's line of them, from one line to the next: NULL after the last
static const char *next_line(const char *line)
{
    const char *end = strchr(line, '\n');
    return end ? end + 1 : NULL;
}

static bool same_key(const char *a, const char *b)
{
    const size_t n = strcspn(a, "\t\n");
    return n == strcspn(b, "\t\n") && memcmp(a, b, n) == 0;
}

// What a line of a thing's keys calls it, `*n` bytes: its key where it says no more
static const char *line_name(const char *line, size_t *n)
{
    const size_t key = strcspn(line, "\t\n");
    if (line[key] == '\t') line += key + 1u;
    *n = strcspn(line, "\n");
    return line;
}

static bool same_name(const char *a, const char *b)
{
    size_t n, m;
    a = line_name(a, &n);
    b = line_name(b, &m);
    return n == m && memcmp(a, b, n) == 0;
}

static uint32_t parts_of(const char *keys)
{
    uint32_t n = 0;
    while ((keys = next_line(keys))) n++;
    return n;
}

static int32_t numbering_named(const purr_layout *l, const char *name)
{
    for (uint32_t i = 0; i < purr_layout_numberings(l); i++) {
        if (l->numberings[i].of < 0 && strcmp(l->numberings[i].name, name) == 0) return (int32_t)i;
    }
    return -1;
}

// Which of a numbering's things has the number, or -1
static int32_t thing_numbered(const purr_layout_numbering *n, const int32_t number)
{
    uint32_t low = 0, high = n->count;
    while (low < high) {
        const uint32_t mid = low + (high - low) / 2u;
        if (n->items[mid].number < number) low = mid + 1u;
        else high = mid;
    }
    return low < n->count && n->items[low].number == number ? (int32_t)low : -1;
}

// Where each part of the old build's thing `was` is in `now`: looked for from the one after the last found, as a build mostly
// has them in the order it had. One with no key of its own keeps its place. `by`: same_key, or same_name in a thing made again
static void places_of(const char *was, const char *now, bool (*by)(const char *, const char *), int32_t *places)
{
    const char *const first = next_line(now);
    const char *at = first;
    int32_t at_place = 0, place = 0;
    for (const char *part = next_line(was); part; part = next_line(part), place++) {
        places[place] = strcspn(part, "\t\n") ? -1 : place;
        const char *line = at;
        int32_t of = at_place;
        for (bool again = false; places[place] < 0 && first;) {
            if (!line) {
                if (again) break;
                again = true;
                line = first;
                of = 0;
            }
            if (again && line == at) break;
            const char *next = next_line(line);
            if (by(part, line)) {
                places[place] = of;
                at = next;
                at_place = of + 1;
            }
            line = next;
            of++;
        }
    }
}

// The thing of `now` that `was`, whose key none has there, is by its name: one made again, whose key is new as well (an asset
// written anew at the path it had, a scene that has a UID since). -1 for none
static int32_t made_again(const purr_layout_numbering *was, const uint32_t k, const purr_layout_numbering *now)
{
    size_t n;
    (void)line_name(was->items[k].keys, &n);
    for (uint32_t i = 0; n && i < now->count; i++) {
        if (!same_name(was->items[k].keys, now->items[i].keys)) continue;
        for (uint32_t j = 0; j < was->count; j++) if (same_key(was->items[j].keys, now->items[i].keys)) return -1;
        return (int32_t)i;
    }
    return -1;
}

// What each of the old build's numbers is in the new build. False without the memory
static bool read_numbers(carry *c)
{
    const uint32_t count = purr_layout_numberings(c->from);
    if (!count) return true;
    size_t things = 0, places = 0;
    for (uint32_t i = 0; i < count; i++) {
        const purr_layout_numbering *n = &c->from->numberings[i];
        things += n->count;
        for (uint32_t k = 0; k < n->count; k++) places += parts_of(n->items[k].keys);
    }
    c->numbers = calloc(count, sizeof *c->numbers);
    c->things = calloc(things + 1u, sizeof *c->things);
    c->places = calloc(places + 1u, sizeof *c->places);
    if (!c->numbers || !c->things || !c->places) return false;
    thing *t = c->things;
    int32_t *room = c->places;
    for (uint32_t i = 0; i < count; i++) {
        const purr_layout_numbering *was = &c->from->numberings[i];
        numbers *n = &c->numbers[i];
        n->things = t;
        n->to = was->of < 0 ? numbering_named(c->to, was->name) : -1;
        if (n->to < 0) {
            t += was->count;
            continue;
        }
        const purr_layout_numbering *now = &c->to->numberings[n->to];
        uint32_t after = 0; // The one after the last found, where the next most likely is
        for (uint32_t k = 0; k < was->count; k++, t++) {
            t->to = -1;
            for (uint32_t j = 0; j < now->count && t->to < 0; j++) {
                const uint32_t at = (after + j) % now->count;
                if (same_key(was->items[k].keys, now->items[at].keys)) t->to = (int32_t)at;
            }
            const bool same = t->to >= 0;
            if (!same) t->to = made_again(was, k, now);
            if (t->to < 0) {
                n->changed = n->changed || !now->kept;
                continue;
            }
            n->changed = n->changed || now->items[t->to].number != was->items[k].number;
            after = (uint32_t)t->to + 1u;
            t->places = room;
            t->parts = parts_of(was->items[k].keys);
            places_of(was->items[k].keys, now->items[t->to].keys, same ? same_key : same_name, room);
            for (uint32_t p = 0; p < t->parts; p++) n->changed = n->changed || room[p] != (int32_t)p;
            room += t->parts;
        }
    }
    return true;
}

static void free_numbers(carry *c)
{
    free(c->numbers);
    free(c->things);
    free(c->places);
}

// `name`, `length` bytes of it, added once to those a migration names, with "..." after those that fit
static void name_one(char *named, const size_t size, const char *name, const size_t length)
{
    const size_t used = strlen(named), room = size - used;
    const size_t more = sizeof ", ..."; // Kept free for saying there are others
    if (used >= 3u && strcmp(named + used - 3u, "...") == 0) return;
    for (const char *at = named; used; at += 2) { // Those named are between ", "
        const char *end = strstr(at, ", ");
        const size_t n = end ? (size_t)(end - at) : strlen(at);
        if (n == length && memcmp(at, name, n) == 0) return;
        if (!end) break;
        at = end;
    }
    if (length + (used ? 2u : 0u) + more <= room) snprintf(named + used, room, "%s%.*s", used ? ", " : "", (int)length, name);
    else snprintf(named + used, room, "%s...", used ? ", " : "");
}

// A thing a value stood for, or its part at `place` (-1: the thing whole), that the new build hasn't. A scene is not said
// here: its own entities are what is gone (lost_scene)
static void name_gone(const carry *c, const purr_layout_numbered *was, const int32_t place)
{
    if (!c->m || was->type >= 0) return;
    size_t n, part = 0;
    const char *name = line_name(was->keys, &n), *of = "";
    if (place >= 0) {
        const char *line = was->keys;
        for (int32_t i = 0; line && i <= place; i++) line = next_line(line);
        if (line) of = line_name(line, &part);
    }
    char text[128];
    if (part) snprintf(text, sizeof text, "%.*s of %.*s", (int)(part < 48u ? part : 48u), of, (int)(n < 72u ? n : 72u), name);
    else snprintf(text, sizeof text, "%.*s", (int)(n < 120u ? n : 120u), name);
    name_one(c->m->gone_named, sizeof c->m->gone_named, text, strlen(text));
}

// An int that numbers what the build made it of numbers: the new build's number for the same thing. False when that is gone.
// One the old build's numbering says nothing of (0 for the scene a match begins in, -1 for none) stays, and so does any
// where one of the builds doesn't say what its numbers are.
static bool carry_number(const carry *c, const purr_layout_field *tf, uint8_t *to, const purr_layout_field *ff, const uint8_t *from)
{
    int32_t value;
    memcpy(&value, from, sizeof value);
    if (tf->decl >= 0 && ff->decl >= 0 && c->numbers) {
        const purr_layout_numbering *was = &c->from->numberings[ff->decl], *now = &c->to->numberings[tf->decl];
        const int32_t was_things = was->of < 0 ? ff->decl : was->of, now_things = now->of < 0 ? tf->decl : now->of;
        const numbers *n = &c->numbers[was_things];
        if (n->to == now_things && (was->of < 0) == (now->of < 0)) {
            int32_t number = value, place = -1;
            if (was->of >= 0 && was->step) {
                number = value < 0 ? -1 : value / (int32_t)was->step;
                place = value < 0 ? -1 : value % (int32_t)was->step;
            } else if (was->of >= 0) {
                memcpy(&number, from - ff->offset + ff[-1].offset, sizeof number);
                place = value;
            }
            const int32_t at = was->of >= 0 && place < 0 ? -1 : thing_numbered(&c->from->numberings[was_things], number);
            if (at >= 0) {
                const thing *t = &n->things[at];
                const bool known = t->to >= 0 && (uint32_t)place < t->parts; // (one that is no part keeps its place)
                if (t->to < 0 || (known && t->places[place] < 0)) {
                    if (t->to >= 0 || was->of < 0 || was->step) name_gone(c, &c->from->numberings[was_things].items[at], t->to < 0 ? -1 : place);
                    if (!now->kept || thing_numbered(&c->to->numberings[now_things], number) >= 0) return false; // (or it's another's)
                    memcpy(to, &value, sizeof value);
                    return true;
                }
                if (known) place = t->places[place];
                number = c->to->numberings[now_things].items[t->to].number;
                value = now->of < 0 ? number : now->step ? number * (int32_t)now->step + place : place;
            }
        }
    }
    memcpy(to, &value, sizeof value);
    return true;
}

// How much of a type's name the other build's has to have. Not "#object...", which says the match keeps its objects once
// each: whether it does is one build's own. And one that keeps prefabs by their numbers says which prefabs its build had,
// which makes no difference where both builds say what an element is: its prefabs carry over by their names.
static size_t name_length(const char *type, const bool held)
{
    const char *objects = strstr(type, "#object"), *prefabs = held ? strstr(type, "#prefabs-") : NULL;
    const char *end = !prefabs || (objects && objects < prefabs) ? objects : prefabs;
    return end ? (size_t)(end - type) : strlen(type);
}

static bool is_object_type(const char *name)
{
    const size_t n = strlen(name), end = sizeof "#object" - 1u;
    return n > end && strcmp(name + n - end, "#object") == 0;
}

// The type of the objects `name` says ("List<Row>#objects#object"), in a build whose own may say more or less in between:
// what those hold is an object in one build alone. -1: that build keeps none, or it's no such type
static int32_t find_object_type(const purr_layout *l, const uint32_t all, const char *name)
{
    const size_t n = name_length(name, true);
    for (uint32_t i = 0; is_object_type(name) && i < all; i++) {
        const char *other = l->types[i].name;
        if (is_object_type(other) && name_length(other, true) == n && memcmp(other, name, n) == 0) return (int32_t)i;
    }
    return -1;
}

// Whether two fields' types are the same by name.
static bool type_named(const purr_layout_field *a, const purr_layout_field *b)
{
    if (strcmp(a->type, b->type) == 0) return true;
    const bool held = a->kind >= PURR_LAYOUT_LIST && b->kind >= PURR_LAYOUT_LIST;
    const size_t n = name_length(a->type, held);
    return n == name_length(b->type, held) && memcmp(a->type, b->type, n) == 0;
}

// Whether a field's bytes name blocks of its owner's heap: not where all of it that would is objects in this build
static bool names_blocks(const purr_layout *l, const purr_layout_field *f)
{
    if (f->heap || f->kind == PURR_LAYOUT_LIST || f->kind == PURR_LAYOUT_MAP || f->kind == PURR_LAYOUT_GRID) return true;
    if (f->kind == PURR_LAYOUT_PLAIN) return strcmp(f->type, "string") == 0;
    if ((f->kind != PURR_LAYOUT_STRUCT && f->kind != PURR_LAYOUT_ARRAY) || f->decl < 0) return false;
    const purr_layout_type *t = &l->types[f->decl]; // (One that holds itself does in a list)
    for (uint32_t i = 0; i < t->field_count; i++) {
        if (names_blocks(l, &t->fields[i])) return true;
    }
    return false;
}

// Whether a field's value carries over to a field of the same name: the same
// type, or a number that converts as Purr converts them implicitly (int to
// float and to long) or by a widening cast (long to float). `any_heap`: what's in a heap is copied, or there's one heap.
static bool carries(const purr_layout *to_layout, const purr_layout_field *to, const purr_layout *from_layout,
                    const purr_layout_field *from, const bool any_heap)
{
    if ((to->kind == PURR_LAYOUT_OBJECT) != (from->kind == PURR_LAYOUT_OBJECT)) { // One made from the other, in its own heap
        const uint32_t value = to->kind == PURR_LAYOUT_OBJECT ? from->kind : to->kind;
        return to->decl >= 0 && from->decl >= 0 && type_named(to, from) && (value == PURR_LAYOUT_STRUCT || value >= PURR_LAYOUT_LIST);
    }
    if (!any_heap && to->heap != from->heap && names_blocks(to_layout, to) && names_blocks(from_layout, from)) {
        return false; // Its handles name a heap that isn't its blocks' any more: it starts again
    }
    if (type_named(to, from)) {
        // As it is, bytes and all: a plain one, and an array of a build that didn't say what an element is
        const bool whole = to->kind == PURR_LAYOUT_PLAIN || (to->kind == PURR_LAYOUT_ARRAY && from->kind != PURR_LAYOUT_ARRAY);
        return !whole || to->size == from->size;
    }
    if (from->dim != to->dim) return false;
    if (to->kind == PURR_LAYOUT_DOUBLE) return from->kind == PURR_LAYOUT_BYTE || from->kind == PURR_LAYOUT_INT
        || from->kind == PURR_LAYOUT_LONG || from->kind == PURR_LAYOUT_FLOAT;
    if (from->kind == PURR_LAYOUT_BYTE) return to->kind == PURR_LAYOUT_INT || to->kind == PURR_LAYOUT_LONG || to->kind == PURR_LAYOUT_FLOAT;
    if (from->kind == PURR_LAYOUT_INT) return to->kind == PURR_LAYOUT_FLOAT || to->kind == PURR_LAYOUT_LONG;
    return from->kind == PURR_LAYOUT_LONG && to->kind == PURR_LAYOUT_FLOAT;
}

static bool carry_fields(carry *c, int32_t to_type, int32_t from_type, uint8_t *to, const uint8_t *from);
static bool carry_fields_at(carry *c, int32_t to_type, int32_t from_type, uint8_t *to, const uint8_t *from, placed at);
static const purr_layout_field *in_box(const purr_layout_type *object, const purr_layout_field *f, const purr_layout_field *place, purr_layout_field *room);
static bool carry_held(carry *c, const purr_layout_field *tf, uint8_t *to, const purr_layout_field *ff, const uint8_t *from);
static bool carry_object(carry *c, const purr_layout_field *tf, uint8_t *to, const purr_layout_field *ff, const uint8_t *from);
static bool open_heaps(carry *c);

// An enum's value, as wide as its field: a byte, a ushort or an int.
static int32_t member_at(const uint8_t *at, const uint32_t size)
{
    if (size == 1) return at[0];
    if (size == 2) {
        uint16_t v;
        memcpy(&v, at, sizeof v);
        return v;
    }
    int32_t v;
    memcpy(&v, at, sizeof v);
    return v;
}

static void set_member(uint8_t *at, const uint32_t size, const int32_t value)
{
    if (size == 1) {
        at[0] = (uint8_t)value;
    } else if (size == 2) {
        const uint16_t v = (uint16_t)value;
        memcpy(at, &v, sizeof v);
    } else {
        memcpy(at, &value, sizeof value);
    }
}

// An enum's member, by its name: the new build's number for it, or false when
// it has none (or it doesn't fit the field, which a new build made narrower). A [Kind]'s whose names the old build
// didn't say keeps its number.
static bool carry_member(const carry *c, const purr_layout_field *tf, uint8_t *to, const purr_layout_field *ff,
                         const uint8_t *from)
{
    if (ff->kind == PURR_LAYOUT_INT) {
        set_member(to, tf->size, member_at(from, ff->size));
        return true;
    }
    if (tf->decl < 0 || ff->decl < 0) return false;
    if (ff->kind != PURR_LAYOUT_ENUM && ff->kind != PURR_LAYOUT_FLAGS) return false; // A type of its name that was no enum
    const purr_layout_enum *te = &c->to->enums[tf->decl];
    const purr_layout_enum *fe = &c->from->enums[ff->decl];
    const int32_t value = member_at(from, ff->size);
    for (uint32_t i = 0; i < fe->member_count; i++) {
        if (fe->members[i].value != value) continue;
        for (uint32_t k = 0; k < te->member_count; k++) {
            if (strcmp(te->members[k].name, fe->members[i].name) != 0) continue;
            set_member(to, tf->size, te->members[k].value);
            return true;
        }
        return false;
    }
    return false;
}

// A flags enum's value, member by member: each member the old value has whole gives the new build's number for
// that name, joined. Members of one bit first; then a member of several where it has a bit none of those named,
// so an `All = A | B`, which a value has whenever it has A and B, brings in no C that the new build's All gained.
// A member the new build hasn't is dropped, and so are bits no member had.
static void carry_flags(const carry *c, const purr_layout_field *tf, uint8_t *to, const purr_layout_field *ff,
                        const uint8_t *from)
{
    if (tf->decl < 0 || ff->decl < 0) return;
    const purr_layout_enum *te = &c->to->enums[tf->decl];
    const purr_layout_enum *fe = &c->from->enums[ff->decl];
    const uint32_t value = (uint32_t)member_at(from, ff->size);
    uint32_t left = value, carried = 0;
    for (int several = 0; several < 2; several++) {
        for (uint32_t i = 0; i < fe->member_count; i++) {
            const uint32_t bits = (uint32_t)fe->members[i].value;
            const bool one = (bits & (bits - 1u)) == 0;
            if (!bits || one == (several == 1) || (value & bits) != bits) continue;
            if (several && !(left & bits)) continue; // Every bit of it is named already
            left &= ~bits;
            for (uint32_t k = 0; k < te->member_count; k++) {
                if (strcmp(te->members[k].name, fe->members[i].name) != 0) continue;
                carried |= (uint32_t)te->members[k].value;
                break;
            }
        }
    }
    set_member(to, tf->size, (int32_t)carried);
}

// One field, into one that has its default already. False where it keeps that because the enum's member or the numbered
// thing it was, or that something in it was, is gone.
static bool carry_field(carry *c, const purr_layout_field *tf, uint8_t *to, const purr_layout_field *ff, const uint8_t *from)
{
    if (!carries(c->to, tf, c->from, ff, c->own || c->copying)) return true;
    if (!type_named(tf, ff)) { // A number converting (see carries)
        for (uint32_t i = 0; i < tf->dim; i++) {
            if (tf->kind == PURR_LAYOUT_DOUBLE) {
                double value;
                if (ff->kind == PURR_LAYOUT_BYTE) value = from[i];
                else if (ff->kind == PURR_LAYOUT_INT) {
                    int32_t n;
                    memcpy(&n, from + 4u * i, sizeof n);
                    value = (double)n;
                } else if (ff->kind == PURR_LAYOUT_LONG) {
                    int64_t n;
                    memcpy(&n, from + 8u * i, sizeof n);
                    value = (double)n;
                } else {
                    float n;
                    memcpy(&n, from + 4u * i, sizeof n);
                    value = (double)n;
                }
                memcpy(to + 8u * i, &value, sizeof value);
            } else if (ff->kind == PURR_LAYOUT_BYTE) {
                const int32_t n = from[i];
                if (tf->kind == PURR_LAYOUT_LONG) {
                    const int64_t l = n;
                    memcpy(to + 8u * i, &l, sizeof l);
                } else if (tf->kind == PURR_LAYOUT_FLOAT) {
                    const float f = (float)n;
                    memcpy(to + 4u * i, &f, sizeof f);
                } else {
                    memcpy(to + 4u * i, &n, sizeof n);
                }
            } else if (ff->kind == PURR_LAYOUT_LONG) { // To a float
                int64_t n;
                memcpy(&n, from + 8u * i, sizeof n);
                const float f = (float)n;
                memcpy(to + 4u * i, &f, sizeof f);
            } else if (tf->kind == PURR_LAYOUT_LONG) { // An int to a long
                int32_t n;
                memcpy(&n, from + 4u * i, sizeof n);
                const int64_t l = n;
                memcpy(to + 8u * i, &l, sizeof l);
            } else { // An int to a float
                int32_t n;
                memcpy(&n, from + 4u * i, sizeof n);
                const float f = (float)n;
                memcpy(to + 4u * i, &f, sizeof f);
            }
        }
        return true;
    }
    if (tf->kind == PURR_LAYOUT_OBJECT || ff->kind == PURR_LAYOUT_OBJECT) return carry_object(c, tf, to, ff, from);
    switch (tf->kind) {
    case PURR_LAYOUT_STRUCT:
        return carry_fields(c, tf->decl, ff->decl, to, from);
    case PURR_LAYOUT_ENUM:
        return carry_member(c, tf, to, ff, from);
    case PURR_LAYOUT_FLAGS: // One that was a plain enum in the old build is the one member it was
        if (ff->kind != PURR_LAYOUT_FLAGS) return carry_member(c, tf, to, ff, from);
        carry_flags(c, tf, to, ff, from);
        return true;
    case PURR_LAYOUT_LIST:
    case PURR_LAYOUT_ARRAY:
    case PURR_LAYOUT_MAP:
    case PURR_LAYOUT_GRID:
        return carry_held(c, tf, to, ff, from);
    case PURR_LAYOUT_INT:
        if (tf->dim == 1u && ff->kind == PURR_LAYOUT_INT) return carry_number(c, tf, to, ff, from);
        memcpy(to, from, tf->size);
        return true;
    default:
        memcpy(to, from, tf->size);
        if (c->copying && strcmp(tf->type, "string") == 0 && open_heaps(c)) {
            purr_handle at;
            memcpy(&at, from, sizeof at);
            c->failed = !c->binding->carry->text(c->heaps, &at, c->where);
            memcpy(to, &at, sizeof at);
        }
        return true;
    }
}

// Whether a value of a `T?` has none, from its bytes: what's in it is nothing then, an object neither
static bool has_none(const purr_layout_type *t, const uint8_t *value)
{
    const size_t n = strlen(t->name);
    const purr_layout_field *ok = n && t->name[n - 1u] == '?' ? find_field(t, "ok") : NULL;
    return ok && !value[ok->offset];
}

// The fields of a value of `from_type` into one of `to_type` that has its
// defaults already.
static bool carry_fields(carry *c, const int32_t to_type, const int32_t from_type, uint8_t *to, const uint8_t *from)
{
    return carry_fields_at(c, to_type, from_type, to, from, (placed){0});
}

// ...of an object that place `at` names
static bool carry_fields_at(carry *c, const int32_t to_type, const int32_t from_type, uint8_t *to, const uint8_t *from, const placed at)
{
    if (to_type < 0 || from_type < 0) return true;
    const purr_layout_type *tt = &c->to->types[to_type];
    const purr_layout_type *ft = &c->from->types[from_type];
    if (has_none(ft, from)) { // Nothing still, whatever its default says
        memset(to, 0, tt->size);
        return true;
    }
    bool whole = true;
    for (uint32_t i = 0; i < tt->field_count; i++) {
        const purr_layout_field *ff = find_field(ft, tt->fields[i].name);
        if (!ff) continue;
        placed_rooms rooms;
        whole = carry_field(c, in_box(tt, &tt->fields[i], at.to, &rooms.to), to + tt->fields[i].offset,
                            in_box(ft, ff, at.from, &rooms.from), from + ff->offset) && whole;
    }
    return whole;
}

// The new build's store of the objects that have type `type`, or NULL
static new_store *store_of(const carry *c, const int32_t type)
{
    for (uint32_t i = 0; i < c->store_count; i++) {
        if (c->stores[i].type == &c->to->types[type]) return &c->stores[i];
    }
    return NULL;
}

// Text, lists, maps and grids of a value left empty: a default's are borrowed, in the scratch area
static void clear_blocks(const purr_layout *l, const purr_layout_type *t, uint8_t *value)
{
    for (uint32_t i = 0; i < t->field_count; i++) {
        const purr_layout_field *f = &t->fields[i];
        uint8_t *at = value + f->offset;
        const bool held = f->kind == PURR_LAYOUT_LIST || f->kind == PURR_LAYOUT_MAP || f->kind == PURR_LAYOUT_GRID;
        if (held || (f->kind == PURR_LAYOUT_PLAIN && strcmp(f->type, "string") == 0)) memset(at, 0, f->size);
        const uint32_t many = f->kind == PURR_LAYOUT_STRUCT ? 1u : f->kind == PURR_LAYOUT_ARRAY ? f->dim : 0u;
        for (uint32_t k = 0; f->decl >= 0 && k < many; k++) clear_blocks(l, &l->types[f->decl], at + (size_t)k * l->types[f->decl].size);
    }
}

// Whether a place of this machine's can have one of the match's
static bool lends(const purr_layout_type *object)
{
    return find_field(object, "purrMadeKey") != NULL;
}

// What says which each object is (purr_objects_desc.key), or NULL
static const purr_layout_field *key_of(const purr_layout_type *object)
{
    const purr_layout_field *key = find_field(object, "purrKey");
    return key ? key : find_field(object, "purrMadeKey");
}

static uint64_t mixed(uint64_t h)
{
    h = (h ^ h >> 30) * UINT64_C(0xbf58476d1ce4e5b9);
    h = (h ^ h >> 27) * UINT64_C(0x94d049bb133111eb);
    return h ^ h >> 31;
}

// ...of object `id`, made here: another than every other's, by when it is, the type and the number it has here
static uint64_t made_key(const carry *c, const purr_layout_type *t, const uint32_t id)
{
    const uint64_t of = mixed(UINT64_C(0x6d696772617465) ^ mixed((uint64_t)(t - c->to->types) << 32 | id) ^ mixed((uint64_t)c->now << 32 | c->own));
    return of ? of : 1u;
}

static void key_now(const carry *c, const purr_layout_type *t, const uint32_t id, uint8_t *data)
{
    const purr_layout_field *key = key_of(t);
    const uint64_t of = made_key(c, t, id);
    if (key) memcpy(data + key->offset, &of, sizeof of);
}

// An object that has `data`, after those the store has: its number there
static uint32_t add_object(const carry *c, new_store *s, const uint8_t *data)
{
    const uint32_t size = s->type->size;
    if (s->count == s->room) {
        const uint32_t room = s->room ? s->room * 2u : 64u;
        s->rows = purr_realloc(s->rows, (size_t)s->room * size, (size_t)room * size);
        s->alive = purr_realloc(s->alive, s->room / 8u, room / 8u);
        memset(s->rows + (size_t)s->room * size, 0, (size_t)(room - s->room) * size);
        memset(s->alive + s->room / 8u, 0, (room - s->room) / 8u);
        s->room = room;
    }
    const uint32_t at = s->count++;
    memcpy(s->rows + (size_t)at * size, data, size);
    key_now(c, s->type, at + 1u, s->rows + (size_t)at * size);
    s->alive[at / 8u] |= (uint8_t)(1u << (at % 8u));
    return at + 1u;
}

// The objects of a value's defaults, on their way from the stores they were made in to the world's (purr_layout_take): each
// once, however many places name it
typedef struct taken {
    uint32_t store, id, at; // In which of the stores, its number there, and here
} taken;

// A type's defaults as its code makes them, and every object they lead to, by its number there. Made once: a match can have
// thousands of a type whose every one lacks an object
typedef struct whole_object {
    uint32_t store, id;
    uint8_t *data;
} whole_object;

typedef struct whole {
    uint8_t *made;
    whole_object *objects;
    uint32_t count, room;
} whole;

// What a value that may lack objects was carried from: the old build's `type`, or nothing (`fresh`). Neither: it isn't known
typedef struct carried_from {
    const purr_layout_type *type;
    bool fresh;
} carried_from;

typedef struct taking {
    carry *c;
    const purr_layout_type *type; // The value's
    uint8_t *value;
    carried_from from;
    taken *objects;
    uint32_t count, room;
} taking;

static uint32_t take_object(void *context, const int32_t type, const uint32_t id)
{
    taking *t = context;
    const new_store *of = id ? store_of(t->c, type) : NULL;
    if (!of) return 0u;
    const uint32_t store = (uint32_t)(of - t->c->stores);
    for (uint32_t i = 0; i < t->count; i++) {
        if (t->objects[i].store == store && t->objects[i].id == id) return t->objects[i].at | t->c->own;
    }
    if (t->count == t->room) {
        const uint32_t room = t->room ? t->room * 2u : 16u;
        t->objects = purr_realloc(t->objects, t->room * sizeof *t->objects, room * sizeof *t->objects);
        t->room = room;
    }
    uint8_t *none = purr_alloc_zeroed(1, of->type->size + 1u);
    const uint32_t at = add_object(t->c, &t->c->stores[store], none); // (What it has comes in its turn: one can name itself)
    free(none);
    t->objects[t->count++] = (taken){store, id, at};
    return at | t->c->own;
}

// Every place of `value` that names an object names what `now` says for it, also one in a T? with no value with `hidden`
static void each_object(const purr_layout *l, const purr_layout_type *type, uint8_t *value, const bool hidden,
                        uint32_t (*now)(void *context, int32_t type, uint32_t id), void *context)
{
    if (!hidden && has_none(type, value)) return;
    for (uint32_t i = 0; i < type->field_count; i++) {
        const purr_layout_field *f = &type->fields[i];
        if (f->kind == PURR_LAYOUT_OBJECT) {
            uint32_t id;
            memcpy(&id, value + f->offset, sizeof id);
            id = now(context, f->decl, id);
            memcpy(value + f->offset, &id, sizeof id);
        }
        const uint32_t many = f->kind == PURR_LAYOUT_STRUCT ? 1u : f->kind == PURR_LAYOUT_ARRAY ? f->dim : 0u;
        for (uint32_t k = 0; f->decl >= 0 && k < many; k++) {
            const purr_layout_type *e = &l->types[f->decl];
            each_object(l, e, value + f->offset + (size_t)k * e->size, hidden, now, context);
        }
    }
}

static void take_places(taking *t, const purr_layout_type *type, uint8_t *value)
{
    each_object(t->c->to, type, value, false, take_object, t);
}

static carried_from from_type_of(const carry *c, const int32_t type)
{
    return (carried_from){type >= 0 ? &c->from->types[type] : NULL, false};
}

// ...and field `f` of it
static carried_from from_field(const carry *c, const carried_from from, const purr_layout_field *f)
{
    if (from.fresh || !from.type) return from;
    const purr_layout_field *ff = find_field(from.type, f->name);
    if (!ff) return (carried_from){NULL, true};
    return from_type_of(c, ff->kind == f->kind ? ff->decl : -1);
}

// Whether a T? field the old build hadn't got has nothing yet, though its default may have an object
static bool lacks_value(const purr_layout *l, const purr_layout_field *f, const carried_from from, const uint8_t *at)
{
    if (!from.fresh || f->kind != PURR_LAYOUT_STRUCT || f->decl < 0 || !has_none(&l->types[f->decl], at)) return false;
    const purr_layout_field *value = find_field(&l->types[f->decl], "value");
    return value && value->kind == PURR_LAYOUT_OBJECT;
}

// Whether a value of `t` has a place with no object where its default has one that belongs there: a place that always has
// one, or one the old build hadn't got
static bool lacks_object(const carry *c, const purr_layout_type *t, const uint8_t *value, const carried_from from)
{
    if (has_none(t, value)) return false;
    for (uint32_t i = 0; i < t->field_count; i++) {
        const purr_layout_field *f = &t->fields[i];
        const carried_from had = from_field(c, from, f);
        uint32_t id;
        if (f->kind == PURR_LAYOUT_OBJECT && f->dim & PURR_LAYOUT_ALWAYS) {
            memcpy(&id, value + f->offset, sizeof id);
            if (!id) return true;
        }
        if (lacks_value(c->to, f, had, value + f->offset)) return true;
        const uint32_t many = f->kind == PURR_LAYOUT_STRUCT ? 1u : f->kind == PURR_LAYOUT_ARRAY ? f->dim : 0u;
        for (uint32_t k = 0; f->decl >= 0 && k < many; k++) {
            const purr_layout_type *e = &c->to->types[f->decl];
            if (lacks_object(c, e, value + f->offset + (size_t)k * e->size, had)) return true;
        }
    }
    return false;
}

// ...and those places what `made`, its default, has there
static void give_objects(taking *g, const purr_layout_type *t, uint8_t *value, const uint8_t *made, const carried_from from)
{
    const carry *c = g->c;
    if (has_none(t, value)) return;
    for (uint32_t i = 0; i < t->field_count; i++) {
        const purr_layout_field *f = &t->fields[i];
        const carried_from had = from_field(c, from, f);
        uint32_t id;
        if (f->kind == PURR_LAYOUT_OBJECT && f->dim & PURR_LAYOUT_ALWAYS) {
            memcpy(&id, value + f->offset, sizeof id);
            if (id) continue;
            memcpy(&id, made + f->offset, sizeof id);
            id = take_object(g, f->decl, id);
            memcpy(value + f->offset, &id, sizeof id);
        }
        if (lacks_value(c->to, f, had, value + f->offset)) {
            const purr_layout_type *e = &c->to->types[f->decl];
            memcpy(value + f->offset, made + f->offset, f->size);
            take_places(g, e, value + f->offset);
            continue;
        }
        const uint32_t many = f->kind == PURR_LAYOUT_STRUCT ? 1u : f->kind == PURR_LAYOUT_ARRAY ? f->dim : 0u;
        for (uint32_t k = 0; f->decl >= 0 && k < many; k++) {
            const purr_layout_type *e = &c->to->types[f->decl];
            const size_t at = f->offset + (size_t)k * e->size;
            give_objects(g, e, value + at, made + at, had);
        }
    }
}

static uint8_t *whole_data(const whole *w, const uint32_t store, const uint32_t id)
{
    for (uint32_t i = 0; i < w->count; i++) {
        if (w->objects[i].store == store && w->objects[i].id == id) return w->objects[i].data;
    }
    return NULL;
}

typedef struct keeping {
    const carry *c;
    const purr_layout_type *type;
    whole *w;
} keeping;

static uint32_t keep_object(void *context, const int32_t type, const uint32_t id)
{
    const keeping *k = context;
    whole *w = k->w;
    const new_store *of = id ? store_of(k->c, type) : NULL;
    if (!of) return id;
    const uint32_t store = (uint32_t)(of - k->c->stores);
    if (whole_data(w, store, id)) return id;
    if (w->count == w->room) {
        const uint32_t room = w->room ? w->room * 2u : 16u;
        w->objects = purr_realloc(w->objects, w->room * sizeof *w->objects, room * sizeof *w->objects);
        w->room = room;
    }
    w->objects[w->count++] = (whole_object){store, id, purr_alloc_zeroed(1, of->type->size + 1u)};
    return id;
}

// ...while the stores they were made in are there
static void keep_whole(void *context, const purr_layout_read read)
{
    const keeping *k = context;
    whole *w = k->w;
    each_object(k->c->to, k->type, w->made, true, keep_object, context);
    for (uint32_t i = 0; i < w->count; i++) { // Each one's own can add more
        const whole_object o = w->objects[i];
        const purr_layout_type *type = k->c->stores[o.store].type;
        for (uint32_t f = 0; f < type->field_count; f++) {
            const void *had = read(o.store, o.id, f);
            if (had) memcpy(o.data + type->fields[f].offset, had, type->fields[f].size);
        }
        clear_blocks(k->c->to, type, o.data);
        each_object(k->c->to, type, o.data, true, keep_object, context);
    }
}

static const whole *whole_of(const carry *c, const int32_t type)
{
    if (!c->wholes[type]) {
        const purr_layout_type *t = &c->to->types[type];
        whole *w = c->wholes[type] = purr_alloc_zeroed(1, sizeof *w);
        w->made = purr_alloc_zeroed(1, t->size + 1u);
        keeping k = {c, t, w};
        c->binding->whole[type](w->made, keep_whole, &k);
    }
    return c->wholes[type];
}

static void free_wholes(carry *c, const uint32_t types)
{
    for (uint32_t i = 0; c->wholes && i < types; i++) {
        whole *w = c->wholes[i];
        for (uint32_t k = 0; w && k < w->count; k++) free(w->objects[k].data);
        if (w) {
            free(w->objects);
            free(w->made);
        }
        free(w);
    }
    free(c->wholes);
}

static void take_objects(taking *t, const whole *w)
{
    give_objects(t, t->type, t->value, w->made, t->from);
    for (uint32_t i = 0; i < t->count; i++) { // Each one's own can add more
        const taken o = t->objects[i];
        const purr_layout_type *type = t->c->stores[o.store].type;
        uint8_t *data = purr_alloc_zeroed(1, type->size + 1u);
        const uint8_t *had = whole_data(w, o.store, o.id);
        if (had) memcpy(data, had, type->size);
        take_places(t, type, data);
        key_now(t->c, type, o.at, data);
        memcpy(t->c->stores[o.store].rows + (size_t)(o.at - 1u) * type->size, data, type->size);
        free(data);
    }
    free(t->objects);
}

// An object for each place of a value of `type` that lacks one its default has
static void fill(carry *c, const int32_t type, uint8_t *value, const carried_from from)
{
    const purr_layout_type *t = &c->to->types[type];
    if (!c->store_count || !c->binding || !c->binding->whole || !c->binding->whole[type] || !lacks_object(c, t, value, from)) return;
    taking objects = {.c = c, .type = t, .value = value, .from = from};
    take_objects(&objects, whole_of(c, type));
}

// ...and the same for an element's field, whose struct's own defaults it has
static void fill_field(carry *c, const purr_layout_field *f, uint8_t *at, const carried_from from)
{
    if (f->decl < 0 || !c->store_count) return;
    const purr_layout_type *t = &c->to->types[f->decl];
    if (f->kind == PURR_LAYOUT_STRUCT) fill(c, f->decl, at, from);
    for (uint32_t i = 0; f->kind == PURR_LAYOUT_ARRAY && i < f->dim; i++) {
        fill_field(c, &t->fields[0], at + (size_t)i * t->size, from_field(c, from, &t->fields[0]));
    }
}

// Where the text, lists, maps and grids of an owner in `world` are, `heap` being its layout's id: the local state has one heap
static uint32_t owner_where(const uint32_t world, const uint32_t heap)
{
    return PURR_WHERE(world, world == PURR_IN_LOCAL ? 0u : heap);
}

// ...and of an object of type `t`
static uint32_t object_where(const uint32_t world, const purr_layout_type *t)
{
    uint32_t heap = 0u;
    for (uint32_t i = 0; i < t->field_count && !heap; i++) heap = t->fields[i].heap;
    return owner_where(world, heap);
}

// A whole value of a world's own, a component's, singleton's, input's or object's: the new type's defaults, then what
// carries over. `from` may be NULL, for a value that's new. Once for each value there is, as what a list of it held is
// let go of when it's made again. `at`: of an object, a place that names it.
static void carry_value_at(carry *c, const int32_t to_type, const int32_t from_type, uint8_t *to, const uint8_t *from, const placed at)
{
    const purr_layout_type *tt = &c->to->types[to_type];
    tt->defaults(to);
    for (uint32_t i = 0; from && from_type >= 0 && i < tt->field_count; i++) {
        const purr_layout_field *tf = &tt->fields[i];
        const purr_layout_field *ff = find_field(&c->from->types[from_type], tf->name);
        c->where = owner_where(c->world, ff && !names_blocks(c->to, tf) ? ff->heap : tf->heap); // (An object's number is in no heap)
        if (!ff) continue;
        placed_rooms rooms;
        (void)carry_field(c, in_box(tt, tf, at.to, &rooms.to), to + tf->offset,
                          in_box(&c->from->types[from_type], ff, at.from, &rooms.from), from + ff->offset);
    }
    fill(c, to_type, to, from && from_type >= 0 ? from_type_of(c, from_type) : (carried_from){NULL, true});
}

static void carry_value(carry *c, const int32_t to_type, const int32_t from_type, uint8_t *to, const uint8_t *from)
{
    carry_value_at(c, to_type, from_type, to, from, (placed){0});
}

// Whether the old store has an object of that number: 0 is none
static bool had_object(const old_store *s, const uint32_t id)
{
    return id && id <= s->count && (s->alive[(id - 1u) / 64u] >> ((id - 1u) % 64u) & 1u);
}

// Where what object `id`, which it has, has in field `field` is
static const uint8_t *old_value(const old_store *s, const uint32_t id, const uint32_t field)
{
    const uint32_t word = (id - 1u) / 64u, lower = (uint32_t)__builtin_popcountll(s->alive[word] & ((UINT64_C(1) << ((id - 1u) % 64u)) - 1u));
    return s->columns[field] + (size_t)(s->before[word] + lower) * s->type->fields[field].size;
}

// A store of this build's, as purr_objects_pack writes one. With no `w`, its bytes alone
static uint64_t write_store(const new_store *s, purr_writer *w)
{
    const uint32_t chunks = (s->count + PURR_STORE_CHUNK - 1u) / PURR_STORE_CHUNK;
    uint64_t bytes = 8u + (chunks > 1u ? (chunks + 63u) / 64u * 8u : 0u), some = 0u, objects = 0u;
    if (w) {
        purr_write_u32(w, s->count);
        purr_write_u32(w, s->was ? s->was->collect_at : 0u);
    }
    for (int pass = 0; pass < 2; pass++) { // Which chunks have any, then which places there do
        for (uint32_t c = 0; c < chunks; c++) {
            const uint32_t left = s->count - c * PURR_STORE_CHUNK, rows = left < PURR_STORE_CHUNK ? left : PURR_STORE_CHUNK;
            const uint8_t *const alive = s->alive + (size_t)c * (PURR_STORE_CHUNK / 8u);
            uint32_t here = 0u;
            for (uint32_t row = 0; row < rows; row++) here += alive[row / 8u] >> (row % 8u) & 1u;
            if (!pass) {
                some |= (uint64_t)(here || c + 1u == chunks) << (c % 64u);
                objects += here;
                if (w && chunks > 1u && (c % 64u == 63u || c + 1u == chunks)) purr_write_u64(w, some);
                if (c % 64u == 63u) some = 0u;
            } else if (here || c + 1u == chunks) {
                const uint32_t size = (rows + 63u) / 64u * 8u;
                bytes += size;
                if (w) purr_write_bytes(w, alive, size);
            }
        }
    }
    for (uint32_t i = 0; i < s->type->field_count; i++) {
        const purr_layout_field *const f = &s->type->fields[i];
        bytes += objects * f->size;
        for (uint32_t row = 0; w && row < s->count; row++) {
            if (s->alive[row / 8u] >> (row % 8u) & 1u) purr_write_bytes(w, s->rows + (size_t)row * s->type->size + f->offset, f->size);
        }
    }
    return bytes;
}

// What the old store's object `id` has, gathered from its columns
static void object_at(const old_store *s, const uint32_t id, uint8_t *data)
{
    for (uint32_t i = 0; i < s->type->field_count; i++) {
        const purr_layout_field *f = &s->type->fields[i];
        memcpy(data + f->offset, old_value(s, id, i), f->size);
    }
}

// Begins or ends copying what's read from `where` for an owner whose own is `there`, and gives back what was there before
typedef struct copy_state {
    bool copying;
    uint32_t where, there;
    bool begun; // Not where the old world's heaps can't be read
} copy_state;

static copy_state begin_copy(carry *c, const uint32_t where, const uint32_t there)
{
    const copy_state before = {c->copying, c->where, c->there, open_heaps(c)};
    c->copying = true;
    c->where = where;
    c->there = there;
    if (before.begun) (void)c->binding->carry->copies(c->heaps, true, there);
    return before;
}

static void end_copy(carry *c, const copy_state before)
{
    if (before.begun) (void)c->binding->carry->copies(c->heaps, false, before.there);
    c->copying = before.copying;
    c->where = before.where;
    c->there = before.there;
}

// Whether an object's type is what a list, a map or another value kept as an object has, rather than a class's fields
static bool is_box(const purr_layout_field *value)
{
    return value->kind != PURR_LAYOUT_STRUCT;
}

// ...and the field of it that has that: any other says which one the object is (key_of). NULL: it's
// no such type
static const purr_layout_field *boxed(const purr_layout_type *object)
{
    const purr_layout_field *value = NULL;
    for (uint32_t i = 0; i < object->field_count; i++) {
        const purr_layout_field *f = &object->fields[i];
        if (f == key_of(object)) continue;
        if (value) return NULL;
        value = f;
    }
    return value;
}

// Field `f` of an object `place` names: `f` itself, or for the collection in it what the place says its numbers are, in `room`
static const purr_layout_field *in_box(const purr_layout_type *object, const purr_layout_field *f, const purr_layout_field *place,
                                       purr_layout_field *room)
{
    if (!place || purr_layout_numbered_in(place) < 0 || f != boxed(object)) return f;
    *room = *f;
    room->decl = purr_layout_numbered_in(place);
    return room;
}

// Object `id` of the store with `type`, named by a place that says what its numbers are: it's carried by the first that does
static void note_place(const carry *c, const purr_layout_field *tf, const purr_layout_field *ff, const uint32_t id)
{
    if (!id || purr_layout_numbered_in(tf) < 0 || purr_layout_numbered_in(ff) < 0) return;
    new_store *s = store_of(c, tf->decl);
    if (!s || !s->numbered) return;
    if (id > s->place_room) {
        const uint32_t room = (id + 63u) & ~63u;
        s->places = purr_realloc(s->places, s->place_room * sizeof *s->places, room * sizeof *s->places);
        memset(s->places + s->place_room, 0, (room - s->place_room) * sizeof *s->places);
        s->place_room = room;
    }
    if (!s->places[id - 1u].to) s->places[id - 1u] = (placed){tf, ff};
}

static placed place_noted(const new_store *s, const uint32_t id)
{
    return id && id <= s->place_room ? s->places[id - 1u] : (placed){0};
}

// One of the match's that a place of this machine's named, for a build where that place has one of this machine's own
typedef struct own_copy {
    const old_store *of;
    uint32_t id;
    new_store *to;
    uint32_t at;
} own_copy;

// The one of `stores` with a type's objects, or NULL
static const old_store *store_with(const old_store *stores, const uint32_t count, const purr_layout_type *type)
{
    for (uint32_t i = 0; i < count; i++) if (stores[i].type == type) return &stores[i];
    return NULL;
}

// Whether a place of this machine's goes on with the match's object `id`: where the new build has such places, and the
// object. One of the old build's constants isn't there, and neither is one that only a field that's gone named
static bool stays_lent(const carry *c, const int32_t to_type, const uint32_t id)
{
    const purr_layout_type *t = &c->to->types[to_type];
    if (!lends(t)) return false;
    if (id & PURR_STORE_PAST) return true;
    const old_store *s = store_with(c->after, c->after_count, t);
    return s && had_object(s, id & ~PURR_STORE_ELSEWHERE);
}

// How many of the match's objects of the type of `s` the old build's local places had, where those of both can
static uint32_t had_lent(const new_store *s)
{
    return s->was && lends(s->type) && lends(s->was->type) ? s->was->lent_count : 0u;
}

// A place of this machine's has the match's object `id` in the new build, with the key the match has there: noted once, where
// the old build's places didn't have it
static void lend_now(const carry *c, new_store *s, const uint32_t id)
{
    if (id & PURR_STORE_ELSEWHERE) return; // (Only the old build's own places say so)
    const old_store *const from = store_with(c->after, c->after_count, s->type);
    const purr_layout_field *const key = from && had_object(from, id) ? key_of(s->type) : NULL;
    if (!key) return;
    if (!s->lent) {
        s->lent_bits = from->count;
        s->lent = purr_alloc_zeroed((size_t)from->count / 8u + 1u, 1u);
        purr_reader r = {.data = had_lent(s) ? s->was->lent : NULL, .size = had_lent(s) * PURR_LENT_BYTES};
        while (r.at < r.size) {
            const uint32_t one = purr_read_u32(&r) - 1u;
            (void)purr_read_bytes(&r, PURR_LENT_BYTES - 4u);
            if (one < s->lent_bits) s->lent[one / 8u] |= (uint8_t)(1u << (one % 8u));
        }
    }
    uint8_t *const bits = &s->lent[(id - 1u) / 8u], bit = (uint8_t)(1u << ((id - 1u) % 8u));
    if (*bits & bit) return;
    *bits |= bit;
    if (s->more_count == s->more_room) {
        const uint32_t room = s->more_room ? s->more_room * 2u : 16u;
        s->more = purr_realloc(s->more, s->more_room * sizeof *s->more, room * sizeof *s->more);
        s->more_room = room;
    }
    lent_now *const one = &s->more[s->more_count++];
    one->id = id;
    memcpy(&one->key, old_value(from, id, (uint32_t)(key - s->type->fields)), sizeof one->key);
}

// What the new build has of which of the match's objects the local state's places have, in store `s`: those the old one's
// had, and those that only this one's do. Written to `w` where that's given. Its bytes
static uint32_t carry_lent(const carry *c, const new_store *s, purr_writer *w)
{
    if (!c->own) return 0u;
    const uint32_t count = had_lent(s);
    if (w) purr_write_u32(w, count + s->more_count);
    if (w && count) purr_write_bytes(w, s->was->lent, count * PURR_LENT_BYTES);
    for (uint32_t i = 0; w && i < s->more_count; i++) { // (As purr_objects_lent_pack writes one)
        purr_write_u32(w, s->more[i].id);
        purr_write_u64(w, 0u);
        purr_write_u64(w, s->more[i].key);
    }
    return 4u + (count + s->more_count) * PURR_LENT_BYTES;
}

// Which of the match's one is that a place of this machine's says, without how a frame shows it and whether it's the confirmed
// world's: the old build has them all by their numbers in the match that's given (purr_migrate_local)
static uint32_t in_match(const uint32_t id) { return purr_objects_itself(id) & ~PURR_STORE_CONFIRMED; }

static uint32_t own_of_match(carry *c, const int32_t to_type, const int32_t from_type, const uint32_t id)
{
    if (id & PURR_STORE_ELSEWHERE) return 0u; // It's gone
    const old_store *s = store_with(c->match_stores, c->match_store_count, &c->from->types[from_type]);
    new_store *n = store_of(c, to_type);
    if (!s || !n || !had_object(s, id)) return 0u;
    if (!c->own_of) c->own_of = purr_alloc_zeroed(c->match_store_count, sizeof *c->own_of);
    uint32_t **own = &c->own_of[s - c->match_stores];
    if (!*own) *own = purr_alloc_zeroed((size_t)s->count + 1u, sizeof **own);
    if ((*own)[id]) return (*own)[id];
    uint8_t *data = purr_alloc_zeroed(1, n->type->size);
    n->type->defaults(data);
    const uint32_t at = add_object(c, n, data);
    free(data);
    if (c->own_copy_count == c->own_copy_room) {
        const uint32_t room = c->own_copy_room ? c->own_copy_room * 2u : 16u;
        c->own_copies = purr_realloc(c->own_copies, c->own_copy_room * sizeof *c->own_copies, room * sizeof *c->own_copies);
        c->own_copy_room = room;
    }
    c->own_copies[c->own_copy_count++] = (own_copy){s, id, n, at};
    return (*own)[id] = at | c->own;
}

// What each of those has: the match's, whose own objects can be more of them
static void carry_own_copies(carry *c)
{
    while (c->own_copy_count && !c->failed) {
        const own_copy o = c->own_copies[--c->own_copy_count];
        const purr_layout_type *t = o.to->type;
        const int32_t to_type = (int32_t)(t - c->to->types);
        uint8_t *had = purr_alloc_zeroed(1, o.of->type->size + 1u), *has = purr_alloc_zeroed(1, t->size + 1u);
        t->defaults(has);
        object_at(o.of, o.id, had);
        const copy_state before = begin_copy(c, object_where(PURR_IN_MATCH, o.of->type), object_where(c->world, t));
        (void)carry_fields_at(c, to_type, (int32_t)(o.of->type - c->from->types), has, had, place_noted(o.to, o.at));
        end_copy(c, before);
        fill(c, to_type, has, (carried_from){o.of->type, false});
        key_now(c, t, o.at, has); // (Not the match's own)
        memcpy(o.to->rows + (size_t)(o.at - 1u) * t->size, has, t->size);
        free(had);
        free(has);
    }
}

// A place that names an object in one of the builds, or in both: its number where it does in both, as each object keeps
// its own (carry_stores); a new object that has what the plain value had; or a copy of what the object has
static bool carry_object(carry *c, const purr_layout_field *tf, uint8_t *to, const purr_layout_field *ff, const uint8_t *from)
{
    if (tf->kind == ff->kind) {
        uint32_t id;
        memcpy(&id, from, sizeof id);
        if (c->own && id && !(id & c->own)) {
            if (stays_lent(c, tf->decl, id)) lend_now(c, store_of(c, tf->decl), id);
            else id = own_of_match(c, tf->decl, ff->decl, in_match(id));
        }
        if (!c->own || id & c->own) note_place(c, tf, ff, purr_objects_itself(id) & ~c->own);
        memcpy(to, &id, sizeof id);
        return true;
    }
    if (tf->kind == PURR_LAYOUT_OBJECT) {
        const purr_layout_type *t = &c->to->types[tf->decl];
        new_store *s = store_of(c, tf->decl);
        if (!s) c->failed = true; // (Each type of object has one)
        if (!s) return true;
        uint8_t *data = purr_alloc_zeroed(1, t->size);
        t->defaults(data);
        const copy_state before = begin_copy(c, c->where, object_where(c->world, t));
        if (!is_box(ff)) (void)carry_fields(c, tf->decl, ff->decl, data, from);
        else {
            purr_layout_field room, value = *ff; // In the object's heap now, whoever's it was in
            const purr_layout_field *box = boxed(t), *has = box ? in_box(t, box, tf, &room) : NULL;
            if (has) value.heap = has->heap;
            if (has && carries(c->to, has, c->from, &value, true)) (void)carry_field(c, has, data + has->offset, &value, from);
            else c->failed = true;
        }
        end_copy(c, before);
        fill(c, tf->decl, data, from_type_of(c, is_box(ff) ? -1 : ff->decl));
        const uint32_t id = add_object(c, s, data) | c->own;
        free(data);
        memcpy(to, &id, sizeof id);
        return true;
    }
    uint32_t id;
    memcpy(&id, from, sizeof id);
    const bool match = c->own && !(id & c->own);
    id = match ? in_match(id) : purr_objects_itself(id);
    if (match && id & PURR_STORE_ELSEWHERE) return true; // One that's gone: empty
    const old_store *s = store_with(match ? c->match_stores : c->old_stores, match ? c->match_store_count : c->old_store_count,
                                    &c->from->types[ff->decl]);
    if (!id || (match && !s)) return true; // (No match was given)
    if (!s) c->failed = true;
    if (!s) return true;
    id &= ~c->own;
    if (!had_object(s, id)) {
        if (match) return true; // The match let go of it since the last frame
        c->failed = true;
        return true;
    }
    for (const copied *in = c->chain; in; in = in->in) {
        if (in->store != s || in->id != id) continue;
        c->cut++;
        return true; // It holds itself, which no plain value can: its default there
    }
    if (c->copies++ >= COPIES_MOST) c->too_many = c->failed = true;
    if (c->failed) return true;
    const copied here = {c->chain, s, id};
    c->chain = &here;
    uint8_t *data = purr_alloc_zeroed(1, s->type->size);
    object_at(s, id, data);
    const copy_state before = begin_copy(c, object_where(match ? PURR_IN_MATCH : c->world, s->type), c->copying ? c->there : c->where);
    bool whole = true;
    if (!is_box(tf)) whole = carry_fields(c, tf->decl, ff->decl, to, data);
    else {
        const purr_layout_field *has = boxed(s->type);
        purr_layout_field value = *tf;
        if (has) value = *in_box(s->type, has, ff, &value);
        value.heap = tf->heap;
        if (has && carries(c->to, tf, c->from, &value, true)) whole = carry_field(c, tf, to, &value, data + value.offset);
        else c->failed = true;
    }
    end_copy(c, before);
    free(data);
    c->chain = here.in;
    return whole;
}

// What the old build's object `id` has into the new build's store of its type, under the same number
static void carry_kept(carry *c, new_store *s, const uint32_t id, const placed at)
{
    const old_store *was = s->was;
    const purr_layout_type *t = s->type;
    uint8_t *had = purr_alloc_zeroed(1, was->type->size + 1u), *has = purr_alloc_zeroed(1, t->size + 1u);
    object_at(was, id, had);
    carry_value_at(c, (int32_t)(t - c->to->types), (int32_t)(was->type - c->from->types), has, had, at);
    const purr_layout_field *key = key_of(t), *had_key = key_of(was->type);
    if (key && had_key) memcpy(has + key->offset, had + had_key->offset, sizeof(uint64_t));
    else key_now(c, t, id, has);
    memcpy(s->rows + (size_t)(id - 1u) * t->size, has, t->size);
    s->alive[(id - 1u) / 8u] |= (uint8_t)(1u << ((id - 1u) % 8u));
    free(had);
    free(has);
}

// The objects the old build kept, each under its own number in the new build's store of its type: what they have is carried
// over as any value is. Those of a type the new build keeps no longer are copied out where they're named (carry_object), and
// collections whose places say what their numbers are wait until all of those have been gone through (carry_numbered)
static void carry_stores(carry *c)
{
    const uint32_t types = purr_layout_types_all(c->to);
    for (uint32_t i = 0; i < types; i++) {
        for (uint32_t k = 0; k < c->to->types[i].field_count; k++) {
            const purr_layout_field *f = &c->to->types[i].fields[k];
            const int32_t numbered = purr_layout_numbered_in(f);
            new_store *s = numbered >= 0 && c->differs[numbered] ? store_of(c, f->decl) : NULL;
            if (s) s->numbered = true;
        }
    }
    for (uint32_t i = 0; i < c->store_count; i++) { // Room for all of them first: a field of one can make another's object
        new_store *s = &c->stores[i];
        s->count = s->was ? s->was->count : 0u;
        s->room = (s->count + 63u) & ~63u;
        s->rows = purr_alloc_zeroed((size_t)s->room + 1u, s->type->size ? s->type->size : 1u);
        s->alive = purr_alloc_zeroed((size_t)s->room / 8u + 1u, 1u);
    }
    for (uint32_t i = 0; i < c->store_count; i++) {
        const old_store *was = c->stores[i].was;
        for (uint32_t id = 1; was && !c->stores[i].numbered && id <= was->count; id++) {
            if (had_object(was, id)) carry_kept(c, &c->stores[i], id, (placed){0});
        }
    }
}

// ...which is now: first those a place has said it of, whose own places can say it of more, then those none has
static void carry_numbered(carry *c)
{
    for (int said = 1; said >= 0; said--) {
        for (bool more = true; more;) {
            more = false;
            for (uint32_t i = 0; i < c->store_count; i++) {
                new_store *s = &c->stores[i];
                for (uint32_t id = 1; s->was && s->numbered && id <= s->was->count; id++) {
                    const placed at = place_noted(s, id);
                    if ((said && !at.to) || !had_object(s->was, id) || s->alive[(id - 1u) / 8u] >> ((id - 1u) % 8u) & 1u) continue;
                    carry_kept(c, s, id, at);
                    more = true;
                }
            }
        }
    }
}

// What a list's or a map's elements are in the two builds: the types past the layouts' counts that say so
typedef struct held {
    carry *c;
    const purr_layout_type *to, *from;
} held;

// A field of an element, zeros until now, as one the new build has just made
static void fresh(const carry *c, const purr_layout_field *f, uint8_t *to)
{
    if (f->decl < 0) return;
    if (f->kind == PURR_LAYOUT_INT) { // It numbers things: none of them, which is 0 where no thing has that number
        const purr_layout_numbering *n = &c->to->numberings[f->decl];
        const int32_t none = n->of >= 0 || thing_numbered(n, 0) >= 0 ? -1 : 0;
        memcpy(to, &none, sizeof none);
        return;
    }
    const purr_layout_type *t = &c->to->types[f->decl];
    if (f->kind == PURR_LAYOUT_STRUCT) t->defaults(to);
    for (uint32_t i = 0; f->kind == PURR_LAYOUT_ARRAY && i < f->dim; i++) fresh(c, &t->fields[0], to + (size_t)i * t->size);
}

// The object an entry's key at `at` names, `tf`: a map or a set finds it by a key of its own (purr_objects_key), which the
// build's engine can't look up here
static void tell_key(carry *c, const purr_layout_field *tf, const uint8_t *at)
{
    uint32_t id;
    memcpy(&id, at, sizeof id);
    new_store *const s = id && !(id & c->own) ? store_of(c, tf->decl) : NULL;
    const purr_layout_field *const key = s ? key_of(s->type) : NULL, *const had = key && s->was ? key_of(s->was->type) : NULL;
    if (!key) return;
    const uint32_t store = (uint32_t)(s - c->stores);
    if (c->own) { // Those of the match's: as the old build packed them (purr_objects_lent_pack), and those it had not (lend_now)
        purr_reader r = {.data = had ? s->was->lent : NULL, .size = had && !s->told ? s->was->lent_count * PURR_LENT_BYTES : 0u};
        while (r.at < r.size) {
            const uint32_t one = purr_read_u32(&r);
            (void)purr_read_u64(&r);
            c->binding->carry->object(c->heaps, store, one, purr_read_u64(&r));
        }
        s->told = true;
        for (; s->more_told < s->more_count; s->more_told++) c->binding->carry->object(c->heaps, store, s->more[s->more_told].id, s->more[s->more_told].key);
        return;
    }
    uint64_t of = made_key(c, s->type, id);
    if (had && had_object(s->was, id)) memcpy(&of, old_value(s->was, id, (uint32_t)(had - s->was->type->fields)), sizeof of);
    c->binding->carry->object(c->heaps, store, id, of);
}

// An element of a list or a grid, or an entry of a map (purr_carry_each): false for one whose key is gone
static bool carry_element(void *context, void *to, const void *from)
{
    const held *h = context;
    bool kept = true;
    for (uint32_t i = 0; i < h->to->field_count; i++) {
        const purr_layout_field *tf = &h->to->fields[i];
        const purr_layout_field *ff = find_field(h->from, tf->name);
        uint8_t *at = (uint8_t *)to + tf->offset;
        fresh(h->c, tf, at);
        const bool whole = !ff || carry_field(h->c, tf, at, ff, (const uint8_t *)from + ff->offset);
        fill_field(h->c, tf, at, !ff ? (carried_from){NULL, true} : from_type_of(h->c, ff->kind == tf->kind ? ff->decl : -1));
        if (strcmp(tf->name, "key") != 0) continue;
        kept = whole;
        if (kept && tf->kind == PURR_LAYOUT_OBJECT) tell_key(h->c, tf, at);
    }
    return kept;
}

// Whether a type's values hold text, a list, a map or a grid: handles, which name blocks of a heap. `depth`: how many
// types it may still go through, as one can hold a list of itself
static bool holds_blocks(const purr_layout *l, const purr_layout_type *t, const uint32_t depth)
{
    for (uint32_t i = 0; i < t->field_count; i++) {
        const purr_layout_field *f = &t->fields[i];
        if (f->kind == PURR_LAYOUT_LIST || f->kind == PURR_LAYOUT_MAP || f->kind == PURR_LAYOUT_GRID) return true;
        if (f->kind == PURR_LAYOUT_OBJECT) return true; // (No pack's list holds one)
        if (f->kind == PURR_LAYOUT_PLAIN && strcmp(f->type, "string") == 0) return true;
        const bool in = f->kind == PURR_LAYOUT_STRUCT || f->kind == PURR_LAYOUT_ARRAY;
        if (in && (f->decl < 0 || depth == 0 || holds_blocks(l, &l->types[f->decl], depth - 1u))) return true;
    }
    return false;
}

static purr_grid_shape cells_of(const purr_layout_field *f, const purr_layout_type *cell)
{
    return (purr_grid_shape){cell->size, f->dim & 0xFFu, {f->dim >> 8 & 0xFFu, f->dim >> 16 & 0xFFu, f->dim >> 24}, NULL};
}

// What makes the old world's text, lists, maps and grids again; NULL where one of the worlds has no heap
static const purr_carry_api *carry_api(const carry *c)
{
    return c->binding && c->heap ? c->binding->carry : NULL;
}

// The old world's heaps, open for that: false where they can't be, and then `failed` where that's its bytes' fault
static bool open_heaps(carry *c)
{
    const purr_carry_api *api = carry_api(c);
    if (!api || c->failed) return false;
    if (!c->heaps) {
        c->heaps = api->begin(c->heap, c->heap_size);
        c->failed = !c->heaps || (c->match_heap && !api->beside(c->heaps, c->match_heap, c->match_heap_size));
        if (c->heaps && c->store_count) api->object(c->heaps, c->store_count - 1u, 0u, 0u); // (An entry's key can be of any)
    }
    return !c->failed;
}

// A field that holds many: an array's elements are in it, and any other's in the world's heaps, where the new build's
// engine makes it again from the old world's. Carried as it is where an element is the same bytes in both builds.
static bool carry_held(carry *c, const purr_layout_field *tf, uint8_t *to, const purr_layout_field *ff, const uint8_t *from)
{
    const purr_carry_api *api = carry_api(c);
    const bool array = tf->kind == PURR_LAYOUT_ARRAY;
    const bool same = !c->copying && c->differs && tf->decl >= 0 && !c->differs[tf->decl] && c->types[tf->decl] == ff->decl;
    if (ff->kind != tf->kind || tf->decl < 0 || ff->decl < 0 || same || (!array && !api)) {
        memcpy(to, from, tf->size < ff->size ? tf->size : ff->size);
        return true;
    }
    held h = {c, &c->to->types[tf->decl], &c->from->types[ff->decl]};
    if (array) {
        bool whole = h.to->field_count == 1u && h.from->field_count == 1u;
        for (uint32_t i = 0; h.to->field_count == 1u && h.from->field_count == 1u && i < tf->dim && i < ff->dim; i++) {
            whole = carry_field(c, &h.to->fields[0], to + (size_t)i * h.to->size, &h.from->fields[0], from + (size_t)i * h.from->size)
                 && whole;
        }
        return whole;
    }
    if (!open_heaps(c)) return true;
    const uint32_t where = c->where;
    const bool plain = !holds_blocks(c->from, h.from, 16u);
    const void *way = c->binding->ways[(uint32_t)tf->decl - c->to->type_count];
    bool ok;
    if (tf->kind == PURR_LAYOUT_MAP) {
        purr_map m;
        memcpy(&m, from, sizeof m);
        const purr_layout_field *key = find_field(h.to, "key");
        ok = api->map(c->heaps, &m, where, h.from->size, way, key && strcmp(key->type, "string") == 0, plain, carry_element, &h);
        memcpy(to, &m, sizeof m);
    } else {
        purr_handle at;
        memcpy(&at, from, sizeof at);
        const purr_grid_shape cells = cells_of(ff, h.from);
        ok = tf->kind == PURR_LAYOUT_LIST ? api->list(c->heaps, &at, where, h.from->size, h.to->size, plain, carry_element, &h)
                                          : api->grid(c->heaps, &at, where, &cells, way, carry_element, &h);
        memcpy(to, &at, sizeof at);
    }
    c->failed = !ok;
    return true;
}

static bool enum_differs(const purr_layout_enum *a, const purr_layout_enum *b)
{
    if (a->member_count != b->member_count) return true;
    for (uint32_t i = 0; i < a->member_count; i++) {
        if (a->members[i].value != b->members[i].value || strcmp(a->members[i].name, b->members[i].name) != 0) return true;
    }
    return false;
}

// Whether some number of `from`'s numbering `was` is another in `to`'s `now`
static bool number_differs(const carry *c, const int32_t now, const int32_t was)
{
    const purr_layout_numbering *a = &c->to->numberings[now], *b = &c->from->numberings[was];
    return a->of < 0 ? c->numbers[was].changed : a->step != b->step || (b->of >= 0 && c->numbers[b->of].changed);
}

// Which of a layout's numbered scenes has the type, or NULL
static const purr_layout_numbered *scene_numbered(const purr_layout *l, const int32_t type)
{
    for (uint32_t i = 0; type >= 0 && i < purr_layout_numberings(l); i++) {
        for (uint32_t k = 0; k < l->numberings[i].count; k++) {
            if (l->numberings[i].items[k].type == type) return &l->numberings[i].items[k];
        }
    }
    return NULL;
}

// The old build's type of the new one's `type`: that of its name, or for a scene both builds number that of its key, as what a
// build names a scene can have its number in it
static int32_t type_before(const carry *c, const int32_t type)
{
    const int32_t named = find_type(c->from, c->to->types[type].name);
    const purr_layout_numbered *is = c->to->types[type].scene ? scene_numbered(c->to, type) : NULL;
    for (uint32_t i = 0; is && i < purr_layout_numberings(c->from); i++) {
        const purr_layout_numbering *was = &c->from->numberings[i];
        const numbers *n = &c->numbers[i];
        for (uint32_t k = 0; n->to >= 0 && k < was->count; k++) {
            if (n->things[k].to >= 0 && &c->to->numberings[n->to].items[n->things[k].to] == is) return was->items[k].type;
        }
    }
    return is && scene_numbered(c->from, named) ? -1 : named; // One of its name with another key is another scene
}

// ...and the new build's of the old one's
static int32_t type_now(const carry *c, const int32_t type)
{
    for (uint32_t i = 0; i < c->to->type_count; i++) {
        if (c->types[i] == type) return (int32_t)i;
    }
    return -1;
}

// Whether a value of `to`'s type `now` isn't `from`'s `was` byte for byte, for what the two say of themselves: what
// they hold of other types is gone through after (types_differ)
static bool type_differs(const carry *c, const purr_layout_type *now, const purr_layout_type *was)
{
    if (now->size != was->size || now->field_count != was->field_count) return true;
    for (uint32_t i = 0; i < now->field_count; i++) {
        const purr_layout_field *a = &now->fields[i], *b = &was->fields[i];
        const uint32_t dims = a->kind == PURR_LAYOUT_OBJECT ? (a->dim ^ b->dim) & PURR_LAYOUT_ALWAYS : a->dim ^ b->dim;
        if (strcmp(a->name, b->name) != 0 || strcmp(a->type, b->type) != 0 || a->kind != b->kind || dims
            || a->offset != b->offset || a->size != b->size || a->heap != b->heap) return true;
        if (c->own && a->kind == PURR_LAYOUT_OBJECT && lends(&c->from->types[b->decl])) return true; // (Each place is looked at: stays_lent)
        if (a->kind == PURR_LAYOUT_INT) {
            if (a->decl >= 0 && b->decl >= 0 && number_differs(c, a->decl, b->decl)) return true;
            continue;
        }
        if ((a->decl < 0) != (b->decl < 0)) return true;
        const bool named = a->kind == PURR_LAYOUT_ENUM || a->kind == PURR_LAYOUT_FLAGS;
        if (named && a->decl >= 0 && enum_differs(&c->to->enums[a->decl], &c->from->enums[b->decl])) return true;
    }
    return false;
}

// Works out `differs`, and which type past `from`'s count each past `to`'s is: a type that holds one that differs does too
static void types_differ(carry *c, const uint32_t to_all, const uint32_t from_all)
{
    for (uint32_t i = 0; i < to_all; i++) {
        c->types[i] = -1;
        if (i < c->to->type_count) c->types[i] = type_before(c, (int32_t)i);
        for (uint32_t k = c->from->type_count; i >= c->to->type_count && k < from_all && c->types[i] < 0; k++) {
            if (strcmp(c->from->types[k].name, c->to->types[i].name) == 0) c->types[i] = (int32_t)k;
        }
        if (c->types[i] < 0) c->types[i] = find_object_type(c->from, from_all, c->to->types[i].name);
        c->differs[i] = c->types[i] < 0 || type_differs(c, &c->to->types[i], &c->from->types[c->types[i]]);
    }
    for (bool more = true; more;) {
        more = false;
        for (uint32_t i = 0; i < to_all; i++) {
            const purr_layout_type *t = &c->to->types[i];
            for (uint32_t k = 0; !c->differs[i] && k < t->field_count; k++) {
                const purr_layout_field *f = &t->fields[k];
                if (f->decl < 0 || (f->kind != PURR_LAYOUT_STRUCT && f->kind < PURR_LAYOUT_LIST)) continue;
                if (c->differs[f->decl]) c->differs[i] = more = true;
                const int32_t numbered = purr_layout_numbered_in(f);
                if (numbered >= 0 && c->differs[numbered]) c->differs[i] = more = true; // (Its places are gone through: note_place)
            }
        }
    }
}

// The component of `from`'s archetype `a` that carries over to `to_type`, or
// NULL.
static const purr_layout_place *old_component(const carry *c, const purr_layout_archetype *a, const int32_t to_type)
{
    const int32_t from_type = c->types[to_type];
    for (uint32_t i = 0; from_type >= 0 && i < a->component_count; i++) {
        if (a->components[i].type == from_type) return &a->components[i];
    }
    return NULL;
}

// Where the entities of `from`'s archetype `a` go: the new archetype with the
// components of theirs the new build has, or -1.
// Whether the new build keeps the component at `p` as part of its archetypes
// (a sparse one in the new build is a row's own, so it tells no archetype apart).
static bool solid_kept(const carry *c, const purr_layout_world *tw, const purr_layout_place *p)
{
    const int32_t to_type = type_now(c, p->type);
    if (to_type < 0) return false;
    for (uint32_t k = 0; k < tw->archetype_count; k++) {
        const purr_layout_archetype *b = &tw->archetypes[k];
        for (uint32_t i = 0; i < b->component_count; i++) {
            if (b->components[i].type == to_type) return !b->components[i].sparse;
        }
    }
    return true;
}

static int32_t new_archetype(const carry *c, const purr_layout_world *tw, const purr_layout_archetype *a)
{
    uint32_t kept = 0; // Its components the new build keeps as parts of archetypes
    for (uint32_t i = 0; i < a->component_count; i++) kept += solid_kept(c, tw, &a->components[i]);
    for (uint32_t k = 0; k < tw->archetype_count; k++) {
        const purr_layout_archetype *b = &tw->archetypes[k];
        uint32_t solid = 0;
        bool all = true;
        for (uint32_t i = 0; all && i < b->component_count; i++) {
            if (b->components[i].sparse) continue; // A row's own: there whether the old entity had it or not
            solid++;
            all = old_component(c, a, b->components[i].type) != NULL;
        }
        if (all && solid == kept) return (int32_t)k;
    }
    return -1;
}

// The scene component of `a`'s entities, when the new build has no scene of
// that name or nowhere to keep them: the scene is gone, and `name` is what it was.
static bool lost_scene(const carry *c, const purr_layout_world *tw, const purr_layout_archetype *a, char *name, const size_t size)
{
    for (uint32_t i = 0; i < a->component_count; i++) {
        const purr_layout_type *t = &c->from->types[a->components[i].type];
        if (!t->scene) continue;
        const int32_t now = type_now(c, a->components[i].type);
        if (now >= 0 && c->to->types[now].scene && new_archetype(c, tw, a) >= 0) continue;
        const purr_layout_numbered *is = scene_numbered(c->from, a->components[i].type);
        size_t n = 0;
        const char *said = is ? line_name(is->keys, &n) : "";
        snprintf(name, size, "%.*s", n ? (int)n : (int)strlen(t->name), n ? said : t->name);
        return true;
    }
    return false;
}

// An archetype's columns, as a world's bytes have them (purr/table.h): the
// entity, the scene each is in, then its components' lanes (each component
// `purr_lane_width` bytes at a time, from the column its place says), each
// column's values one after another.
// Its columns: a presence byte first, for a sparse one.
static uint32_t lanes_of(const purr_layout *l, const purr_layout_place *p)
{
    const uint32_t size = l->types[p->type].size;
    return (p->sparse ? 1u : 0u) + size / purr_lane_width(size);
}

// Whether column `column` of the archetype is `p`'s presence byte.
static bool is_presence(const purr_layout_place *p, const uint32_t column)
{
    return p->sparse && column == p->offset;
}

static uint32_t column_count(const purr_layout *l, const purr_layout_archetype *a)
{
    uint32_t count = 1u + (a->scenes ? 1u : 0u);
    for (uint32_t i = 0; i < a->component_count; i++) count += lanes_of(l, &a->components[i]);
    return count;
}

// The component whose lanes take in column `column`, or NULL.
static const purr_layout_place *component_at(const purr_layout *l, const purr_layout_archetype *a, const uint32_t column)
{
    for (uint32_t i = 0; i < a->component_count; i++) {
        const purr_layout_place *p = &a->components[i];
        if (column >= p->offset && column < p->offset + lanes_of(l, p)) return p;
    }
    return NULL;
}

static uint32_t column_size(const purr_layout *l, const purr_layout_archetype *a, const uint32_t column)
{
    if (column == 0 || (a->scenes && column == 1)) return (uint32_t)sizeof(purr_entity);
    const purr_layout_place *p = component_at(l, a, column);
    if (!p) return 0u;
    return is_presence(p, column) ? 1u : purr_lane_width(l->types[p->type].size);
}

static uint64_t row_size(const purr_layout *l, const purr_layout_archetype *a)
{
    uint64_t size = 0;
    for (uint32_t k = 0; k < column_count(l, a); k++) size += column_size(l, a, k);
    return size;
}

// Where row `row` of column `column` is in an archetype's `count` rows.
static const uint8_t *cell(const purr_layout *l, const purr_layout_archetype *a, const uint8_t *rows,
                           const uint32_t count, const uint32_t column, const uint32_t row)
{
    uint64_t at = 0;
    for (uint32_t k = 0; k < column; k++) at += (uint64_t)count * column_size(l, a, k);
    return rows + at + (uint64_t)row * column_size(l, a, column);
}

// Whether row `row` is a hole an entity left (purr_table_remove): its entity is the null one.
static bool gone(const purr_layout *l, const purr_layout_archetype *a, const uint8_t *rows, const uint32_t count, const uint32_t row)
{
    purr_entity e;
    memcpy(&e, cell(l, a, rows, count, 0, row), sizeof e);
    return purr_row_gone(&e);
}

// Row `row`'s component at `p`, gathered from its lanes (after its presence
// byte, for a sparse one) into `value`.
static void gather(const purr_layout *l, const purr_layout_archetype *a, const uint8_t *rows, const uint32_t count,
                   const purr_layout_place *p, const uint32_t row, uint8_t *value)
{
    const uint32_t width = purr_lane_width(l->types[p->type].size);
    const uint32_t first = p->offset + (p->sparse ? 1u : 0u);
    for (uint32_t k = 0; k < lanes_of(l, p) - (p->sparse ? 1u : 0u); k++) {
        memcpy(value + k * width, cell(l, a, rows, count, first + k, row), width);
    }
}

// Whether row `row` has the component at `p`: a sparse one by its presence byte, any other always.
static bool present(const purr_layout *l, const purr_layout_archetype *a, const uint8_t *rows, const uint32_t count,
                    const purr_layout_place *p, const uint32_t row)
{
    return !p->sparse || *cell(l, a, rows, count, p->offset, row) != 0;
}

// The new bytes, `n` more of them.
static uint8_t *take(purr_writer *w, const uint32_t n)
{
    uint8_t *at = w->data + w->size;
    w->size += n;
    return at;
}

// What's read of the old world's bytes.
typedef struct old_world {
    purr_entities entities;
    const uint8_t **rows; // Each archetype's
    uint32_t *counts;
    const uint8_t **task_rows; // Each table of tasks'
    uint32_t *task_counts;
    const uint8_t **attached_rows; // Each table of local fields': its entities, then their values
    uint32_t *attached_counts;
    const uint8_t **resident_parts; // Each resident's canonical bytes, with their kind and size before them
    uint32_t *resident_sizes;
    old_store *stores; // Its objects, each store's of `store_count`
    uint32_t store_count;
    const uint8_t *heap;  // Its heap's bytes, the rest of them
    uint32_t heap_size;
    uint32_t commands; // The local world's: how many were waiting to be sent, which go to no other layout
} old_world;

static void free_old(old_world *w)
{
    purr_entities_free(&w->entities);
    free(w->rows);
    free(w->counts);
    free(w->task_rows);
    free(w->task_counts);
    free(w->attached_rows);
    free(w->attached_counts);
    free(w->resident_parts);
    free(w->resident_sizes);
    for (uint32_t i = 0; i < w->store_count; i++) {
        free(w->stores[i].alive);
        free(w->stores[i].before);
        free(w->stores[i].columns);
    }
    free(w->stores);
}

// How many of a world's `attached` are tables of local fields: its stores of objects come after those
static uint32_t field_tables(const purr_layout_world *w)
{
    uint32_t n = 0;
    while (n < w->attached_count && w->attached[n].offset != PURR_LAYOUT_STORE) n++;
    return n;
}

// The old table of local fields that `p`'s carries over from: the one of the
// type of the same name ("<Component> local"), or -1.
static int32_t old_attached(const carry *c, const purr_layout_world *fw, const purr_layout_place *p)
{
    for (uint32_t i = 0; i < field_tables(fw) && c->types[p->type] >= 0; i++) {
        if (fw->attached[i].type == c->types[p->type]) return (int32_t)i;
    }
    return -1;
}

// The old table of tasks that `t` carries over from: one of the same name,
// whose code and frame are the same, or -1.
static int32_t old_tasks(const purr_layout_world *fw, const purr_layout_tasks *t)
{
    for (uint32_t i = 0; i < fw->task_count; i++) {
        if (strcmp(fw->tasks[i].name, t->name) == 0 && fw->tasks[i].size == t->size) return (int32_t)i;
    }
    return -1;
}

// A function whose waiting tasks were dropped, added to those the migration names. A table of tasks is named by its
// function and a fingerprint of its code and frame ("Burn 0123456789ABCDEF"; one of several of a name with its
// parameters' types, "Burn(int) ..."): what is before the last space is what a developer wrote
static void name_dropped(purr_migration *m, const char *table)
{
    const char *end = strrchr(table, ' ');
    name_one(m->tasks_named, sizeof m->tasks_named, table, end ? (size_t)(end - table) : strlen(table));
}

// The old resident `name` carries over from: the one of the same name, or -1.
static int32_t old_resident(const purr_layout_world *fw, const char *name)
{
    for (uint32_t i = 0; i < fw->resident_count; i++) {
        if (strcmp(fw->residents[i], name) == 0) return (int32_t)i;
    }
    return -1;
}

// A store of objects, as purr_objects_pack wrote it
static bool read_store(purr_reader *r, old_store *s)
{
    s->count = purr_read_u32(r);
    s->collect_at = purr_read_u32(r);
    if (r->failed || s->count >= PURR_STORE_KEPT) return false; // (More than a number has room for)
    const uint32_t words = (s->count + 63u) / 64u, chunks = (s->count + PURR_STORE_CHUNK - 1u) / PURR_STORE_CHUNK;
    const uint8_t *const some = chunks > 1u ? purr_read_bytes(r, (chunks + 63u) / 64u * 8u) : NULL;
    s->alive = calloc(words + 1u, sizeof *s->alive);
    s->before = calloc(words + 1u, sizeof *s->before);
    s->columns = calloc(s->type->field_count + 1u, sizeof *s->columns);
    if (r->failed || !s->alive || !s->before || !s->columns) return false;
    for (uint32_t c = 0; c < chunks; c++) {
        if (some && !(some[c / 8u] >> (c % 8u) & 1u)) continue;
        const uint32_t first = c * PURR_STORE_BITMAP_WORDS, left = words - first;
        const uint32_t bytes = (left < PURR_STORE_BITMAP_WORDS ? left : PURR_STORE_BITMAP_WORDS) * 8u;
        const uint8_t *const bits = purr_read_bytes(r, bytes);
        if (r->failed) return false;
        memcpy(s->alive + first, bits, bytes);
    }
    if (s->count % 64u) s->alive[words - 1u] &= (UINT64_C(1) << s->count % 64u) - 1u;
    uint32_t objects = 0u;
    for (uint32_t w = 0; w < words; w++) {
        s->before[w] = objects;
        objects += (uint32_t)__builtin_popcountll(s->alive[w]);
    }
    for (uint32_t i = 0; i < s->type->field_count; i++) {
        const uint64_t bytes = (uint64_t)objects * s->type->fields[i].size;
        if (r->failed || bytes > r->size - r->at) return false;
        s->columns[i] = purr_read_bytes(r, (uint32_t)bytes);
    }
    return !r->failed;
}

static bool read_old(const purr_layout *l, const purr_layout_world *fw, const uint8_t *from, const uint32_t size,
                     old_world *w, purr_migration *m)
{
    w->rows = calloc(fw->archetype_count ? fw->archetype_count : 1u, sizeof *w->rows);
    w->counts = calloc(fw->archetype_count ? fw->archetype_count : 1u, sizeof *w->counts);
    w->task_rows = calloc(fw->task_count ? fw->task_count : 1u, sizeof *w->task_rows);
    w->task_counts = calloc(fw->task_count ? fw->task_count : 1u, sizeof *w->task_counts);
    w->attached_rows = calloc(fw->attached_count ? fw->attached_count : 1u, sizeof *w->attached_rows);
    w->attached_counts = calloc(fw->attached_count ? fw->attached_count : 1u, sizeof *w->attached_counts);
    w->resident_parts = calloc(fw->resident_count ? fw->resident_count : 1u, sizeof *w->resident_parts);
    w->resident_sizes = calloc(fw->resident_count ? fw->resident_count : 1u, sizeof *w->resident_sizes);
    const uint32_t attached = field_tables(fw), stores = fw->attached_count - attached;
    w->stores = calloc(stores + 1u, sizeof *w->stores);
    if (!w->rows || !w->counts || !w->task_rows || !w->task_counts || !w->attached_rows || !w->attached_counts || !w->resident_parts
        || !w->resident_sizes || !w->stores) {
        snprintf(m->failed, sizeof m->failed, "there wasn't enough memory");
        return false;
    }
    purr_reader r = {from, size, fw->size, size < fw->size};
    // The commands waiting to be sent come first (purr_layout_world.outbox), each its channel, its size and its
    // bytes. They are the old build's wire values, which no other layout has a translation of: read past, and
    // counted, as the session lets go of its own (purr_session_migrate)
    const uint32_t waiting = fw->outbox && !r.failed ? purr_read_varint(&r) : 0u;
    for (uint32_t i = 0; i < waiting && !r.failed; i++) {
        (void)purr_read_varint(&r);
        const uint32_t bytes = purr_read_varint(&r);
        if (!r.failed) (void)purr_read_bytes(&r, bytes);
    }
    w->commands = r.failed ? 0u : waiting;
    bool ok = !r.failed && purr_entities_unpack(&w->entities, &r);
    for (uint32_t a = 0; ok && a < fw->archetype_count; a++) {
        w->counts[a] = purr_read_u32(&r);
        const uint64_t bytes = (uint64_t)w->counts[a] * row_size(l, &fw->archetypes[a]);
        ok = !r.failed && bytes <= r.size - r.at;
        if (ok) w->rows[a] = purr_read_bytes(&r, (uint32_t)bytes);
    }
    const uint32_t commands = ok ? purr_read_u32(&r) : 0u;
    ok = ok && !r.failed;
    if (ok && commands) {
        snprintf(m->failed, sizeof m->failed, "it had changes waiting to be applied");
        return false;
    }
    for (uint32_t t = 0; ok && t < fw->task_count; t++) {
        w->task_counts[t] = purr_read_u32(&r);
        const uint64_t bytes = (uint64_t)w->task_counts[t] * fw->tasks[t].size;
        ok = !r.failed && bytes <= r.size - r.at;
        if (ok) w->task_rows[t] = purr_read_bytes(&r, (uint32_t)bytes);
    }
    for (uint32_t t = 0; ok && t < attached; t++) {
        w->attached_counts[t] = purr_read_u32(&r);
        const uint64_t bytes = (uint64_t)w->attached_counts[t]
                             * (sizeof(purr_entity) + l->types[fw->attached[t].type].size);
        ok = !r.failed && bytes <= r.size - r.at;
        if (ok) w->attached_rows[t] = purr_read_bytes(&r, (uint32_t)bytes);
    }
    for (uint32_t t = 0; ok && t < fw->resident_count; t++) { // Its kind, its size, its bytes
        const uint32_t start = r.at;
        (void)purr_read_u64(&r);
        const uint32_t bytes = purr_read_u32(&r);
        ok = !r.failed && bytes <= r.size - r.at;
        if (ok) {
            purr_read_bytes(&r, bytes);
            w->resident_parts[t] = from + start;
            w->resident_sizes[t] = r.at - start;
        }
    }
    for (uint32_t t = 0; ok && t < stores; t++) {
        w->store_count = t + 1u;
        w->stores[t].type = &l->types[fw->attached[attached + t].type];
        ok = read_store(&r, &w->stores[t]);
    }
    for (uint32_t t = 0; ok && fw == &l->local && t < stores; t++) {
        old_store *const s = &w->stores[t];
        s->lent_count = purr_read_u32(&r);
        ok = !r.failed && (uint64_t)s->lent_count * PURR_LENT_BYTES <= r.size - r.at;
        if (ok) s->lent = purr_read_bytes(&r, s->lent_count * PURR_LENT_BYTES);
    }
    w->heap = from + r.at;
    w->heap_size = ok ? size - r.at : 0u;
    if (!ok || (!fw->heap && w->heap_size)) {
        snprintf(m->failed, sizeof m->failed, "its data isn't a valid world of the old build");
        return false;
    }
    return true;
}

static bool identity_layout_fits(const purr_layout_world *w)
{
    if (w->identity_clock && (w->identity_clock > w->size || sizeof(uint64_t) > w->size - w->identity_clock)) return false;
    if (w->main_occurrence && (w->main_occurrence > w->size || sizeof(uint64_t) > w->size - w->main_occurrence)) return false;
    if ((!w->lifecycle_occurrences) != (!w->lifecycle_count)) return false;
    return !w->lifecycle_count || (uint64_t)w->lifecycle_occurrences + (uint64_t)w->lifecycle_count * sizeof(uint64_t) <= w->size;
}

// An entity a prefab offers a Transform (purr/layout.h) that the old build made in a way the new build never
// does, of the match's or of the local world's (`local`, whose names begin so): NULL where there's none.
// `*without`: the old build made it without the Transform, and the new one always makes it with one. Both builds'
// are in the order of their names.
static const purr_layout_offered *offered_otherwise(const purr_layout *from, const purr_layout *to, const bool local,
                                                    bool *without)
{
    uint32_t t = 0;
    for (uint32_t f = 0; f < from->offered_count && t < to->offered_count; f++) {
        const purr_layout_offered *old = &from->offered[f];
        if ((strncmp(old->name, "local ", 6) == 0) != local) continue;
        while (t < to->offered_count && strcmp(to->offered[t].name, old->name) < 0) t++;
        if (t == to->offered_count) break;
        const purr_layout_offered *now = &to->offered[t];
        if (strcmp(now->name, old->name) != 0) continue; // The new build's prefabs have no entity of that name
        *without = old->dropped && !now->dropped;
        if (*without || (old->kept && !now->kept)) return old;
    }
    return NULL;
}

static const uint32_t *archetype_numbers(const purr_layout_world *w)
{
    return w->bound ? w->binding->archetype_numbers : w->archetype_numbers;
}

// `match`, `match_size`: for the local state, the match it was shown with, packed by the old build, or NULL
static bool migrate(const purr_layout *from_layout, const purr_layout_world *fw, const void *from_bytes,
                    const uint32_t from_size, const purr_layout *to_layout, const purr_layout_world *tw, void **to_bytes,
                    uint32_t *to_size, purr_migration *m, const bool forced, const void *match, const uint32_t match_size)
{
    const uint8_t *from = from_bytes;
    *m = (purr_migration){0};
    *to_bytes = NULL;
    *to_size = 0;
    if (!identity_layout_fits(fw) || !identity_layout_fits(tw)
        || (tw->identity_clock && !fw->identity_clock) || (tw->lifecycle_count && !fw->lifecycle_count)
        || (tw->main_occurrence && !fw->main_occurrence)) {
        snprintf(m->failed, sizeof m->failed, "the two builds number entities differently");
        return false;
    }
    // An entity keeps the Transform its prefab offers only where its build's code can reach it. One the old build
    // made without can't be given it back, and one made with it may have nowhere to go: the world isn't carried.
    // Forced, it is, as it's found: without the Transforms, and without the entities that have nowhere to go
    bool without = false;
    const purr_layout_offered *other = forced ? NULL : offered_otherwise(from_layout, to_layout, fw == &from_layout->local, &without);
    if (other) {
        snprintf(m->failed, sizeof m->failed,
                 without ? "the new build uses the Transform of %s, but the old build's entities don't have one"
                         : "the new build doesn't use the Transform of %s, but the old build's entities have one",
                 other->name + (strncmp(other->name, "local ", 6) == 0 ? 6 : 0));
        return false;
    }
    old_world old = {0}, beside = {0}, after = {0};
    void *match_after = NULL;
    const uint32_t to_all = purr_layout_types_all(to_layout), from_all = purr_layout_types_all(from_layout);
    carry c = {.from = from_layout, .to = to_layout, .types = calloc(to_all + 1u, sizeof(int32_t)), .wholes = calloc(to_all + 1u, sizeof(whole *)),
               .differs = calloc(to_all + 1u, sizeof(bool)), .world = tw == &to_layout->local ? PURR_IN_LOCAL : PURR_IN_MATCH, .m = m};
    if (tw->bound) c.binding = tw->binding;
    if (tw == &to_layout->local) c.own = PURR_STORE_LOCAL;
    const uint32_t attached_count = field_tables(tw), store_count = tw->attached_count - attached_count;
    c.stores = calloc(store_count + 1u, sizeof *c.stores);
    uint32_t *counts = calloc(tw->archetype_count ? tw->archetype_count : 1u, sizeof *counts);
    int32_t *goes = calloc(fw->archetype_count ? fw->archetype_count : 1u, sizeof *goes);
    uint32_t largest = 1; // A component's value, whole, on its way between lanes
    for (uint32_t i = 0; i < from_layout->type_count; i++) largest = from_layout->types[i].size > largest ? from_layout->types[i].size : largest;
    for (uint32_t i = 0; i < to_layout->type_count; i++) largest = to_layout->types[i].size > largest ? to_layout->types[i].size : largest;
    uint8_t *old_value = malloc(largest);
    uint8_t *new_value = malloc(largest);
    bool ok = c.types && c.wholes && c.differs && c.stores && counts && goes && old_value && new_value && read_numbers(&c);
    if (!ok) snprintf(m->failed, sizeof m->failed, "there wasn't enough memory");
    ok = ok && read_old(from_layout, fw, from, from_size, &old, m);
    if (ok && match && old.store_count) {
        ok = read_old(from_layout, &from_layout->match, match, match_size, &beside, m);
        c.match_stores = beside.stores;
        c.match_store_count = beside.store_count;
        c.match_heap = ok && from_layout->match.heap ? beside.heap : NULL;
        c.match_heap_size = beside.heap_size;
        // Every machine carries the match over the same way: this is what the new build goes on with
        purr_migration done;
        uint32_t size = 0;
        if (ok && migrate(from_layout, &from_layout->match, match, match_size, to_layout, &to_layout->match, &match_after, &size, &done, forced, NULL, 0u)
            && read_old(to_layout, &to_layout->match, match_after, size, &after, &done)) {
            c.after = after.stores;
            c.after_count = after.store_count;
        }
    }
    uint64_t identity_clock = 0;
    if (ok && tw->identity_clock) {
        memcpy(&identity_clock, from + fw->identity_clock, sizeof identity_clock);
        if (!identity_clock) {
            snprintf(m->failed, sizeof m->failed, "its entity numbering is invalid");
            ok = false;
        }
    }
    if (ok) types_differ(&c, to_all, from_all);
    if (!c.own) c.now = (uint32_t)identity_clock ? (uint32_t)identity_clock : 1u;
    c.heap = tw->heap && fw->heap ? old.heap : NULL;
    c.heap_size = old.heap_size;
    c.old_stores = old.stores;
    c.old_store_count = old.store_count;
    for (uint32_t k = 0; ok && k < store_count; k++) {
        const int32_t type = tw->attached[attached_count + k].type;
        c.stores[k].type = &to_layout->types[type];
        for (uint32_t t = 0; t < old.store_count; t++) {
            if (c.types[type] >= 0 && old.stores[t].type == &from_layout->types[c.types[type]]) c.stores[k].was = &old.stores[t];
        }
        c.store_count = k + 1u;
    }
    // This machine's own copies of the game's constants say they're that where its objects say which each is
    // (PURR_STORE_FIXED): from a build whose objects said nothing, the constants are made again
    bool unsaid = false;
    for (uint32_t k = 0; c.own && k < c.store_count; k++) unsaid |= c.stores[k].was && lends(c.stores[k].type) && !lends(c.stores[k].was->type);
    for (uint32_t k = 0; unsaid && k < c.store_count; k++) {
        if (strcmp(c.stores[k].type->name, "PurrConstantObjects#object") == 0) c.stores[k].was = NULL;
    }

    // A scene that's gone takes the match with it, or forced, its entities alone
    bool *lost = calloc(fw->archetype_count ? fw->archetype_count : 1u, sizeof *lost);
    if (ok && !lost) {
        snprintf(m->failed, sizeof m->failed, "there wasn't enough memory");
        ok = false;
    }
    for (uint32_t a = 0; ok && a < fw->archetype_count; a++) {
        char scene[64];
        if (!old.counts[a] || !lost_scene(&c, tw, &fw->archetypes[a], scene, sizeof scene)) continue;
        if (forced) {
            lost[a] = true;
            if (!m->scene_dropped[0]) snprintf(m->scene_dropped, sizeof m->scene_dropped, "%s", scene);
        } else {
            snprintf(m->failed, sizeof m->failed, "the scene %s is gone", scene);
            ok = false;
        }
    }

    // Forced, the entities in a scene that's gone go with it: the scenes' own entities, and each row whose scene is
    // one of them (dropped row by row, `dropped` from each archetype's `first`)
    uint32_t *first = calloc(fw->archetype_count + 1u, sizeof *first);
    purr_entity *scenes_gone = NULL;
    uint32_t scenes_gone_count = 0;
    if (ok && !first) {
        snprintf(m->failed, sizeof m->failed, "there wasn't enough memory");
        ok = false;
    }
    for (uint32_t a = 0; ok && a < fw->archetype_count; a++) {
        first[a + 1u] = first[a] + old.counts[a];
        if (lost[a]) scenes_gone_count += old.counts[a];
    }
    bool *dropped = ok ? calloc(first[fw->archetype_count] + 1u, sizeof *dropped) : NULL;
    if (ok && scenes_gone_count) scenes_gone = calloc(scenes_gone_count, sizeof *scenes_gone);
    if (ok && (!dropped || (scenes_gone_count && !scenes_gone))) {
        snprintf(m->failed, sizeof m->failed, "there wasn't enough memory");
        ok = false;
    }
    scenes_gone_count = 0;
    for (uint32_t a = 0; ok && a < fw->archetype_count; a++) {
        for (uint32_t row = 0; lost[a] && row < old.counts[a]; row++) {
            memcpy(&scenes_gone[scenes_gone_count++], cell(from_layout, &fw->archetypes[a], old.rows[a], old.counts[a], 0, row),
                   sizeof(purr_entity));
        }
    }
    for (uint32_t a = 0; ok && scenes_gone_count && a < fw->archetype_count; a++) {
        const purr_layout_archetype *fa = &fw->archetypes[a];
        for (uint32_t row = 0; !lost[a] && fa->scenes && row < old.counts[a]; row++) {
            purr_entity scene;
            memcpy(&scene, cell(from_layout, fa, old.rows[a], old.counts[a], 1, row), sizeof scene);
            for (uint32_t s = 0; s < scenes_gone_count && !dropped[first[a] + row]; s++)
                dropped[first[a] + row] = !purr_entity_is_null(scene) && purr_entity_equal(scene, scenes_gone[s]);
        }
    }

    // Entities keep their IDs, and go to the storage for their components, in
    // the order of the old archetypes and their rows
    for (uint32_t a = 0; ok && a < fw->archetype_count; a++) {
        const purr_layout_archetype *fa = &fw->archetypes[a];
        goes[a] = lost[a] ? -1 : new_archetype(&c, tw, fa);
        for (uint32_t row = 0; row < old.counts[a]; row++) {
            purr_entity e;
            memcpy(&e, cell(from_layout, fa, old.rows[a], old.counts[a], 0, row), sizeof e);
            if (purr_row_gone(&e)) continue; // A hole: no entity, and no row in the new world
            if (goes[a] < 0 || dropped[first[a] + row]) {
                purr_entity_destroy(&old.entities, e);
                m->entities_dropped++;
            } else {
                // Located by the archetype's number among the game's, which a world's own archetypes needn't start at
                const uint32_t *numbers = archetype_numbers(tw);
                const uint32_t number = numbers ? numbers[goes[a]] : (uint32_t)goes[a];
                purr_entity_set_location(&old.entities, e, (purr_location){number, counts[goes[a]]++});
            }
        }
    }

    // Tasks carry over to tables of the same name; the rest are dropped
    for (uint32_t t = 0; ok && t < fw->task_count; t++) {
        bool kept = false;
        for (uint32_t k = 0; k < tw->task_count && !kept; k++) kept = old_tasks(fw, &tw->tasks[k]) == (int32_t)t;
        if (kept || !old.task_counts[t]) continue;
        m->tasks_dropped += old.task_counts[t];
        name_dropped(m, fw->tasks[t].name);
    }

    // The new world's bytes (see purr_world_pack): its struct, the entities, the
    // tables, an empty queue, the tasks and the heap as it was
    // Its first heap's asset dictionary's count, then what it's handed out, its free lists and what's pending
    // (purr_heap_pack), and how many more heaps follow: none (purr_heaps_pack)
    const uint32_t empty_heap = (uint32_t)(sizeof(uint32_t) + sizeof(uint64_t) * (2u + PURR_HEAP_CLASSES) + sizeof(uint32_t));
    uint64_t size = tw->size + (tw->outbox ? 1u : 0u) + (ok ? purr_entities_packed_size(&old.entities) : 0u) + 4u;
    for (uint32_t k = 0; k < tw->archetype_count; k++) size += 4u + (uint64_t)counts[k] * row_size(to_layout, &tw->archetypes[k]);
    for (uint32_t k = 0; ok && k < tw->task_count; k++) {
        const int32_t t = old_tasks(fw, &tw->tasks[k]);
        size += 4u + (t >= 0 ? (uint64_t)old.task_counts[t] * tw->tasks[k].size : 0u);
    }
    for (uint32_t k = 0; ok && k < attached_count; k++) {
        const int32_t t = old_attached(&c, fw, &tw->attached[k]);
        const uint64_t row = sizeof(purr_entity) + to_layout->types[tw->attached[k].type].size;
        size += 4u + (t >= 0 ? old.attached_counts[t] * row : 0u);
    }
    for (uint32_t k = 0; ok && k < tw->resident_count; k++) {
        const int32_t t = old_resident(fw, tw->residents[k]);
        size += t >= 0 ? old.resident_sizes[t] : 12u;
    }
    uint8_t *to = ok && size <= UINT32_MAX ? calloc(1, (size_t)size) : NULL;
    if (ok && !to) {
        snprintf(m->failed, sizeof m->failed, "there wasn't enough memory");
        ok = false;
    }
    if (!ok) {
        free_old(&old);
        free_old(&beside);
        free_old(&after);
        free(match_after);
        free(c.types);
        free_wholes(&c, to_all);
        free(c.differs);
        free(c.stores);
        free_numbers(&c);
        free(counts);
        free(goes);
        free(lost);
        free(first);
        free(dropped);
        free(scenes_gone);
        free(old_value);
        free(new_value);
        return false;
    }
    purr_writer w = {to, (uint32_t)size, tw->size, false, false};
    if (tw->identity_clock) memcpy(to + tw->identity_clock, &identity_clock, sizeof identity_clock);
    if (tw->main_occurrence) memcpy(to + tw->main_occurrence, from + fw->main_occurrence, sizeof(uint64_t));
    if (tw->lifecycle_count) {
        const uint32_t count = fw->lifecycle_count < tw->lifecycle_count ? fw->lifecycle_count : tw->lifecycle_count;
        memcpy(to + tw->lifecycle_occurrences, from + fw->lifecycle_occurrences, (size_t)count * sizeof(uint64_t));
    }

    carry_stores(&c);
    for (uint32_t i = 0; i < tw->singleton_count; i++) {
        const purr_layout_place *ts = &tw->singletons[i];
        const purr_layout_place *fs = NULL;
        for (uint32_t k = 0; k < fw->singleton_count && c.types[ts->type] >= 0; k++) {
            if (fw->singletons[k].type == c.types[ts->type]) fs = &fw->singletons[k];
        }
        carry_value(&c, ts->type, fs ? fs->type : -1, to + ts->offset, fs ? from + fs->offset : NULL);
    }

    // The input, whatever its name
    if (tw->input >= 0) {
        const uint32_t input = to_layout->types[tw->input].size;
        const uint32_t old_input = fw->input >= 0 ? from_layout->types[fw->input].size : 0u;
        // The players' by index, and the server's, the slot after theirs in
        // each: a build that takes another number of players has it elsewhere
        const uint32_t server = tw->input_count ? tw->input_count - 1u : 0u;
        const uint32_t old_server = fw->input >= 0 && fw->input_count ? fw->input_count - 1u : 0u;
        for (uint32_t i = 0; i < tw->input_count; i++) {
            const uint32_t at = i == server ? old_server : i;
            const bool had = fw->input >= 0 && fw->input_count && (i == server || i < old_server);
            carry_value(&c, tw->input, fw->input, to + tw->inputs + i * input, had ? from + fw->inputs + at * old_input : NULL);
            carry_value(&c, tw->input, fw->input, to + tw->previous + i * input,
                        had ? from + fw->previous + at * old_input : NULL);
        }
    }

    if (tw->outbox) purr_write_varint(&w, 0); // No command waiting to be sent: the old build's were its own
    m->commands_dropped = old.commands;
    purr_entities_pack(&old.entities, &w);

    for (uint32_t k = 0; k < tw->archetype_count; k++) {
        const purr_layout_archetype *ta = &tw->archetypes[k];
        purr_write_u32(&w, counts[k]);
        // Its columns, each `counts[k]` values from `column` on: the entities, the scenes they're in, then each
        // component's, whose whole value is carried over once and goes to its lanes
        for (uint32_t i = 0; i < (ta->scenes ? 2u : 1u); i++) {
            for (uint32_t a = 0; a < fw->archetype_count; a++) {
                if (goes[a] != (int32_t)k) continue;
                const purr_layout_archetype *fa = &fw->archetypes[a];
                for (uint32_t row = 0; row < old.counts[a]; row++) {
                    if (gone(from_layout, fa, old.rows[a], old.counts[a], row) || dropped[first[a] + row]) continue;
                    uint8_t *value = take(&w, sizeof(purr_entity));
                    if (i == 0 || fa->scenes) memcpy(value, cell(from_layout, fa, old.rows[a], old.counts[a], i, row), sizeof(purr_entity));
                }
            }
        }
        for (uint32_t i = 0; i < ta->component_count; i++) {
            const purr_layout_place *tc = &ta->components[i];
            const uint32_t size = to_layout->types[tc->type].size, width = purr_lane_width(size), lanes = size / width;
            uint8_t *there = take(&w, counts[k] * ((tc->sparse ? 1u : 0u) + size)); // Zeros: a sparse one it hasn't
            uint32_t at = 0;
            for (uint32_t a = 0; a < fw->archetype_count; a++) {
                if (goes[a] != (int32_t)k) continue;
                const purr_layout_archetype *fa = &fw->archetypes[a];
                const purr_layout_place *fc = old_component(&c, fa, tc->type);
                for (uint32_t row = 0; row < old.counts[a]; row++) {
                    if (gone(from_layout, fa, old.rows[a], old.counts[a], row) || dropped[first[a] + row]) continue;
                    const uint32_t to_row = at++;
                    const bool had = fc && present(from_layout, fa, old.rows[a], old.counts[a], fc, row);
                    if (!had && tc->sparse) continue;
                    if (had) gather(from_layout, fa, old.rows[a], old.counts[a], fc, row, old_value);
                    carry_value(&c, tc->type, had ? fc->type : -1, new_value, had ? old_value : NULL);
                    if (tc->sparse) there[to_row] = 1u; // Its presence
                    uint8_t *values = there + (tc->sparse ? counts[k] : 0u);
                    for (uint32_t lane = 0; lane < lanes; lane++) {
                        memcpy(values + ((size_t)lane * counts[k] + to_row) * width, new_value + (size_t)lane * width, width);
                    }
                }
            }
        }
    }
    purr_write_u32(&w, 0); // No changes waiting
    for (uint32_t k = 0; k < tw->task_count; k++) {
        const int32_t t = old_tasks(fw, &tw->tasks[k]);
        purr_write_u32(&w, t >= 0 ? old.task_counts[t] : 0u);
        if (t >= 0) purr_write_bytes(&w, old.task_rows[t], old.task_counts[t] * tw->tasks[k].size);
    }
    // The tasks' order, and the frames local ones count, go on from where they were
    if (tw->task_count && fw->task_count) {
        memcpy(to + tw->task_order, from + fw->task_order, sizeof(uint32_t));
        if (tw->frames && fw->frames) memcpy(to + tw->frames, from + fw->frames, sizeof(int32_t));
    }
    // The local fields kept for the match's entities carry over like any value,
    // by their component's name: the entities as they are, then each one's value
    for (uint32_t k = 0; k < attached_count; k++) {
        const int32_t t = old_attached(&c, fw, &tw->attached[k]);
        const uint32_t count = t >= 0 ? old.attached_counts[t] : 0u;
        purr_write_u32(&w, count);
        if (!count) continue;
        const int32_t new_type = tw->attached[k].type;
        const int32_t old_type = fw->attached[t].type;
        const uint32_t old_size = from_layout->types[old_type].size;
        const uint32_t new_size = to_layout->types[new_type].size;
        purr_write_bytes(&w, old.attached_rows[t], count * (uint32_t)sizeof(purr_entity));
        const uint8_t *values = old.attached_rows[t] + (size_t)count * sizeof(purr_entity);
        for (uint32_t row = 0; row < count; row++) {
            // Packed rows need not be aligned for the typed defaults callback.
            carry_value(&c, new_type, old_type, new_value, values + (size_t)row * old_size);
            purr_write_bytes(&w, new_value, new_size);
        }
    }
    // Resident state carries over as its canonical bytes, by its field's name; a new one holds nothing
    for (uint32_t k = 0; k < tw->resident_count; k++) {
        const int32_t t = old_resident(fw, tw->residents[k]);
        if (t >= 0) {
            purr_write_bytes(&w, old.resident_parts[t], old.resident_sizes[t]);
        } else {
            purr_write_u64(&w, 0);
            purr_write_u32(&w, 0);
        }
    }
    carry_numbered(&c);
    carry_own_copies(&c);
    // The objects, then the heaps: as they were, or what some of its fields held made again
    uint64_t rest = 0;
    for (uint32_t k = 0; k < c.store_count; k++) {
        const new_store *s = &c.stores[k];
        rest += write_store(s, NULL);
        rest += carry_lent(&c, s, NULL);
    }
    const uint32_t heap_size = c.failed || !tw->heap ? 0u : c.heaps ? c.binding->carry->size(c.heaps) : fw->heap ? old.heap_size : empty_heap;
    const uint64_t all = w.size + rest + heap_size;
    uint8_t *grown = !c.failed && all <= UINT32_MAX ? realloc(to, (size_t)all + 1u) : NULL;
    if (grown) to = grown;
    else if (!c.failed) snprintf(m->failed, sizeof m->failed, "there wasn't enough memory");
    if (grown) memset(to + w.size, 0, (size_t)all - w.size);
    w = (purr_writer){to, grown ? (uint32_t)all : w.size, w.size, false, false};
    for (uint32_t k = 0; grown && k < c.store_count; k++) (void)write_store(&c.stores[k], &w);
    for (uint32_t k = 0; grown && k < c.store_count; k++) (void)carry_lent(&c, &c.stores[k], &w);
    const uint32_t heap_at = w.size;
    if (c.heaps) c.binding->carry->end(c.heaps, grown ? take(&w, heap_size) : NULL);
    else if (grown && tw->heap && fw->heap) purr_write_bytes(&w, old.heap, old.heap_size);
    else if (grown) take(&w, heap_size); // Zeros: an empty heap
    if (c.too_many) snprintf(m->failed, sizeof m->failed, "its objects hold each other in too many ways for the plain values this build has");
    else if (c.failed) snprintf(m->failed, sizeof m->failed, "its data isn't a valid world of the old build");
    const bool objects = c.store_count || old.store_count;
    m->fields_reset = c.cut;

    for (uint32_t i = 0; c.own_of && i < c.match_store_count; i++) free(c.own_of[i]);
    free(c.own_of);
    free(c.own_copies);
    free_old(&old);
    free_old(&beside);
    free_old(&after);
    free(match_after);
    for (uint32_t k = 0; k < c.store_count; k++) {
        free(c.stores[k].rows);
        free(c.stores[k].places);
        free(c.stores[k].more);
        free(c.stores[k].lent);
        free(c.stores[k].alive);
    }
    free(c.stores);
    free(c.types);
    free_wholes(&c, to_all);
    free(c.differs);
    free_numbers(&c);
    free(counts);
    free(goes);
    free(lost);
    free(first);
    free(dropped);
    free(scenes_gone);
    free(old_value);
    free(new_value);
    if (m->failed[0]) {
        free(to);
        return false;
    }
    // What a field that's gone, a dropped task or an element made again without a field had, or an object nothing names now
    if (((tw->heap && fw->heap) || store_count) && tw->bound && tw->binding->reclaim
        && !tw->binding->reclaim(to, &w.size, heap_at)) {
        free(to);
        snprintf(m->failed, sizeof m->failed, objects ? "what its objects, lists, maps and grids hold isn't valid"
                                                      : "what its lists, maps and grids hold isn't valid");
        return false;
    }
    *to_bytes = to;
    *to_size = w.size;
    return true;
}

uint32_t purr_layout_numbers_differ(const purr_layout *from, const purr_layout *to)
{
    carry c = {.from = from, .to = to};
    uint32_t differ = 0;
    if (read_numbers(&c)) {
        for (uint32_t i = 0; i < purr_layout_numberings(from) && differ < 2u; i++) {
            if (c.numbers[i].changed) differ = 2u;
            for (uint32_t k = 0; c.numbers[i].to >= 0 && !differ && k < from->numberings[i].count; k++) differ = c.numbers[i].things[k].to < 0;
        }
    }
    free_numbers(&c);
    return differ;
}

bool purr_same_data(const struct purr_host_game *old, const struct purr_host_game *next)
{
    return next->game->hash == old->game->hash && next->local_size == old->local_size
        && !(old->layout && next->layout && purr_layout_numbers_differ(old->layout, next->layout) == 2u);
}

uint32_t purr_layout_fields_reset(const purr_layout *from, const purr_layout *to)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < to->type_count; i++) {
        const int32_t old = find_type(from, to->types[i].name);
        if (old < 0) continue;
        const purr_layout_type *tt = &to->types[i];
        for (uint32_t k = 0; k < tt->field_count; k++) {
            const purr_layout_field *ff = find_field(&from->types[old], tt->fields[k].name);
            n += ff && !carries(to, &tt->fields[k], from, ff, false);
        }
    }
    return n;
}

// ---------------------------------------------------------------------------
// A packed layout: the structures one after another, 8-aligned, with each
// pointer an offset from the block's start plus one (0 for NULL).

typedef struct packer {
    uint8_t *data;
    uint32_t size;
    uint32_t cap;
    bool failed;
} packer;

// Where `n` bytes went, copied from `bytes` (NULL: zeros).
static uint32_t put(packer *p, const void *bytes, const uint32_t n)
{
    const uint32_t at = (p->size + 7u) & ~7u;
    if (p->failed) return 0;
    if (at + n > p->cap) {
        uint32_t cap = p->cap ? p->cap : 4096u;
        while (cap < at + n) cap *= 2u;
        uint8_t *grown = realloc(p->data, cap);
        if (!grown) {
            p->failed = true;
            return 0;
        }
        memset(grown + p->cap, 0, cap - p->cap);
        p->data = grown;
        p->cap = cap;
    }
    if (bytes && n) memcpy(p->data + at, bytes, n);
    p->size = at + n;
    return at;
}

// The pointer at `at` becomes one to `target`.
static void point(packer *p, const uint32_t at, const uint32_t target)
{
    const uintptr_t v = (uintptr_t)target + 1u;
    if (!p->failed) memcpy(p->data + at, &v, sizeof v);
}

// The pointer at `at` becomes one to an array copied from `items`, or NULL
// when there are none. Returns where the array went.
static uint32_t put_array(packer *p, const uint32_t at, const void *items, const uint32_t count, const size_t size)
{
    const uintptr_t none = 0;
    if (!count) {
        if (!p->failed) memcpy(p->data + at, &none, sizeof none);
        return 0;
    }
    const uint32_t array = put(p, items, count * (uint32_t)size);
    point(p, at, array);
    return array;
}

static void put_string(packer *p, const uint32_t at, const char *s)
{
    point(p, at, put(p, s, (uint32_t)strlen(s) + 1u));
}

static void pack_world(packer *p, const uint32_t at, const purr_layout_world *w)
{
    put_array(p, at + offsetof(purr_layout_world, singletons), w->singletons, w->singleton_count,
              sizeof *w->singletons);
    const uint32_t archetypes = put_array(p, at + offsetof(purr_layout_world, archetypes), w->archetypes,
                                          w->archetype_count, sizeof *w->archetypes);
    for (uint32_t i = 0; i < w->archetype_count; i++) {
        const uint32_t a = archetypes + i * (uint32_t)sizeof(purr_layout_archetype);
        put_array(p, a + offsetof(purr_layout_archetype, components), w->archetypes[i].components,
                  w->archetypes[i].component_count, sizeof *w->archetypes[i].components);
    }
    const uint32_t *numbers = archetype_numbers(w);
    if (!p->failed) p->data[at + offsetof(purr_layout_world, bound)] = 0;
    put_array(p, at + offsetof(purr_layout_world, archetype_numbers), numbers,
              numbers ? w->archetype_count : 0u, sizeof *numbers);
    const uint32_t tasks = put_array(p, at + offsetof(purr_layout_world, tasks), w->tasks, w->task_count, sizeof *w->tasks);
    for (uint32_t i = 0; i < w->task_count; i++) {
        put_string(p, tasks + i * (uint32_t)sizeof(purr_layout_tasks) + offsetof(purr_layout_tasks, name), w->tasks[i].name);
    }
    put_array(p, at + offsetof(purr_layout_world, attached), w->attached, w->attached_count, sizeof *w->attached);
    const uint32_t residents = put_array(p, at + offsetof(purr_layout_world, residents), w->residents, w->resident_count,
                                         sizeof *w->residents);
    for (uint32_t i = 0; i < w->resident_count; i++) put_string(p, residents + i * (uint32_t)sizeof(const char *), w->residents[i]);
}

void *purr_layout_pack(const purr_layout *l, uint32_t *size)
{
    packer p = {0};
    purr_layout whole = {0}; // One of a build made before numberings were said ends before them
    const uint32_t numbering_count = purr_layout_numberings(l);
    memcpy(&whole, l, numbering_count ? sizeof whole : offsetof(purr_layout, numbering_count));
    const uint32_t root = put(&p, &whole, sizeof whole);
    const uint32_t all = purr_layout_types_all(l);
    const uint32_t types = put_array(&p, root + offsetof(purr_layout, types), l->types, all, sizeof *l->types);
    for (uint32_t i = 0; i < all; i++) {
        const purr_layout_type *type = &l->types[i];
        const uint32_t t = types + i * (uint32_t)sizeof *type;
        put_string(&p, t + offsetof(purr_layout_type, name), type->name);
        const uint32_t fields = put_array(&p, t + offsetof(purr_layout_type, fields), type->fields, type->field_count,
                                          sizeof *type->fields);
        if (!p.failed) memset(p.data + t + offsetof(purr_layout_type, defaults), 0, sizeof type->defaults);
        for (uint32_t k = 0; k < type->field_count; k++) {
            const uint32_t f = fields + k * (uint32_t)sizeof *type->fields;
            put_string(&p, f + offsetof(purr_layout_field, name), type->fields[k].name);
            put_string(&p, f + offsetof(purr_layout_field, type), type->fields[k].type);
        }
    }
    const uint32_t enums = put_array(&p, root + offsetof(purr_layout, enums), l->enums, l->enum_count, sizeof *l->enums);
    for (uint32_t i = 0; i < l->enum_count; i++) {
        const purr_layout_enum *e = &l->enums[i];
        const uint32_t at = enums + i * (uint32_t)sizeof *e;
        put_string(&p, at + offsetof(purr_layout_enum, name), e->name);
        const uint32_t members = put_array(&p, at + offsetof(purr_layout_enum, members), e->members, e->member_count,
                                           sizeof *e->members);
        for (uint32_t k = 0; k < e->member_count; k++) {
            put_string(&p, members + k * (uint32_t)sizeof *e->members + offsetof(purr_layout_member, name),
                       e->members[k].name);
        }
    }
    pack_world(&p, root + offsetof(purr_layout, match), &l->match);
    pack_world(&p, root + offsetof(purr_layout, local), &l->local);
    const uint32_t offered = put_array(&p, root + offsetof(purr_layout, offered), l->offered, l->offered_count, sizeof *l->offered);
    for (uint32_t i = 0; i < l->offered_count; i++) {
        put_string(&p, offered + i * (uint32_t)sizeof *l->offered + offsetof(purr_layout_offered, name), l->offered[i].name);
    }
    const uint32_t numberings = put_array(&p, root + offsetof(purr_layout, numberings), whole.numberings, numbering_count, sizeof *l->numberings);
    for (uint32_t i = 0; i < numbering_count; i++) {
        const purr_layout_numbering *n = &l->numberings[i];
        const uint32_t at = numberings + i * (uint32_t)sizeof *n;
        put_string(&p, at + offsetof(purr_layout_numbering, name), n->name);
        const uint32_t items = put_array(&p, at + offsetof(purr_layout_numbering, items), n->items, n->count, sizeof *n->items);
        for (uint32_t k = 0; k < n->count; k++) {
            put_string(&p, items + k * (uint32_t)sizeof *n->items + offsetof(purr_layout_numbered, keys), n->items[k].keys);
        }
    }
    if (p.failed) {
        free(p.data);
        return NULL;
    }
    *size = p.size;
    return p.data;
}

// A packed pointer, at `field`, made a real one to `count` items of `size`
// bytes in the block. False if they aren't in it.
static bool unpack_pointer(uint8_t *block, const uint32_t block_size, void *field, const uint32_t count,
                           const size_t size)
{
    uintptr_t v;
    memcpy(&v, field, sizeof v);
    if (v == 0) return count == 0;
    const uintptr_t at = v - 1u;
    if (at > block_size || (block_size - at) / (size ? size : 1u) < count) return false;
    void *target = block + at;
    memcpy(field, &target, sizeof target);
    return true;
}

// A packed string: in the block, and ending in it.
static bool unpack_string(uint8_t *block, const uint32_t block_size, const char **field)
{
    if (!unpack_pointer(block, block_size, (void *)field, 1, 1)) return false;
    return memchr(*field, '\0', block_size - (uint32_t)((const uint8_t *)*field - block)) != NULL;
}

static bool unpack_world(uint8_t *b, const uint32_t size, purr_layout_world *w)
{
    if (!identity_layout_fits(w)) return false;
    if (!unpack_pointer(b, size, (void *)&w->singletons, w->singleton_count, sizeof *w->singletons)) return false;
    if (!unpack_pointer(b, size, (void *)&w->archetypes, w->archetype_count, sizeof *w->archetypes)) return false;
    purr_layout_archetype *archetypes = (purr_layout_archetype *)w->archetypes;
    for (uint32_t i = 0; i < w->archetype_count; i++) {
        purr_layout_archetype *a = &archetypes[i];
        if (!unpack_pointer(b, size, (void *)&a->components, a->component_count, sizeof *a->components)) return false;
    }
    // The archetypes' numbers, where the layout said them (NULL: their places)
    uintptr_t numbers;
    memcpy(&numbers, &w->archetype_numbers, sizeof numbers);
    if (numbers && !unpack_pointer(b, size, (void *)&w->archetype_numbers, w->archetype_count, sizeof *w->archetype_numbers)) {
        return false;
    }
    if (!unpack_pointer(b, size, (void *)&w->tasks, w->task_count, sizeof *w->tasks)) return false;
    purr_layout_tasks *tasks = (purr_layout_tasks *)w->tasks;
    for (uint32_t i = 0; i < w->task_count; i++) {
        if (!unpack_string(b, size, &tasks[i].name)) return false;
    }
    if (!unpack_pointer(b, size, (void *)&w->attached, w->attached_count, sizeof *w->attached)) return false;
    if (!unpack_pointer(b, size, (void *)&w->residents, w->resident_count, sizeof *w->residents)) return false;
    const char **residents = (const char **)w->residents;
    for (uint32_t i = 0; i < w->resident_count; i++) {
        if (!unpack_string(b, size, &residents[i])) return false;
    }
    return true;
}

// ...and that each field says one there is: a part's thing in the int field before it, where its number says none
static bool unpack_numberings(uint8_t *b, const uint32_t size, purr_layout *l)
{
    const uint32_t count = purr_layout_numberings(l);
    if (count && !unpack_pointer(b, size, (void *)&l->numberings, count, sizeof *l->numberings)) return false;
    purr_layout_numbering *all = count ? (purr_layout_numbering *)l->numberings : NULL;
    for (uint32_t i = 0; i < count; i++) {
        purr_layout_numbering *n = &all[i];
        if (!unpack_string(b, size, &n->name)) return false;
        if (n->of >= 0 && ((uint32_t)n->of >= count || all[n->of].of >= 0 || n->step > INT32_MAX)) return false;
        if (!unpack_pointer(b, size, (void *)&n->items, n->count, sizeof *n->items)) return false;
        purr_layout_numbered *items = (purr_layout_numbered *)n->items;
        for (uint32_t k = 0; k < n->count; k++) {
            if (!unpack_string(b, size, &items[k].keys) || (items[k].type >= 0 && (uint32_t)items[k].type >= l->type_count)) return false;
        }
    }
    const uint32_t types = purr_layout_types_all(l);
    for (uint32_t i = 0; i < types; i++) {
        for (uint32_t k = 0; k < l->types[i].field_count; k++) {
            const purr_layout_field *f = &l->types[i].fields[k];
            if (f->kind != PURR_LAYOUT_INT || f->decl < 0) continue;
            if ((uint32_t)f->decl >= count) return false;
            const purr_layout_numbering *n = &l->numberings[f->decl];
            if (n->of >= 0 && !n->step && (k == 0 || f[-1].kind != PURR_LAYOUT_INT || f[-1].decl != n->of)) return false;
        }
    }
    return true;
}

const purr_layout *purr_layout_unpack(void *block, const uint32_t size)
{
    uint8_t *b = block;
    if (!block || (uintptr_t)block % _Alignof(purr_layout) || size < offsetof(purr_layout, numbering_count)) return NULL;
    purr_layout *l = block;
    if (!unpack_pointer(b, size, (void *)&l->types, l->type_count, sizeof *l->types)) return NULL;
    // Where they begin says whether it has numberings (purr_layout_numberings), which a file may be too short for
    if (l->types && (const uint8_t *)l->types < b + offsetof(purr_layout, numbering_count)) return NULL;
    if (!unpack_pointer(b, size, (void *)&l->enums, l->enum_count, sizeof *l->enums)) return NULL;
    purr_layout_type *types = (purr_layout_type *)l->types;
    const uint32_t room = types ? (size - (uint32_t)((const uint8_t *)types - b)) / (uint32_t)sizeof *types : 0u;
    if (!unpack_world(b, size, &l->match) || !unpack_world(b, size, &l->local)) return NULL;
    uint32_t all = l->type_count; // Those past the count too, which its stores and the fields gone through so far name
    for (int k = 0; k < 2; k++) {
        const purr_layout_world *w = k ? &l->local : &l->match;
        for (uint32_t i = 0; i < w->attached_count; i++) {
            const int32_t type = w->attached[i].type;
            if (type < 0 || (uint32_t)type >= room) return NULL;
            if ((uint32_t)type >= all) all = (uint32_t)type + 1u;
        }
    }
    for (uint32_t i = 0; i < all; i++) {
        purr_layout_type *t = &types[i];
        if (!unpack_string(b, size, &t->name)) return NULL;
        if (!unpack_pointer(b, size, (void *)&t->fields, t->field_count, sizeof *t->fields)) return NULL;
        purr_layout_field *fields = (purr_layout_field *)t->fields;
        for (uint32_t k = 0; k < t->field_count; k++) {
            if (!unpack_string(b, size, &fields[k].name) || !unpack_string(b, size, &fields[k].type)) return NULL;
            const int32_t numbered = purr_layout_numbered_in(&fields[k]);
            if (numbered >= 0 && (uint32_t)numbered >= room) return NULL;
            if (numbered >= 0 && (uint32_t)numbered >= all) all = (uint32_t)numbered + 1u;
            if (fields[k].kind < PURR_LAYOUT_LIST || fields[k].decl < 0 || (uint32_t)fields[k].decl < all) continue;
            if ((uint32_t)fields[k].decl >= room) return NULL;
            all = (uint32_t)fields[k].decl + 1u;
        }
    }
    purr_layout_enum *enums = (purr_layout_enum *)l->enums;
    for (uint32_t i = 0; i < l->enum_count; i++) {
        purr_layout_enum *e = &enums[i];
        if (!unpack_string(b, size, &e->name)) return NULL;
        if (!unpack_pointer(b, size, (void *)&e->members, e->member_count, sizeof *e->members)) return NULL;
        purr_layout_member *members = (purr_layout_member *)e->members;
        for (uint32_t k = 0; k < e->member_count; k++) {
            if (!unpack_string(b, size, &members[k].name)) return NULL;
        }
    }
    if (!unpack_pointer(b, size, (void *)&l->offered, l->offered_count, sizeof *l->offered)) return NULL;
    purr_layout_offered *offered = (purr_layout_offered *)l->offered;
    for (uint32_t i = 0; i < l->offered_count; i++) {
        if (!unpack_string(b, size, &offered[i].name)) return NULL;
    }
    if (!unpack_numberings(b, size, l)) return NULL;
    // This byte was padding in earlier files. Never trust a file to supply a function binding.
    l->match.bound = l->local.bound = false;
    return l;
}

bool purr_migrate_world(const purr_layout *from_layout, const purr_layout_world *fw, const void *from_bytes,
                        const uint32_t from_size, const purr_layout *to_layout, const purr_layout_world *tw, void **to_bytes,
                        uint32_t *to_size, purr_migration *m)
{
    return migrate(from_layout, fw, from_bytes, from_size, to_layout, tw, to_bytes, to_size, m, false, NULL, 0u);
}

bool purr_migrate_local(const purr_layout *from_layout, const void *from_bytes, const uint32_t from_size, const void *match,
                        const uint32_t match_size, const purr_layout *to_layout, void **to_bytes, uint32_t *to_size, purr_migration *m)
{
    return migrate(from_layout, &from_layout->local, from_bytes, from_size, to_layout, &to_layout->local, to_bytes, to_size, m, false,
                   match, match_size);
}

bool purr_layout_local_objects(const purr_layout *l)
{
    return field_tables(&l->local) < l->local.attached_count;
}

bool purr_migrate_world_forced(const purr_layout *from_layout, const purr_layout_world *fw, const void *from_bytes,
                               const uint32_t from_size, const purr_layout *to_layout, const purr_layout_world *tw,
                               void **to_bytes, uint32_t *to_size, purr_migration *m)
{
    return migrate(from_layout, fw, from_bytes, from_size, to_layout, tw, to_bytes, to_size, m, true, NULL, 0u);
}

bool purr_migrate_input(const purr_layout *from_layout, const int32_t was, const void *from, const purr_layout *to_layout,
                        const int32_t now, void *to)
{
    if (was < 0 || now < 0 || strcmp(from_layout->types[was].name, to_layout->types[now].name) != 0) return false;
    carry c = {.from = from_layout, .to = to_layout}; // An input holds no text, list, map or grid
    const bool ok = read_numbers(&c);
    if (ok) carry_value(&c, now, was, to, from);
    free_numbers(&c);
    return ok;
}
