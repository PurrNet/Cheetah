#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "entity_order_test.h"
#include "purr/events.h"
#include "purr/jobs.h"
#include "purr_test.h"

// events_runs.purr, worked out in C: each system visits shooters in full-key
// order, then handlers append their events behind the recorded tick. Neither
// Log.targets nor the actual trace/hearing records is sorted for comparison.

#define TARGETS 3000
#define SHOOTERS 5000
#define TICKS 6u

typedef struct model_target {
    int32_t value; // Health's, or Armor's
    bool armor, shielded, alive;
} model_target;

typedef struct model {
    model_target targets[TARGETS];
    int32_t *trace;
    uint32_t trace_count;
    uint32_t pings; // Pings that reached a target, which the local handler hears
    uint32_t *heard; // Their targets, in order
} model;

static void model_add(model *m, const int32_t value)
{
    m->trace = realloc(m->trace, (m->trace_count + 1u) * sizeof *m->trace);
    PURR_REQUIRE(m->trace);
    m->trace[m->trace_count++] = value;
}

static void model_init(model *m)
{
    memset(m, 0, sizeof *m);
    for (int32_t i = 0; i < TARGETS; i++) {
        model_target *t = &m->targets[i];
        t->armor = i % 4 == 3;
        t->shielded = !t->armor && i % 6 == 1;
        t->value = t->armor ? 50 : 30;
        t->alive = true;
    }
}

static int32_t aim(const int32_t shooter)
{
    return (shooter * 7 + 3) % TARGETS;
}

static void model_tick(model *m, const uint32_t tick, const entity_order_value *shooters)
{
    if (tick == 0) return; // The shooters spawn at its end
    if (tick == 3) {
        for (int32_t i = 0; i < TARGETS; i++) {
            if (i % 9 == 2) m->targets[i].alive = false;
        }
    }
    int32_t *echoes = malloc(2u * SHOOTERS * sizeof *echoes);
    PURR_REQUIRE(echoes);
    uint32_t echo_count = 0;
    for (int32_t index = 0; index < SHOOTERS; index++) {
        const int32_t s = shooters[index].value;
        model_target *t = &m->targets[aim(s)];
        if (!t->alive || t->armor || t->shielded) continue;
        t->value -= 1 + s % 13;
        model_add(m, s * 10000 + aim(s));
        if (t->value <= 0) {
            t->value += 100;
            echoes[echo_count++] = s;
        }
    }
    m->heard = realloc(m->heard, (m->pings + SHOOTERS) * sizeof *m->heard);
    PURR_REQUIRE(m->heard);
    for (int32_t index = 0; index < SHOOTERS; index++) {
        const int32_t s = shooters[index].value;
        model_target *t = &m->targets[aim(s)];
        if (!t->alive) continue;
        m->heard[m->pings++] = (uint32_t)aim(s);
        if (!t->armor) {
            t->value += 1;
            continue;
        }
        t->value -= 1;
        model_add(m, -1 - (s * 10000 + aim(s)));
    }
    for (int32_t index = 0; index < SHOOTERS; index++) {
        const int32_t s = shooters[index].value;
        if (s % 97 == 0) model_add(m, 900000000 + s);
    }
    for (int32_t index = 0; index < SHOOTERS; index++) { // Graze
        const int32_t s = shooters[index].value;
        if (s % 3 != 0) continue;
        model_target *t = &m->targets[aim(s)];
        if (!t->alive || t->armor || t->shielded) continue;
        t->value -= 1;
        model_add(m, (-1 - s) * 10000 + aim(s));
        if (t->value <= 0) {
            t->value += 100;
            echoes[echo_count++] = -1 - s;
        }
    }
    for (uint32_t i = 0; i < echo_count; i++) model_add(m, 2000000000 - echoes[i]);
    free(echoes);
}

static purr_entity target_of(const purr_world *w, const int32_t i)
{
    return *(const purr_entity *)purr_list_read(&w->heap, w->Log.targets, (uint32_t)i, sizeof(purr_entity));
}

// Build a separate lexicographic key oracle, without the runtime ordered cache.
// Payload IDs still follow Setup's authored lists and arithmetic, not key order.
static bool shooter_order(const purr_world *w, entity_order_value *shooters)
{
    bool seen[SHOOTERS] = {0};
    uint32_t count = 0;
    for (uint32_t slot = 0; slot < w->entities.next_unused; slot++) {
        const purr_entity key = purr_entity_in_slot(&w->entities, slot);
        if (!purr_has_Shooter(w, key)) continue;
        const Shooter shooter = purr_get_Shooter(w, key);
        if (count == SHOOTERS || shooter.id < 0 || shooter.id >= SHOOTERS || seen[shooter.id]) return false;
        if (shooter.damage != 1 + shooter.id % 13 || !purr_entity_equal(shooter.target, target_of(w, aim(shooter.id)))) return false;
        seen[shooter.id] = true;
        shooters[count++] = (entity_order_value){key, shooter.id};
    }
    if (count != SHOOTERS) return false;
    qsort(shooters, count, sizeof *shooters, entity_order_compare);
    return true; // In whatever order the keys put them: the model goes by the keys
}

static void check_world(const purr_world *w, const model *m)
{
    PURR_REQUIRE(purr_list_count(w->Log.targets) == TARGETS);
    uint32_t wrong = 0;
    for (int32_t i = 0; i < TARGETS; i++) {
        const model_target *t = &m->targets[i];
        const purr_entity e = target_of(w, i);
        if (!t->alive) {
            wrong += purr_has_Target(w, e);
            continue;
        }
        wrong += !purr_has_Target(w, e) || purr_get_Target(w, e).id != i;
        if (t->armor) wrong += !purr_has_Armor(w, e) || purr_get_Armor(w, e).value != t->value;
        else wrong += !purr_has_Health(w, e) || purr_get_Health(w, e).value != t->value;
    }
    PURR_CHECK(wrong == 0);
    const uint32_t count = (uint32_t)purr_list_count(w->Log.trace);
    PURR_CHECK(count == m->trace_count);
    uint32_t differ = 0;
    for (uint32_t i = 0; i < m->trace_count && i < count; i++) {
        differ += *(const int32_t *)purr_list_read(&w->heap, w->Log.trace, i, sizeof(int32_t)) != m->trace[i];
    }
    PURR_CHECK(differ == 0);
    PURR_CHECK(w->commands.count == 0);
}

static void work(void *self, void (*run)(void *, uint32_t), void *context)
{
    (void)self;
    run(context, 0u);
}

PURR_TEST(events_runs_take_each_event_as_its_turn_finds_its_target)
{
    model m;
    model_init(&m);
    purr_world one = {0}, many = {0}, heard = {0}, back = {0};
    purr_world_init(&one, 1.0f);
    purr_world_copy(&many, &one);
    purr_world_copy(&heard, &one);
    // A pool that says it has four threads: each system's chunks record into queues of their own
    const purr_jobs jobs = {NULL, 4u, work, NULL, NULL, NULL, NULL, NULL, false, NULL, NULL, NULL};
    purr_event_log log = {0};
    uint32_t back_from = 0;
    entity_order_value *shooters = malloc(SHOOTERS * sizeof *shooters);
    PURR_REQUIRE(shooters);
    for (uint32_t tick = 0; tick < TICKS; tick++) {
        if (tick == 1u) PURR_REQUIRE(shooter_order(&one, shooters));
        model_tick(&m, tick, shooters);
        purr_world_tick(&one);
        purr_world_tick_on(&many, &jobs);
        purr_world_tick_events(&heard, NULL, &log);
        if (tick == 2u) { // The world as bytes, ticked on from there
            const uint32_t size = purr_world_pack(&one, NULL, 0);
            uint8_t *bytes = malloc(size);
            PURR_REQUIRE(bytes);
            PURR_REQUIRE(purr_world_pack(&one, bytes, size) == size);
            PURR_REQUIRE(purr_world_unpack(&back, bytes, size));
            free(bytes);
            back_from = tick + 1u;
        } else if (back_from) {
            purr_world_tick(&back);
        }
        check_world(&one, &m);
        PURR_CHECK(purr_world_hash(&many) == purr_world_hash(&one));
        PURR_CHECK(purr_world_hash(&heard) == purr_world_hash(&one));
        if (back_from) PURR_CHECK(purr_world_hash(&back) == purr_world_hash(&one));
    }
    check_world(&many, &m);
    check_world(&back, &m);
    // The local handler hears each Ping that reached its target, in order
    uint32_t records = 0, misplaced = 0;
    for (uint32_t at = 0; at < log.size;) {
        const purr_heard *h = (const purr_heard *)(log.bytes + at);
        if (h->event != PURR_HEARD_ROWS && h->handlers) {
            if (records >= m.pings || !purr_entity_equal(h->target, target_of(&one, (int32_t)m.heard[records]))) misplaced++;
            records++;
        }
        at += h->size;
    }
    PURR_CHECK(records == m.pings);
    PURR_CHECK(misplaced == 0);
    purr_event_log_free(&log);
    free(shooters);
    free(m.trace);
    free(m.heard);
    purr_world_free(&back);
    purr_world_free(&heard);
    purr_world_free(&many);
    purr_world_free(&one);
}
