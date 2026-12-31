// purr/embed_shown.h against everything read again: a made-up match in which entities come, go, change what they're shown
// as, whom they're under and whose they are, its packets given to a program that keeps only what it's told.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/embed_game.h"
#include "purr/embed_shown.h"
#include "purr_test.h"

#define NONE PURR_PACKET_NONE

// What an entity can have. SCENE, NODE and PART show one, the last it has; a PART is shown with its root
enum { TRANSFORM, OWNER, SCENE, NODE, PART, BODY, SCORE, LOOKS, KINDS };
enum { MOST = 1200, SLOTS = 2048 };

typedef struct part {
    uint64_t birth, lineage;
    int32_t node, pad;
} part;

typedef struct entity {
    uint64_t birth, lineage;
    int parent; // A place in `world`, below its own, or -1
    bool local, mine, has[KINDS];
    int32_t values[KINDS][6];
} entity;

static entity world[MOST];
static int count, store_value;
static uint64_t next_birth;
static uint32_t seed;

static const char *const names[KINDS] = {"Transform", "Owner", "Scene", "Node", "Part", "Body", "Score", "Score.local"};
static const uint32_t sizes[KINDS] = {12, 4, 4, 4, 24, 4, 8, 4};

static uint32_t roll(const uint32_t below)
{
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) % below;
}

// ---------------------------------------------------------------------------
// Two builds of the game: the same types under other numbers

typedef struct build {
    purr_view_schema *schema;
    char json[8192];
    uint32_t type[KINDS], store, said;
} build;

typedef struct event {
    uint64_t birth, lineage; // Whom it's sent to, zeros for the world
    uint32_t tick;
    char text[16];
} event;

static event events[4];
static uint32_t event_count;

static void make_build(build *b, const bool other)
{
    static const char *const fields[KINDS] = {
        "{\"name\":\"p\",\"type\":\"float3\",\"kind\":\"float\",\"dim\":3,\"ref\":-1,\"offset\":0,\"size\":12,\"element\":0,\"shape\":0}",
        "{\"name\":\"player\",\"type\":\"PlayerID\",\"kind\":\"int\",\"dim\":1,\"ref\":-1,\"offset\":0,\"size\":4,\"element\":0,\"shape\":1}",
        "{\"name\":\"scene\",\"type\":\"int\",\"kind\":\"int\",\"dim\":1,\"ref\":-1,\"offset\":0,\"size\":4,\"element\":0,\"shape\":2}",
        "{\"name\":\"node\",\"type\":\"int\",\"kind\":\"int\",\"dim\":1,\"ref\":-1,\"offset\":0,\"size\":4,\"element\":0,\"shape\":2}",
        "{\"name\":\"node\",\"type\":\"int\",\"kind\":\"int\",\"dim\":1,\"ref\":-1,\"offset\":16,\"size\":4,\"element\":0,\"shape\":2}",
        "{\"name\":\"v\",\"type\":\"int\",\"kind\":\"int\",\"dim\":1,\"ref\":-1,\"offset\":0,\"size\":4,\"element\":0,\"shape\":2}",
        "{\"name\":\"a\",\"type\":\"int\",\"kind\":\"int\",\"dim\":1,\"ref\":-1,\"offset\":0,\"size\":4,\"element\":0,\"shape\":2}",
        "{\"name\":\"b\",\"type\":\"int\",\"kind\":\"int\",\"dim\":1,\"ref\":-1,\"offset\":0,\"size\":4,\"element\":0,\"shape\":2}",
    };
    char *json = b->json;
    const size_t room = sizeof b->json;
    for (int k = 0; k < KINDS; k++) b->type[k] = other ? (uint32_t)(KINDS - k) : (uint32_t)k; // The singleton: past the rest, or first
    b->store = other ? 0u : KINDS;
    b->said = KINDS + 1;
    size_t at = (size_t)snprintf(json, room, "{\"abi\":%u,\"hash\":\"%016x\",\"typesHash\":\"%016x\",\"game\":\"Shown\",\"tickRate\":60,\"types\":[",
                                 (unsigned)PURR_SCHEMA_ABI, other ? 2 : 1, other ? 2 : 1);
    for (uint32_t id = 0; id <= KINDS; id++) {
        int kind = -1;
        for (int k = 0; k < KINDS; k++) kind = b->type[k] == id ? k : kind;
        at += (size_t)snprintf(json + at, room - at, "%s{\"name\":\"%s\",\"kind\":\"%s\",\"size\":%u,\"local\":%d,\"fields\":[%s]}", id ? "," : "",
                               kind < 0 ? "Store" : names[kind], kind < 0 ? "singleton" : kind == LOOKS ? "local" : "component", kind < 0 ? 4u : sizes[kind],
                               kind == SCORE ? (int)b->type[LOOKS] : -1, fields[kind < 0 ? BODY : kind]);
    }
    at += (size_t)snprintf(json + at, room - at,
                           ",{\"name\":\"Said\",\"kind\":\"event\",\"size\":8,\"local\":-1,\"fields\":[{\"name\":\"text\",\"type\":\"string\","
                           "\"kind\":\"text\",\"dim\":1,\"ref\":-1,\"offset\":0,\"size\":8,\"element\":0,\"shape\":3}]}],\"enums\":[],\"components\":[");
    bool first = true;
    for (int k = 0; k < KINDS; k++) {
        if (k == LOOKS) continue;
        at += (size_t)snprintf(json + at, room - at, "%s%u", first ? "" : ",", b->type[k]);
        first = false;
    }
    at += (size_t)snprintf(json + at, room - at, "],\"singletons\":[%u],\"commands\":[],\"events\":[{\"name\":\"Said\",\"type\":%u}],\"prefabs\":[],\"scenes\":[],\"shapes\":["
                           "{\"type\":\"float3\",\"kind\":\"float\",\"dim\":3,\"size\":12,\"count\":0,\"ref\":-1,\"item\":-1,\"value\":-1},"
                           "{\"type\":\"PlayerID\",\"kind\":\"player\",\"dim\":0,\"size\":4,\"count\":0,\"ref\":-1,\"item\":-1,\"value\":-1},"
                           "{\"type\":\"int\",\"kind\":\"int\",\"dim\":1,\"size\":4,\"count\":0,\"ref\":-1,\"item\":-1,\"value\":-1},"
                           "{\"type\":\"string\",\"kind\":\"text\",\"dim\":0,\"size\":8,\"count\":0,\"ref\":-1,\"item\":-1,\"value\":-1}]}", b->store, b->said);
    char why[256] = "";
    b->schema = purr_view_schema_parse(json, at, why, sizeof why);
    if (!b->schema) printf("     %s\n", why);
}

// ---------------------------------------------------------------------------
// The match

static void give(entity *e, const int kind)
{
    e->has[kind] = true;
    for (uint32_t i = 0; i < sizes[kind] / 4; i++) e->values[kind][i] = (int32_t)roll(kind == SCENE || kind == NODE ? 3 : 1000);
    if ((kind == SCENE || kind == NODE) && roll(6) == 0) e->values[kind][0] = -1; // It shows nothing by this one
    if (kind == OWNER) e->values[kind][0] = (int32_t)roll(4);
    if (kind != PART) return;
    part of = {.node = (int32_t)roll(4)};
    const entity *root = count ? &world[roll((uint32_t)count)] : e;
    if (roll(8) && !root->local) { // Of one that is shown, mostly. The match names none of a machine's own
        of.birth = root->birth;
        of.lineage = root->lineage;
    }
    memcpy(e->values[kind], &of, sizeof of);
}

static void come(const bool shown)
{
    if (count == MOST) return;
    entity *e = &world[count];
    *e = (entity){.birth = next_birth++, .lineage = 7, .parent = count && roll(3) == 0 ? (int)roll((uint32_t)count) : -1};
    e->local = shown && roll(12) == 0;
    if (e->local) e->parent = -1;
    if (roll(8)) give(e, TRANSFORM);
    if (shown) give(e, roll(3) == 0 ? NODE : SCENE);
    if (roll(3) == 0) give(e, BODY);
    if (roll(3) == 0) give(e, SCORE);
    if (e->has[SCORE]) give(e, LOOKS);
    if (shown && !e->local && roll(4) == 0) give(e, PART);
    count++;
}

static void leave(const int at)
{
    for (int i = at + 1; i < count; i++) {
        if (world[i].parent == at) world[i].parent = -1;
        if (world[i].parent > at) world[i].parent--;
    }
    memmove(&world[at], &world[at + 1], (size_t)(count - at - 1) * sizeof *world);
    count--;
}

static void step(const uint32_t much)
{
    for (uint32_t i = 0; i < much; i++) {
        const int at = count ? (int)roll((uint32_t)count) : 0;
        entity *e = &world[at];
        const int kind = (int)roll(KINDS);
        switch (count ? roll(12) : 0) {
            case 0: come(true); break;
            case 1: leave(at); break;
            case 2:
                if (kind == LOOKS || (kind == PART && e->local)) break;
                e->has[kind] = !e->has[kind];
                if (e->has[kind]) give(e, kind);
                e->has[LOOKS] = e->has[SCORE];
                break;
            case 3: e->parent = at && roll(2) && !e->local ? (int)roll((uint32_t)at) : -1; break;
            case 4: e->mine = !e->mine; break;
            case 5: store_value += (int)roll(2); break;
            case 6: // Goes, and is back under its own name as a rollback would have it, maybe as another thing
                if (count < MOST) {
                    entity same = *e;
                    leave(at);
                    if (roll(2)) give(&same, SCENE);
                    same.parent = -1;
                    world[count++] = same;
                }
                break;
            default:
                if (e->has[kind]) give(e, kind);
                break;
        }
    }
    for (int i = 0; i < count; i++)
        if (world[i].parent >= 0 && world[world[i].parent].local != world[i].local) world[i].parent = -1;
}

// ---------------------------------------------------------------------------
// Its packet, with a stamp for each part that is the last one's when that's the last one's bytes

typedef struct said {
    uint8_t *bytes;
    uint32_t size, stamp;
} said;

static said said_of[KINDS + 1];
static uint32_t stamps;

static uint32_t stamp_for(said *was, const uint8_t *bytes, const uint32_t size)
{
    if (!was->stamp || was->size != size || memcmp(was->bytes, bytes, size) != 0) {
        was->bytes = realloc(was->bytes, size + 1u);
        memcpy(was->bytes, bytes, size);
        was->size = size;
        was->stamp = roll(16) ? ++stamps : 0; // Now and then a writer that doesn't know
    }
    return was->stamp;
}

static void write_packet(purr_packet *p, const build *b, const uint32_t tick)
{
    purr_packet_begin(p);
    uint8_t *rows = purr_packet_entity_rows(p, (uint32_t)count);
    for (int i = 0; i < count; i++) {
        const uint64_t key[2] = {world[i].birth, world[i].lineage};
        const uint32_t rest[4] = {(world[i].mine ? PURR_VIEW_ENTITY_OWNED_BY_ME : 0u) | (world[i].local ? PURR_VIEW_ENTITY_LOCAL : 0u), NONE,
                                  world[i].parent < 0 ? NONE : (uint32_t)world[i].parent, 0};
        memcpy(rows + (size_t)i * PURR_PACKET_ENTITY, key, sizeof key);
        memcpy(rows + (size_t)i * PURR_PACKET_ENTITY + sizeof key, rest, sizeof rest);
    }
    const uint32_t entities = stamp_for(&said_of[KINDS], p->bytes + PURR_PACKET_HEADER, (uint32_t)count * PURR_PACKET_ENTITY);
    for (int k = 0; k < KINDS; k++) {
        uint32_t has = 0, *of = NULL;
        for (int i = 0; i < count; i++) has += world[i].has[k];
        if (!has) continue;
        const uint32_t at = (p->size + 7u) & ~7u;
        uint8_t *values = purr_packet_section(p, k == LOOKS ? PURR_PACKET_COMPONENT_LOCAL : PURR_PACKET_COMPONENT, b->type[k], has, sizes[k], &of);
        uint32_t n = 0;
        for (int i = 0; i < count; i++) {
            if (!world[i].has[k]) continue;
            of[n] = (uint32_t)i;
            memcpy(values + (size_t)n++ * sizes[k], world[i].values[k], sizes[k]);
        }
        const uint32_t stamp = stamp_for(&said_of[k], p->bytes + at + PURR_PACKET_SECTION, p->size - at - PURR_PACKET_SECTION);
        memcpy(p->bytes + at + 20, &stamp, sizeof stamp);
    }
    memcpy(purr_packet_section(p, PURR_PACKET_SINGLETON, b->store, 1, 4, NULL), &store_value, 4);
    if (event_count) {
        const uint32_t bytes = event_count * (PURR_PACKET_EVENT + 8), header[6] = {PURR_PACKET_EVENTS, 0, event_count, 0, bytes, 0};
        uint8_t *to = purr_packet_grow(p, PURR_PACKET_SECTION + bytes, true);
        memcpy(to, header, sizeof header);
        to += PURR_PACKET_SECTION;
        p->sections++;
        for (uint32_t i = 0; i < event_count; i++, to += PURR_PACKET_EVENT + 8) {
            const uint32_t is[4] = {PURR_PACKET_EVENT + 8, b->said, PURR_VIEW_EVENT_PREDICTED, events[i].tick};
            const uint64_t of[2] = {events[i].birth, events[i].lineage};
            const uint32_t rest[4] = {NONE, 0, purr_packet_text(p, events[i].text, (uint32_t)strlen(events[i].text)), 0};
            memcpy(to, is, sizeof is);
            memcpy(to + 16, of, sizeof of);
            memcpy(to + 32, rest, sizeof rest);
        }
    }
    purr_packet_end(p, b->schema->hash, true, tick, tick, 0.0f, (uint32_t)count);
    memcpy(p->bytes + PURR_PACKET_HEADER - 4, &entities, sizeof entities);
}

// ---------------------------------------------------------------------------
// The program: what it shows, kept by what it's told alone

typedef struct shows {
    bool used, held, leaves;
    uint64_t birth, lineage;
    int kind; // By which it's shown
    int32_t as, also, owner; // `also`: what a part says of that beside its class (says_more), -1 for nothing
    bool mine, has[KINDS];
    int32_t values[KINDS][6];
    uint32_t parent, waited, which, root; // `which`: the how manieth it made. `root`: which its root was then
    int32_t places[16][4]; // Its place and those it's under, as they were when it was last said to have moved
} shows;

static shows has_shown[SLOTS];
static uint32_t made;
static int32_t store_shown;
static const int shown_by[] = {SCENE, NODE, PART};
static bool says_more; // Where the program has its Score say what shows an entity, too

static uint32_t follow(const build *b, purr_shown_class *out, const bool more)
{
    uint32_t n = 0;
    out[n++] = (purr_shown_class){.type = b->type[SCENE], .absent = true, .as_size = 4};
    out[n++] = (purr_shown_class){.type = b->type[NODE], .absent = true, .as_size = 4};
    out[n++] = (purr_shown_class){.type = b->type[PART], .absent = true, .absent_at = 16, .as_size = 20, .rooted = true};
    out[n++] = (purr_shown_class){.type = b->type[TRANSFORM], .part = true};
    out[n++] = (purr_shown_class){.type = b->type[BODY], .part = true};
    out[n++] = (purr_shown_class){.type = b->store, .part = true};
    if (more) out[n++] = (purr_shown_class){.type = b->type[LOOKS], .part = true};
    if (more || says_more) out[n++] = (purr_shown_class){.type = b->type[SCORE], .part = true, .as_size = says_more ? 3 : 0};
    return n;
}

static bool read_now(const int kind, const bool more)
{
    return kind != OWNER && (more || (kind != LOOKS && (kind != SCORE || says_more)));
}

static int kind_of(const entity *e, int32_t *as)
{
    if (e->has[PART] && ((const part *)(const void *)e->values[PART])->node != -1) return *as = e->values[PART][4], PART;
    if (e->has[NODE] && e->values[NODE][0] != -1) return *as = e->values[NODE][0], NODE;
    if (e->has[SCENE] && e->values[SCENE][0] != -1) return *as = e->values[SCENE][0], SCENE;
    return -1;
}

// The first bytes of its Score, as many as its class and which part it is leave room for beside a PART's
static int32_t also_of(const entity *e)
{
    int32_t also = -1;
    if (says_more && e->has[SCORE]) also = e->values[SCORE][0] & 0xffffff;
    return also;
}

static uint32_t shows_it(const uint64_t birth, const uint64_t lineage, const bool local)
{
    (void)local;
    for (uint32_t i = 0; i < SLOTS; i++)
        if (has_shown[i].used && !has_shown[i].leaves && has_shown[i].birth == birth && has_shown[i].lineage == lineage) return i;
    return NONE;
}

static void places_of(int at, int32_t out[16][4])
{
    memset(out, 0, 16 * sizeof *out);
    for (int depth = 0; at >= 0 && depth < 16; at = world[at].parent, depth++) {
        out[depth][0] = 1 + world[at].has[TRANSFORM];
        if (world[at].has[TRANSFORM]) memcpy(&out[depth][1], world[at].values[TRANSFORM], 12);
    }
}

static int failed_at;
#define SAME(what) \
    do { \
        if (!(what)) { \
            failed_at = __LINE__; \
            return false; \
        } \
    } while (0)

typedef struct asked {
    uint32_t came, gone, moved, owned, parented, values, lost;
} asked;

static bool tell(purr_shown *s, build *b, const purr_view_packet *packet, const uint32_t flags, const bool more, asked *much)
{
    purr_shown_changes now;
    *much = (asked){0};
    SAME(purr_shown_changes_of(s, b->schema, packet, &now));
    *much = (asked){now.came_count, now.gone_count, now.moved_count, now.owned_count, now.parented_count, 0, 0};
    for (uint32_t i = 0; i < now.gone_count; i++) {
        shows *is = &has_shown[now.gone[i]];
        SAME(is->used && is->held && !is->leaves && now.shown[now.gone[i]].row == NONE);
        SAME(now.shown[now.gone[i]].birth == is->birth && now.shown[now.gone[i]].lineage == is->lineage);
        SAME(purr_shown_value(s, b->type[TRANSFORM], now.gone[i]) == NULL);
        is->leaves = true;
    }
    for (uint32_t i = 0; i < SLOTS; i++) // One that wasn't held isn't said to go: it isn't said to have come any more
        if (has_shown[i].used && !has_shown[i].held) has_shown[i].used = false;
    for (uint32_t i = 0; i < now.came_count; i++) {
        const uint32_t slot = now.came[i];
        const purr_shown_entity *of = &now.shown[slot];
        SAME(slot < SLOTS && !has_shown[slot].used && of->class_index < 3 && of->row < (uint32_t)count);
        const shows had = has_shown[slot]; // Said again until it's held, and still the one it was
        int32_t as;
        const int kind = shown_by[of->class_index];
        const uint8_t *says = now.as[slot] + (kind == PART ? 16 : 0);
        memcpy(&as, says, 4);
        const int32_t also = says[4] ? says[5] | says[6] << 8 | says[7] << 16 : -1;
        const bool named = had.birth == of->birth && had.lineage == of->lineage;
        const bool still = named && had.kind == kind && had.as == as && had.also == also;
        SAME(i == 0 || of->row > now.shown[now.came[i - 1]].row);
        has_shown[slot] = (shows){.used = true, .birth = of->birth, .lineage = of->lineage, .kind = kind, .as = as, .also = also, .owner = of->owner,
                                  .mine = of->mine != 0, .parent = now.parents[slot], .waited = named ? had.waited : 0, .which = still ? had.which : ++made};
        places_of((int)of->row, has_shown[slot].places);
        SAME(purr_shown_slot(s, of->birth, of->lineage) == slot && purr_shown_waits(s, of->birth, of->lineage));
    }
    for (uint32_t i = 0; i < now.came_count; i++) {
        const uint32_t slot = now.came[i];
        const bool rooted = has_shown[slot].kind == PART;
        SAME(rooted || now.roots[slot] == NONE);
        has_shown[slot].root = now.roots[slot] == NONE ? 0 : has_shown[now.roots[slot]].which;
        if (now.shown[slot].birth % 7 == 0 && has_shown[slot].waited++ < 2) continue; // Held the third time it's said, as a level that loads
        purr_shown_hold(s, slot);
        SAME(!purr_shown_waits(s, now.shown[slot].birth, now.shown[slot].lineage));
        has_shown[slot].held = true;
        has_shown[slot].waited = 0;
    }
    const uint8_t *value = NULL, *before = NULL;
    uint32_t of_type = 0;
    for (int k = 0; k < KINDS; k++) {
        if (!read_now(k, more)) continue;
        purr_shown_values rows;
        purr_shown_values_of(s, b->type[k], &rows);
        much->values += rows.count;
        for (uint32_t i = 0; i < rows.count; i++) {
            shows *is = &has_shown[rows.slots[i]];
            SAME(is->held && !is->leaves && rows.stride == sizes[k]);
            if (rows.before[i]) SAME(is->has[k] && memcmp(rows.before[i], is->values[k], sizes[k]) == 0 && memcmp(rows.values[i], is->values[k], sizes[k]) != 0);
            is->has[k] = true;
            memcpy(is->values[k], rows.values[i], sizes[k]);
            if (rows.before[i]) value = rows.values[i], before = rows.before[i], of_type = b->type[k];
        }
        const uint32_t *lost, none = purr_shown_lost(s, b->type[k], &lost);
        much->lost += none;
        for (uint32_t i = 0; i < none; i++) has_shown[lost[i]].has[k] = false;
    }
    uint32_t size = 0;
    const uint8_t *was, *store = purr_shown_singleton(s, b->store, &was, &size);
    if (store && was) SAME(memcmp(was, &store_shown, sizeof store_shown) == 0 && memcmp(store, was, sizeof store_shown) != 0);
    if (store) memcpy(&store_shown, store, sizeof store_shown);
    SAME(store_shown == store_value && (!store || size == 4));
    if (value) { // The program reads the schema anew before it has gone through what was said, and lets the last one go
        purr_view_schema_free(b->schema);
        b->schema = purr_view_schema_parse(b->json, strlen(b->json), NULL, 0);
        SAME(b->schema != NULL);
        const purr_view_type *type = purr_view_schema_type(b->schema, of_type);
        const purr_view_field *f = &type->fields[0];
        SAME(purr_shown_field_changed(s, b->schema, of_type, 0, value, before, type->size) == (memcmp(value + f->offset, before + f->offset, f->size) != 0));
    }
    for (uint32_t i = 0; i < now.owned_count; i++) {
        has_shown[now.owned[i]].owner = now.shown[now.owned[i]].owner;
        has_shown[now.owned[i]].mine = now.shown[now.owned[i]].mine != 0;
    }
    for (uint32_t i = 0; i < now.parented_count; i++) has_shown[now.parented[i]].parent = now.parents[now.parented[i]];
    for (uint32_t i = 0; i < now.moved_count; i++) places_of((int)now.shown[now.moved[i]].row, has_shown[now.moved[i]].places);

    // Against the match itself
    uint32_t due = 0;
    for (int i = 0; i < count; i++) {
        const entity *e = &world[i];
        int32_t as = 0;
        const int kind = e->local && !(flags & PURR_SHOWN_LOCAL) ? -1 : kind_of(e, &as);
        const uint32_t slot = shows_it(e->birth, e->lineage, e->local);
        SAME((kind < 0) == (slot == NONE));
        if (kind < 0) continue;
        due++;
        const shows *is = &has_shown[slot];
        SAME(is->kind == kind && is->as == as && is->also == also_of(e) && now.shown[slot].row == (uint32_t)i && purr_shown_slot(s, e->birth, e->lineage) == slot);
        if (kind == PART) { // It's shown with what its root is shown with now
            const part *of = (const part *)(const void *)e->values[PART];
            uint32_t root = shows_it(of->birth, of->lineage, false);
            if (root != NONE && has_shown[root].kind == PART) root = NONE;
            SAME(is->root == (root == NONE ? 0 : has_shown[root].which));
        }
        if (!is->held) continue;
        for (int k = 0; k < KINDS; k++) {
            if (!read_now(k, more)) continue;
            SAME(is->has[k] == e->has[k] && (!e->has[k] || memcmp(is->values[k], e->values[k], sizes[k]) == 0));
        }
        SAME(is->owner == (e->has[OWNER] ? e->values[OWNER][0] : 0) && is->mine == e->mine);
        const uint32_t up = e->parent < 0 ? NONE : shows_it(world[e->parent].birth, world[e->parent].lineage, e->local);
        SAME(is->parent == up);
        int32_t places[16][4];
        places_of(i, places);
        SAME(!(flags & PURR_SHOWN_PLACES) || memcmp(places, is->places, sizeof places) == 0);
    }
    uint32_t used = 0;
    for (uint32_t i = 0; i < SLOTS; i++) {
        if (has_shown[i].leaves) has_shown[i] = (shows){0};
        used += has_shown[i].used;
    }
    SAME(used == due);
    return true;
}

static build builds[2];

static bool begin(const uint32_t from, const int others)
{
    seed = from;
    count = 0;
    event_count = 0;
    next_birth = 1;
    made = 0;
    memset(has_shown, 0, sizeof has_shown);
    store_shown = -1;
    make_build(&builds[0], false);
    make_build(&builds[1], true);
    if (!builds[0].schema || !builds[1].schema) return false;
    for (int i = 0; i < 60; i++) come(true);
    for (int i = 0; i < others; i++) come(false); // Many more that nothing shows: what is shown is kept in a packet of its own
    for (int i = 0; i < count / 2; i++) { // ...and mixed among them
        const int a = (int)roll((uint32_t)count), b = (int)roll((uint32_t)count);
        const entity was = world[a];
        world[a] = world[b];
        world[b] = was;
    }
    for (int i = 0; i < count; i++) world[i].parent = -1;
    return true;
}

static void end(purr_packet *raw)
{
    purr_packet_free(raw);
    for (int i = 0; i < 2; i++) purr_view_schema_free(builds[i].schema);
    for (int i = 0; i <= KINDS; i++) {
        free(said_of[i].bytes);
        said_of[i] = (said){0};
    }
}

static bool play(const uint32_t from, const int others, const uint32_t flags)
{
    if (!begin(from, others)) return false;
    purr_shown *s = purr_shown_new();
    purr_packet raw = {0};
    int is = 0;
    bool more = false, right = true;
    purr_shown_class classes[8];
    purr_shown_follow(s, builds[is].schema, classes, follow(&builds[is], classes, more), flags);
    for (int frame = 0; frame < 400 && right; frame++) {
        const uint32_t kind = roll(20);
        const bool rests = kind < 5;
        for (uint32_t i = 0; i < SLOTS && kind % 3 == 0; i++) { // The program lost what it showed some with
            if (!has_shown[i].used || !has_shown[i].held || roll(20)) continue;
            purr_shown_let_go(s, i);
            has_shown[i].held = false;
            memset(has_shown[i].has, 0, sizeof has_shown[i].has);
        }
        step(rests ? 0 : kind < 8 ? 40 : 1 + roll(4));
        bool again = false;
        if (frame == 200 || frame == 300) { // Another build, which shows the same
            is ^= 1;
            again = true;
            for (int i = 0; i <= KINDS; i++) said_of[i].stamp = 0;
            purr_shown_changes none;
            purr_view_packet unread;
            write_packet(&raw, &builds[is], (uint32_t)frame);
            right = purr_shown_open(s, &unread, raw.bytes, raw.size, NULL, 0) && !purr_shown_changes_of(s, builds[is].schema, &unread, &none) && !none.came_count;
        }
        if (frame == 100 || frame == 250) { // The program reads more, or less
            more = !more;
            again = true;
            for (uint32_t i = 0; more && i < SLOTS; i++) {
                has_shown[i].has[LOOKS] = false;
                if (!says_more) has_shown[i].has[SCORE] = false; // Else it was read all along
            }
        }
        if (again) purr_shown_follow(s, builds[is].schema, classes, follow(&builds[is], classes, more), flags);
        write_packet(&raw, &builds[is], (uint32_t)frame);
        purr_view_packet packet;
        asked much = {0};
        right = right && purr_shown_open(s, &packet, raw.bytes, raw.size, NULL, 0) && tell(s, &builds[is], &packet, flags, more, &much);
        if (right && rests && !again) { // Nothing is said where nothing changed, but of who waits to be shown
            asked still = {0};
            write_packet(&raw, &builds[is], (uint32_t)frame);
            for (int i = 0; i < 4 && right; i++) right = purr_shown_open(s, &packet, raw.bytes, raw.size, NULL, 0) && tell(s, &builds[is], &packet, flags, more, &still);
            right = right && !still.came && !still.gone && !still.moved && !still.owned && !still.parented && !still.values && !still.lost;
            if (!right && !failed_at) printf("     %u came, %u gone, %u moved, %u owned, %u parented, %u values, %u lost where nothing changed\n",
                                             still.came, still.gone, still.moved, still.owned, still.parented, still.values, still.lost);
        }
        if (!right) printf("     game %u, frame %d, line %d\n", from, frame, failed_at);
    }
    purr_shown_free(s);
    end(&raw);
    return right;
}

PURR_TEST(embed_shown_says_what_changed)
{
    for (uint32_t game = 1; game <= 12; game++) PURR_REQUIRE(play(game, 0, game % 2 ? PURR_SHOWN_PLACES : PURR_SHOWN_LOCAL));
}

PURR_TEST(embed_shown_among_many_others)
{
    for (uint32_t game = 21; game <= 28; game++) PURR_REQUIRE(play(game, 700, game % 2 ? PURR_SHOWN_PLACES | PURR_SHOWN_LOCAL : 0));
}

// A level's own Actor is shown by its class and by which of the level's it is, which another component says: an entity whose
// other component says another comes anew
PURR_TEST(embed_shown_as_a_part_says)
{
    says_more = true;
    bool right = true;
    for (uint32_t game = 41; game <= 52 && right; game++) right = play(game, game % 3 ? 0 : 700, game % 2 ? PURR_SHOWN_PLACES : PURR_SHOWN_LOCAL);
    says_more = false;
    PURR_CHECK(right);
}

// Another build that numbers a scene and the parts of one otherwise, as the match does with it: said which was which, no entity
// goes or comes for it. One whose number is gone from that build goes, and so do the parts shown with it
PURR_TEST(embed_shown_stays_as_its_numbers_change)
{
    enum { GONE = 1 }; // The scene that the other build hasn't
    static const int32_t scenes[][2] = {{0, 2}, {2, 0}}, parts[][2] = {{0, 7}, {1, 0}, {2, 1}, {3, 9}};
    PURR_REQUIRE(begin(61, 40));
    purr_shown *s = purr_shown_new();
    purr_packet raw = {0};
    purr_view_packet packet;
    asked much;
    purr_shown_class classes[8];
    purr_shown_follow(s, builds[0].schema, classes, follow(&builds[0], classes, false), PURR_SHOWN_LOCAL);
    for (uint32_t frame = 0; frame < 4; frame++) { // Until all are held
        write_packet(&raw, &builds[0], frame);
        PURR_REQUIRE(purr_shown_open(s, &packet, raw.bytes, raw.size, NULL, 0) && tell(s, &builds[0], &packet, PURR_SHOWN_LOCAL, false, &much));
    }
    uint32_t some = 0;
    for (int i = 0; i < count; i++) {
        entity *e = &world[i];
        int32_t *scene = &e->values[SCENE][0], *node = &e->values[PART][4];
        if (e->has[SCENE] && *scene >= 0) some++, *scene = *scene == GONE ? -1 : *scene == 0 ? 2 : 0;
        if (e->has[PART] && *node >= 0) some++, *node = parts[*node][1];
    }
    uint32_t go = 0, come_again = 0; // Those of the scene that's gone; the parts of one of those, shown without it from now on
    for (uint32_t i = 0; i < SLOTS; i++) {
        shows *is = &has_shown[i];
        if (!is->used) continue;
        if (is->kind == SCENE && is->as == GONE) go++;
        else if (is->kind == SCENE) is->as = is->as == 0 ? 2 : 0;
        if (is->kind != PART) continue;
        is->as = parts[is->as][1];
        for (uint32_t k = 0; is->root && k < SLOTS; k++)
            come_again += has_shown[k].used && has_shown[k].which == is->root && has_shown[k].kind == SCENE && has_shown[k].as == GONE;
    }
    purr_shown_renumber(s, builds[0].type[SCENE], scenes, 2);
    purr_shown_renumber(s, builds[0].type[PART], parts, 4);
    for (int i = 0; i <= KINDS; i++) said_of[i].stamp = 0;
    purr_shown_follow(s, builds[1].schema, classes, follow(&builds[1], classes, false), PURR_SHOWN_LOCAL);
    write_packet(&raw, &builds[1], 4);
    PURR_REQUIRE(purr_shown_open(s, &packet, raw.bytes, raw.size, NULL, 0) && tell(s, &builds[1], &packet, PURR_SHOWN_LOCAL, false, &much));
    PURR_CHECK(go > 0 && go + come_again < some / 2);
    PURR_CHECK(much.gone == go + come_again && much.came == come_again);
    purr_shown_free(s);
    end(&raw);
}

// A game with nothing a program shows (its match is data alone) follows no class: no entity comes, and nothing fails.
// Following some later shows them
PURR_TEST(embed_shown_follows_nothing)
{
    PURR_REQUIRE(begin(31, 40));
    purr_shown *s = purr_shown_new();
    purr_packet raw = {0};
    purr_view_packet packet;
    purr_shown_changes now;
    purr_shown_class classes[8];
    write_packet(&raw, &builds[0], 0);
    PURR_REQUIRE(purr_shown_open(s, &packet, raw.bytes, raw.size, NULL, 0));
    PURR_REQUIRE(!purr_shown_changes_of(s, builds[0].schema, &packet, &now)); // Nothing was said of what to follow
    PURR_REQUIRE(purr_shown_follow(s, builds[0].schema, NULL, 0, PURR_SHOWN_LOCAL));
    for (uint32_t frame = 1; frame < 20; frame++) {
        step(20);
        write_packet(&raw, &builds[0], frame);
        PURR_REQUIRE(purr_shown_open(s, &packet, raw.bytes, raw.size, NULL, 0));
        PURR_REQUIRE(purr_shown_changes_of(s, builds[0].schema, &packet, &now));
        PURR_REQUIRE(!now.came_count && !now.gone_count && !now.moved_count && !now.owned_count && !now.parented_count);
    }
    purr_shown_follow(s, builds[0].schema, classes, follow(&builds[0], classes, false), PURR_SHOWN_LOCAL);
    write_packet(&raw, &builds[0], 20);
    PURR_REQUIRE(purr_shown_open(s, &packet, raw.bytes, raw.size, NULL, 0));
    PURR_REQUIRE(purr_shown_changes_of(s, builds[0].schema, &packet, &now));
    PURR_REQUIRE(now.came_count > 0);
    // And none again, as a hot reload that takes out the last of them says: what was shown goes, by no class
    const uint32_t came = now.came_count;
    for (uint32_t i = 0; i < came; i++) purr_shown_hold(s, now.came[i]);
    PURR_REQUIRE(purr_shown_follow(s, builds[0].schema, NULL, 0, PURR_SHOWN_LOCAL));
    write_packet(&raw, &builds[0], 21);
    PURR_REQUIRE(purr_shown_open(s, &packet, raw.bytes, raw.size, NULL, 0));
    PURR_REQUIRE(purr_shown_changes_of(s, builds[0].schema, &packet, &now));
    PURR_REQUIRE(now.gone_count == came && !now.came_count);
    for (uint32_t i = 0; i < now.gone_count; i++) PURR_REQUIRE(now.shown[now.gone[i]].class_index == PURR_PACKET_NONE);
    purr_shown_free(s);
    end(&raw);
}

// ---------------------------------------------------------------------------
// The same as one block of bytes, to a program that reads nothing else. It places an entity by its body, else by its
// Transform, of which it wants two of the three numbers

enum { BY_SCENE, BY_NODE, BY_PART, BY_BODY, BY_TRANSFORM, READS_SCORE, READS_LOOKS, READS_STORE, READS };

typedef struct told {
    bool used, has_score, has_looks;
    purr_step_came came;
    uint32_t placed_by; // One of the reads, 0 for neither
    int32_t place[2], score[2], looks;
} told;

static told shows_told[SLOTS];

static void step_reads(const build *b, purr_step_read out[READS])
{
    memset(out, 0, READS * sizeof *out);
    out[BY_SCENE].is = (purr_shown_class){.type = b->type[SCENE], .absent = true, .as_size = 4};
    out[BY_NODE].is = (purr_shown_class){.type = b->type[NODE], .absent = true, .as_size = 4};
    out[BY_PART].is = (purr_shown_class){.type = b->type[PART], .absent = true, .absent_at = 16, .as_size = 20, .rooted = true};
    out[BY_BODY] = (purr_step_read){.is = {.type = b->type[BODY], .part = true}, .placed = 1, .part_count = 1, .parts = {{0, 4}}};
    out[BY_TRANSFORM] = (purr_step_read){.is = {.type = b->type[TRANSFORM], .part = true}, .placed = 1, .part_count = 2, .parts = {{0, 4}, {8, 4}}};
    out[READS_SCORE].is = (purr_shown_class){.type = b->type[SCORE], .part = true};
    out[READS_LOOKS].is = (purr_shown_class){.type = b->type[LOOKS], .part = true};
    out[READS_STORE].is = (purr_shown_class){.type = b->store, .part = true};
}

static bool take(const uint8_t **at, const uint8_t *end, void *out, const size_t size)
{
    if (size > (size_t)(end - *at)) return false;
    if (size) memcpy(out, *at, size);
    *at += (size + 3) / 4 * 4;
    return true;
}

// `whole`: rows may be said that are what they were
static bool hear(const uint8_t *bytes, const uint32_t size, const uint32_t frame, const uint32_t flags, const bool anew, const bool whole)
{
    const uint8_t *at = bytes, *end = bytes + size;
    purr_step_header header;
    SAME(bytes && take(&at, end, &header, sizeof header));
    SAME(header.magic == PURR_STEP_MAGIC && header.size == size && header.tick == frame && header.verified_tick == frame && header.in_match);
    SAME((header.anew != 0) == anew);
    if (anew) memset(shows_told, 0, sizeof shows_told);
    bool left[SLOTS] = {false}, under[SLOTS] = {false}; // `under`: another than it was, by which its place is said again
    for (uint32_t i = 0; i < header.gone_count; i++) {
        uint32_t slot;
        SAME(take(&at, end, &slot, sizeof slot) && slot < SLOTS && shows_told[slot].used);
        shows_told[slot].used = false;
        left[slot] = true;
    }
    for (uint32_t i = 0; i < header.came_count; i++) {
        purr_step_came came;
        SAME(take(&at, end, &came, sizeof came) && came.slot < SLOTS && !shows_told[came.slot].used && !left[came.slot]);
        shows_told[came.slot] = (told){.used = true, .came = came};
    }
    for (uint32_t i = 0; i < header.owned_count + header.parented_count; i++) {
        uint32_t pair[2];
        SAME(take(&at, end, pair, sizeof pair) && pair[0] < SLOTS && shows_told[pair[0]].used);
        if (i < header.owned_count) shows_told[pair[0]].came.owner = (int32_t)pair[1];
        else shows_told[pair[0]].came.parent = pair[1], under[pair[0]] = true;
    }
    for (uint32_t i = 0, last = 0; i < header.read_count; i++) {
        static uint32_t slots[SLOTS], masks[SLOTS];
        purr_step_rows rows;
        SAME(take(&at, end, &rows, sizeof rows) && rows.read >= BY_BODY && rows.read < READS && rows.read > last);
        SAME(rows.count <= SLOTS && (rows.count || rows.lost));
        last = rows.read;
        const bool parts = rows.read == BY_BODY || rows.read == BY_TRANSFORM;
        const uint32_t strides[READS] = {[BY_BODY] = 4, [BY_TRANSFORM] = 8, [READS_SCORE] = 8, [READS_LOOKS] = 4, [READS_STORE] = 4};
        SAME((rows.stride == strides[rows.read] || (!rows.count && !rows.stride)) && rows.fields == (parts ? 0 : 1));
        SAME(take(&at, end, slots, rows.count * sizeof *slots) && take(&at, end, masks, (size_t)rows.count * rows.fields * sizeof *masks));
        for (uint32_t k = 0; k < rows.count; k++) {
            int32_t value[2] = {0};
            SAME(take(&at, end, value, rows.stride));
            if (rows.read == READS_STORE) {
                SAME(rows.count == 1 && slots[k] == NONE && masks[k] == 1 && (whole || value[0] != store_shown));
                store_shown = value[0];
                continue;
            }
            SAME(slots[k] < SLOTS && shows_told[slots[k]].used);
            told *is = &shows_told[slots[k]];
            if (parts) {
                SAME(whole || (under[slots[k]] && rows.read == BY_TRANSFORM) || is->placed_by != rows.read || memcmp(is->place, value, sizeof value) != 0);
                is->placed_by = rows.read;
                memcpy(is->place, value, sizeof value);
            } else if (rows.read == READS_SCORE) { // Its second number is no field of its own
                SAME(whole || masks[k] == (!is->has_score || is->score[0] != value[0]));
                SAME(masks[k] || (is->has_score && is->score[0] == value[0]));
                is->has_score = true;
                memcpy(is->score, value, sizeof value);
            } else {
                SAME(masks[k] == 1 && (whole || !is->has_looks || is->looks != value[0]));
                is->has_looks = true;
                is->looks = value[0];
            }
        }
        for (uint32_t k = 0; k < rows.lost; k++) {
            uint32_t slot;
            SAME(take(&at, end, &slot, sizeof slot) && slot < SLOTS && shows_told[slot].used);
            told *is = &shows_told[slot];
            if (parts && is->placed_by == rows.read) is->placed_by = 0;
            if (rows.read == READS_SCORE) is->has_score = false;
            if (rows.read == READS_LOOKS) is->has_looks = false;
        }
    }

    // Against the match itself
    uint32_t due = 0, used = 0;
    static uint32_t slot_of[MOST];
    for (int i = 0; i < count; i++) {
        int32_t as = 0;
        slot_of[i] = NONE;
        if ((world[i].local && !(flags & PURR_SHOWN_LOCAL)) || kind_of(&world[i], &as) < 0) continue;
        for (uint32_t k = 0; k < SLOTS && slot_of[i] == NONE; k++)
            if (shows_told[k].used && shows_told[k].came.birth == world[i].birth && shows_told[k].came.lineage == world[i].lineage) slot_of[i] = k;
        SAME(slot_of[i] != NONE);
        due++;
    }
    for (uint32_t i = 0; i < SLOTS; i++) used += shows_told[i].used;
    SAME(used == due);
    for (int i = 0; i < count; i++) {
        const entity *e = &world[i];
        if (slot_of[i] == NONE) continue;
        const told *is = &shows_told[slot_of[i]];
        int32_t as = 0;
        const int kind = kind_of(e, &as);
        SAME(is->came.read == (kind == SCENE ? BY_SCENE : kind == NODE ? BY_NODE : BY_PART));
        SAME(memcmp(is->came.as + (kind == PART ? 16 : 0), &as, sizeof as) == 0);
        SAME(is->came.owner == (e->has[OWNER] ? e->values[OWNER][0] : 0));
        SAME(is->came.parent == (e->parent < 0 ? NONE : slot_of[e->parent]));
        SAME(is->placed_by == (e->has[BODY] ? BY_BODY : e->has[TRANSFORM] ? BY_TRANSFORM : 0u));
        if (is->placed_by == BY_BODY) SAME(is->place[0] == e->values[BODY][0]);
        if (is->placed_by == BY_TRANSFORM) SAME(is->place[0] == e->values[TRANSFORM][0] && is->place[1] == e->values[TRANSFORM][2]);
        SAME(is->has_score == e->has[SCORE] && (!is->has_score || memcmp(is->score, e->values[SCORE], sizeof is->score) == 0));
        SAME(is->has_looks == e->has[LOOKS] && (!is->has_looks || is->looks == e->values[LOOKS][0]));
    }
    SAME(store_shown == store_value);

    SAME(header.event_count == event_count && (event_count > 0) == (header.strings_count > 0) && header.strings_count == event_count);
    for (uint32_t i = 0; i < event_count; i++) {
        purr_step_event is;
        uint32_t text[2], entry[2], slot = NONE;
        SAME(take(&at, end, &is, sizeof is) && is.size == sizeof text && take(&at, end, text, sizeof text));
        for (int k = 0; k < count; k++)
            if (world[k].birth == events[i].birth && world[k].lineage == events[i].lineage) slot = slot_of[k];
        for (uint32_t k = 0; k < SLOTS && slot == NONE; k++) // ...or the one it left just now
            if (left[k] && events[i].birth && shows_told[k].came.birth == events[i].birth && shows_told[k].came.lineage == events[i].lineage) slot = k;
        SAME(is.birth == events[i].birth && is.lineage == events[i].lineage && is.slot == slot && is.type == builds[0].said);
        SAME(is.tick == events[i].tick && is.flags == PURR_VIEW_EVENT_PREDICTED && text[0] >= 1 && text[0] <= header.strings_count);
        memcpy(entry, bytes + header.strings_at + (text[0] - 1) * sizeof entry, sizeof entry);
        const uint8_t *said_text = bytes + header.strings_at + header.strings_count * sizeof entry + entry[0];
        SAME(entry[1] == strlen(events[i].text) && said_text + entry[1] <= end && memcmp(said_text, events[i].text, entry[1]) == 0);
    }
    SAME(event_count ? bytes + header.strings_at == at : at == end);
    return true;
}

static bool play_steps(const uint32_t from, const int others, const uint32_t flags)
{
    if (!begin(from, others)) return false;
    memset(shows_told, 0, sizeof shows_told);
    purr_step *s = purr_step_new();
    purr_packet raw = {0};
    purr_step_read reads[READS];
    int is = 0;
    bool right = true;
    failed_at = 0;
    for (uint32_t frame = 0; frame < 400 && right; frame++) {
        const bool rests = roll(4) == 0, again = frame == 0 || frame == 150 || frame == 200 || frame == 300;
        bool lost = false;
        for (uint32_t i = 0; i < SLOTS && frame % 5 == 4; i++) { // The program lost what it showed some with
            if (!shows_told[i].used || roll(20)) continue;
            purr_step_let_go(s, i);
            shows_told[i] = (told){0};
            lost = true; // What is under it has all of its own said
        }
        step(rests ? 0 : roll(5) == 0 ? 40 : 1 + roll(4));
        event_count = roll(3) ? 0 : roll(5);
        for (uint32_t i = 0; i < event_count; i++) {
            const entity *to = count && roll(4) ? &world[roll((uint32_t)count)] : NULL;
            events[i] = (event){.birth = to ? to->birth : 0, .lineage = to ? to->lineage : 0, .tick = roll(1000)};
            snprintf(events[i].text, sizeof events[i].text, "said %u", roll(100000));
        }
        uint32_t size = 0;
        if (frame == 200 || frame == 300) { // Another build, which shows the same
            is ^= 1;
            for (int i = 0; i <= KINDS; i++) said_of[i].stamp = 0;
            write_packet(&raw, &builds[is], frame);
            right = purr_step_take(s, raw.bytes, raw.size, &size) == NULL && size == 0;
        }
        const bool anew = frame == 0 || frame == 150;
        step_reads(&builds[is], reads);
        if (again) right = right && purr_step_follow(s, builds[is].json, (uint32_t)strlen(builds[is].json), reads, READS, flags | (anew ? PURR_SHOWN_ANEW : 0));
        write_packet(&raw, &builds[is], frame);
        const uint8_t *block = purr_step_take(s, raw.bytes, raw.size, &size);
        right = right && hear(block, size, frame, flags, anew, again || lost);
        if (right) { // The same packet again says nothing but what happened
            event_count = 0;
            write_packet(&raw, &builds[is], frame);
            block = purr_step_take(s, raw.bytes, raw.size, &size);
            right = hear(block, size, frame, flags, false, lost) && (lost || size == sizeof(purr_step_header)); // (...and who is under those that came again)
        }
        if (!right) printf("     steps of game %u, frame %u, line %d\n", from, frame, failed_at);
    }
    purr_step_free(s);
    end(&raw);
    return right;
}

PURR_TEST(embed_shown_as_one_block)
{
    for (uint32_t game = 41; game <= 50; game++) PURR_REQUIRE(play_steps(game, game % 3 ? 0 : 400, game % 2 ? PURR_SHOWN_LOCAL : 0));
}

PURR_TEST(embed_shown_step_refuses_what_it_cannot_read)
{
    PURR_REQUIRE(begin(3, 0));
    purr_step *s = purr_step_new();
    purr_step_read reads[READS];
    purr_packet raw = {0};
    uint32_t size = 1;
    const char *json = builds[0].json;
    const uint32_t length = (uint32_t)strlen(json);
    write_packet(&raw, &builds[0], 1);
    PURR_CHECK(!purr_step_take(s, raw.bytes, raw.size, &size) && size == 0); // Nothing is followed yet
    step_reads(&builds[0], reads);
    PURR_CHECK(!purr_step_follow(s, json, length / 2, reads, READS, 0));
    reads[BY_TRANSFORM].parts[1].size = 8; // Past the end of its value
    PURR_CHECK(!purr_step_follow(s, json, length, reads, READS, 0));
    reads[BY_TRANSFORM].parts[1].size = 3;
    PURR_CHECK(!purr_step_follow(s, json, length, reads, READS, 0));
    step_reads(&builds[0], reads);
    reads[BY_BODY].part_count = PURR_STEP_PARTS + 1;
    PURR_CHECK(!purr_step_follow(s, json, length, reads, READS, 0));
    step_reads(&builds[0], reads);
    reads[BY_BODY].is.type = 1000;
    PURR_CHECK(!purr_step_follow(s, json, length, reads, READS, 0));
    step_reads(&builds[0], reads);
    PURR_REQUIRE(purr_step_follow(s, json, length, reads, READS, 0));
    PURR_CHECK(!purr_step_take(s, raw.bytes, raw.size - 8, &size) && size == 0);
    PURR_CHECK(purr_step_take(s, raw.bytes, raw.size, &size) && size > sizeof(purr_step_header));
    purr_step_free(s);
    end(&raw);
}
