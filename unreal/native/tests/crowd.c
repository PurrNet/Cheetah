// What a frame with ten thousand Actors costs, short of Unreal's own part: `crowd <purr_unreal> <game folder>`, the game of
// tests/crowd built as a packaged one is. No Unreal is here, so the Actors are plain memory, an Actor and its root apart as
// Unreal has them, and `show` below is FPurrMirror::Update (unreal/Purr/Source/Purr/Private/PurrMirror.cpp) without the
// engine's calls: what is asked of the bridge, and what is looked up, compared and written. A measurement, printed as
// [measured] lines and held to no number: run it alone, in an optimized build. What is checked is that every Actor has
// what the match says.

#if !defined(_WIN32) && !defined(_DEFAULT_SOURCE)
#define _DEFAULT_SOURCE // clock_gettime under strict C
#endif

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "program.h"

#define CROWD 10000u
#define FRAMES 480
#define NONE PURR_UNREAL_NONE

// An Actor and its root component, as far apart and as big as Unreal's are, some 1 KB and 700 bytes
typedef struct root {
    uint8_t before[256];
    double position[3], rotation[4], scale[3];
    uint8_t after[360];
} root;
typedef struct actor {
    uint8_t before[256];
    root *root;
    int32_t owner;
    bool mine;
    int32_t number, steps, health, life; // UPROPERTYs
    bool walks, beats, invites;
    int32_t heard;
    uint8_t after[640];
} actor;

typedef struct key {
    uint64_t birth, lineage;
} key;

// TMap<FPurrEntity, FTrackedActor>: its items side by side, and a table of chains of them
typedef struct tracked {
    key of;
    actor *shows;
    bool used;
    uint32_t next;
} tracked;
typedef struct map {
    tracked *items;
    uint32_t *heads;
    uint32_t count, capacity, buckets, unused;
} map;

static uint32_t hash(const key k)
{
    const uint64_t h = k.birth * 0x9E3779B97F4A7C15ull ^ (k.lineage * 0xC2B2AE3D27D4EB4Full + (k.birth >> 29));
    return (uint32_t)(h ^ h >> 32);
}

static tracked *map_find(const map *m, const key k)
{
    for (uint32_t i = m->buckets ? m->heads[hash(k) & (m->buckets - 1)] : NONE; i != NONE; i = m->items[i].next)
        if (m->items[i].of.birth == k.birth && m->items[i].of.lineage == k.lineage) return &m->items[i];
    return NULL;
}

static tracked *map_add(map *m, const key k)
{
    if (m->unused == NONE && m->count == m->capacity) {
        m->capacity = m->capacity ? m->capacity * 2 : 64;
        m->items = realloc(m->items, m->capacity * sizeof *m->items);
        m->buckets = m->capacity;
        m->heads = realloc(m->heads, m->buckets * sizeof *m->heads);
        if (!m->items || !m->heads) abort();
        memset(m->heads, 0xFF, m->buckets * sizeof *m->heads);
        for (uint32_t i = 0; i < m->count; i++) {
            if (!m->items[i].used) continue;
            uint32_t *head = &m->heads[hash(m->items[i].of) & (m->buckets - 1)];
            m->items[i].next = *head;
            *head = i;
        }
    }
    const uint32_t at = m->unused != NONE ? m->unused : m->count++;
    if (m->unused != NONE) m->unused = m->items[at].next;
    uint32_t *head = &m->heads[hash(k) & (m->buckets - 1)];
    m->items[at] = (tracked){.of = k, .used = true, .next = *head};
    *head = at;
    return &m->items[at];
}

static void map_remove(map *m, const uint32_t at)
{
    uint32_t *from = &m->heads[hash(m->items[at].of) & (m->buckets - 1)];
    while (*from != at) from = &m->items[*from].next;
    *from = m->items[at].next;
    m->items[at] = (tracked){.next = m->unused};
    m->unused = at;
}

typedef enum kind { WHOLE, TRUTH } kind;
typedef struct step { // A UPROPERTY, and where the match's value has it
    const char *name;
    kind kind;
    size_t at;
    purr_unreal_field field;
} step;
typedef struct class {
    const char *name;
    uint32_t type, step_count;
    step steps[8];
} class;
static class classes[] = {
    {.name = "ASimulatedActor"},
    {.name = "AWalker", .step_count = 5, .steps = {{"Number", WHOLE, offsetof(actor, number), {0}}, {"Steps", WHOLE, offsetof(actor, steps), {0}},
        {"Health", WHOLE, offsetof(actor, health), {0}}, {"bWalks", TRUTH, offsetof(actor, walks), {0}}, {"bBeats", TRUTH, offsetof(actor, beats), {0}}}},
    {.name = "AGuest", .step_count = 1, .steps = {{"Life", WHOLE, offsetof(actor, life), {0}}}},
    {.name = "ACrowd", .step_count = 1, .steps = {{"bInvites", TRUTH, offsetof(actor, invites), {0}}}},
};
#define CLASSES (sizeof classes / sizeof *classes)
static uint32_t beat; // The event AWalker::Heard hears

typedef struct mirror {
    map actors;
    actor **shows; // By slot
    uint32_t slots;
    uint32_t came, went, heard, written; // Counted, rows and places written among them
} mirror;

static void learn(const purr_unreal_api *api, purr_unreal_match *m)
{
    purr_unreal_class follows[CLASSES] = {0};
    for (uint32_t c = 0; c < CLASSES; c++) {
        follows[c].type = classes[c].type = api->type(m, classes[c].name);
        for (uint32_t s = 0; s < classes[c].step_count; s++)
            if (!api->field(m, classes[c].type, classes[c].steps[s].name, &classes[c].steps[s].field)) check(false, classes[c].steps[s].name);
    }
    beat = api->type(m, "FBeat");
    api->follow(m, follows, CLASSES, true);
}

static void turn(const double q[4], const double v[3], double out[3])
{
    const double t[3] = {2 * (q[1] * v[2] - q[2] * v[1]), 2 * (q[2] * v[0] - q[0] * v[2]), 2 * (q[0] * v[1] - q[1] * v[0])};
    out[0] = v[0] + q[3] * t[0] + q[1] * t[2] - q[2] * t[1];
    out[1] = v[1] + q[3] * t[1] + q[2] * t[0] - q[0] * t[2];
    out[2] = v[2] + q[3] * t[2] + q[0] * t[1] - q[1] * t[0];
}

// UPurrMatch::PlaceOfRow: up the entity's parents, a FTransform each
static bool place_of(const purr_unreal_api *api, purr_unreal_match *m, uint32_t row, double position[3], double rotation[4], double scale[3])
{
    for (int i = 0; i < 3; i++) position[i] = 0, rotation[i] = 0, scale[i] = 1;
    rotation[3] = 1;
    for (uint32_t left = api->entity_count(m); row != NONE && left > 0; left--) {
        purr_unreal_place at;
        if (!api->place(m, row, &at)) return false;
        const float *p = at.position, *r = at.rotation, *s = at.scale;
        const double q[4] = {(double)r[0], (double)r[1], (double)r[2], (double)r[3]}, o[4] = {rotation[0], rotation[1], rotation[2], rotation[3]};
        for (int i = 0; i < 3; i++) position[i] *= (double)s[i], scale[i] *= (double)s[i];
        turn(q, position, position);
        for (int i = 0; i < 3; i++) position[i] += (double)p[i];
        rotation[0] = q[3] * o[0] + q[0] * o[3] + q[1] * o[2] - q[2] * o[1];
        rotation[1] = q[3] * o[1] - q[0] * o[2] + q[1] * o[3] + q[2] * o[0];
        rotation[2] = q[3] * o[2] + q[0] * o[1] - q[1] * o[0] + q[2] * o[3];
        rotation[3] = q[3] * o[3] - q[0] * o[0] - q[1] * o[1] - q[2] * o[2];
        row = at.parent;
    }
    return true;
}

static void put(actor *a, const double position[3], const double rotation[4], const double scale[3])
{
    memcpy(a->root->position, position, sizeof a->root->position);
    memcpy(a->root->rotation, rotation, sizeof a->root->rotation);
    memcpy(a->root->scale, scale, sizeof a->root->scale);
}

static void copy(const step *s, actor *a, const uint8_t *value)
{
    uint8_t *to = (uint8_t *)a + s->at;
    if (s->kind == TRUTH && s->field.size == 1) *(bool *)to = value[s->field.offset] != 0;
    else if (s->field.size == 4) memcpy(to, value + s->field.offset, 4);
}

static uint32_t row_at(const purr_unreal_rows *rows, const uint32_t k)
{
    uint32_t row;
    memcpy(&row, rows->rows + (size_t)k * sizeof row, sizeof row);
    return row;
}

static actor *made(void)
{
    actor *a = calloc(1, sizeof *a);
    root *r = calloc(1, sizeof *r);
    if (!a || !r) abort();
    a->root = r;
    return a;
}

static void placed(const purr_unreal_api *api, purr_unreal_match *m, const uint32_t row, actor *a)
{
    double position[3], rotation[4], scale[3];
    if (place_of(api, m, row, position, rotation, scale)) put(a, position, rotation, scale);
}

// FPurrMirror::Update
static void show(const purr_unreal_api *api, purr_unreal_match *m, mirror *to)
{
    purr_unreal_changes now;
    if (!api->changes(m, &now)) return;
    for (uint32_t i = 0; i < now.came_count; i++) {
        const uint32_t slot = now.came[i];
        const purr_unreal_shown *is = &now.shown[slot];
        if (to->slots <= slot) {
            const uint32_t room = slot + slot / 2 + 64;
            to->shows = realloc(to->shows, room * sizeof *to->shows);
            if (!to->shows) abort();
            memset(to->shows + to->slots, 0, (room - to->slots) * sizeof *to->shows);
            to->slots = room;
        }
        actor *a = made();
        placed(api, m, is->row, a);
        a->mine = is->mine;
        a->owner = is->owner;
        map_add(&to->actors, (key){is->birth, is->lineage})->shows = to->shows[slot] = a;
        api->hold(m, slot);
    }
    for (uint32_t c = 0; c < CLASSES; c++) {
        purr_unreal_values rows;
        if (!classes[c].step_count) continue;
        api->values(m, classes[c].type, &rows);
        for (uint32_t k = 0; k < rows.count; k++)
            for (uint32_t s = 0; s < classes[c].step_count; s++) copy(&classes[c].steps[s], to->shows[rows.slots[k]], rows.values[k]);
        to->written += rows.count;
    }
    for (uint32_t i = 0; i < now.owned_count; i++) {
        to->shows[now.owned[i]]->mine = now.shown[now.owned[i]].mine;
        to->shows[now.owned[i]]->owner = now.shown[now.owned[i]].owner;
    }
    for (uint32_t i = 0; i < now.moved_count; i++) placed(api, m, now.shown[now.moved[i]].row, to->shows[now.moved[i]]);
    purr_unreal_event event;
    while (api->event(m, &event)) {
        const tracked *whom = event.verified || event.type != beat ? NULL : map_find(&to->actors, (key){event.birth, event.lineage});
        if (whom && event.size >= 4) memcpy(&whom->shows->heard, event.value, 4), to->heard++;
    }
    for (uint32_t i = 0; i < now.gone_count; i++) {
        const purr_unreal_shown *was = &now.shown[now.gone[i]];
        actor *a = to->shows[now.gone[i]];
        free(a->root);
        free(a);
        to->shows[now.gone[i]] = NULL;
        map_remove(&to->actors, (uint32_t)(map_find(&to->actors, (key){was->birth, was->lineage}) - to->actors.items));
    }
    to->came += now.came_count;
    to->went += now.gone_count;
    to->written += now.moved_count;
}

// Each Actor against the match's own word for it
static void agrees(const purr_unreal_api *api, purr_unreal_match *m, const mirror *of, const char *when)
{
    purr_unreal_rows rows, at;
    uint32_t wrong = 0, shown = 0, seen = 0, where = 0;
    const class *c = &classes[1];
    const uint32_t place = api->type(m, "Transform");
    purr_unreal_field position;
    if (!api->rows(m, c->type, &rows) || !api->rows(m, place, &at) || !api->field(m, place, "localPosition", &position)) wrong++;
    for (uint32_t k = 0; !wrong && k < rows.count; k++, seen++) {
        for (uint32_t left = at.count; left > 0 && row_at(&at, where) != row_at(&rows, k); left--) where = (where + 1) % at.count;
        purr_unreal_entity e;
        const tracked *t = api->entity(m, row_at(&rows, k), &e) ? map_find(&of->actors, (key){e.birth, e.lineage}) : NULL;
        int32_t said[3];
        float x[3] = {-1};
        for (int s = 0; s < 3; s++) memcpy(&said[s], rows.values + (size_t)k * rows.stride + c->steps[s].field.offset, 4);
        if (at.count) memcpy(x, at.values + (size_t)where * at.stride + position.offset, sizeof x);
        if (!t || t->shows->number != said[0] || t->shows->steps != said[1] || t->shows->health != said[2] || t->shows->root->position[0] != (double)x[0] ||
            t->shows->root->position[1] != (double)x[1] || t->shows->root->position[2] != (double)x[2] || t->shows->root->scale[0] != 1 || t->shows->root->rotation[3] != 1) wrong++;
    }
    for (uint32_t i = 0; i < of->actors.count; i++) shown += of->actors.items[i].used;
    if (api->rows(m, classes[2].type, &rows)) seen += rows.count;
    if (wrong || shown != seen + 1) printf("     %s: %u wrong, %u shown of %u\n", when, wrong, shown, seen + 1);
    check(!wrong && shown == seen + 1, when);
}

static double sorted(double *all, const int count, const double part)
{
    qsort(all, (size_t)count, sizeof *all, compare_times);
    return count ? all[(int)((count - 1) * part)] : 0;
}

static void tell(const purr_unreal_api *api, purr_unreal_match *m, const char *command, const void *value, const uint32_t size)
{
    char why[512] = "";
    purr_unreal_rows rows;
    purr_unreal_entity e;
    const purr_unreal_value v = {.data = value, .size = size};
    const bool sent = api->rows(m, classes[3].type, &rows) && rows.count == 1 && api->entity(m, row_at(&rows, 0), &e) &&
        api->command(m, command, e.birth, e.lineage, &v, size > 0, why, sizeof why);
    if (!sent) printf("     %s\n", why);
    check(sent, command);
}

typedef struct took {
    double frame, show; // Of a frame with a tick due, the median
} took;

// 480 frames at 120 a second of a match that ticks 60 times: every other one has a tick due
static took scene(const purr_unreal_api *api, purr_unreal_match *m, mirror *to, const char *name)
{
    static double frames[2][FRAMES], shows[2][FRAMES];
    int count[2] = {0};
    for (int i = -60; i < FRAMES; i++) {
        if (!i) to->written = 0;
        purr_unreal_status before, after;
        api->status(m, &before);
        const double from = micros();
        const bool read = api->frame(m, 1.0f / 120.0f, 1280, 720, NULL);
        const double mid = micros();
        show(api, m, to);
        const double end = micros();
        api->status(m, &after);
        if (!read) check(false, api->last_error(m));
        if (i < 0) continue;
        const int ticked = after.predicted_tick != before.predicted_tick;
        frames[ticked][count[ticked]] = mid - from;
        shows[ticked][count[ticked]++] = end - mid;
    }
    for (int t = 1; t >= 0; t--)
        printf("[measured] %s, %s, %d frames: frame %.0f us (p95 %.0f), show %.0f us (p95 %.0f)\n", name, t ? "a tick due" : "no tick", count[t],
               sorted(frames[t], count[t], 0.5), sorted(frames[t], count[t], 0.95), sorted(shows[t], count[t], 0.5), sorted(shows[t], count[t], 0.95));
    agrees(api, m, to, name);
    return (took){sorted(frames[1], count[1], 0.5), sorted(shows[1], count[1], 0.5)};
}

// The same Actors moved and their fields written from arrays, with no match
static void by_hand(const mirror *of)
{
    static double at[CROWD + 1][3], took[FRAMES];
    static int32_t fields[CROWD + 1][3];
    static actor *all[CROWD + 1];
    uint32_t count = 0;
    for (uint32_t i = 0; i < of->actors.count && count <= CROWD; i++)
        if (of->actors.items[i].used) all[count++] = of->actors.items[i].shows;
    const double upright[4] = {0, 0, 0, 1}, whole[3] = {1, 1, 1};
    for (uint32_t i = 0; i < count; i++) {
        memcpy(at[i], all[i]->root->position, sizeof at[i]);
        fields[i][0] = all[i]->number, fields[i][1] = all[i]->steps, fields[i][2] = all[i]->health;
    }
    for (int f = 0; f < FRAMES; f++) {
        const double from = micros();
        for (uint32_t i = 0; i < count; i++) {
            put(all[i], at[i], upright, whole);
            all[i]->number = fields[i][0], all[i]->steps = fields[i][1], all[i]->health = fields[i][2];
        }
        took[f] = micros() - from;
    }
    printf("[measured] by hand, %u moved and written from arrays: %.0f us (p95 %.0f)\n", count, sorted(took, FRAMES, 0.5), sorted(took, FRAMES, 0.95));
}

// A field of every entity, as a program with no Actors reads it: a column at once, and an entity at a time
static void reads(const purr_unreal_api *api, purr_unreal_match *m)
{
    static double column[FRAMES], one[FRAMES], who[FRAMES];
    static key keys[CROWD + 64];
    const uint32_t entities = api->entity_count(m);
    uint32_t known = 0;
    for (uint32_t row = 0; row < entities && known < CROWD + 64; row++) {
        purr_unreal_entity e;
        if (api->entity(m, row, &e) && !e.local) keys[known++] = (key){e.birth, e.lineage};
    }
    int64_t want = (int64_t)CROWD * (CROWD - 1) / 2, sums[3] = {0};
    for (int f = 0; f < FRAMES; f++) {
        const double from = micros();
        purr_unreal_rows rows = {0};
        sums[0] = 0;
        if (purr_unreal_column(api, m, "AWalker", "Number", 4, &rows))
            for (uint32_t k = 0; k < rows.count; k++) {
                int32_t v;
                memcpy(&v, rows.values + (size_t)k * rows.stride, sizeof v);
                sums[0] += v;
            }
        column[f] = micros() - from;
    }
    const int times = 20;
    for (int f = 0; f < times; f++) {
        const double from = micros();
        sums[1] = 0;
        for (uint32_t row = 0; row < entities; row++) {
            int32_t v = 0;
            if (api->read(m, row, "AWalker", "Number", &v, sizeof v)) sums[1] += v;
        }
        one[f] = micros() - from;
    }
    for (int f = 0; f < times; f++) {
        const double from = micros();
        sums[2] = 0;
        for (uint32_t i = 0; i < known; i++) {
            int32_t v = 0;
            if (api->read(m, api->find(m, keys[i].birth, keys[i].lineage), "AWalker", "Number", &v, sizeof v)) sums[2] += v;
        }
        who[f] = micros() - from;
    }
    printf("[measured] one field of %u: a column %.1f us, an entity at a time %.0f us, by which it is %.0f us\n", CROWD, sorted(column, FRAMES, 0.5),
           sorted(one, times, 0.5), sorted(who, times, 0.5));
    check(sums[0] == want && sums[1] == want && sums[2] == want, "each read adds up");
}

int main(const int argc, char **argv)
{
    const purr_unreal_api *api = argc == 3 ? load_bridge(argv[1]) : NULL;
    if (!api) return 2;
    char why[1024] = "";
    purr_unreal_match *m = api->open(argv[2], "", PURR_UNREAL_PLAYER, "", "", why, sizeof why);
    if (!m) return printf("FAIL %s\n", why), 1;
    api->request(m, PURR_UNREAL_START, NULL, 0);
    for (int i = 0; i < 10; i++) api->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
    learn(api, m);
    mirror shown = {.actors.unused = NONE};
    const double from = micros();
    show(api, m, &shown);
    printf("[measured] the first %u shown: %.0f us\n", shown.came, micros() - from);
    int32_t each = 0, beats = 1000;
    uint8_t on = 1;
    const took standing = scene(api, m, &shown, "standing");
    check(!shown.written, "nothing is written of those that stand");
    reads(api, m);
    each = 100;
    tell(api, m, "ACrowd_Walk", &each, 4);
    scene(api, m, &shown, "one in 100 walking");
    check(shown.written <= FRAMES * 200, "and of who walks, their own");
    each = 1;
    tell(api, m, "ACrowd_Walk", &each, 4);
    const took walking = scene(api, m, &shown, "walking");
    each = 0;
    tell(api, m, "ACrowd_Walk", &each, 4);
    tell(api, m, "ACrowd_Beat", &beats, 4);
    shown.heard = 0;
    scene(api, m, &shown, "standing, 1,000 events a tick");
    check(shown.heard >= 1000 * (FRAMES / 2 - 1), "each was heard");
    beats = 0;
    tell(api, m, "ACrowd_Beat", &beats, 4);
    tell(api, m, "ACrowd_Invite", &on, 1);
    shown.came = shown.went = 0;
    scene(api, m, &shown, "standing, one comes and one goes a tick");
    check(shown.came >= FRAMES / 2 && shown.went >= FRAMES / 2 - 30, "each came and went");
    on = 0;
    tell(api, m, "ACrowd_Invite", &on, 1);
    tell(api, m, "ACrowd_Lade", NULL, 0);
    for (int i = 0; i < 120; i++) api->frame(m, 1.0f / 60.0f, 1280, 720, NULL), show(api, m, &shown);
    const took laden = scene(api, m, &shown, "standing, each with 160 bytes no class shows");
    check(!shown.written, "nor of what no class shows");
    by_hand(&shown);
    // tools/conformance.mjs reads it:
    printf("PURR_CONFORMANCE {\"scenario\":\"C11_frame_perf\",\"frontend\":\"unreal\",\"pass\":%s,\"metrics\":{\"actors\":%u,"
           "\"standingFrameUs\":%.0f,\"standingShowUs\":%.0f,\"walkingFrameUs\":%.0f,\"walkingShowUs\":%.0f,\"unshownFrameUs\":%.0f}}\n",
           failed ? "false" : "true", CROWD, standing.frame, standing.show, walking.frame, walking.show, laden.frame);
    api->close(m);
    return failed ? 1 : 0;
}
