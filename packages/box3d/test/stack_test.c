// The Box3D package under what a match does to a world: ticks, rollbacks,
// joins and threads (stack.purr).

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr/net.h"
#include "purr/profile.h"
#include "purr/time.h"
#include "purr/resident.h"
#include "purr_test.h"

// What the match holds of Box3D's state: the pages its resident keeps (purr/resident.h), in bytes
static int physics_bytes(const purr_world *w)
{
    return w->Box3D_Physics.state.pages ? (int)w->Box3D_Physics.state.pages->count * PURR_ARENA_PAGE : 0;
}


#ifdef BOX3D_TEST_JOBS
#include "purr/platform.h"
#endif

// bridge.c
void b3t_forget(void);
int32_t b3t_kept(void); // Runs of rows the package's systems left alone (kept.inc)
int32_t b3t_looked(void); // ...and went through
int32_t b3t_copy_passes(void); // Ticks that went through the bodies for other shards'
void b3t_narrow(bool on);
void b3t_check(bool on, bool whenever);
void b3t_images(int32_t *whole, int32_t *in_parts);
void b3t_compare(bool on);
uint64_t b3t_copied(void);
uint64_t b3t_image_hash(void); // Of the resident digests committed so far
int32_t b3t_shared_steps(void);
int32_t b3t_restores(void);
void b3t_measure(uint64_t *step, uint64_t *image);
void b3t_measure_blocks(uint64_t *changed, uint64_t *in_all, uint64_t *took);

#define DT (1.0f / 60.0f)

// The match after 300 ticks, on every platform and in every configuration:
// Box3D's own math, SIMD or not, and its resident stamp and digest.
#define SETTLED_HASH UINT64_C(0xe396e6d895afbf04)
#define IMAGES_HASH UINT64_C(0x1564f539a1125ad9)
// Box3D's own digest at each of the 300 ticks, apart from everything else the
// match holds. A change to what the match keeps
// beside it (a field of Physics, a component of the package's) moves the two
// above and leaves this one.
#define OWN_HASH UINT64_C(0x9e39e212e39922f9)
// Where the crates are and how fast, at each of the 300 ticks: the simulation
// alone. A change to the resident stamp or digest moves the three above and
// leaves this one; a change to how the world steps moves all four.
#define BODIES_HASH UINT64_C(0x66285453a6c776db)

static purr_world a;
static purr_world b;
static purr_world kept;
#ifdef BOX3D_TEST_JOBS
static purr_world kept_too;
#endif

static void start(purr_world *w, const int crates)
{
    purr_world_init(w, DT);
    w->Size.crates = crates;
}

static void tick(purr_world *w, const int ticks)
{
    for (int i = 0; i < ticks; i++) purr_world_tick(w);
}

// How many resident commits used whole or sparse marks since `*whole` and
// `*in_parts` were last read, which they are again.
static void images_since(int32_t *whole, int32_t *in_parts)
{
    int32_t now_whole;
    int32_t now_in_parts;
    b3t_images(&now_whole, &now_in_parts);
    const int32_t were_whole = *whole;
    const int32_t were_in_parts = *in_parts;
    *whole = now_whole - were_whole;
    *in_parts = now_in_parts - were_in_parts;
}

// Where each crate is and how fast, as its component says, into `hash`.
static uint64_t places(const purr_world *w, uint64_t hash)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Crate(w, e)) continue;
        const Box3D_Body body = purr_get_Box3D_Body(w, e);
        const float place[13] = {body.position.x,        body.position.y,        body.position.z,        body.rotation.value.x, body.rotation.value.y,
                                 body.rotation.value.z,  body.rotation.value.w,  body.velocity.x,        body.velocity.y,       body.velocity.z,
                                 body.angularVelocity.x, body.angularVelocity.y, body.angularVelocity.z};
        hash = purr_hash_more(hash, place, sizeof place);
    }
    return hash;
}

PURR_TEST(box3d_steps_a_match)
{
    for (int narrow = 0; narrow < 2; narrow++) {
        int32_t whole = 0;
        int32_t in_parts = 0;
        images_since(&whole, &in_parts);
        b3t_forget();
        b3t_narrow(narrow);
        // Every committed resident page is compared with the live arena,
        // here and in every test but the timed ones. Once with sparse marks
        // whenever possible, and once as a match uses them: whole while most
        // of the world is awake.
        b3t_check(true, narrow == 0);
        start(&a, 12);
        uint64_t images = 0;
        uint64_t bodies = 0;
        uint64_t bytes = 0;
        for (int t = 0; t < 300; t++) {
            purr_world_tick(&a);
            const uint64_t hash = purr_world_hash(&a); // The resident stamp and digest are in it
            images = purr_hash_more(images, &hash, sizeof hash);
            bodies = places(&a, bodies);
            const uint64_t image = b3t_image_hash();
            bytes = purr_hash_more(bytes, &image, sizeof image);
        }
        int crates = 0;
        int resting = 0;
        for (uint32_t i = 0; i < a.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&a.entities, i);
            if (!purr_has_Crate(&a, e)) continue;
            const Box3D_Body body = purr_get_Box3D_Body(&a, e);
            PURR_CHECK(body.id != 0);
            PURR_CHECK(body.position.y > 0.0f && body.position.y < 20.0f); // On the floor or on each other, not through it
            crates++;
            if (body.velocity.x == 0.0f && body.velocity.y == 0.0f && body.velocity.z == 0.0f) resting++;
        }
        printf("    %s: %d crates, %d at rest; %d touches began and %d ended; the resident arena is %d bytes\n",
               narrow ? "4 at a time" : "as this CPU does", crates, resting, (int)a.Tally.touched, (int)a.Tally.parted,
               physics_bytes(&a));
        PURR_CHECK(crates == 22); // 12 stacked, 8 thrown, 1 pushed, 1 capsule: the doomed one went
        PURR_CHECK(a.Box3D_Physics.bodies == 24 && a.Box3D_Physics.shapes == 24);
        PURR_CHECK(a.Tally.touched > 20 && a.Tally.parted > 0);
        printf("    the world's hash is %016llx, its 300 ticks' %016llx, and its bodies' %016llx\n",
               (unsigned long long)purr_world_hash(&a), (unsigned long long)purr_hash_end(images), (unsigned long long)purr_hash_end(bodies));
        printf("    Box3D's own resident digests, apart from the match: %016llx\n", (unsigned long long)purr_hash_end(bytes));
        PURR_CHECK(purr_world_hash(&a) == SETTLED_HASH);
        PURR_CHECK(purr_hash_end(images) == IMAGES_HASH);
        PURR_CHECK(purr_hash_end(bytes) == OWN_HASH);
        PURR_CHECK(purr_hash_end(bodies) == BODIES_HASH);
        images_since(&whole, &in_parts);
        printf("    %d resident commits used whole marks, and %d sparse marks\n", (int)whole, (int)in_parts);
        PURR_CHECK(whole > 0 && in_parts > (narrow ? 20 : 250)); // Both ways are in the pinned hashes
        purr_world_free(&a);
    }
    b3t_narrow(false);
}

// A snapshot taken at any tick goes on as the world it was taken of did,
// whatever C's worlds have been through since.
PURR_TEST(box3d_rolls_back)
{
    b3t_check(true, true);
    b3t_forget();
    start(&a, 12);
    tick(&a, 100);
    purr_world_copy(&kept, &a);
    uint64_t went[80];
    for (int i = 0; i < 80; i++) {
        purr_world_tick(&a);
        went[i] = purr_world_hash(&a);
    }
    for (int round = 0; round < 3; round++) {
        purr_world_copy(&b, &kept);
        for (int i = 0; i < 80; i++) {
            purr_world_tick(&b);
            if (purr_world_hash(&b) != went[i]) printf("    round %d: tick %d came out different\n", round, i);
            PURR_REQUIRE(purr_world_hash(&b) == went[i]);
        }
    }
    PURR_CHECK(b3t_restores() >= 3);
    purr_world_free(&a);
    purr_world_free(&b);
    purr_world_free(&kept);
}

// Restoring resident pages before every step gives the same world as running
// straight through: the pages keep everything, and a restore leaves nothing
// of its own in the next step.
PURR_TEST(box3d_images_say_everything)
{
    enum { TICKS = 240 };
    static uint64_t went[TICKS];
    b3t_check(true, true);
    b3t_forget();
    start(&a, 12);
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&a);
        went[i] = purr_world_hash(&a);
    }
    start(&b, 12);
    for (int i = 0; i < TICKS; i++) {
        const int32_t before = b3t_restores();
        b3t_forget();
        purr_world_tick(&b);
        PURR_REQUIRE(i == 0 || b3t_restores() == before + 1);
        if (purr_world_hash(&b) != went[i]) printf("    tick %d came out different\n", i);
        PURR_REQUIRE(purr_world_hash(&b) == went[i]);
    }
    purr_world_free(&a);
    purr_world_free(&b);
}

// Where every body is awake the whole arena is marked, and a page that didn't
// change stays the one the match's copies share: the match is the same as one
// whose commits copy every page.
PURR_TEST(box3d_keeps_unchanged_pages_with_everything_awake)
{
    enum { CRATES = 240, TICKS = 60 };
    uint64_t copied[2], hashes[2];
    uint32_t same[2] = {0}; // Pages the match still shares with its copy after a tick
    b3t_check(true, false);
    for (int comparing = 0; comparing < 2; comparing++) {
        b3t_forget();
        b3t_compare(comparing);
        start(&a, CRATES);
        a.Box3D_Physics.sleeping = false;
        tick(&a, 1);
        int32_t whole = 0;
        int32_t in_parts = 0;
        images_since(&whole, &in_parts);
        copied[comparing] = b3t_copied();
        for (int i = 0; i < TICKS; i++) {
            purr_world_copy(&kept, &a); // Only a page a copy has is worth comparing
            tick(&a, 1);
        }
        copied[comparing] = b3t_copied() - copied[comparing];
        images_since(&whole, &in_parts);
        PURR_CHECK(whole == TICKS && in_parts == 0);
        hashes[comparing] = purr_world_hash(&a);

        purr_world_copy(&kept, &a);
        purr_world_tick(&a);
        const purr_resident_pages *now = a.Box3D_Physics.state.pages;
        const purr_resident_pages *was = kept.Box3D_Physics.state.pages;
        // Without comparing, only what nothing was ever written in, which isn't marked
        for (uint32_t i = 0; i < now->count && i < was->count; i++) same[comparing] += now->page[i] && now->page[i] == was->page[i];
        purr_world_free(&a);
        purr_world_free(&kept);
    }
    b3t_compare(true);
    PURR_CHECK(hashes[0] == hashes[1]);
    PURR_CHECK(copied[1] < copied[0] && same[1] > same[0]);
}

// A player who joins gets the world as bytes, and has none of C's.
PURR_TEST(box3d_joins)
{
    b3t_check(true, true);
    b3t_forget();
    start(&a, 12);
    tick(&a, 100);
    const uint32_t size = purr_world_pack(&a, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(purr_world_pack(&a, bytes, size) == size);
    tick(&a, 100);
    const uint64_t went = purr_world_hash(&a);

    b3t_forget();
    PURR_REQUIRE(purr_world_unpack(&b, bytes, size));
    tick(&b, 100);
    PURR_CHECK(purr_world_hash(&b) == went);
    printf("    the world is %u bytes packed; Box3D's resident arena is %d bytes\n", (unsigned)size, physics_bytes(&b));
    free(bytes);
    purr_world_free(&a);
    purr_world_free(&b);
}

// Bytes of a world that end early are refused, and leave nothing of it behind: the match that starts next has a world of
// its own, and not what was read by then
PURR_TEST(box3d_a_world_cut_short_leaves_nothing)
{
    b3t_forget();
    start(&a, 12);
    tick(&a, 30);
    const uint64_t went = purr_world_hash(&a);
    const purr_resident *state = &a.Box3D_Physics.state;
    const uint32_t size = purr_resident_packed_size(state);
    uint8_t *bytes = malloc(size), *cut = malloc(size);
    PURR_REQUIRE(bytes && cut);
    purr_writer w = {bytes, size, 0, false, false};
    purr_resident_pack(state, &w);
    enum { IMAGE_SIZE = 8 + 4 + 8, IMAGE = IMAGE_SIZE + 4 }; // After the kind, the bytes' count and the stamp
    uint32_t image;
    memcpy(&image, bytes + IMAGE_SIZE, sizeof image);
    int refused = 0;
    for (uint32_t less = 4; less <= 64; less += 12) {
        const uint32_t kept = image - less, count = size - less - 8 - 4;
        memcpy(cut, bytes, IMAGE + kept);
        memcpy(cut + 8, &count, sizeof count);
        memcpy(cut + IMAGE_SIZE, &kept, sizeof kept);
        memcpy(cut + IMAGE + kept, bytes + IMAGE + image, size - IMAGE - image);
        purr_resident read = {0};
        purr_reader rd = {cut, size - less, 0, false};
        refused += !purr_resident_unpack(&read, &rd);
        purr_resident_free(&read);
        purr_world_free(&b);
        start(&b, 12);
        tick(&b, 30);
        PURR_CHECK(purr_world_hash(&b) == went);
    }
    PURR_CHECK(refused == 6);
    free(bytes);
    free(cut);
    purr_world_free(&a);
    purr_world_free(&b);
}

// What a tick costs, and where it goes, with everything moving, with a little
// moving, and at rest: nothing checked but that rest costs next to nothing,
// as times are the machine's.
//
// Gives how many runs of rows the package's systems left alone in those ticks (the package's kept.inc): what a
// world at rest costs is that every one of them is, which a count says where a time can't.
static int32_t cost(purr_world *w, const char *what, const int ticks)
{
    const int32_t left = b3t_kept();
    uint64_t least = UINT64_MAX; // The tick the machine wasn't busy in
    uint64_t step;
    uint64_t image;
    uint64_t changed;
    uint64_t in_all;
    uint64_t counting; // Optional full-arena check time inside the ticks, which no match pays
    b3t_measure(&step, &image);
    b3t_measure_blocks(&changed, &in_all, &counting);
    int32_t whole = 0;
    int32_t in_parts = 0;
    images_since(&whole, &in_parts);
    uint64_t took = 0;
    uint64_t kept_ns = 0;
    static purr_profile profile;
    const purr_jobs alone = {.threads = 1, .profile = &profile};
    purr_profile_clear(&profile);
    // A system's name, or what several start with, ending in a dot ("Box3D." for the package's own): what it
    // took, or they took together, in each of these ticks, in microseconds
    const char *each = getenv("B3T_EACH");
    const size_t each_start = each && *each && each[strlen(each) - 1] == '.' ? strlen(each) : 0;
    double each_so_far = 0;
    if (each) printf("        %s, each tick:", each);
    for (int i = 0; i < ticks; i++) {
        const uint64_t began = purr_time_now_ns();
        purr_world_tick_on(w, &alone);
        const uint64_t ticked = purr_time_now_ns();
        double each_now = 0;
        for (uint32_t k = 0; each && k < profile.systems.count; k++) {
            const char *name = profile.systems.items[k].name;
            if (each_start ? !strncmp(name, each, each_start) : !strcmp(name, each)) each_now += profile.systems.items[k].total;
        }
        if (each) printf(" %.1f", (each_now - each_so_far) * 1e3);
        each_so_far = each_now;
        purr_world_copy(&kept, w);
        (void)purr_world_hash(w);
        took += ticked - began;
        if (ticked - began < least) least = ticked - began;
        kept_ns += purr_time_now_ns() - ticked;
    }
    b3t_measure(&step, &image);
    b3t_measure_blocks(&changed, &in_all, &counting);
    took -= counting;
    if (each) printf("\n");
    images_since(&whole, &in_parts);
    printf("    %-19s a tick takes %.3f ms: %.3f Box3D's step, %.3f resident restore/commit, %.3f the rest; keeping and hashing it %.3f, "
           "with %.0f%% of arena pages touched; %d commits whole and %d sparse\n",
           what, (double)took / (ticks * 1e6), (double)step / (ticks * 1e6), (double)image / (ticks * 1e6),
           (double)(took - step - image) / (ticks * 1e6), (double)kept_ns / (ticks * 1e6),
           in_all ? 100.0 * (double)changed / (double)in_all : 0.0, (int)whole, (int)in_parts);
    if (getenv("B3T_SYSTEMS")) { // Where it goes, to four places: the step and what follows it apart from the systems
        printf("        %-24s %.4f ms\n", "(Box3D's step)", (double)step / (ticks * 1e6));
        printf("        %-24s %.4f ms\n", "(restore/commit)", (double)image / (ticks * 1e6));
        for (uint32_t i = 0; i < profile.systems.count; i++) {
            printf("        %-24s %.4f ms\n", profile.systems.items[i].name, profile.systems.items[i].total / ticks);
        }
        printf("        %-24s %.4f ms\n", "(changes and events)", profile.changes_ms / ticks);
    }
    printf("        the least of its ticks took %.3f ms; %d runs of rows left alone\n", (double)least / 1e6, (int)(b3t_kept() - left));
    return b3t_kept() - left;
}

PURR_TEST(box3d_costs)
{
    enum { CRATES = 2400 };
    b3t_check(false, false); // Timed: as a match runs it
    b3t_forget();
    start(&a, CRATES);
    cost(&a, "everything moving:", 120);
    if (getenv("B3T_QUICK")) { // For whoever measures that line many times over: nothing else, and nothing checked
        purr_world_free(&a);
        purr_world_free(&kept);
        return;
    }
    tick(&a, 600); // The stacks settle and sleep; one crate is still pushed around
    cost(&a, "one crate pushed:", 240);
    a.Size.calm = true;
    tick(&a, 600);
    for (int i = 0; i < 50 && a.Box3D_Physics.moved; i++) tick(&a, 100); // Stacks that were knocked over topple the next ones
    const uint64_t stamp = (uint64_t)a.Box3D_Physics.stamp;
    const int32_t left = cost(&a, "at rest:", 240);
    // At rest, every run of bodies and of boxes is left alone by each system that looks at one every tick (the
    // bodies not made yet, what code wrote into a body, the boxes, the settings): none is gone through, in
    // ticks kept and hashed as a match's are. A system that goes through its rows again, as each did every
    // tick, fails this, which is how a world at rest is held to what it costs where a time can't be
    const int32_t looked = b3t_looked();
    for (int i = 0; i < 20; i++) {
        purr_world_tick(&a);
        purr_world_copy(&kept, &a);
        (void)purr_world_hash(&a);
    }
    printf("        at rest, %d runs of rows were gone through in 20 ticks more\n", (int)(b3t_looked() - looked));
    PURR_CHECK(b3t_looked() == looked && left >= 240 * 4 * (CRATES / 1024));
    // ...and no tick went through the bodies to copy another shard's: this world isn't sharded (CopyBodies)
    PURR_CHECK(b3t_copy_passes() == 0);
    PURR_CHECK((uint64_t)a.Box3D_Physics.stamp == stamp && !a.Box3D_Physics.moved); // Nothing stepped, and nothing was written
    // What the sparse tracking doesn't follow marks the whole arena: one crate's type, changed
    // every tick, in a world that's otherwise asleep
    a.Size.flip = true;
    cost(&a, "a type changed:", 60);
    a.Size.flip = false;
    a.Size.lull = true;
    cost(&a, "a crate put to sleep:", 60);
    a.Size.lull = false;
    printf("    %d crates; the resident arena is %d bytes\n", CRATES, physics_bytes(&a));
    purr_world_free(&a);
    purr_world_free(&kept);
}

#ifdef BOX3D_TEST_JOBS
// A step shared out over the tick's threads leaves the world a step on one
// thread does.
PURR_TEST(box3d_threads_change_nothing)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    enum { CRATES = 2400, TICKS = 120 };
    b3t_check(false, false); // Timed: as a match runs it. parts_test.c checks images in parts on threads
    b3t_forget();
    start(&a, CRATES);
    start(&b, CRATES);
    const int32_t before = b3t_shared_steps();
    uint64_t ticks[2] = {0, 0};
    uint64_t steps[2] = {0, 0};
    uint64_t images[2] = {0, 0};
    uint64_t step;
    uint64_t image;
    uint64_t changed;
    uint64_t in_all;
    uint64_t counting; // The measuring's own time inside a tick, taken off it
    b3t_measure(&step, &image);
    b3t_measure_blocks(&changed, &in_all, &counting);
    for (int i = 0; i < TICKS; i++) {
        for (int on = 0; on < 2; on++) {
            const uint64_t t = purr_time_now_ns();
            if (on) purr_world_tick_on(&b, jobs);
            else purr_world_tick(&a);
            ticks[on] += purr_time_now_ns() - t;
            purr_world_copy(on ? &kept_too : &kept, on ? &b : &a);
            b3t_measure(&step, &image);
            b3t_measure_blocks(&changed, &in_all, &counting);
            ticks[on] -= counting;
            steps[on] += step;
            images[on] += image;
        }
        if (purr_world_hash(&a) != purr_world_hash(&b)) printf("    tick %d came out different\n", i);
        PURR_REQUIRE(purr_world_hash(&a) == purr_world_hash(&b));
    }
    for (int on = 0; on < 2; on++) {
        printf("    %d crates on %u thread%s: a tick takes %.2f ms: %.2f Box3D's step, %.2f resident restore/commit, %.2f the rest\n", CRATES,
               on ? (unsigned)jobs->threads : 1u, on ? "s" : "", (double)ticks[on] / (TICKS * 1e6), (double)steps[on] / (TICKS * 1e6),
               (double)images[on] / (TICKS * 1e6), (double)(ticks[on] - steps[on] - images[on]) / (TICKS * 1e6));
    }
    printf("    %d steps were shared out; the resident arena is %d bytes\n", (int)(b3t_shared_steps() - before), physics_bytes(&a));
    PURR_CHECK(b3t_shared_steps() - before > TICKS / 2);

    b3t_forget();
    b3t_measure(&step, &image);
    const uint64_t t = purr_time_now_ns();
    purr_world_tick(&a);
    b3t_measure(&step, &image);
    b3t_measure_blocks(&changed, &in_all, &counting);
    const uint64_t ticked = purr_time_now_ns() - t - counting;
    printf("    a tick that restores Box3D's resident state first takes %.2f ms, %.2f more than one that has it\n",
           (double)ticked / 1e6, ((double)ticked - (double)ticks[0] / TICKS) / 1e6);
    purr_world_free(&a);
    purr_world_free(&b);
    purr_world_free(&kept);
    purr_world_free(&kept_too);
}
#endif
