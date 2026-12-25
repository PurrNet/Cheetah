// Statics of simulated classes, for a game written in C# (compiler/csharp/tests/identity-statics, whose lowered Purr
// this is). A static the simulation's code uses is one value for the match (a field of a singleton made for its
// class); a list every instance adds itself to and removes itself from is every entity that has the class; and
// `Instance` is a reference the match keeps to the entity that set it. Every number below is worked out by hand from
// the C#.
//
// The scene: two managers (the second destroys itself, as the usual guard says), a bank that starts with 40, two
// creeps (the first at (4, 0, 0) with 3 health and a bounty of 5, the second at (1, 0, 0) with 9 and 7), a tower at
// the origin that reaches 3, two nodes (10 and 30), two squads, a scorer that marks the first creep, two fallen, and
// two each of the classes whose `Instance` is set in a message of Unity's (Hub, Lead, Camp) with one that reads them;
// and the same forms in messages that are marked, which the simulation runs itself: three wisps (a registry and
// static properties with code), two keepers (the second destroys itself) and two fans that reach the keeper by `?.`;
// and an alarm, whose methods run later by their names use a static and read where the alarm faces.
//
// For measuring, from a release build: PURR_IDENTITY_STATICS_TIME=<how many of each shape> prints each timed
// system's mean time over 200 ticks on one thread: a read through `Instance` by each of that many entities, the
// same behind a test for null, the same read of a singleton written by hand, and a method that reads nothing.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr/profile.h"
#include "purr/time.h"
#include "purr_test.h"

static purr_world world;

// The scene is made in the first tick, and everything in it has run once by the end of it
static void start(const int32_t each)
{
    purr_world_init(&world, 1.0f / 30.0f);
    world.Crowd.each = each;
    purr_world_tick(&world);
}

static void ticks(const int count)
{
    for (int i = 0; i < count; i++) purr_world_tick(&world);
}

#define FIND(type) \
    static uint32_t all_##type(purr_entity *found, const uint32_t room) \
    { \
        uint32_t count = 0; \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) { \
            const purr_entity e = purr_entity_in_slot(&world.entities, i); \
            if (!purr_has_##type(&world, e)) continue; \
            if (count < room) found[count] = e; \
            count++; \
        } \
        return count; \
    }

FIND(Manager)
FIND(Bank)
FIND(Creep)
FIND(Tower)
FIND(Node)
FIND(Squad)
FIND(Scorer)
FIND(Fallen)
FIND(Hub)
FIND(Lead)
FIND(Camp)
FIND(Looks)
FIND(Wisp)
FIND(Keeper)
FIND(Fan)
FIND(Herald)
FIND(Alarm)
FIND(ViaInstance)
FIND(ViaGuard)
FIND(ViaHand)
FIND(ViaNothing)

static int32_t payment(const int32_t i)
{
    const int32_t *at = purr_list_at(world.BankStatics.payments, i, sizeof *at);
    return at ? *at : -1;
}

// A static that changes is one value for the match, whoever of the simulation's code reads or writes it: the
// class's own methods, another class's, a static method, an [On<T>] method
PURR_TEST(identity_statics_run_a_static_is_the_matchs)
{
    start(0);
    purr_entity bank = {0};
    PURR_CHECK(all_Bank(&bank, 1) == 1);
    // `Setup` gave it the bank's own start, and a static's initializer is what it starts at
    PURR_CHECK(world.BankStatics.Money == 40);
    PURR_CHECK(world.BankStatics.Lives == 20);
    PURR_CHECK(world.BankStatics.Rounds == 1);
    PURR_CHECK(world.BankStatics.wind.x == 1.5f && world.BankStatics.wind.y == 0.0f && world.BankStatics.wind.z == 0.0f);
    PURR_CHECK(!world.BankStatics.over);
    PURR_CHECK(purr_list_count(world.BankStatics.payments) == 0);
    // `Watch` runs before `Count`: the wind was 1, which is not over `Least`
    PURR_CHECK(purr_get_Bank(&world, bank).spent == 0);
    ticks(3);
    PURR_CHECK(world.BankStatics.Rounds == 4);
    PURR_CHECK(world.BankStatics.wind.x == 3.0f);
    PURR_CHECK(purr_get_Bank(&world, bank).spent == 3);
    // Every fourth round the money is kept in the static list
    PURR_CHECK(purr_list_count(world.BankStatics.payments) == 1 && payment(0) == 40);
    // The singleton a static method reads, in a class that is no identity
    PURR_CHECK(world.Report.lives == 20);
    purr_world_free(&world);
}

// The scorer sends itself `Paid` once it has seen a score of 3; its [On<T>] method rewards the creep it marks through
// a reference (`Bank.Pay` in a method called on another entity), and the creep, its health gone, pays again and
// takes a life as it goes: two writers of the bank's statics that are no method of the bank
PURR_TEST(identity_statics_run_other_classes_change_it)
{
    start(0);
    ticks(11);
    PURR_CHECK(world.BankStatics.Money == 50); // 40, the reward of 5, the bounty of 5
    PURR_CHECK(world.BankStatics.Lives == 19);
    PURR_CHECK(world.Report.lives == 19);
    PURR_CHECK(world.BankStatics.Rounds == 12);
    PURR_CHECK(purr_list_count(world.BankStatics.payments) == 3);
    PURR_CHECK(payment(0) == 40 && payment(1) == 50 && payment(2) == 50);
    PURR_CHECK(!world.BankStatics.over); // `Broke`: the money is not gone
    // A player joins: every scorer hears it, reads the money and adds a life
    purr_entity scorer = {0};
    PURR_CHECK(all_Scorer(&scorer, 1) == 1);
    purr_world_player_joined(&world, purr_player_from_index(0));
    Manager stop;
    purr_entity manager = {0};
    PURR_CHECK(all_Manager(&manager, 1) == 1);
    stop = purr_get_Manager(&world, manager);
    stop.quits = true; // So that `Read` leaves what `Joined` stored
    PURR_CHECK(purr_set_Manager(&world, manager, stop));
    ticks(2);
    PURR_CHECK(world.BankStatics.Lives == 20);
    PURR_CHECK(purr_get_Scorer(&world, scorer).seen == 50);
    purr_world_free(&world);
}

// A list every creep adds itself to and removes itself from is every entity with a Creep: gone through, counted,
// read by a number in a counted loop, in a method of another class and in a function it calls
PURR_TEST(identity_statics_run_a_registry_is_every_entity_with_the_class)
{
    start(0);
    purr_entity creeps[2] = {0}, tower = {0}, nodes[2] = {0};
    PURR_CHECK(all_Creep(creeps, 2) == 2);
    PURR_CHECK(all_Tower(&tower, 1) == 1);
    PURR_CHECK(all_Node(nodes, 2) == 2);
    const purr_entity near = purr_get_Creep(&world, creeps[0]).bounty == 7 ? creeps[0] : creeps[1];
    Tower t = purr_get_Tower(&world, tower);
    PURR_CHECK(t.total == 2);     // `Creep.All.Count`
    PURR_CHECK(t.alive == 2);     // The counted loop, with `Creep c = Creep.All[i];`
    PURR_CHECK(t.inRange == 1);   // `foreach`: the one at (1, 0, 0)
    PURR_CHECK(t.strongest == 9); // The counted loop, with `Creep.All[i].health`
    PURR_CHECK(purr_entity_equal(t.target, near)); // The loop in a method `Aim` calls
    PURR_CHECK(world.Report.seen == 2);            // And the count in a static method of a static class
    // A registry kept in [On<T>] methods, read by a static method: the node with the most is the first
    for (int i = 0; i < 2; i++) {
        const Node n = purr_get_Node(&world, nodes[i]);
        PURR_CHECK(n.rank == (n.amount == 30 ? 1 : 2));
    }
    // The first creep goes (above): the list is one shorter, with nothing done to it
    ticks(11);
    PURR_CHECK(all_Creep(creeps, 2) == 1);
    t = purr_get_Tower(&world, tower);
    PURR_CHECK(t.total == 1 && t.alive == 1 && t.inRange == 1 && t.strongest == 9);
    PURR_CHECK(purr_entity_equal(t.target, near));
    PURR_CHECK(world.Report.seen == 1);
    purr_world_free(&world);
}

// `Instance`: the first manager made is the one, the second destroys itself, another class reads and changes the
// one through the static, and once it is gone the static is null
PURR_TEST(identity_statics_run_instance_is_the_one_that_set_it)
{
    start(0);
    purr_entity manager = {0}, scorer = {0};
    PURR_CHECK(all_Manager(&manager, 1) == 1);
    PURR_CHECK(all_Scorer(&scorer, 1) == 1);
    PURR_CHECK(purr_entity_equal(world.ManagerStatics.Instance, manager));
    // `Score` adds one a tick through `Instance.AddScore(1)`, and `Read`, before it, sees the tick before's
    PURR_CHECK(purr_get_Manager(&world, manager).score == 1);
    PURR_CHECK(purr_get_Scorer(&world, scorer).seen == 0);
    ticks(5);
    PURR_CHECK(purr_get_Manager(&world, manager).score == 6);
    PURR_CHECK(purr_get_Scorer(&world, scorer).seen == 5);
    // The method called through `Instance` reads the manager's own field
    Manager m = purr_get_Manager(&world, manager);
    m.over = true;
    PURR_CHECK(purr_set_Manager(&world, manager, m));
    ticks(3);
    PURR_CHECK(purr_get_Manager(&world, manager).score == 6);
    PURR_CHECK(purr_get_Scorer(&world, scorer).seen == 6);
    // It goes: `Gone` sets the static to null, `Read` returns at its test, and `Score`'s call does nothing where
    // Unity would throw (a call through a reference to nothing)
    m.quits = true;
    PURR_CHECK(purr_set_Manager(&world, manager, m));
    ticks(3);
    PURR_CHECK(all_Manager(&manager, 1) == 0);
    PURR_CHECK(purr_entity_equal(world.ManagerStatics.Instance, (purr_entity){0}));
    PURR_CHECK(purr_get_Scorer(&world, scorer).seen == 6);
    purr_world_free(&world);
}

// A coroutine goes through `Instance` and through a static that changes (Herald.cs). It is started in the herald's
// second tick, and what it does before its first wait is done there, inside `Update`: one to the manager's count
// and one to the static. A coroutine that waits a tick goes on at the end of the tick after, once that tick's
// methods have run: at the end of tick 3 it adds ten to each, and at the end of tick 4 it reads what that tick left
// (the score, 4: one a tick; its own age, 4; the static, 11).
PURR_TEST(identity_statics_run_a_coroutine_goes_through_instance_and_a_static)
{
    start(0);
    purr_entity manager = {0}, herald = {0};
    PURR_CHECK(all_Manager(&manager, 1) == 1);
    PURR_CHECK(all_Herald(&herald, 1) == 1);
    Herald h = purr_get_Herald(&world, herald);
    PURR_CHECK(h.age == 1 && h.before == 0 && h.after == 0);
    PURR_CHECK(purr_get_Manager(&world, manager).heralded == 0 && world.HeraldStatics.Heard == 0);
    ticks(1);
    h = purr_get_Herald(&world, herald);
    PURR_CHECK(h.age == 2 && h.before == 2 && h.after == 0);
    PURR_CHECK(purr_get_Manager(&world, manager).heralded == 1 && world.HeraldStatics.Heard == 1);
    ticks(1);
    h = purr_get_Herald(&world, herald);
    PURR_CHECK(h.age == 3 && h.after == 0 && h.seenScore == 0 && h.heardThen == 0);
    PURR_CHECK(purr_get_Manager(&world, manager).heralded == 11 && world.HeraldStatics.Heard == 11);
    ticks(1);
    h = purr_get_Herald(&world, herald);
    PURR_CHECK(h.age == 4 && h.after == 4 && h.seenScore == 4 && h.heardThen == 11);
    ticks(3);
    h = purr_get_Herald(&world, herald);
    PURR_CHECK(h.age == 7 && h.before == 2 && h.after == 4 && h.seenScore == 4 && h.heardThen == 11);
    PURR_CHECK(purr_get_Manager(&world, manager).heralded == 11 && world.HeraldStatics.Heard == 11);
    purr_world_free(&world);
}

// ...and `Instance` is asked for again each time the coroutine goes on. The manager is told to leave in tick 3 and
// is gone as that tick ends, before the coroutine goes on: what the coroutine adds through `Instance` then goes to
// nothing where Unity would throw, the static still gets its ten, and the score it reads in tick 4 is that of no
// manager, 0.
PURR_TEST(identity_statics_run_a_coroutine_finds_instance_gone)
{
    start(0);
    purr_entity manager = {0}, herald = {0};
    PURR_CHECK(all_Manager(&manager, 1) == 1);
    PURR_CHECK(all_Herald(&herald, 1) == 1);
    ticks(1);
    PURR_CHECK(purr_get_Manager(&world, manager).heralded == 1 && world.HeraldStatics.Heard == 1);
    Manager m = purr_get_Manager(&world, manager);
    m.quits = true;
    PURR_CHECK(purr_set_Manager(&world, manager, m));
    ticks(1);
    PURR_CHECK(all_Manager(&manager, 1) == 0);
    PURR_CHECK(purr_entity_equal(world.ManagerStatics.Instance, (purr_entity){0}));
    PURR_CHECK(world.HeraldStatics.Heard == 11);
    ticks(1);
    const Herald h = purr_get_Herald(&world, herald);
    PURR_CHECK(h.age == 4 && h.before == 2 && h.after == 4 && h.seenScore == 0 && h.heardThen == 11);
    purr_world_free(&world);
}

// `Instance = this;` in Unity's own messages (`Awake`, `Start`, `OnEnable`), which the simulation doesn't run: what
// the lines mean is run for them as an entity is made. Behind the usual guard the first made is the one and the
// second destroys itself (Hub); under `if (Home == null)` the first is the one and the second lives (Camp); with no
// test the last made is the one (Lead)
PURR_TEST(identity_statics_run_instance_set_in_awake_is_kept_for_the_simulation)
{
    start(0);
    purr_entity hubs[2] = {0}, leads[2] = {0}, camps[2] = {0}, looks = {0};
    PURR_CHECK(all_Hub(hubs, 2) == 1);
    PURR_CHECK(all_Lead(leads, 2) == 2);
    PURR_CHECK(all_Camp(camps, 2) == 2);
    PURR_CHECK(all_Looks(&looks, 1) == 1);
    PURR_CHECK(purr_entity_equal(world.HubStatics.Instance, hubs[0]) && purr_get_Hub(&world, hubs[0]).mark == 3);
    PURR_CHECK(purr_entity_equal(world.LeadStatics.Current, leads[1]) && purr_get_Lead(&world, leads[1]).mark == 6);
    PURR_CHECK(purr_entity_equal(world.CampStatics.Home, camps[0]) && purr_get_Camp(&world, camps[0]).mark == 7);
    // A method that reads a static and calls one that changes it: the camp marked 7 lights a fire a tick, and the
    // camp after it sees that tick's
    PURR_CHECK(world.CampStatics.Fires == 1);
    PURR_CHECK(purr_get_Camp(&world, camps[0]).seen == 0 && purr_get_Camp(&world, camps[1]).seen == 1);
    ticks(1);
    PURR_CHECK(world.CampStatics.Fires == 2);
    PURR_CHECK(purr_get_Camp(&world, camps[0]).seen == 1 && purr_get_Camp(&world, camps[1]).seen == 2);
    Looks l = purr_get_Looks(&world, looks);
    PURR_CHECK(l.hub == 3 && l.lead == 6 && l.camp == 7);
    // The one goes. `Instance = null` in `OnDestroy` is Unity's line, for plain C#; the simulation needs none: what
    // it keeps names an entity that is gone, which is null to every test and read
    Hub h = purr_get_Hub(&world, hubs[0]);
    h.quits = true;
    PURR_CHECK(purr_set_Hub(&world, hubs[0], h));
    ticks(3);
    PURR_CHECK(all_Hub(hubs, 2) == 0);
    l = purr_get_Looks(&world, looks);
    PURR_CHECK(l.hub == -1 && l.lead == 6 && l.camp == 7);
    purr_world_free(&world);
}

// A static list of the class's instances that code reads by a number and clears is a list the match keeps
PURR_TEST(identity_statics_run_a_list_that_is_no_registry_is_kept)
{
    start(0);
    purr_entity squads[2] = {0};
    PURR_CHECK(all_Squad(squads, 2) == 2);
    PURR_CHECK(purr_list_count(world.SquadStatics.Members) == 2);
    const purr_entity *first = purr_list_at(world.SquadStatics.Members, 0, sizeof *first);
    PURR_CHECK(first != NULL);
    int leaders = 0;
    for (int i = 0; i < 2 && first; i++) {
        const bool leads = purr_get_Squad(&world, squads[i]).leads;
        PURR_CHECK(leads == purr_entity_equal(*first, squads[i]));
        leaders += leads ? 1 : 0;
    }
    PURR_CHECK(leaders == 1);
    // One of them clears the list: by the tick after, nobody leads
    Squad s = purr_get_Squad(&world, squads[1]);
    s.rank = -1;
    PURR_CHECK(purr_set_Squad(&world, squads[1], s));
    ticks(2);
    PURR_CHECK(purr_list_count(world.SquadStatics.Members) == 0);
    for (int i = 0; i < 2; i++) PURR_CHECK(!purr_get_Squad(&world, squads[i]).leads);
    purr_world_free(&world);
}

// A static list its class adds itself to and never removes itself from goes on holding what was destroyed, as in
// C#: it is kept, where a registry would be one shorter
PURR_TEST(identity_statics_run_a_list_never_removed_from_keeps_what_went)
{
    start(0);
    purr_entity fallen[2] = {0};
    PURR_CHECK(all_Fallen(fallen, 2) == 2);
    for (int i = 0; i < 2; i++) {
        PURR_CHECK(purr_get_Fallen(&world, fallen[i]).ever == 2);
        PURR_CHECK(purr_get_Fallen(&world, fallen[i]).here == 2);
    }
    // The one with a life of 2 goes at the end of the second tick
    ticks(2);
    PURR_CHECK(all_Fallen(fallen, 2) == 1);
    PURR_CHECK(purr_list_count(world.FallenStatics.Ever) == 2);
    const Fallen left = purr_get_Fallen(&world, fallen[0]);
    PURR_CHECK(left.ever == 2); // `Ever.Count`: both, still
    PURR_CHECK(left.here == 1); // `one != null`: the one that is left
    purr_world_free(&world);
}

// A registry kept in messages that are marked (`[On<Events.EarlySpawned>] void Awake() => All.Add(this);`), which the simulation runs: the
// list's lines are nothing, its count is the entities', and a static property with code is read as its expression
PURR_TEST(identity_statics_run_a_registry_in_marked_messages_is_the_query)
{
    start(0);
    purr_entity wisps[3] = {0};
    PURR_CHECK(all_Wisp(wisps, 3) == 3);
    // `OnEnable` ran for each as it was made, and `Update` once: all three counted, none gone
    int glows = 0;
    for (int i = 0; i < 3; i++) {
        const Wisp w = purr_get_Wisp(&world, wisps[i]);
        glows += w.glow;
        PURR_CHECK(w.seen == 3 && w.ever == 3 && !w.thin);
    }
    PURR_CHECK(glows == 6 + 10 + 3);
    PURR_CHECK(world.WispStatics.Gone == 0);
    // The brightest is kept by a function handed the reference: the one that glows 10
    PURR_CHECK(purr_has_Wisp(&world, world.WispStatics.Brightest));
    PURR_CHECK(purr_get_Wisp(&world, world.WispStatics.Brightest).glow == 10);
    // The one with a life of 2 goes at the end of the second tick and the one with 3 at the end of the third:
    // `OnDisable` counts each as it goes, and the list is shorter with nothing done to it
    ticks(5);
    PURR_CHECK(all_Wisp(wisps, 3) == 1);
    PURR_CHECK(world.WispStatics.Gone == 2);
    const Wisp left = purr_get_Wisp(&world, wisps[0]);
    PURR_CHECK(left.glow == 10 && left.seen == 1 && left.ever == 3 && left.thin);
    purr_world_free(&world);
}

// `Instance = this;` in an `Awake` that is marked, lowered as written: the first keeper made is the one and the
// second destroys itself. `?.` through the static is the call and the read where there is one, and nothing and what
// `??` says where there is none; `??=` in a marked `Start` leaves the first fan the first
PURR_TEST(identity_statics_run_instance_set_in_a_marked_awake)
{
    start(0);
    purr_entity keeper = {0}, fans[2] = {0};
    PURR_CHECK(all_Keeper(&keeper, 1) == 1);
    PURR_CHECK(all_Fan(fans, 2) == 2);
    PURR_CHECK(purr_entity_equal(world.KeeperStatics.Instance, keeper));
    // The one with a life of 4, after its first tick; each fan added one through `Instance?.AddScore(1)`
    const Keeper k = purr_get_Keeper(&world, keeper);
    PURR_CHECK(k.life == 3 && k.score == 2);
    int firsts = 0;
    for (int i = 0; i < 2; i++) {
        const Fan f = purr_get_Fan(&world, fans[i]);
        PURR_CHECK(f.cheers == 1 && (f.best == 1 || f.best == 2));
        PURR_CHECK(f.first == purr_entity_equal(world.FanStatics.First, fans[i]));
        firsts += f.first ? 1 : 0;
    }
    PURR_CHECK(firsts == 1);
    ticks(2);
    PURR_CHECK(purr_get_Keeper(&world, keeper).score == 6);
    // Its life runs out in the fourth tick: `OnDestroy` clears the static, the call does nothing, and the read is -1
    ticks(3);
    PURR_CHECK(all_Keeper(&keeper, 1) == 0);
    PURR_CHECK(purr_entity_equal(world.KeeperStatics.Instance, (purr_entity){0}));
    for (int i = 0; i < 2; i++) {
        const Fan f = purr_get_Fan(&world, fans[i]);
        PURR_CHECK(f.best == -1 && f.cheers == 6);
    }
    purr_world_free(&world);
}

// A method run later by its name is handed what it is handed where it is called at once: the singleton of the
// static it changes, what is above its entity, which the handler made for it asks the World for, and the query its
// loop goes through (Alarm.cs). The alarm asks in its first tick: `Ring`, `Face` and `Stock` after 0.1 seconds,
// three ticks at 30 a second, and `Both` after 0.2, six. It is turned a quarter round its y axis, so ahead of it is
// +x; the two nodes hold 10 and 30.
PURR_TEST(identity_statics_run_a_method_run_later_is_handed_its_statics_and_its_place)
{
    start(0);
    purr_entity alarm = {0};
    PURR_CHECK(all_Alarm(&alarm, 1) == 1);
    ticks(2);
    Alarm a = purr_get_Alarm(&world, alarm);
    PURR_CHECK(a.age == 3 && a.rangAt == 0 && a.facedAt == 0 && a.stock == 0 && world.AlarmStatics.Rung == 0);
    ticks(1);
    a = purr_get_Alarm(&world, alarm);
    PURR_CHECK(a.age == 4 && a.rangAt == 4 && a.facedAt == 4 && a.bothAt == 0 && a.stock == 40);
    PURR_CHECK(world.AlarmStatics.Rung == 1);
    PURR_CHECK(a.ahead.x > 0.999f && a.ahead.x < 1.001f && a.ahead.y == 0.0f && a.ahead.z > -0.001f && a.ahead.z < 0.001f);
    ticks(3);
    a = purr_get_Alarm(&world, alarm);
    PURR_CHECK(a.age == 7 && a.rangAt == 4 && a.bothAt == 7 && a.heard == 11);
    PURR_CHECK(world.AlarmStatics.Rung == 11);
    PURR_CHECK(a.ahead.x > 1.999f && a.ahead.x < 2.001f);
    purr_world_free(&world);
}

// The timed shapes read what they say they read
PURR_TEST(identity_statics_run_the_timed_shapes_read_the_same)
{
    start(3);
    purr_entity manager = {0}, via[3] = {0}, guard[3] = {0}, hand[3] = {0}, nothing[3] = {0};
    PURR_CHECK(all_Manager(&manager, 1) == 1);
    // Made by `Fill` in the first tick, after which the score is 1. Their files come after the scorer's, so each
    // tick they read the score `Score` has just added to: 2, 3 and 4
    ticks(3);
    PURR_CHECK(all_ViaInstance(via, 3) == 3 && all_ViaGuard(guard, 3) == 3 && all_ViaHand(hand, 3) == 3 && all_ViaNothing(nothing, 3) == 3);
    for (int i = 0; i < 3; i++) {
        PURR_CHECK(purr_get_ViaInstance(&world, via[i]).seen == 2 + 3 + 4);
        PURR_CHECK(purr_get_ViaGuard(&world, guard[i]).seen == 2 + 3 + 4);
        PURR_CHECK(purr_get_ViaHand(&world, hand[i]).seen == 2 + 2 + 2);
        PURR_CHECK(purr_get_ViaNothing(&world, nothing[i]).seen == 2 + 2 + 2);
    }
    purr_world_free(&world);
}

static void alone(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    work(context, 0);
}

// For measuring (above). The manager's score is held at the hand-written singleton's, so each shape adds the same.
PURR_TEST(identity_statics_run_time)
{
    const char *asked = getenv("PURR_IDENTITY_STATICS_TIME");
    const int32_t each = asked ? atoi(asked) : 0;
    if (each <= 0) return;
    static purr_profile profile;
    for (int round = 0; round < 3; round++) {
        start(each);
        purr_entity manager = {0};
        if (all_Manager(&manager, 1) != 1) return;
        Manager m = purr_get_Manager(&world, manager);
        m.score = 2;
        m.over = true;
        purr_set_Manager(&world, manager, m);
        purr_jobs jobs = {.threads = 1u, .run = alone};
        jobs.profile = &profile;
        for (int i = 0; i < 220; i++) {
            if (i == 20) purr_profile_clear(&profile);
            purr_world_tick_on(&world, &jobs);
        }
        printf("    %d of each, one thread, ms a tick:", (int)each);
        for (uint32_t k = 0; k < profile.systems.count; k++) {
            const char *name = profile.systems.items[k].name;
            if (strncmp(name, "Via", 3) == 0 || strncmp(name, "By", 2) == 0) printf(" %s %.4f", name, profile.systems.items[k].total / profile.ticks);
        }
        printf("; the world's hash %016llx\n", (unsigned long long)purr_world_hash(&world));
        purr_world_free(&world);
        purr_profile_free(&profile);
    }
}
