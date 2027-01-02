// State machines in states, as Unreal plays them: nested.purr's controllers, whose four bools change at random, beside Unreal's
// own rules for a machine (FAnimNode_StateMachine's Update_AnyThread, TransitionToState, SetState and GetStateWeight), written
// here again over the same tables. Each step has the same states, each as much and as far in, and tells of the same ones
// entered and left. Where a blend ends on a tick by its rounding alone, or a pose shows too little for Unreal to play it, either
// is right, and that controller is left till the next round

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nested.h"
#include "purr_test.h"

enum { NESTS = 8, ROUNDS = 60, TICKS = 300, DEEP = 32, STATES = 16, MOST = 256, EACH_STEP = 3 };

static purr_world world;

static const void *row(const purr_list l, int i, size_t size) { return purr_list_at(l, i, size); }
#define ROW(list, type, i) ((const type *)row(world.Nest.list, i, sizeof(type)))

// One controller's tables start here
typedef struct { int machines, states, transitions, conditions, machine_count, state_count; } tables;

// A state of a machine, in Unreal's way: one of the controller's states, or a machine in it
typedef struct { int state, machine; } place;

typedef struct { place from, to; double elapsed, length, alpha; bool goes, rounds; } blend;

// Of a state machine the first five, and the rest of a Blend Poses, by its poses
typedef struct {
    place now;
    bool first;
    double since;
    int blends;
    blend blend[MOST];
    int pose; // -1 before its first step
    double shows[STATES], from[STATES], elapsed, length;
    int updated; // the last step it was played in
} play;

typedef struct {
    tables t;
    play play[DEEP];
    double at[STATES], shows[STATES]; // each state's time, and how much it shows
    int told[MOST], tells;
    bool unsure;
    int step;
} model;

static const Animator_Machine *machine_of(const model *m, int i) { return ROW(machines, Animator_Machine, m->t.machines + i); }
static const Animator_State *state_of(const model *m, int i) { return ROW(states, Animator_State, m->t.states + i); }
static const Animator_Transition *way_of(const model *m, int i) { return ROW(transitions, Animator_Transition, m->t.transitions + i); }

static bool same(place a, place b) { return a.state == b.state && a.machine == b.machine; }

// Where a state is, seen from a machine: itself, the machine in that one that it's in, or nowhere
static place place_in(const model *m, int machine, int state)
{
    int at = state_of(m, state)->machine;
    if (at == machine) return (place){state, -1};
    while (at >= 0 && machine_of(m, at)->parent != machine) at = machine_of(m, at)->parent;
    return (place){-1, at};
}

static bool starts_over(const model *m, place p) { return p.state >= 0 ? state_of(m, p.state)->startsOver : machine_of(m, p.machine)->startsOver; }

// A Blend Poses: its poses are its entries', each by its conditions and in its time
static bool is_list(const model *m, int machine)
{
    const Animator_Machine *its = machine_of(m, machine);
    return its->entries > 0 && way_of(m, its->firstEntry)->stops;
}

static place pose_of(const model *m, int machine, int i)
{
    const Animator_Transition *t = way_of(m, machine_of(m, machine)->firstEntry + i);
    return t->destination >= 0 ? (place){t->destination, -1} : (place){-1, t->destinationMachine};
}

static double weight(const model *m, int machine, place s)
{
    const play *p = &m->play[machine];
    if (is_list(m, machine)) {
        for (int i = 0; i < machine_of(m, machine)->entries; i++)
            if (same(pose_of(m, machine, i), s)) return p->shows[i];
        return 0;
    }
    if (!p->blends) return same(s, p->now);
    double all = 0;
    for (int i = 0; i < p->blends; i++) {
        if (i > 0) all *= 1 - p->blend[i].alpha;
        else if (same(p->blend[i].from, s)) all += 1 - p->blend[i].alpha;
        if (same(p->blend[i].to, s)) all += p->blend[i].alpha;
    }
    return fmin(fmax(all, 0), 1);
}

static void tell(model *m, place p, bool entered)
{
    PURR_REQUIRE(m->tells < MOST);
    if (p.state >= 0) m->told[m->tells++] = p.state * 2 + entered;
}

static void begin(model *m, place p)
{
    if (p.state >= 0) {
        m->at[p.state] = 0;
        return;
    }
    play *in = &m->play[p.machine];
    if (is_list(m, p.machine)) { // All of its poses are, and the first shows till it's played
        in->pose = -1;
        memset(in->shows, 0, sizeof in->shows);
        in->shows[0] = 1;
        for (int i = 0; i < machine_of(m, p.machine)->entries; i++) begin(m, pose_of(m, p.machine, i));
        return;
    }
    in->now = place_in(m, p.machine, machine_of(m, p.machine)->defaultState);
    in->since = 0;
    in->blends = 0;
    in->first = true;
    begin(m, in->now);
}

static bool holds(const model *m, const play *p, const Animator_Transition *t)
{
    for (int i = 0; i < t->conditions; i++) {
        const Animator_Condition *c = ROW(conditions, Animator_Condition, m->t.conditions + t->firstCondition + i);
        const bool is = c->of == Animator_Measure_InState ? p->since >= c->threshold : ((world.Nest.bits >> c->parameter) & 1) == (c->mode == Animator_ConditionMode_If);
        if (!is) return false;
    }
    return true;
}

// The first way out of what a machine is in that's open. A machine's own ways are each of its states'
static const Animator_Transition *open_way(const model *m, int machine, bool active, place *to)
{
    const play *p = &m->play[machine];
    int state = p->now.state;
    for (int i = 0; state < 0; i++)
        if (same(p->now, place_in(m, machine, i))) state = i;
    const Animator_State *s = state_of(m, state);
    for (int i = s->firstTransition; i < s->firstTransition + s->transitions; i++) {
        const Animator_Transition *t = way_of(m, i);
        const int is_in = t->destination >= 0 ? state_of(m, t->destination)->machine : machine_of(m, t->destinationMachine)->parent;
        if (is_in != machine || (t->onlyActive && !active) || !holds(m, p, t)) continue;
        *to = t->destination >= 0 ? (place){t->destination, -1} : (place){-1, t->destinationMachine};
        return t;
    }
    return NULL;
}

static void update(model *m, int machine, bool active, double step);

static void update_state(model *m, place p, bool active, double step, place *done, int *count)
{
    for (int i = 0; i < *count; i++)
        if (same(done[i], p)) return;
    done[(*count)++] = p;
    if (p.state >= 0) m->at[p.state] += step;
    else update(m, p.machine, active, step);
}

// A step of a Blend Poses
static void update_list(model *m, int machine, bool active, double step)
{
    play *p = &m->play[machine];
    const Animator_Machine *its = machine_of(m, machine);
    const Animator_Transition *ways = way_of(m, its->firstEntry);
    place done[STATES + DEEP];
    int pose = 0, count = 0;
    while (!holds(m, p, &ways[pose])) pose++;
    if (pose != p->pose) {
        const double has = p->shows[pose];
        p->length = p->pose < 0 ? 0 : ways[pose].duration * (1 - has);
        p->elapsed = 0;
        if (p->length <= 0 && p->pose >= 0) update_state(m, pose_of(m, machine, p->pose), active, step, done, &count); // ...with no weight
        memcpy(p->from, p->shows, sizeof p->from);
        const place to = pose_of(m, machine, pose);
        const bool waits = to.state >= 0 ? state_of(m, to.state)->waits : machine_of(m, to.machine)->waits;
        if (has <= 1e-5 && !waits) begin(m, to); // (Reset Child on Activation)
        p->pose = pose;
    }
    p->elapsed += step;
    const double part = p->elapsed < p->length - 1e-9 ? p->elapsed / p->length : 1;
    m->unsure |= p->length > 0 && fabs(p->elapsed - p->length) < 1e-5 && p->length * 1024 != floor(p->length * 1024);
    for (int i = 0; i < its->entries; i++) p->shows[i] = p->from[i] + ((i == pose) - p->from[i]) * part;
    for (int i = 0; i < its->entries; i++) m->unsure |= p->shows[i] > 0 && p->shows[i] <= 1e-5;
    for (int i = 0; i < its->entries; i++)
        if (p->shows[i] > 1e-5) update_state(m, pose_of(m, machine, i), active && i == pose, step, done, &count);
}

static void update(model *m, int machine, bool active, double step)
{
    play *p = &m->play[machine];
    const bool went_on = p->updated == m->step - 1;
    p->updated = m->step;
    if (is_list(m, machine)) {
        update_list(m, machine, active, step);
        return;
    }
    if (!went_on) begin(m, (place){-1, machine}); // (Reinitialize on Becoming Relevant)
    if (p->first) tell(m, p->now, true);
    for (int i = 0; i < EACH_STEP; i++) {
        place to;
        const Animator_Transition *t = open_way(m, machine, active, &to);
        if (!t) break;
        PURR_REQUIRE(p->blends < MOST);
        tell(m, p->now, false);
        tell(m, to, true);
        const double has = weight(m, machine, to);
        p->blend[p->blends++] = (blend){.from = p->now, .to = to, .length = t->duration * (1 - has), .goes = true,
            .rounds = has * 1024 != floor(has * 1024) || t->duration * 1024 != floor(t->duration * 1024)};
        p->now = to;
        p->since = 0;
        if (has <= 0 || starts_over(m, to)) begin(m, to);
    }
    if (p->first && machine_of(m, machine)->jumps) p->blends = 0;
    p->first = false;
    place done[STATES + DEEP];
    int count = 0;
    for (int i = 0; i < p->blends; i++) {
        blend *b = &p->blend[i];
        b->elapsed += step;
        b->goes = b->elapsed < b->length - 1e-9;
        b->alpha = b->goes ? b->elapsed / b->length : 1;
        m->unsure |= b->rounds && fabs(b->elapsed - b->length) < 1e-5;
    }
    for (int i = 0; i < p->blends; i++) {
        const blend b = p->blend[i];
        if (!b.goes) continue;
        update_state(m, b.from, active && same(b.from, p->now), step, done, &count);
        update_state(m, b.to, active && same(b.to, p->now), step, done, &count);
    }
    for (int i = p->blends - 1; i >= 0; i--) {
        if (p->blend[i].goes) continue;
        p->blends -= i + 1; // The older ones are over with one that is
        memmove(p->blend, p->blend + i + 1, sizeof(blend) * (size_t)p->blends);
        break;
    }
    if (!p->blends) update_state(m, p->now, active, step, done, &count);
    p->since += step;
}

// How much each state shows: of its machine, and that of the one it's in
static void show(model *m)
{
    for (int i = 0; i < m->t.state_count; i++) {
        double is = 1;
        for (int at = state_of(m, i)->machine; at >= 0; at = machine_of(m, at)->parent) is *= weight(m, at, place_in(m, at, i));
        m->shows[i] = is;
    }
}

static int order(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }

static uint32_t roll(uint32_t *seed)
{
    *seed ^= *seed << 13;
    *seed ^= *seed >> 17;
    *seed ^= *seed << 5;
    return *seed;
}

// Whether the match has of a controller what the model has, in this step
static bool same_step(model *m, int which)
{
    double shows[STATES] = {0}, at[STATES] = {0};
    for (int32_t i = 0; i < purr_list_count(world.Nest.shown); i++) {
        const Plays *s = ROW(shown, Plays, i);
        if (s->of != which) continue;
        shows[s->state] += s->weight;
        at[s->state] = s->time;
    }
    int told[MOST], tells = 0;
    for (int32_t i = 0; i < purr_list_count(world.Nest.went) && tells < MOST; i++) {
        const int32_t went = *ROW(went, int32_t, i);
        if (went / 1000 == which && !is_list(m, state_of(m, went % 1000 / 2)->machine)) told[tells++] = went % 1000; // (A pose tells of nothing)
    }
    qsort(told, (size_t)tells, sizeof *told, order);
    qsort(m->told, (size_t)m->tells, sizeof *told, order);
    bool is = tells == m->tells && !memcmp(told, m->told, sizeof *told * (size_t)tells);
    for (int i = 0; i < m->t.state_count; i++) {
        is &= fabs(shows[i] - m->shows[i]) < 2e-4;
        is &= m->shows[i] < 2e-4 || fabs(remainder(at[i] - m->at[i], 1)) < 1e-4;
    }
    if (is) return true;
    for (int i = 0; i < m->t.state_count; i++)
        if (shows[i] > 0 || m->shows[i] > 0) printf("    state %d: %g at %g, not %g at %g\n", i, shows[i], at[i], m->shows[i], m->at[i]);
    printf("    entered + and left -:");
    for (int i = 0; i < tells; i++) printf(" %c%d", told[i] & 1 ? '+' : '-', told[i] / 2);
    printf(", not");
    for (int i = 0; i < m->tells; i++) printf(" %c%d", m->told[i] & 1 ? '+' : '-', m->told[i] / 2);
    printf("\n");
    return false;
}

PURR_TEST(nested_machines_go_as_unreals)
{
    static model models[NESTS];
    int compared = 0, blended = 0, count = 0;
    for (uint32_t round = 0; round < ROUNDS; round++) {
        uint32_t seed = 2463534242u + round * 7919u;
        purr_world_init(&world, 1.0f / 16);
        const uint32_t pace = 1 + roll(&seed) % 12; // ticks a bool stays, about
        int bits = 0;
        bool out[NESTS] = {0};
        for (int t = 0; t < TICKS; t++) {
            if (roll(&seed) % pace == 0) bits ^= 1 << (roll(&seed) & 3);
            world.Nest.bits = bits;
            purr_world_tick(&world);
            count = purr_list_count(world.Nest.tables);
            PURR_REQUIRE(count > 0 && count <= NESTS);
            for (int k = 0; k < count; k++) {
                model *m = &models[k];
                if (t == 0) {
                    const tables *has = (const tables *)ROW(tables, Tables, k);
                    *m = (model){.t = *has};
                    PURR_REQUIRE(m->t.machine_count <= DEEP && m->t.state_count <= STATES);
                    begin(m, (place){-1, 0});
                }
                if (out[k]) continue;
                m->tells = 0;
                m->step = t;
                update(m, 0, true, 1.0 / 16);
                show(m);
                out[k] = m->unsure;
                if (out[k]) continue;
                if (!same_step(m, k)) {
                    printf("    ...of %d, in tick %d of round %u with %d\n", k, t, round, bits);
                    PURR_CHECK(false);
                    out[k] = true;
                }
                compared++;
                int parts = 0;
                for (int i = 0; i < m->t.state_count; i++) parts += m->shows[i] > 0;
                blended += parts > 2;
            }
        }
        purr_world_free(&world);
    }
    PURR_CHECK(compared > count * ROUNDS * TICKS / 3 && blended > 500); // (It had much to compare)
    printf("    %d steps, %d with more than two states\n", compared, blended);
}
