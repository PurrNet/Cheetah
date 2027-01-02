// What frames draw of random worlds, each thing held against the world it has to come from: the confirmed one for what's far,
// the predicted one for what's near, each on its way from its own tick before. Its objects too, which change, go and are
// handed from one to another in between. Run by hand with a number, it goes on for so many matches from that one on.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/embed_game.h"
#include "purr/inspect.h"
#include "purr/layout.h"
#ifdef RENEWS
#include "jobs_in_turn.h"
#ifdef PURR_DRAW_THREADS
#include "purr/platform.h"
#endif
#endif
#include "purr_test.h"

extern const purr_embed_game purr_game_embed;

// Where a store has each field (the order of predict_draw_objects.purr's types)
enum { CORE, FLOATS, BAG, BAGS, READS };
enum { HUE, COINS, NAME, CORE_OF, NOTES };

typedef struct world_pair { // A world a frame draws from, and the tick before
    const purr_world *now, *before;
    float t;
} world_pair;

typedef struct all_reads {
    Read *items;
    uint32_t count, room;
} all_reads;

static purr_world confirmed, confirmed_was, predicted, predicted_was, tags, ahead;
static purr_local local;
static purr_views views;
static purr_packet kept, fresh;
static all_reads wants, before, drawn; // What a frame has to show, what the last one showed as it was, and this one does
static uint64_t now_seed;
static int now_step, wrongs;
static int32_t been; // How many of what views wrote down other frames did
static uint64_t counts[16], of_far[16], glided, packed_rows;
static uint64_t handed[2][2]; // Where a field had another the tick before: by side, one that had been made since, or one the match had
static uint64_t dice;
// How a packet has each type: an object as what it holds. Only the schema is made of it: the build has the game call this for
// purr_schema_json (compiler/tests/CMakeLists.txt)
static const purr_layout *packets;
uint32_t purr_schema_json(const purr_layout *layout, const purr_embed_game *embed, uint64_t hash, uint64_t types_hash, const char *title,
                          uint32_t tick_rate, const purr_dev_command *dev, char *out, uint32_t capacity)
{
    (void)embed, (void)hash, (void)types_hash, (void)title, (void)tick_rate, (void)dev, (void)out, (void)capacity;
    packets = layout;
    return 0;
}

static uint32_t roll(const uint32_t below)
{
    dice += UINT64_C(0x9e3779b97f4a7c15);
    return (uint32_t)((purr_random_mix(dice) >> 32) % below);
}

static void wrong(const char *what, const Read *got, const Read *want)
{
    if (wrongs++ < 6) {
        const Read none = {.by = -1}, *const g = got ? got : &none, *const w = want ? want : &none;
        printf("seed %llu step %d: %s: by %d of %llu/%llu, drawn %d: %d %g %g %g %g %d, not %d: %d %g %g %g %g %d\n", (unsigned long long)now_seed, now_step, what,
               got ? g->by : w->by, (unsigned long long)(got ? g : w)->of.birth, (unsigned long long)(got ? g : w)->of.lineage, g->by, g->id, (double)g->a, (double)g->b,
               (double)g->c, (double)g->d, g->n, w->by, w->id, (double)w->a, (double)w->b, (double)w->c, (double)w->d, w->n);
    }
}

static void add(all_reads *all, const Read r)
{
    if (all->count == all->room) {
        all->room = all->room * 2u + 64u;
        all->items = realloc(all->items, all->room * sizeof *all->items);
        if (!all->items) abort();
    }
    all->items[all->count++] = r;
}

static const void *held(const purr_world *w, const uint32_t store, const uint32_t column, const uint32_t size, const uint32_t id)
{
    const void *const at = purr_objects_read_at(&w->purr_stores[store], column, size, id);
    if (!at) abort();
    return at;
}

static float hue_of(const purr_world *w, const uint32_t bag) { return *(const float *)held(w, BAG, HUE, 4u, bag); }
static float heat_of(const purr_world *w, const uint32_t bag) { return *(const float *)held(w, CORE, 0u, 4u, *(const uint32_t *)held(w, BAG, CORE_OF, 4u, bag)); }

static int32_t whole_of(const purr_world *w, const uint32_t bag)
{
    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&w->heap;
    const purr_str name = purr_text_view(*(const purr_text *)held(w, BAG, NAME, sizeof(purr_text), bag));
    const purr_list notes = *(const purr_list *)held(w, FLOATS, 0u, sizeof(purr_list), *(const uint32_t *)held(w, BAG, NOTES, 4u, bag));
    return *(const int32_t *)held(w, BAG, COINS, 4u, bag) * 7 + (int32_t)name.bytes * 3
         + *(const int32_t *)held(w, CORE, 1u, 4u, *(const uint32_t *)held(w, BAG, CORE_OF, 4u, bag)) + purr_list_count(notes) * 1000;
}

// What a field shows of bag `now`, which had `was` the tick before (0: no tick before): from what the one showed to what the other has
static void bag_read(Read *r, const world_pair *p, const uint32_t was, const uint32_t now)
{
    r->a = hue_of(p->now, now);
    r->b = heat_of(p->now, now);
    r->n = whole_of(p->now, now);
    if (!was) return;
    const float a = hue_of(p->before, was), b = heat_of(p->before, was);
    glided += a != r->a || b != r->b;
    if (was != now) handed[p->now == &confirmed][purr_objects_read_at(&p->before->purr_stores[BAG], HUE, 4u, now) != NULL]++;
    r->a = purr_lerp_f(a, r->a, p->t);
    r->b = purr_lerp_f(b, r->b, p->t);
}

static Read thing_read(const world_pair *p, const purr_entity e, const int by, const bool glides)
{
    const Thing now = purr_get_Thing(p->now, e);
    Read r = {.by = by, .of = e, .id = now.id, .c = now.at.x, .d = purr_get_Level(p->now, e).height};
    const bool from = glides && p->before && p->t < 1.0f && purr_has_Thing(p->before, e);
    const Thing was = from ? purr_get_Thing(p->before, e) : (Thing){0};
    bag_read(&r, p, from ? was.bag.id : 0u, now.bag.id);
    if (!from) return r;
    r.c = purr_lerp_f(was.at.x, r.c, p->t);
    r.d = purr_lerp_f(purr_get_Level(p->before, e).height, r.d, p->t);
    return r;
}

static Read extra_read(const world_pair *p, const purr_entity e, const int by, const bool glides)
{
    const Extra now = purr_get_Extra(p->now, e);
    Read r = {.by = by, .of = e, .c = now.glow};
    const bool from = glides && p->before && p->t < 1.0f && purr_has_Extra(p->before, e);
    const Extra was = from ? purr_get_Extra(p->before, e) : (Extra){0};
    bag_read(&r, p, from ? was.bag.id : 0u, now.bag.id);
    if (from) r.c = purr_lerp_f(was.glow, r.c, p->t);
    return r;
}

static const purr_list *bags_of(const purr_world *w, const uint32_t list)
{
    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&w->heap;
    return held(w, BAGS, 0u, sizeof(purr_list), list);
}

// Whether a frame has the entity, and in which of its two worlds: confirmed (1) where it's far
static bool shown_in(const purr_entity e, const bool sure, int *side)
{
    if (!sure) {
        *side = 0;
        return true;
    }
    const bool is = purr_entity_alive(&confirmed.entities, e), guessed = purr_entity_alive(&predicted.entities, e);
    const bool born = !is && e.birth >= confirmed.purr_identity_clock;
    *side = guessed ? purr_has_purr_far(&predicted, e) || (born && purr_has_purr_far(&ahead, e)) : is && purr_has_purr_far(&tags, e);
    return *side ? is : guessed;
}

static void want_all(const bool sure, const float alpha, const float sure_alpha, const bool moves, const bool sure_moves)
{
    const world_pair of[2] = {{&predicted, moves ? &predicted_was : NULL, alpha}, {&confirmed, sure && sure_moves ? &confirmed_was : NULL, sure_alpha}};
    wants.count = 0;
    for (int from = 0; from < (sure ? 2 : 1); from++) {
        const purr_world *const w = of[from].now;
        for (uint32_t i = 0; i < purr_entity_slots_used(&w->entities); i++) {
            const purr_entity e = purr_entity_in_slot(&w->entities, i);
            int side;
            if (purr_entity_is_null(e) || !purr_entity_alive(&w->entities, e) || !purr_has_Thing(w, e) || !shown_in(e, sure, &side) || side != from) continue;
            const world_pair *const p = &of[side];
            const uint32_t first = wants.count;
            add(&wants, thing_read(p, e, 0, true));
            if (purr_has_Extra(w, e)) add(&wants, extra_read(p, e, 1, true));
#ifndef ROWS
            add(&wants, thing_read(p, e, 2, true));
#endif
#ifdef LOOKS
            const purr_entity peer = purr_get_Thing(w, e).peer;
            int there;
            if (!purr_entity_is_null(peer) && shown_in(peer, sure, &there) && purr_has_Thing(of[there].now, peer)) {
                add(&wants, thing_read(&of[there], peer, 3, false));
                if (purr_has_Extra(of[there].now, peer)) add(&wants, extra_read(&of[there], peer, 4, false));
                if (purr_has_Tint(of[there].now, peer)) add(&wants, (Read){.by = 5, .of = peer, .c = purr_get_Tint(of[there].now, peer).shade});
            }
#endif
            if (purr_has_Tint(w, e)) {
                const float now = purr_get_Tint(w, e).shade;
                const bool was = p->before && p->t < 1.0f && purr_has_Tint(p->before, e);
                add(&wants, (Read){.by = 6, .of = e, .c = was ? purr_lerp_f(purr_get_Tint(p->before, e).shade, now, p->t) : now});
            }
            if (purr_has_Pack(w, e)) {
                const Pack pack = purr_get_Pack(w, e);
                const purr_list bags = *bags_of(w, pack.bags.id);
                const float letters = (float)purr_text_view(pack.label).bytes;
                for (int32_t k = 0; k < purr_list_count(bags); k++) {
                    Read r = {.by = 7, .of = e, .id = k, .c = letters};
                    bag_read(&r, p, 0u, ((const Bag_object *)purr_list_at(*bags_of(w, pack.bags.id), k, sizeof(Bag_object)))->id);
                    add(&wants, r);
                }
            }
            for (uint32_t k = first; k < wants.count; k++) of_far[wants.items[k].by] += (uint64_t)side;
        }
    }
    // (What a predicted tick writes is as predicted for everyone)
    Read best = {.by = 8};
    bag_read(&best, &of[0], of[0].before && alpha < 1.0f ? predicted_was.Board.best.id : 0u, predicted.Board.best.id);
    add(&wants, best);
    const int32_t n = purr_list_count(*bags_of(&predicted, predicted.Board.all.id));
    for (int32_t k = 0; k < n; k++) {
        Read r = {.by = 9, .id = k};
        bag_read(&r, &of[0], 0u, ((const Bag_object *)purr_list_at(*bags_of(&predicted, predicted.Board.all.id), k, sizeof(Bag_object)))->id);
        add(&wants, r);
    }
#ifdef HEARS
    // What came since the last frame, as it is, and what went, as it was then
    static all_reads is;
    is.count = 0;
    for (int from = 0; from < (sure ? 2 : 1); from++) {
        const purr_world *const w = of[from].now;
        for (uint32_t i = 0; i < purr_entity_slots_used(&w->entities); i++) {
            const purr_entity e = purr_entity_in_slot(&w->entities, i);
            int side;
            if (purr_entity_is_null(e) || !purr_entity_alive(&w->entities, e) || !purr_has_Thing(w, e) || !shown_in(e, sure, &side) || side != from) continue;
            add(&is, thing_read(&of[side], e, 10, false));
            if (purr_has_Extra(w, e)) add(&is, extra_read(&of[side], e, 12, false));
        }
    }
    for (int n_side = 0; n_side < 2; n_side++) {
        const all_reads *const from = n_side ? &before : &is, *const to = n_side ? &is : &before;
        for (uint32_t i = 0; i < from->count; i++) {
            bool there = false;
            for (uint32_t k = 0; k < to->count && !there; k++) there = to->items[k].by == from->items[i].by && purr_entity_equal(to->items[k].of, from->items[i].of);
            if (there) continue;
            Read r = from->items[i];
            r.by += n_side;
            add(&wants, r);
        }
    }
    const all_reads had = before;
    before = is;
    is = had;
#endif
}

static int by_what(const void *a, const void *b)
{
    const Read *const x = a, *const y = b;
    if (x->by != y->by) return x->by < y->by ? -1 : 1;
    const int of = purr_entity_compare(x->of, y->of);
    if (of) return of;
    if (x->id != y->id) return x->id < y->id ? -1 : 1;
    return 0;
}

static bool near_to(const float a, const float b) { return fabsf(a - b) <= 1e-3f + fabsf(b) * 1e-5f; }

static void compare(void)
{
    drawn.count = 0;
    purr_world_heaps[PURR_IN_LOCAL] = &local.heap;
    const purr_list *const all = (const void *)purr_objects_read_at(&local.purr_stores[READS], 0u, sizeof(purr_list), local.Seen.all.id & ~PURR_STORE_ELSEWHERE);
    for (; all && been < purr_list_count(*all); been++) add(&drawn, *(const Read *)purr_list_at(*all, been, sizeof(Read)));
    if (wants.count) qsort(wants.items, wants.count, sizeof *wants.items, by_what);
    if (drawn.count) qsort(drawn.items, drawn.count, sizeof *drawn.items, by_what);
    uint32_t i = 0, k = 0;
    while (i < wants.count || k < drawn.count) {
        const int order = i == wants.count ? 1 : k == drawn.count ? -1 : by_what(&wants.items[i], &drawn.items[k]);
        if (order) {
            if (order < 0) wrong("not drawn", NULL, &wants.items[i++]);
            else wrong("drawn, and isn't there", &drawn.items[k++], NULL);
            continue;
        }
        const Read *const w = &wants.items[i++], *const d = &drawn.items[k++];
        counts[w->by]++;
        if (!near_to(d->a, w->a) || !near_to(d->b, w->b) || !near_to(d->c, w->c) || !near_to(d->d, w->d) || d->n != w->n) wrong("drawn otherwise", d, w);
    }
}

// What a packet says of a type's field, as a path of names, in a row of it
static float packed(const uint32_t type, const char *path, const uint8_t *row)
{
    const purr_layout_type *t = &packets->types[type];
    for (;;) {
        const size_t n = strcspn(path, ".");
        const purr_layout_field *f = NULL;
        for (uint32_t i = 0; i < t->field_count && !f; i++) if (strlen(t->fields[i].name) == n && !memcmp(t->fields[i].name, path, n)) f = &t->fields[i];
        if (!f) abort();
        row += f->offset;
        path += n;
        if (!*path++) {
            if (f->kind == PURR_LAYOUT_INT) return (float)*(const int32_t *)(const void *)row;
            return *(const float *)(const void *)row;
        }
        t = &packets->types[f->decl];
    }
}

static const Read *wanted(const int by, const purr_entity e)
{
    const Read key = {.by = by, .of = e};
    for (uint32_t lo = 0, hi = wants.count; lo < hi;) {
        const uint32_t mid = lo + (hi - lo) / 2u;
        const Read *const r = &wants.items[mid];
        if (r->by == by && purr_entity_equal(r->of, e)) return r;
        if (r->by < by || (r->by == by && purr_entity_compare(r->of, key.of) < 0)) lo = mid + 1u;
        else hi = mid;
    }
    return NULL;
}

static void check_packet(const purr_packet *p, const char *what)
{
    uint32_t at = 0, rows[7] = {0}, want[7] = {0};
    for (uint32_t i = 0; i < wants.count; i++) if (wants.items[i].by < 7) want[wants.items[i].by]++;
    for (purr_packet_part part; purr_packet_next(p->bytes, p->size, &at, &part);) {
        if (part.kind != PURR_PACKET_COMPONENT) continue;
        const char *const name = packets->types[part.type].name;
        const bool thing = !strcmp(name, "Thing"), level = !strcmp(name, "Level"), extra = !strcmp(name, "Extra"), tint = !strcmp(name, "Tint");
        if (!thing && !level && !extra && !tint) continue;
        const int by = thing ? 0 : level ? 2 : extra ? 1 : 6;
        rows[by] += part.count;
        for (uint32_t i = 0; i < part.count; i++) {
            const uint8_t *const row = part.values + (size_t)i * part.stride;
            const purr_entity e = purr_packet_entity(p->bytes, p->size, part.rows[i], NULL);
            const Read *const w = wanted(level ? 0 : by, e);
            Read got = {.by = by, .of = e};
            if (!w) {
                wrong(what, &got, NULL);
                continue;
            }
            packed_rows++;
            got = *w;
            if (thing) {
                got.id = (int32_t)packed(part.type, "id", row);
                got.a = packed(part.type, "bag.hue", row);
                got.b = packed(part.type, "bag.core.heat", row);
                got.c = packed(part.type, "at", row);
            } else if (level) got.d = packed(part.type, "height", row);
            else if (extra) {
                got.a = packed(part.type, "bag.hue", row);
                got.b = packed(part.type, "bag.core.heat", row);
                got.c = packed(part.type, "glow", row);
            } else got.c = packed(part.type, "shade", row);
            if (!near_to(got.a, w->a) || !near_to(got.b, w->b) || !near_to(got.c, w->c) || !near_to(got.d, w->d) || got.id != w->id) wrong(what, &got, w);
        }
    }
    want[2] = want[0];
    for (int by = 0; by < 7; by++) {
        if ((by < 3 || by == 6) && rows[by] != want[by]) wrong(what, &(Read){.by = by, .n = (int32_t)rows[by]}, &(Read){.by = by, .n = (int32_t)want[by]});
    }
}

static void packet(purr_packet *p, const bool sure, const float alpha, const float sure_alpha, const bool moves, const bool sure_moves)
{
    p->far_world = sure ? &confirmed : NULL;
    p->far_previous = sure && sure_moves ? &confirmed_was : NULL;
    p->far_alpha = sure_alpha;
    purr_game_embed.view(&predicted, moves ? &predicted_was : NULL, alpha, &local, 0, p);
}

static void frame(const bool sure)
{
    static const float ways[] = {0.25f, 0.5f, 0.875f, 1.0f, 0.0f};
    const float alpha = ways[roll(5)], sure_alpha = ways[roll(5)];
    const bool moves = roll(8) != 0, sure_moves = roll(8) != 0;
    const uint64_t p = purr_world_hash(&predicted), c = purr_world_hash(&confirmed);
    want_all(sure, alpha, sure_alpha, moves, sure_moves);
    purr_frame(&predicted, moves ? &predicted_was : NULL, alpha, sure ? &confirmed : NULL, sure && sure_moves ? &confirmed_was : NULL, sure_alpha, &local, &views);
    compare();
    packet(&kept, sure, alpha, sure_alpha, moves, sure_moves);
    check_packet(&kept, "the packet says");
    packet(&fresh, sure, alpha, sure_alpha, moves, sure_moves);
    check_packet(&fresh, "a packet of its own says");
    purr_packet_free(&fresh);
    fresh = (purr_packet){0};
    if (purr_world_hash(&predicted) != p || purr_world_hash(&confirmed) != c) wrong("a world was changed", NULL, NULL);
}

// One tick, with rows that go in runs (RENEWS) on one thread, two, three, eight or the machine's own
static void run(purr_world *w)
{
#ifdef RENEWS
    static uint32_t ticks;
    const purr_jobs *pool = NULL;
#ifdef PURR_DRAW_THREADS
    pool = purr_platform_jobs();
#endif
    purr_world_tick_on(w, purr_jobs_by_turns((uint32_t)now_seed + ticks++, pool));
#else
    purr_world_tick(w);
#endif
}

static void tick(purr_world *w, purr_world *was, const bool all)
{
    purr_world_copy(was, w);
    w->Order.many = (int32_t)roll(7);
    w->Order.does = 0;
    if (all) w->purr_predicting = false;
    run(w);
}

// Only what something far away holds changes, and it goes in the next: what its Hidden tells is what the frame between showed
static void goes(const purr_player_id me)
{
    purr_entity it = {0};
    for (uint32_t i = 0, n = roll(20); i < purr_entity_slots_used(&confirmed.entities); i++) {
        const purr_entity e = purr_entity_in_slot(&confirmed.entities, i);
        if (!purr_entity_alive(&confirmed.entities, e) || !purr_has_Thing(&confirmed, e)) continue;
        purr_world_copy(&tags, &confirmed);
        purr_game_api.predict_far(&tags, me, NULL);
        if (purr_has_purr_far(&tags, e) && purr_has_purr_far(&predicted, e)) it = e;
        if (!purr_entity_is_null(it) && i >= n) break;
    }
    if (purr_entity_is_null(it)) return;
    for (int does = 1; does <= 2 && confirmed.purr_identity_clock < predicted.purr_identity_clock; does++) {
        purr_world_copy(&confirmed_was, &confirmed);
        confirmed.Order.many = 0;
        confirmed.Order.does = does;
        confirmed.Order.it = it;
        run(&confirmed);
        purr_world_copy(&tags, &confirmed);
        purr_game_api.predict_far(&tags, me, NULL);
        purr_world_copy(&ahead, &predicted);
        purr_game_api.predict_far(&ahead, me, NULL);
        frame(true);
    }
}

static void play(const uint64_t seed)
{
    const purr_player_id me = purr_player_from_index(0);
    now_seed = seed;
    dice = purr_random_mix(seed);
    before.count = 0;
    been = 0;
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, me, 0, false, false, "");
    purr_world_init(&confirmed, 1.0f / 60.0f);
    confirmed.Board.random.state = (int64_t)purr_random_mix(seed + 77u);
    confirmed.Order.big = seed % 5u == 4u ? 2300 : 0;
    run(&confirmed);
    purr_world_copy(&confirmed_was, &confirmed);
    purr_world_copy(&predicted, &confirmed);
    purr_game_api.predict_far(&predicted, me, NULL);
    purr_world_copy(&predicted_was, &predicted);
    const int steps = confirmed.Order.big ? 24 : 80;
    for (now_step = 0; now_step < steps; now_step++) {
        const uint32_t what = roll(10);
        if (what < 7) tick(&confirmed, &confirmed_was, false);
        if (what > 2 && what < 9) { // On from where it was, as a client does whose prediction held, or not
            tick(&predicted, &predicted_was, roll(3) == 0);
            purr_game_api.predict_far(&predicted, me, NULL);
        }
        // ...and from what was confirmed: a tick ago, or now. (None is ever behind that, either)
        const bool behind = predicted.purr_identity_clock < confirmed.purr_identity_clock;
        if (behind || what == 1 || what == 6) {
            const bool ago = roll(2) == 0;
            purr_world_copy(&predicted, ago ? &confirmed_was : &confirmed);
            purr_game_api.predict_far(&predicted, me, NULL);
            purr_world_copy(&predicted_was, &predicted);
            for (uint32_t n = ago + roll(3); n > 0; n--) tick(&predicted, &predicted_was, roll(2) == 0);
            purr_game_api.predict_far(&predicted, me, NULL);
        }
        purr_world_copy(&tags, &confirmed);
        purr_game_api.predict_far(&tags, me, NULL);
        purr_world_copy(&ahead, &predicted);
        purr_game_api.predict_far(&ahead, me, NULL);
        const bool sure = roll(12) != 0;
        for (uint32_t n = 1u + roll(2); n > 0; n--) frame(sure);
        if (roll(10) == 0) goes(me);
    }
    purr_local_free(&local);
    purr_world *const all[] = {&confirmed, &confirmed_was, &predicted, &predicted_was, &tags, &ahead};
    for (int i = 0; i < 6; i++) purr_world_free(all[i]);
}

PURR_TEST(predict_draw_objects)
{
    const char *const from = getenv("DRAW_FROM"), *const many = getenv("DRAW_SEEDS");
    (void)purr_game_embed.schema(NULL, 0);
    const uint64_t first = from ? strtoull(from, NULL, 10) : 1u, n = many ? strtoull(many, NULL, 10) : 25u;
    for (uint64_t seed = first; seed < first + n; seed++) play(seed);
    PURR_CHECK(wrongs == 0);
    if (many) {
        printf("%d wrong, %llu glided, %llu rows of packets; on the way to a new one: near %llu, far %llu, to one handed on: near %llu, far %llu\n", wrongs,
               (unsigned long long)glided, (unsigned long long)packed_rows, (unsigned long long)handed[0][0], (unsigned long long)handed[1][0],
               (unsigned long long)handed[0][1], (unsigned long long)handed[1][1]);
        for (int by = 0; by < 16; by++) if (counts[by]) printf("  by %d: %llu (%llu far)\n", by, (unsigned long long)counts[by], (unsigned long long)of_far[by]);
    }
    PURR_CHECK(glided > 0 && handed[0][0] > 0 && handed[0][1] > 0 && handed[1][0] > 0 && handed[1][1] > 0 && packed_rows > 0 && counts[0] > 0 && of_far[0] > 0 && counts[0] > of_far[0]);
    purr_packet_free(&kept);
    free(wants.items);
    free(before.items);
    free(drawn.items);
    wants = before = drawn = (all_reads){0};
}
