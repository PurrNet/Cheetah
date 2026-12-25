// Properties with code that reach what a method reaches, for a game written in C# (compiler/csharp/tests/
// identity-reach-properties, whose lowered Purr this is): a Node's `IsDepleted` and `HasRoom`, first named in a static
// helper and a method that only an override calls, and an AuraWeapon's `CurrentRadius` and `Reach`, which read `level`,
// a field of the class above it, on the weapon's own entity and through a Watcher's reference. The model below is what
// C# does: a property left unread, or read with another component's `level`, would leave other numbers.

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

typedef struct Seen {
    Node node[2];
    Gatherer gatherer;
    Worker worker;
    AuraWeapon aura;
    WeaponBase weapon;
    Watcher watcher;
    bool all;
} Seen;

static Seen look(void)
{
    Seen s = {0};
    int nodes = 0, found = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Node(&world, e) && nodes < 2) {
            s.node[nodes++] = purr_get_Node(&world, e);
            found++;
        }
        if (purr_has_Gatherer(&world, e)) {
            s.gatherer = purr_get_Gatherer(&world, e);
            s.worker = purr_get_Worker(&world, e);
            found++;
        }
        if (purr_has_AuraWeapon(&world, e)) {
            s.aura = purr_get_AuraWeapon(&world, e);
            s.weapon = purr_get_WeaponBase(&world, e);
            found++;
        }
        if (purr_has_Watcher(&world, e)) {
            s.watcher = purr_get_Watcher(&world, e);
            found++;
        }
    }
    s.all = found == 5;
    return s;
}

// What C# does, the systems in the order they run: the Gatherer's Tick, each Node's Rest, the Watcher's Look, the
// weapon's Tick
typedef struct Pile {
    int amount, most, harvesters, rested;
} Pile;

typedef struct Model {
    Pile node[2];
    int at; // The Gatherer's node: -1 for none
    int carried, switches, idle;
    int level, ticks;
    float shown, hit, seen;
} Model;

static bool depleted(const Pile *p) { return p->amount <= 0; }
static bool room(const Pile *p) { return p->harvesters < p->most; }

static bool reserve(Pile *p)
{
    if (!room(p) || depleted(p))
        return false;
    p->harvesters++;
    return true;
}

static int take(Pile *p, int requested)
{
    int taken = requested < p->amount ? requested : p->amount;
    p->amount -= taken;
    return taken;
}

static int best(const Model *m)
{
    int found = -1, most = 0;
    for (int i = 0; i < 2; i++) {
        if (depleted(&m->node[i]) || !room(&m->node[i]))
            continue;
        if (m->node[i].amount > most) {
            most = m->node[i].amount;
            found = i;
        }
    }
    return found;
}

static float radius(int level) { return 2.0f + 0.25f * (float)(level - 1); }
static float damage(int level) { return 2.0f * (1.0f + 0.2f * (float)(level - 1)); }

static void tick(Model *m, int t)
{
    // Gatherer.Tick: Worker's, then FindWork, then a release every third tick
    if (m->at >= 0 && !depleted(&m->node[m->at]) && reserve(&m->node[m->at]))
        m->carried += take(&m->node[m->at], 3);
    else {
        m->at = best(m);
        m->switches++;
        if (m->at >= 0 && reserve(&m->node[m->at]))
            m->carried += take(&m->node[m->at], 3);
        else
            m->idle++;
    }
    if (t % 3 == 0 && m->at >= 0 && m->node[m->at].harvesters > 0)
        m->node[m->at].harvesters--;
    // Node.Rest: a harvester leaves every other tick
    for (int i = 0; i < 2; i++)
        if (++m->node[i].rested % 2 == 0 && m->node[i].harvesters > 0)
            m->node[i].harvesters--;
    // Watcher.Look: the weapon's `Reach` through the reference, as the weapon is before its own Tick
    m->seen = radius(m->level) * 2.0f + damage(m->level);
    // AuraWeapon's Tick: WeaponBase's, then Fire
    m->ticks++;
    m->shown = radius(m->level);
    m->hit = damage(m->level);
    if (m->ticks % 4 == 0)
        m->level++;
}

PURR_TEST(identity_reach_properties_read_where_named)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Seen s = look();
    // The scene's entities are made in the first tick: the ticks until each has run once count for nothing
    for (int i = 0; i < 4 && !(s.all && s.worker.ticks == 1); i++) {
        purr_world_tick(&world);
        s = look();
    }
    PURR_REQUIRE(s.all && s.worker.ticks == 1 && s.weapon.ticks == 1);
    Model m = {.node = {{10, 2, 0, 0}, {7, 1, 0, 0}}, .at = -1, .level = 1};
    for (int t = 1; t <= 14; t++) {
        if (t > 1) {
            purr_world_tick(&world);
            s = look();
        }
        tick(&m, t);
        PURR_REQUIRE(s.all && s.worker.ticks == t && s.weapon.ticks == t);
        printf("    tick %d: nodes %d/%d and %d/%d, carried %d, switches %d, idle %d; level %d, shown %g, hit %g, seen %g\n", t,
            s.node[0].amount, s.node[0].harvesters, s.node[1].amount, s.node[1].harvesters, s.gatherer.carried, s.gatherer.switches,
            s.gatherer.idle, s.weapon.level, (double)s.aura.shown, (double)s.aura.hit, (double)s.watcher.seen);
        for (int i = 0; i < 2; i++)
            PURR_CHECK(s.node[i].amount == m.node[i].amount && s.node[i].harvesters == m.node[i].harvesters && s.node[i].rested == t);
        PURR_CHECK(s.gatherer.carried == m.carried);
        PURR_CHECK(s.gatherer.switches == m.switches);
        PURR_CHECK(s.gatherer.idle == m.idle);
        PURR_CHECK(s.weapon.level == m.level);
        PURR_CHECK(s.aura.shown == m.shown);
        PURR_CHECK(s.aura.hit == m.hit);
        PURR_CHECK(s.watcher.seen == m.seen);
    }
    purr_world_free(&world);
}
