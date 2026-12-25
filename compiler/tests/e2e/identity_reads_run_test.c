// Reads of another entity through a reference, made once, for a game written in C# (compiler/csharp/tests/
// identity-reads, whose lowered Purr this is). Where several reads of one reference are one read, and where they
// stay apart, the values are what the C# says: every number below is worked out by hand from it, and holds whether
// the reads are shared or not.
//
// The scene: three enemies, each the next of the one before (health 9, 6, 4; armor 2, 3, 1; level 3, 5, 7), a Reader
// whose target is the first and whose other is the second, and one of each timed shape (Lone, Pair, Trio, Guarded)
// for each enemy of the crowd.
//
// For measuring, from a release build: PURR_IDENTITY_READS_TIME=<how many of each shape> prints each system's mean
// time over 200 ticks on one thread, the shapes' targets spread over the enemies as a game's are.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr/profile.h"
#include "purr/time.h"
#include "purr_test.h"

static purr_world world;

static void start(const int32_t each)
{
    purr_world_init(&world, 1.0f / 30.0f);
    world.Crowd.each = each;
    // The crowd is made in the first tick, and by the second the Reader has heard that it was made
    for (int i = 0; i < 2; i++) purr_world_tick(&world);
}

static purr_entity reader(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Reader(&world, e)) return e;
    }
    return (purr_entity){0};
}

static Reader the_reader(void)
{
    return purr_get_Reader(&world, reader());
}

// The Reader's values that are the same every tick
PURR_TEST(identity_reads_run_reads_made_once_are_what_was_written)
{
    start(0);
    for (int tick = 0; tick < 3; tick++) {
        purr_world_tick(&world);
        const Reader r = the_reader();
        PURR_CHECK(r.tested == 2.0f); // The first's armor, its health being over 0
        PURR_CHECK(r.armed == 2.0f);  // No flag: the armor
        PURR_CHECK(r.behind == 1.0f); // 9 > 5 and 2 > 1
        PURR_CHECK(r.called == 18.0f && r.bumps > 0);
        PURR_CHECK(r.both == 20.0f);    // 9 + 6, then 2 + 3
        PURR_CHECK(r.chained == 9.0f);  // The second's 6 + 3
        PURR_CHECK(r.before == 11.0f);  // 9 + 2: the first never changes
        PURR_CHECK(r.looped == 33.0f);  // 2 + 11 + 20
        PURR_CHECK(r.left == 14.0f);    // 9 + 2 + 3
        PURR_CHECK(r.kept == 12.0f && r.least == 2.0f); // 9 + 3, and the armor between them
        PURR_CHECK(r.logged == 11.0f);  // 9 + 2, with a log that is not written between
        PURR_CHECK(r.lettered == 11.0f && r.a == 3 && r.raw == 4); // 9 + 2, with fields named `a` and `raw` set between
    }
    Reader r = the_reader();
    r.flag = true;
    PURR_CHECK(purr_set_Reader(&world, reader(), r));
    purr_world_tick(&world);
    PURR_CHECK(the_reader().armed == 9.0f); // The flag: the health
    purr_world_free(&world);
}

// What keeps two reads apart: each second read sees what changed between
PURR_TEST(identity_reads_run_reads_kept_apart_see_what_changed_between)
{
    static const float health[3] = {9.0f, 6.0f, 4.0f};
    start(0);
    Reader before = the_reader();
    for (int tick = 0; tick < 5; tick++) {
        purr_world_tick(&world);
        const Reader r = the_reader();
        // The other's level goes up by one a tick, between the two reads: was + (was + 1)
        const Enemy other = purr_get_Enemy(&world, r.other);
        PURR_CHECK(r.changed == (float)(other.level - 1) + (float)other.level);
        // The walker goes to the next between the two reads: the one it was on, and the one it is on now
        const float was_on = purr_get_Enemy(&world, before.walker).health;
        PURR_CHECK(r.moved == was_on + purr_get_Enemy(&world, r.walker).health);
        PURR_CHECK(!purr_entity_equal(before.walker, r.walker) || purr_entity_equal(r.walker, (purr_entity){0}));
        // The index goes on by one between the two reads, once the list is filled
        if (purr_list_count(r.marked) == 3 && purr_list_count(before.marked) == 3) {
            PURR_CHECK(r.cursor == (before.cursor + 1) % 3);
            PURR_CHECK(r.stepped == health[before.cursor] + health[r.cursor]);
            // The same where a called method reads the index, and where it is a part of a vector
            PURR_CHECK(r.pick == (before.pick + 1) % 3);
            PURR_CHECK(r.picked == health[before.pick] + health[r.pick]);
            PURR_CHECK((int)r.slot.x == ((int)before.slot.x + 1) % 3);
            PURR_CHECK(r.slotted == health[(int)before.slot.x] + health[(int)r.slot.x]);
            // And where it is a field of a struct that another of the struct's members reads: the first's
            // health, and the second's armor
            PURR_CHECK(r.spanned == 12.0f && r.span.from == 1);
            // And where an `if` goes on by one and then reads: the one it is on now, and the one it was on
            PURR_CHECK(r.spot == (before.spot + 1) % 3);
            PURR_CHECK(r.turned == health[r.spot] + health[before.spot]);
        }
        // Most() is asked between the reads and changes nothing: the greater of 9 and `least`, and the armor
        PURR_CHECK(r.asked == (before.least > 9.0f ? before.least : 9.0f) + 2.0f);
        before = r;
    }
    PURR_CHECK(purr_list_count(before.marked) == 3 && before.bumps >= 5);
    purr_world_free(&world);
}

// The timed shapes, one of each for each enemy of the crowd: each sum is its target's fields as the C# has them
PURR_TEST(identity_reads_run_the_timed_shapes_read_their_targets)
{
    start(5);
    purr_world_tick(&world);
    int lone = 0, pair = 0, trio = 0, guarded = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Lone(&world, e)) {
            const Lone l = purr_get_Lone(&world, e);
            PURR_CHECK(l.sum == purr_get_Enemy(&world, l.target).health);
            lone++;
        }
        if (purr_has_Pair(&world, e)) {
            const Pair p = purr_get_Pair(&world, e);
            const Enemy t = purr_get_Enemy(&world, p.target);
            PURR_CHECK(p.sum == t.health + t.armor);
            pair++;
        }
        if (purr_has_Trio(&world, e)) {
            const Trio t3 = purr_get_Trio(&world, e);
            const Enemy t = purr_get_Enemy(&world, t3.target);
            PURR_CHECK(t3.sum == t.health + t.armor + t.at.x);
            trio++;
        }
        if (purr_has_Guarded(&world, e)) {
            const Guarded g = purr_get_Guarded(&world, e);
            const Enemy t = purr_get_Enemy(&world, g.target);
            PURR_CHECK(g.sum == t.health - t.armor * 0.5f);
            guarded++;
        }
    }
    PURR_CHECK(lone == 5 && pair == 5 && trio == 5 && guarded == 5);
    // A target out of reach, and none: the sum stays
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Guarded(&world, e)) continue;
        Guarded g = purr_get_Guarded(&world, e);
        g.sum = -1.0f;
        if (guarded-- > 2) g.reach = 1.0f;
        else g.target = (purr_entity){0};
        PURR_CHECK(purr_set_Guarded(&world, e, g));
    }
    purr_world_tick(&world);
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Guarded(&world, e)) PURR_CHECK(purr_get_Guarded(&world, e).sum == -1.0f);
    }
    purr_world_free(&world);
}

// A reference to the class's own kind, once it names the entity itself. A change through it is kept beside the
// entity's own. A read through it is of the entity as the method found it, where C# reads the field the method has
// just changed (7 below, not 6): that is Purr's rule for a system's World ("its own
// entity's as it was before the view ran for it", as a system does), not the lowering's, and it is pinned here so
// that a change of it is seen.
PURR_TEST(identity_reads_run_a_reference_to_the_entity_itself)
{
    start(0);
    purr_entity first = {0}, second = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Link(&world, e)) continue;
        if (purr_has_Link(&world, purr_get_Link(&world, e).next)) second = e;
        else first = e;
    }
    PURR_CHECK(purr_has_Link(&world, first) && purr_has_Link(&world, second));
    // The second reads the first, which no one changes: 3 + 3, and its own turns go up
    Link was = purr_get_Link(&world, second);
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Link(&world, second).seen == 6 && purr_get_Link(&world, second).turns == was.turns + 1);
    PURR_CHECK(purr_get_Link(&world, first).turns == 3 && purr_get_Link(&world, first).seen == 0);
    // The first, its own next
    was = purr_get_Link(&world, first);
    was.next = first;
    PURR_CHECK(purr_set_Link(&world, first, was));
    purr_world_tick(&world);
    const Link now = purr_get_Link(&world, first);
    PURR_CHECK(now.turns == was.turns + 1);
    PURR_CHECK(now.seen == was.turns + was.turns); // C#: was.turns + was.turns + 1
    // Its own change and the one through the reference are both kept, and the second's push of it
    PURR_CHECK(now.pushes == was.pushes + 1);
    PURR_CHECK(now.pushed == was.pushed + 2);
    PURR_CHECK(now.both == was.both + 3);
    // And the second, which reads the first before or after it turned, the same both times
    const int32_t seen = purr_get_Link(&world, second).seen;
    PURR_CHECK(seen == 6 || seen == 8);
    purr_world_free(&world);
}

static void alone(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    work(context, 0);
}

// For measuring (above). The targets are spread: the shape made beside an enemy is given another, some way off.
PURR_TEST(identity_reads_run_time)
{
    const char *asked = getenv("PURR_IDENTITY_READS_TIME");
    const int32_t each = asked ? atoi(asked) : 0;
    if (each <= 0) return;
    static purr_profile profile;
    for (int round = 0; round < 3; round++) {
        start(each);
        purr_entity *enemies = malloc(sizeof *enemies * (size_t)(each + 3));
        uint32_t count = 0;
        for (uint32_t i = 0; i < world.entities.next_unused && enemies; i++) {
            const purr_entity e = purr_entity_in_slot(&world.entities, i);
            if (purr_has_Enemy(&world, e)) enemies[count++] = e;
        }
        uint32_t nth[4] = {0};
        for (uint32_t i = 0; i < world.entities.next_unused && count; i++) {
            const purr_entity e = purr_entity_in_slot(&world.entities, i);
            if (purr_has_Lone(&world, e)) {
                Lone v = purr_get_Lone(&world, e);
                v.target = enemies[(nth[0]++ * 7919u + 13u) % count];
                purr_set_Lone(&world, e, v);
            } else if (purr_has_Pair(&world, e)) {
                Pair v = purr_get_Pair(&world, e);
                v.target = enemies[(nth[1]++ * 7919u + 13u) % count];
                purr_set_Pair(&world, e, v);
            } else if (purr_has_Trio(&world, e)) {
                Trio v = purr_get_Trio(&world, e);
                v.target = enemies[(nth[2]++ * 7919u + 13u) % count];
                purr_set_Trio(&world, e, v);
            } else if (purr_has_Guarded(&world, e)) {
                Guarded v = purr_get_Guarded(&world, e);
                v.target = enemies[(nth[3]++ * 7919u + 13u) % count];
                purr_set_Guarded(&world, e, v);
            }
        }
        free(enemies);
        purr_jobs jobs = {.threads = 1u, .run = alone};
        jobs.profile = &profile;
        for (int i = 0; i < 220; i++) {
            if (i == 20) purr_profile_clear(&profile);
            purr_world_tick_on(&world, &jobs);
        }
        printf("    %d of each, one thread, ms a tick:", (int)each);
        for (uint32_t k = 0; k < profile.systems.count; k++) {
            const char *name = profile.systems.items[k].name;
            if (strncmp(name, "Reader_", 7) != 0 && strncmp(name, "Link_", 5) != 0) printf(" %s %.4f", name, profile.systems.items[k].total / profile.ticks);
        }
        printf("; the world's hash %016llx\n", (unsigned long long)purr_world_hash(&world));
        purr_world_free(&world);
        purr_profile_free(&profile);
    }
}
