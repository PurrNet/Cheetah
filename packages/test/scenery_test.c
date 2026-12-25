// What never moves costs next to nothing, and leaving it alone changes
// nothing: each physics package's systems keep the runs of rows they found
// nothing to do for, and don't go through them again while nothing has
// written them (the package's kept.inc; purr/rows.h, Rows nothing wrote).
// For each package's game (box3d/test/scenery.purr, box2d/test/scenery.purr):
// rows of static boxes, crates in stacks beside them, and everything code can
// do to a piece of scenery.
//
// What's kept is the process's own memory, outside the match, so the one way
// it can be wrong is by leaving alone a run that had something to do: the
// match then comes out different from one that goes through every run every
// tick. The first test plays one script both ways and compares every tick.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenery.h"
#include "purr/jobs.h"
#include "purr/profile.h"
#include "purr/time.h"
#include "purr_test.h"
#ifdef SCENERY_TEST_JOBS
#include "purr/platform.h"
#endif

// Built with the thread sanitizer (the tsan preset, which runs the label `threads`), the program took three minutes,
// nearly all of it in ticks on one thread, which the sanitizer has nothing to say of. There, a test that runs on one
// thread is left to the other builds, and the costs run only their ticks on the pool
#if defined(__SANITIZE_THREAD__)
#define UNDER_TSAN 1
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define UNDER_TSAN 1
#endif
#endif
#ifndef UNDER_TSAN
#define UNDER_TSAN 0
#endif

#define ONE_THREAD_UNDER_TSAN()                                                                                         \
    do {                                                                                                                \
        if (UNDER_TSAN) {                                                                                               \
            printf("    on one thread: left to the builds without the thread sanitizer\n");                             \
            return;                                                                                                     \
        }                                                                                                               \
    } while (0)

#if SCENERY_3D
void b3t_forget(void);
void b3t_keep(bool on);
int32_t b3t_kept(void);
int32_t b3t_looked(void);
int32_t b3t_followed(void);
int32_t b3t_passed(void);
int32_t b3t_copy_passes(void);
void b3t_compare(bool on);
uint64_t b3t_copied(void);
void b3t_check(bool on, bool whenever);
int32_t b3t_places_left(int32_t of);
int32_t b3t_leaves_left(void);
uint64_t b3t_marked(void);
#define FORGET b3t_forget
#define KEEP b3t_keep
#define KEPT b3t_kept
#define LOOKED b3t_looked
#define FOLLOWED b3t_followed
#define PASSED b3t_passed
#define COPY_PASSES b3t_copy_passes
// The physics world's pages: whether a tick's commit keeps the ones that didn't change, how many the commits have
// copied, and every one of the match's compared with what the world holds after each commit, which stops the test
// at one that differs (box3d/bridge.c)
#define COMPARE b3t_compare
#define COPIED b3t_copied
#define CHECK_PAGES(on) b3t_check(on, on)
// ...and how many blocks of them Box3D marked for the commits to compare
#define MARKED b3t_marked
// What goes through everything a world has, left alone piece by piece (the package's kept.inc, By place and By
// span): the pages of the entity table's slots CheckTopology didn't compare, the runs of the shapes' records
// FilterColliders didn't read, and the runs of bodies Leave read no row of
#define SLOTS_LEFT() b3t_places_left(0)
#define RECORDS_LEFT() b3t_places_left(1)
#define LEAVES_LEFT b3t_leaves_left
#define PACKAGE "Box3D."
#define NAMED(name) box3d_##name
#else
void b2t_forget(void);
void b2t_keep(bool on);
int32_t b2t_kept(void);
int32_t b2t_looked(void);
int32_t b2t_followed(void);
int32_t b2t_passed(void);
int32_t b2t_copy_passes(void);
int32_t b2t_places_left(void);
int32_t b2t_leaves_left(void);
#define FORGET b2t_forget
#define KEEP b2t_keep
#define KEPT b2t_kept
#define LOOKED b2t_looked
#define FOLLOWED b2t_followed
#define PASSED b2t_passed
#define COPY_PASSES b2t_copy_passes
// Box2D's world isn't kept in pages
#define COMPARE(on) ((void)(on))
#define COPIED() ((uint64_t)0)
#define CHECK_PAGES(on) ((void)(on))
#define MARKED() ((uint64_t)0)
// What goes through everything a world has, left alone piece by piece (the package's kept.inc, By place and By
// span): the pages of the entity table's slots CheckTopology didn't compare, and the runs of bodies Leave read
// no row of. Box2D's shapes have no record each that a system reads the flags of
#define SLOTS_LEFT b2t_places_left
#define RECORDS_LEFT() ((int32_t)0)
#define LEAVES_LEFT b2t_leaves_left
#define PACKAGE "Box2D."
#define NAMED(name) box2d_##name
#endif
#define NAMED_TEST_(name) PURR_TEST(name)
#define NAMED_TEST(name) NAMED_TEST_(NAMED(name))

#define DT (1.0f / 60.0f)

static purr_world world;
static purr_world last;     // The tick before, kept as a session keeps one of every tick
static purr_world saved[4]; // A match's earlier ticks, to set it back to

enum { MOST = 700, WAYS = 3 };
static uint64_t went[WAYS][MOST];
static int count[WAYS];
static int playing;
static int did[MOST][2]; // What each tick had done in it, and to which piece, for what's said of one that differs

// A tick in which the host has `edit` done to the piece of scenery `which` (scenery.purr), kept and hashed after
// it as a match's ticks are: the hash is what makes the rows' pages say what they hold
static void step(const int edit, const int which)
{
    world.Plan.edit = edit;
    world.Plan.which = which;
    purr_world_tick(&world);
    purr_world_copy(&last, &world);
    PURR_REQUIRE(count[playing] < MOST);
    did[count[playing]][0] = edit;
    did[count[playing]][1] = which;
    went[playing][count[playing]++] = purr_world_hash(&world);
}

static void quiet(const int ticks)
{
    for (int i = 0; i < ticks; i++) step(0, 0);
}

// A tick in which nothing is done, that finds a change (a Body put back as new the tick before) and has to look
// at what changed alone, where anything is kept: nothing it passed by is kept as having something wrong
static void follows(void)
{
    const int32_t before = FOLLOWED();
    quiet(1);
    PURR_CHECK(FOLLOWED() - before == (playing != 1));
}

// What a tick with a change looks at (the package's changed.inc): the entities whose slots changed, and those a
// look at the bodies found something of. Each of these is a way for what was found, or kept, to be less than what
// going through every body and every shape finds.
static void changes(void)
{
    // The scenery is in chunks of 1,024 rows, and what's kept is kept of a chunk's rows. What has to be found in
    // a run that was all right is done to pieces of the chunks after the first, one thing in each; the last is
    // where a piece that comes in goes.
    //
    // The script before this left two pieces whose body went with another entity that had a copy of it. Each
    // gets one again, its Body put back as new before the step and after it: from here every row with a body is
    // its entity's, until something below says otherwise
    step(30, 86);
    quiet(3);
    step(31, 87);
    quiet(3);
    // A piece's Body put back as new: the body it had is nobody's, and goes
    step(30, 90);
    quiet(3);
    step(31, 91);
    quiet(3);
    // ...after a run with a piece that has a box no shape can be made of, and before one: the tick's change is
    // found after that run was passed by, or before it's come to
    step(5, 92);
    quiet(2);
    step(31, 4200);
    quiet(3);
    step(5, 4201);
    quiet(2);
    step(31, 93);
    quiet(3);
    // Another piece's Body written over a piece's, and then a piece comes in: as many rows have a body as bodies
    // have an owner, and one of the rows isn't its entity's
    step(33, 96);
    quiet(3);
    step(17, 0);
    quiet(3);
    // ...written after the step; in the tick a piece comes in; and after a box that's none
    step(34, 97);
    quiet(2);
    step(17, 0);
    quiet(3);
    step(36, 98);
    quiet(3);
    step(5, 101);
    step(34, 102);
    quiet(3);
    step(17, 0);
    quiet(3);
    // Written between the package's look at the bodies and its Begin, in a tick with a change: the look counted a
    // row that's no longer what it was
    step(17, 0);
    step(37, 1700);
    quiet(3);
    // What a tick with a change puts right, it puts right without writing a row: set back to before it, the rows
    // are the ones that had something wrong, whatever was found of them since. A box that's none: a piece comes
    // in (the entry with no shape left goes), and another (the run is found all right), and the match is set
    // back, and one comes in again
    step(5, 1500);
    quiet(3);
    purr_world_copy(&saved[0], &world);
    step(17, 0);
    quiet(2);
    step(17, 0);
    quiet(3);
    purr_world_copy(&world, &saved[0]);
    quiet(2);
    step(17, 0);
    quiet(3);
    // ...and from the same tick again, with a piece that goes
    purr_world_copy(&world, &saved[0]);
    step(12, 103);
    quiet(3);
    // A twin goes: the body it shared is the piece's no longer, though no row of the piece's says so. Then
    // another piece's Body is put back as new, and as many rows are counted as their entity's as there are owners
    // if the piece's still is; and another's is written in the tick a piece comes in
    step(24, 2500);
    quiet(3);
    step(26, 0);
    quiet(3);
    step(31, 4202);
    quiet(3);
    step(36, 4203);
    quiet(3);
    // ...and a twin goes in the tick a Body is put back as new
    step(24, 3200);
    quiet(3);
    step(35, 1600);
    quiet(3);
    // The body that went, named by the piece beside the one that had it: a row with its shape on another body
    // than it names, which no look can make again (there's no such body). It's kept as a run with something
    // wrong, and passed by in the tick whose change is found in a later run
    step(34, 3201);
    quiet(3);
    step(31, 4204);
    quiet(3);
    // That tick dropped what was wrong and wrote no row, so it left the run another version: found since with
    // nothing wrong, it's passed by as that in the next tick whose change is found late
    step(31, 4206);
    follows();
    quiet(2);
    // The same of a body that's there: the piece names the body of the one before it, in a tick with no change,
    // and the next tick's look makes its shape again on that body. The run's bodies are another version from
    // then, and are found with nothing wrong
    step(34, 2100);
    quiet(3);
    step(31, 4205);
    follows();
    quiet(2);
    // ...and set back to before a twin went, in a match that has since kept what it found of the piece's run
    step(24, 3300);
    quiet(3);
    purr_world_copy(&saved[1], &world);
    step(26, 0);
    quiet(3);
    purr_world_copy(&world, &saved[1]);
    quiet(2);
    step(35, 1601);
    quiet(3);
    step(17, 0);
    quiet(3);
    // ...and set back to the tick a twin went in, from a match set back to before it that has since kept what it
    // found of the piece's shape: the rows are the ones that were kept, and the body they name is gone. Then the
    // piece gets a body again
    step(24, 1800);
    quiet(3);
    purr_world_copy(&saved[2], &world);
    step(26, 0);
    purr_world_copy(&saved[3], &world);
    quiet(3);
    purr_world_copy(&world, &saved[2]);
    quiet(3);
    purr_world_copy(&world, &saved[3]);
    quiet(3);
    step(31, 1800);
    quiet(3);
    // A piece and another entity with its Body say other things of how the one body moves: each tick, each puts
    // down what it says
    step(24, 110);
    quiet(2);
    step(21, 110);
    quiet(4);
    step(22, 110);
    quiet(3);
    // Two pieces go in one tick, and two come: what went with each is looked for in the order the match has them
    step(38, 120);
    quiet(2);
    step(17, 0);
    step(17, 0);
    quiet(3);
    // A piece goes, and one comes in the same tick's wake; and several ticks of each
    step(12, 106);
    step(17, 0);
    step(12, 107);
    step(12, 108);
    step(17, 0);
    quiet(4);
    // A piece's Body is put back as new under another entity with a copy of it (the twin of 110 is still
    // there): the body the twin's row names is the piece's no longer, and goes. The twin's box is on that
    // body, a part of it, and the twin goes with it. Before the step and after it
    step(24, 130);
    quiet(3);
    step(30, 130);
    quiet(3);
    step(17, 0);
    quiet(3);
    step(24, 131);
    quiet(3);
    step(31, 131);
    quiet(3);
    step(12, 109);
    quiet(3);
    // A twin whose box no shape can be made of is no part of the body, and is there after it: nothing wrote its
    // rows, which name a body the physics world no longer has, and the match's record of its box is of that
    // body. Only a look at its run finds that, and the look is made: a run with a row whose body isn't its own
    // entity's is never kept, however often it's found with nothing to do. The piece goes; its Body is put back
    // as new, before the step and after it; and a box is made of the twin's, on no body
    step(39, 132);
    quiet(3);
    step(12, 132);
    quiet(3);
    step(39, 133);
    quiet(3);
    step(30, 133);
    quiet(3);
    step(39, 134);
    quiet(3);
    step(31, 134);
    quiet(4);
    // ...and the twins go, each with a Body that names a body gone before it, but for the first
    step(26, 0);
    quiet(3);
}

// Everything that can happen to a piece of scenery, each followed by ticks in which nothing does, so that its run
// is kept again before the next; and the match set back to a tick from before a change, which has to be made again
static void play(void)
{
    quiet(30);
    // A shape's fields, before the step: another size, the size it had, its material, a sensor and not
    step(1, 7);
    quiet(4);
    step(2, 7);
    quiet(4);
    step(3, 8);
    quiet(3);
    step(4, 9);
    quiet(3);
    step(4, 9);
    quiet(3);
    // A size that's no box: its shape goes. Another that's none: the match's record of it changes, and nothing
    // of the physics world. And a box again
    step(5, 10);
    quiet(3);
    step(6, 10);
    quiet(3);
    step(2, 10);
    quiet(3);
    // Written after the step, so the tick is kept with a box that isn't what its shape is. The next tick's look
    // changes the shape; then its run is kept. Set back to the tick that was kept, the look has to be made again:
    // the rows are what they were then, and so is the record that isn't theirs yet
    step(7, 20);
    purr_world_copy(&saved[0], &world);
    quiet(5);
    purr_world_copy(&world, &saved[0]);
    quiet(5);
    // ...and again, more times than the package keeps physics worlds for a match's states: the one it takes for
    // this state then is one that was at it before, and went on from it
    for (int i = 0; i < 6; i++) {
        purr_world_copy(&world, &saved[0]);
        quiet(3);
    }
    // The same with a change that's the record's alone (no box before, none after)
    step(5, 21);
    quiet(3);
    step(9, 21);
    purr_world_copy(&saved[1], &world);
    quiet(4);
    purr_world_copy(&world, &saved[1]);
    quiet(4);
    purr_world_copy(&world, &saved[1]); // ...and again, from the same tick
    quiet(2);
    step(8, 21);
    quiet(3);
    step(8, 20);
    quiet(3);
    // Its body: moved, another type and back
    step(10, 30);
    quiet(3);
    step(11, 31);
    quiet(2);
    step(11, 31);
    quiet(3);
    // ...and the same written after the step: the tick is kept with a body that isn't what the physics world has
    // yet. Its type, and back the tick after, when the rows hold what they held before either; set back to the
    // tick that was kept so, the body has to be told again; and where it is, there and back
    step(18, 80);
    step(18, 80);
    quiet(3);
    step(18, 81);
    purr_world_copy(&saved[3], &world);
    quiet(4);
    purr_world_copy(&world, &saved[3]);
    quiet(4);
    step(18, 81);
    quiet(3);
    step(19, 82);
    step(20, 82);
    quiet(3);
    // What a body is told of how it moves: before the step and back, and after it, there and back in two ticks
    // and with ticks between
    step(21, 83);
    quiet(3);
    step(22, 83);
    quiet(3);
    step(23, 84);
    step(23, 84);
    quiet(3);
    step(23, 85);
    quiet(3);
    // Another entity with a piece's body: the same body in two rows, of two runs. Then one of them says it's
    // another kind, and back, and goes
    step(24, 86);
    quiet(3);
    step(25, 0);
    quiet(3);
    step(25, 0);
    step(25, 0);
    quiet(2);
    step(24, 87);
    quiet(2);
    step(26, 0);
    quiet(3);
    // ...and the piece itself goes, from under the one with its body
    step(24, 88);
    quiet(3);
    step(12, 88);
    quiet(3);
    step(26, 0);
    quiet(2);
    // Its entity: gone; in another archetype and back, with ticks between and without; without its box, and with
    // another
    step(12, 40);
    quiet(3);
    step(13, 50);
    quiet(3);
    step(14, 50);
    quiet(3);
    step(13, 51);
    step(14, 51);
    quiet(3);
    step(15, 60);
    quiet(3);
    step(16, 60);
    quiet(3);
    // Every piece without its box and with one again, with ticks between and without
    step(28, 0);
    quiet(2);
    step(29, 0);
    quiet(3);
    step(28, 0);
    step(29, 0);
    quiet(3);
    // More scenery, a piece a tick and then none
    step(17, 0);
    quiet(3);
    step(17, 0);
    step(17, 0);
    quiet(3);
    // Set back across one that went and one that came, and then another way from there
    purr_world_copy(&saved[2], &world);
    step(12, 70);
    step(17, 0);
    quiet(3);
    purr_world_copy(&world, &saved[2]);
    quiet(2);
    step(1, 70);
    quiet(4);
    step(7, 71);
    purr_world_copy(&world, &saved[2]);
    step(7, 71);
    quiet(4);
    changes();
}

// A match of `scenery` pieces and `crates` crates, with what has nothing to do left alone or, as before any of it
// was, every run of rows gone through every tick and every page the physics world marked copied into the match
static void begin(const int scenery, const int crates, const bool keep)
{
    FORGET();
    KEEP(keep);
    COMPARE(keep);
    purr_world_init(&world, DT);
    world.Plan.scenery = scenery;
    world.Plan.crates = crates;
}

static void end(void)
{
    // No match here is sharded: none went through its bodies for the ones another shard owns, which is what a
    // world at rest paid for every tick (the package's CopyBodies)
    PURR_CHECK(COPY_PASSES() == 0);
    purr_world_free(&world);
    purr_world_free(&last);
    for (int i = 0; i < 4; i++) purr_world_free(&saved[i]);
    KEEP(true);
    COMPARE(true);
    CHECK_PAGES(false);
}

NAMED_TEST(scenery_left_alone_changes_nothing)
{
    ONE_THREAD_UNDER_TSAN();
    enum { SCENERY = 4500, CRATES = 36 };
    // Left alone; gone through and copied whole; and left alone again, with every page of the match's compared
    // with the physics world's own after every commit: a page kept that had changed stops the test there
    static const char *const ways[WAYS] = {"what has nothing to do left alone", "every run gone through", "every kept page checked"};
    int32_t left[WAYS];
    int32_t followed[WAYS];
    int32_t passed[WAYS];
    int32_t slots[WAYS];
    int32_t records[WAYS];
    int32_t leaves[WAYS];
    for (playing = 0; playing < WAYS; playing++) {
        count[playing] = 0;
        begin(SCENERY, CRATES, playing != 1);
        CHECK_PAGES(playing == 2);
        play();
        left[playing] = KEPT();
        followed[playing] = FOLLOWED();
        passed[playing] = PASSED();
        slots[playing] = SLOTS_LEFT();
        records[playing] = RECORDS_LEFT();
        leaves[playing] = LEAVES_LEFT();
        end();
    }
    printf("    %d ticks, with %d runs left alone where they're kept and %d where they aren't; %d ticks with a change looked at what "
           "changed alone\n",
           count[0], (int)left[0], (int)left[1], (int)followed[0]);
    printf("    ...%d pages of the entity table's slots left uncompared, %d runs of shape records unread, %d runs of bodies Leave "
           "read no row of\n",
           (int)slots[0], (int)records[0], (int)leaves[0]);
    PURR_REQUIRE(count[0] > 150);
    for (int way = 1; way < WAYS; way++) {
        PURR_REQUIRE(count[way] == count[0]);
        int first = -1;
        for (int i = 0; i < count[0] && first < 0; i++) {
            if (went[0][i] != went[way][i]) first = i;
        }
        if (first >= 0) {
            printf("    tick %d (edit %d of piece %d) came out %016llx with %s and %016llx with %s\n", first, did[first][0], did[first][1],
                   (unsigned long long)went[0][first], ways[0], (unsigned long long)went[way][first], ways[way]);
        }
        PURR_CHECK(first < 0);
    }
    // It's a test of something: most ticks left the scenery's runs alone, and none was where nothing is kept
    PURR_CHECK(left[0] > 4 * count[0] && left[1] == 0 && left[2] == left[0]);
    // ...and of the ticks with a change, some looked at the changed entities alone and none did where nothing is kept
    PURR_CHECK(followed[0] >= 12 && followed[1] == 0 && followed[2] == followed[0]);
    // The level being made is runs of bodies that aren't made yet, in a tick that goes through everything
    // whatever is found of them: none of their entities is looked up (four chunks of scenery and more). A
    // Body put back as new among scenery that's kept is looked up, or the ticks above wouldn't have looked at
    // what changed alone
    PURR_CHECK(passed[0] >= SCENERY / 1024 && passed[1] == 0 && passed[2] == passed[0]);
    // ...and of what goes through everything the world has: most pages of the entity table's slots weren't
    // compared again (four full ones and some), most runs of bodies had no row read by Leave in a tick that
    // stepped, and the runs of the shapes' records weren't read again in a tick with a change; none of it where
    // nothing is kept, and the script's hashes above are the same for it
    PURR_CHECK(slots[0] >= 4 * count[0] && slots[1] == 0 && slots[2] == slots[0]);
    PURR_CHECK(leaves[0] >= 2 * count[0] && leaves[1] == 0 && leaves[2] == leaves[0]);
#if SCENERY_3D
    PURR_CHECK(records[0] >= 2 * count[0] && records[1] == 0 && records[2] == records[0]);
#else
    PURR_CHECK(records[0] == 0);
#endif
}

// A level that grows a piece a tick, from one piece to three hundred, and then has pieces go, moved and given a
// setting among it. The script above has a level made in one tick and a few pieces more, so nothing in it grows:
// here every array there is one of for the whole level is new memory several times on the way, the entity
// table's slots and the package's copy of them, the shapes' records, and in Box3D's world the records of the
// bodies that never move, their tree's nodes and proxies and every shape's bounds, each of which a commit marks
// by what was said of it only while it's the array the last commit saw.
static void grows(void)
{
    quiet(8);
    for (int i = 0; i < 300; i++) step(17, 0);
    quiet(2);
    // The pieces More made are numbered from a million. One goes; one is moved; one has a setting written; and two
    // go in one tick, in which a commit has two records of bodies that never move said
    for (int i = 0; i < 28; i++) {
        const int piece = 1000000 + 10 * i;
        step(12, piece);
        step(19, piece + 1);
        step(23, piece + 2);
        step(38, piece + 3);
    }
    quiet(3);
}

// Played with what has nothing to do left alone and every page the physics world commits compared with what the
// world has (Box3D: a write of it that nothing said stops the test there), and with every run gone through, to
// the same hash every tick
NAMED_TEST(scenery_that_grows_changes_nothing)
{
    ONE_THREAD_UNDER_TSAN();
    enum { BOTH = 2 };
    int32_t slots[BOTH];
    for (playing = 0; playing < BOTH; playing++) {
        count[playing] = 0;
        begin(1, 0, playing == 0);
        CHECK_PAGES(playing == 0);
        grows();
        slots[playing] = SLOTS_LEFT();
        end();
    }
    playing = 0;
    PURR_REQUIRE(count[0] > 400 && count[1] == count[0]);
    int first = -1;
    for (int i = 0; i < count[0] && first < 0; i++) {
        if (went[0][i] != went[1][i]) first = i;
    }
    if (first >= 0) {
        printf("    tick %d (edit %d of piece %d) came out %016llx with what has nothing to do left alone and %016llx with every run gone "
               "through\n",
               first, did[first][0], did[first][1], (unsigned long long)went[0][first], (unsigned long long)went[1][first]);
    }
    PURR_CHECK(first < 0);
    // It's a test of something: pages of slots were left uncompared on the way, and none where nothing is kept
    PURR_CHECK(slots[0] > 0 && slots[1] == 0);
}

// What a tick takes, the least of `ticks` of them (the machine is busy with other things most of the time, and
// the least is the tick it wasn't), each kept and hashed after it as a match's are, which isn't timed: the whole
// tick, and the package's systems in it. The game's own look at every piece of scenery to do what the host says
// (scenery.purr), which is the test's cost and none of the package's.
typedef struct cost {
    double tick_ms;
    double package_ms;
    int32_t left;     // Runs left alone
    int32_t looked;   // ...and gone through, by the systems that ask
    int32_t followed; // Ticks with a change that looked at the changed entities alone
    uint64_t copied;  // Pages of the physics world copied into the match
    uint64_t marked;  // ...of the blocks of them the physics world marked for the commits to compare
    int32_t slots;    // Pages of the entity table's slots left uncompared
    int32_t records;  // Runs of the shapes' records left unread
    int32_t leaves;   // Runs of bodies Leave read no row of
    double rolled_ms; // Eight ticks played again after the match was set back (rolled)
    double rolled_package_ms; // ...and the package's systems in them
    int32_t rolled_followed;
} cost;

// `edit` is done in every tick: 17 for a piece of scenery that comes (scenery.purr, More), 12 for one that goes
// (Raze), the piece after the one that went the tick before; 23 for a piece in the middle of the scenery that has
// a setting written, and 19 for one that's moved (LatePlace), which the next tick tells the physics world. In
// Box3D's, 18 for one whose type changes (LatePlace), 40 for one with another material (Shape), and 41 for one
// made to move, asleep, with another mass (Place)
static bool in_the_middle(const int edit)
{
    return edit == 23 || edit == 19 || edit == 18 || edit == 40 || edit == 41;
}

static cost timed(const int ticks, const purr_jobs *threads, const int edit)
{
    enum { SYSTEMS = 256 };
    static double least_of[SYSTEMS];
    static double sum_of[SYSTEMS];
    static purr_profile profile;
    cost c = {.tick_ms = 1e9, .package_ms = 1e9};
    const int32_t left = KEPT();
    const int32_t looked = LOOKED();
    const int32_t followed = FOLLOWED();
    const uint64_t copied = COPIED();
    const uint64_t marked = MARKED();
    const int32_t slots = SLOTS_LEFT();
    const int32_t records = RECORDS_LEFT();
    const int32_t leaves = LEAVES_LEFT();
    purr_jobs jobs = threads ? *threads : (purr_jobs){.threads = 1};
    jobs.profile = &profile;
    for (int i = 0; i < SYSTEMS; i++) least_of[i] = 1e9, sum_of[i] = 0;
    // What a tick does shows in the next (an entity that's spawned is there from then): one before any is timed
    for (int i = edit ? -1 : 0; i < ticks; i++) {
        world.Plan.edit = edit;
        world.Plan.which = edit == 12 ? 2 + i : in_the_middle(edit) ? world.Plan.scenery / 2 : 0;
        purr_profile_clear(&profile);
        const uint64_t began = purr_time_now_ns();
        purr_world_tick_on(&world, &jobs);
        const double took = (double)(purr_time_now_ns() - began) / 1e6;
        purr_world_copy(&last, &world);
        (void)purr_world_hash(&world);
        if (i < 0) continue;
        double package = 0;
        for (uint32_t s = 0; s < profile.systems.count; s++) {
            const purr_profile_time *t = &profile.systems.items[s];
            if (!strncmp(t->name, PACKAGE, sizeof PACKAGE - 1)) package += t->total;
            if (s < SYSTEMS && t->total < least_of[s]) least_of[s] = t->total;
            if (s < SYSTEMS) sum_of[s] += t->total;
        }
        if (took < c.tick_ms) c.tick_ms = took;
        if (package < c.package_ms) c.package_ms = package;
    }
    // Where it goes, for whoever asks: the least each system took of a tick, which the clock gives to a tenth of a
    // microsecond where it counts in those, and what it took a tick over all of them
    if (getenv("SCENERY_SYSTEMS")) {
        printf("        %d crates, %d pieces of scenery%s:\n", (int)world.Plan.crates, (int)world.Plan.scenery,
               edit == 17   ? " and one more a tick"
               : edit == 12 ? " and one fewer a tick"
               : edit == 23 ? " and one with a setting written a tick"
               : edit == 19 ? " and one moved a tick"
               : edit == 18 ? " and one with another type a tick"
               : edit == 40 ? " and one with another material a tick"
               : edit == 41 ? " and one with another mass a tick"
                            : "");
        for (uint32_t s = 0; s < profile.systems.count && s < SYSTEMS; s++) {
            if (least_of[s] >= 0.00005) {
                printf("            %-28s %.4f ms, %.5f a tick over all\n", profile.systems.items[s].name, least_of[s], sum_of[s] / ticks);
            }
        }
    }
    c.left = KEPT() - left;
    c.looked = LOOKED() - looked;
    c.followed = FOLLOWED() - followed;
    c.copied = COPIED() - copied;
    c.marked = MARKED() - marked;
    c.slots = SLOTS_LEFT() - slots;
    c.records = RECORDS_LEFT() - records;
    c.leaves = LEAVES_LEFT() - leaves;
    return c;
}

// A rollback of eight ticks, as a client makes one whose guess the server's word didn't bear out: the match set
// back to the tick eight before, and the eight played again with what was done in each (a piece that comes, or
// the next of the pieces from `from` on that goes). The eight ticks together, the least of `rounds` such; each is
// kept and hashed after it, which isn't timed. `package`: the package's systems in them. `followed`: how many of
// the ticks played again looked at what changed alone.
static double rolled(const int rounds, const int edit, const int from, double *package, int32_t *followed)
{
    enum { BACK = 8 };
    static purr_profile profile;
    double least = 1e9;
    purr_jobs jobs = {.threads = 1, .profile = &profile};
    *followed = 0;
    *package = 1e9;
    for (int r = 0; r < rounds; r++) {
        purr_world_copy(&saved[0], &world);
        for (int again = 0; again < 2; again++) {
            if (again) purr_world_copy(&world, &saved[0]);
            const int32_t before = FOLLOWED();
            double took = 0;
            double systems = 0;
            for (int i = 0; i < BACK; i++) {
                world.Plan.edit = edit;
                world.Plan.which = edit == 12 ? from + r * BACK + i : 0;
                purr_profile_clear(&profile);
                const uint64_t began = purr_time_now_ns();
                purr_world_tick_on(&world, &jobs);
                took += (double)(purr_time_now_ns() - began) / 1e6;
                for (uint32_t s = 0; s < profile.systems.count; s++) {
                    const purr_profile_time *t = &profile.systems.items[s];
                    if (!strncmp(t->name, PACKAGE, sizeof PACKAGE - 1)) systems += t->total;
                }
                purr_world_copy(&last, &world);
                (void)purr_world_hash(&world);
            }
            if (!again) continue;
            if (took < least) least = took;
            if (systems < *package) *package = systems;
            *followed += FOLLOWED() - before;
        }
    }
    return least;
}

// The first three of the costs' worlds (a world of crates, the same with scenery, scenery alone) on the tick's
// threads, for what the machine says of it
static void costs_on_threads(const int *pieces, const int *crates, const int ticks)
{
#ifdef SCENERY_TEST_JOBS
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) return;
    for (int k = 0; k < 3; k++) {
        begin(pieces[k], crates[k], true);
        for (int i = 0; i < 8; i++) step(0, 0);
        count[playing] = 0;
        const cost c = timed(ticks, jobs, 0);
        printf("    on %u threads, %d crates and %d pieces of scenery: a tick takes %.3f ms\n", (unsigned)jobs->threads, crates[k],
               pieces[k], c.tick_ms);
        end();
    }
#else
    (void)pieces;
    (void)crates;
    (void)ticks;
#endif
}

// What scenery costs, in a tick where things move beside it and in one where nothing does. Nothing is checked of
// the times, which are the machine's, but what they come of: that every run of scenery was left alone every tick,
// and that the physics world's pages a tick copies into the match are the ones that changed, not the scenery's.
NAMED_TEST(scenery_costs)
{
    enum { SCENERY = 10000, CRATES = 300, TICKS = 100, FEW = 128, ROUNDS = 3 };
    // Four with a change every tick: a piece of scenery that comes, among 10,000 and among none, and one that
    // goes, among 10,000 and among as few as last the ticks. And two with a piece of the 10,000 written every
    // tick, a setting of its body and where it is: no entity comes or goes, and the physics world is told of one
    // body that never moves. In Box3D's, three more: one whose type changes every tick, one with another material
    // every tick, and one that was made to move, lies asleep, and has another mass every tick
#if SCENERY_3D
    enum { WORLDS = 12, COME_AND_GO = 7 };
    static const int pieces[WORLDS] = {0, SCENERY, SCENERY, SCENERY, 0, SCENERY, FEW, SCENERY, SCENERY, SCENERY, SCENERY, SCENERY};
    static const int crates[WORLDS] = {CRATES, CRATES, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    static const int edits[WORLDS] = {0, 0, 0, 17, 17, 12, 12, 23, 19, 18, 40, 41};
#else
    enum { WORLDS = 9, COME_AND_GO = 7 };
    static const int pieces[WORLDS] = {0, SCENERY, SCENERY, SCENERY, 0, SCENERY, FEW, SCENERY, SCENERY};
    static const int crates[WORLDS] = {CRATES, CRATES, 0, 0, 0, 0, 0, 0, 0};
    static const int edits[WORLDS] = {0, 0, 0, 17, 17, 12, 12, 23, 19};
#endif
    if (UNDER_TSAN) { // The rest runs on one thread (above)
        playing = 0;
        costs_on_threads(pieces, crates, TICKS);
        return;
    }
    cost took[2][WORLDS];
    // For whoever measures the lines with no change many times over (SCENERY_QUICK): those worlds, kept, and
    // nothing checked. With a number, that many pieces lie at rest in the last of them
    const bool quick = getenv("SCENERY_QUICK") != NULL;
    const int worlds = quick ? 3 : WORLDS;
    const int rest = quick && atoi(getenv("SCENERY_QUICK")) > 1 ? atoi(getenv("SCENERY_QUICK")) : SCENERY;
    playing = 0;
    // With every run kept, and with none: a world of crates, the same with scenery, scenery alone, and scenery
    // that a piece comes to, or goes from, every tick
    for (int keep = 1; keep >= (quick ? 1 : 0); keep--) {
        for (int k = 0; k < worlds; k++) {
            begin(k == 2 ? rest : pieces[k], crates[k], keep == 1);
            for (int i = 0; i < 8; i++) step(0, 0); // Made, looked at once, and kept
            count[playing] = 0;
            took[keep][k] = timed(TICKS, NULL, edits[k]);
            // The pieces timed() had go are the TICKS + 1 after the first
            if (edits[k] && k < COME_AND_GO) {
                took[keep][k].rolled_ms = rolled(ROUNDS, edits[k], TICKS + 3, &took[keep][k].rolled_package_ms, &took[keep][k].rolled_followed);
            }
            end();
        }
    }
    for (int keep = 1; keep >= (quick ? 1 : 0); keep--) {
        const cost *c = took[keep];
        printf("    %s\n", keep ? "what has nothing to do is left alone:"
                                : "every run gone through and every marked page copied, as before:");
        printf("        %d crates moving:              a tick takes %.3f ms, %.3f of it the package's systems\n", CRATES, c[0].tick_ms,
               c[0].package_ms);
        printf("        ...with %d pieces of scenery: %.3f ms, %.3f the package's: %.1f ns a piece; %.1f pages copied a tick, from %.1f; "
               "%d runs gone through, %d with the crates alone\n",
               SCENERY, c[1].tick_ms, c[1].package_ms, (c[1].package_ms - c[0].package_ms) * 1e6 / SCENERY,
               (double)c[1].copied / TICKS, (double)c[0].copied / TICKS, (int)c[1].looked, (int)c[0].looked);
        printf("        %d pieces of scenery at rest:  %.3f ms, %.3f the package's: %.1f ns a piece; %d runs left alone in %d ticks\n",
               rest, c[2].tick_ms, c[2].package_ms, c[2].package_ms * 1e6 / rest, (int)c[2].left, TICKS);
        if (quick) return;
        printf("        ...and a piece that comes every tick: %.3f ms, %.3f the package's: %.1f ns a piece; %d runs left alone and %d "
               "gone through\n",
               c[3].tick_ms, c[3].package_ms, c[3].package_ms * 1e6 / SCENERY, (int)c[3].left, (int)c[3].looked);
        printf("        ...where one that comes among none takes %.3f ms, %.3f the package's: %.3f ms more for the %d\n", c[4].tick_ms,
               c[4].package_ms, c[3].package_ms - c[4].package_ms, SCENERY);
        printf("        ...and a piece that goes every tick:  %.3f ms, %.3f the package's: %.1f ns a piece; %d runs left alone and %d "
               "gone through\n",
               c[5].tick_ms, c[5].package_ms, c[5].package_ms * 1e6 / SCENERY, (int)c[5].left, (int)c[5].looked);
        printf("        ...where one that goes among %d takes %.3f ms, %.3f the package's: %.3f ms more for the %d\n", FEW, c[6].tick_ms,
               c[6].package_ms, c[5].package_ms - c[6].package_ms, SCENERY);
        printf("        of %d ticks with a change, %d, %d, %d and %d looked at what changed alone\n", TICKS, (int)c[3].followed,
               (int)c[4].followed, (int)c[5].followed, (int)c[6].followed);
        printf("        set back eight ticks, the eight ticks played again: %.3f ms with a piece that comes in each (%.3f among none), "
               "%.3f with one that goes (%.3f among %d); %d, %d, %d and %d of %d looked at what changed alone\n",
               c[3].rolled_ms, c[4].rolled_ms, c[5].rolled_ms, c[6].rolled_ms, FEW, (int)c[3].rolled_followed, (int)c[4].rolled_followed,
               (int)c[5].rolled_followed, (int)c[6].rolled_followed, 8 * ROUNDS);
        printf("        ...of which the package's systems: %.3f ms (%.3f among none), %.3f (%.3f among %d)\n", c[3].rolled_package_ms,
               c[4].rolled_package_ms, c[5].rolled_package_ms, c[6].rolled_package_ms, FEW);
        printf("        left alone a tick, of what goes through everything: beside the crates, %.1f runs of bodies by Leave and %.1f blocks "
               "of the physics world marked (%.1f with the crates alone); a piece that comes, %.1f pages of slots, %.1f runs of shape "
               "records, %.1f runs of bodies and %.1f blocks marked (%.1f among none); one that goes, %.1f, %.1f, %.1f and %.1f (%.1f "
               "among %d)\n",
               (double)c[1].leaves / TICKS, (double)c[1].marked / TICKS, (double)c[0].marked / TICKS, (double)c[3].slots / TICKS,
               (double)c[3].records / TICKS, (double)c[3].leaves / TICKS, (double)c[3].marked / TICKS, (double)c[4].marked / TICKS,
               (double)c[5].slots / TICKS, (double)c[5].records / TICKS, (double)c[5].leaves / TICKS, (double)c[5].marked / TICKS,
               (double)c[6].marked / TICKS, FEW);
        printf("        ...and a piece with a setting written every tick: %.3f ms, %.3f the package's, %.1f blocks marked a tick and %.1f "
               "copied; one moved every tick: %.3f ms, %.3f the package's, %.1f marked and %.1f copied\n",
               c[7].tick_ms, c[7].package_ms, (double)c[7].marked / TICKS, (double)c[7].copied / TICKS, c[8].tick_ms, c[8].package_ms,
               (double)c[8].marked / TICKS, (double)c[8].copied / TICKS);
#if SCENERY_3D
        printf("        ...and a piece with another type every tick: %.3f ms, %.3f the package's, %.1f blocks marked a tick and %.1f "
               "copied; another material: %.3f ms, %.3f, %.1f and %.1f; one asleep with another mass: %.3f ms, %.3f, %.1f and %.1f\n",
               c[9].tick_ms, c[9].package_ms, (double)c[9].marked / TICKS, (double)c[9].copied / TICKS, c[10].tick_ms, c[10].package_ms,
               (double)c[10].marked / TICKS, (double)c[10].copied / TICKS, c[11].tick_ms, c[11].package_ms, (double)c[11].marked / TICKS,
               (double)c[11].copied / TICKS);
#endif
    }
    // 10,000 pieces are ten chunks' worth of rows at the least (a chunk has 1,024 at the most), and four systems
    // look at each run of bodies or boxes every tick: the bodies that aren't made yet, what code wrote into a
    // body, the boxes, the settings to take back
    PURR_CHECK(took[1][2].left >= TICKS * 4 * (SCENERY / 1024));
    PURR_CHECK(took[1][1].left >= TICKS * 4 * (SCENERY / 1024)); // With crates moving beside them too
    PURR_CHECK(took[0][2].left == 0 && took[0][1].left == 0);
    // ...and what's gone through beside the crates is the crates' own runs, as many as with no scenery there: a run
    // that changes every tick leaves a number nothing asks for again each time, and those go before the scenery's,
    // which are asked for every tick (the package's kept.inc)
    PURR_CHECK(took[1][1].looked == took[1][0].looked);
    // A tick in which a piece came or went looks at what changed: every one of them took the short way, and none
    // where nothing is kept. (Each change is made in the tick before the one that finds it. A piece that comes to
    // a world with one shape in it is more to look up than there is to go through: that tick goes through it.)
    for (int k = 3; k < COME_AND_GO; k++) {
        PURR_CHECK(took[1][k].followed >= (k == 4 ? TICKS - 1 : TICKS) && took[1][k].followed <= TICKS && took[0][k].followed == 0);
        // ...and so did every tick played again after the match was set back: what a tick finds of the tick
        // before it, it finds in a match that was at that tick before
        PURR_CHECK(took[1][k].rolled_followed == 8 * ROUNDS && took[0][k].rolled_followed == 0);
    }
    // ...and the systems that ask went through the runs the change was in (the chunk a piece came to or went
    // from; in Box2D, the tick after a body went, every run for what code wrote into a body) and left the others
    // alone, where a tick that looks at everything goes through forty and more (the 4,400 above)
    // A piece that comes writes one chunk, which eight looks go through, and leaves eight numbers nothing asks for
    // again: by the last of these ticks there are more of those than what's kept has room for, and none of the
    // scenery's was put out for one
    PURR_CHECK(took[1][3].looked <= 8 * TICKS && took[1][5].looked <= 20 * TICKS);
    PURR_CHECK(took[1][3].left >= TICKS * 3 * (SCENERY / 1024) && took[1][5].left >= TICKS * 2 * (SCENERY / 1024));
    // What goes through everything a world has leaves the scenery's alone too (the package's kept.inc, By place
    // and By span), and none of it where nothing is kept. Leave reads no row of a run the step said nothing of:
    // every chunk of scenery but the one the crates are in, and but the one a piece came to or went from
    PURR_CHECK(took[1][1].leaves >= TICKS * (SCENERY / 1024 - 1));
    PURR_CHECK(took[1][3].leaves >= TICKS * (SCENERY / 1024 - 2) && took[1][5].leaves >= TICKS * (SCENERY / 1024 - 2));
    // ...CheckTopology compares the pages of the entity table's slots that were written, or whose copy was: the
    // one a piece came to or went from, and in the tick after the ones that share a chunk of the copy with it
    PURR_CHECK(took[1][3].slots >= TICKS * (SCENERY / 1024 - 2) && took[1][5].slots >= TICKS * (SCENERY / 1024 - 2));
    for (int k = 0; k < WORLDS; k++) PURR_CHECK(took[0][k].leaves == 0 && took[0][k].slots == 0 && took[0][k].records == 0);
#if SCENERY_3D
    // ...and FilterColliders reads the flags of the runs of records that were written (341 records a run): the
    // one the new piece's record went to, or the one that lost one
    PURR_CHECK(took[1][3].records >= TICKS * (SCENERY / 341 - 3) && took[1][5].records >= TICKS * (SCENERY / 341 - 3));
#endif
    // The scenery's pages of the physics world stay the match's while crates move beside it: a tick copies what
    // a tick of the crates alone copies and a few more (the crates' bodies are among more), where it copied the
    // scenery's every tick
    if (took[0][1].copied) {
        PURR_CHECK(took[1][1].copied <= 2 * took[1][0].copied + 8 * TICKS);
        // ...and Box3D marks few more of them for a commit to compare than the commit finds changed: not the
        // records of the bodies that never move, nor the tree they're in, nor every shape's bounds, which were
        // marked every tick that stepped and compared, three hundred blocks and more for 10,000 such bodies
        PURR_CHECK(took[1][1].marked <= took[1][1].copied + 32 * TICKS);
        PURR_CHECK(took[0][1].marked == took[0][1].copied); // Where nothing is compared, what's marked is copied
        // Nor in a tick in which one of those bodies comes or goes: its record, its proxy, its bounds and the
        // nodes of the tree from its leaf up are marked, a few blocks more than the same among none or few. (All
        // their records are two hundred blocks and more, their tree near sixty and their bounds fifteen: any of
        // the three marked whole is past these.)
        PURR_CHECK(took[1][3].marked >= TICKS && took[1][3].marked <= took[1][4].marked + 8 * TICKS);
        PURR_CHECK(took[1][5].marked >= TICKS && took[1][5].marked <= took[1][6].marked + 12 * TICKS);
        // ...nor in one in which one of them has a setting written, which is in its record alone, or is moved,
        // which is its record, its bounds and its place in the tree
        PURR_CHECK(took[1][7].marked >= TICKS && took[1][7].marked <= took[1][4].marked + 4 * TICKS);
        PURR_CHECK(took[1][8].marked >= TICKS && took[1][8].marked <= took[1][4].marked + 12 * TICKS);
#if SCENERY_3D
        // ...nor where its type changes, which moves it between the static set and the awake one and its proxy
        // between trees, where it has another material, or where it has another mass, all of which Box3D follows:
        // each marked the whole world, some 350 blocks a tick
        PURR_CHECK(took[1][9].marked >= TICKS && took[1][9].marked <= took[1][4].marked + 16 * TICKS);
        PURR_CHECK(took[1][10].marked >= TICKS && took[1][10].marked <= took[1][4].marked + 4 * TICKS);
        PURR_CHECK(took[1][11].marked >= TICKS && took[1][11].marked <= took[1][4].marked + 8 * TICKS);
#endif
    }
    costs_on_threads(pieces, crates, TICKS);
}

// ---------------------------------------------------------------------------
// The match as a delta (purr/delta.h): what a machine with an earlier world is sent of a
// later one. A tick in which nothing moved is next to nothing of the tick before, and a tick in which the crates
// moved is what moved, however much scenery lies beside them: of the match's own pages, and of the physics world,
// which Box3D keeps as resident state that goes by its library's bytes (purr/resident.h, The field in a delta) and
// Box2D as an image in the match's heap. The sizes are printed as what they are; what's held of them is that a
// world at rest sends none of its physics world, that a world with crates moving sends a small part of it, and
// that every delta, unpacked on its base, is the world it was made of and goes on as that world does.

#if SCENERY_3D
#include "purr/resident.h"
#define PHYSICS Box3D_Physics
#else
#define PHYSICS Box2D_Physics
#endif

typedef struct sent {
    uint32_t whole;   // The world packed
    uint32_t nothing; // ...and as a delta of nothing, which is what a machine with no world is sent
    uint32_t near;    // As a delta of a base both machines have
    uint32_t list;    // The hashes a machine with a world of its own is asked with
    uint32_t lacks;   // ...what it answers
    uint32_t needed;  // ...and what it's sent then
} sent;

static purr_world made;

// The world as a delta of `base`, both ways, each unpacked on `base`: the world's hash, and the hashes of the
// ticks after it
static void as_delta(const purr_world *base, sent *out)
{
    enum { ON = 4, LACKS = 1 << 16 };
    sent s = {0};
    *out = s;
    const uint64_t hash = purr_world_hash(&world);
    s.whole = purr_world_pack(&world, NULL, 0);
    free(purr_world_pack_delta(&world, NULL, NULL, 0, &s.nothing));
    uint64_t on[ON];
    purr_world_copy(&saved[3], &world);
    for (int i = 0; i < ON; i++) {
        purr_world_tick(&saved[3]);
        on[i] = purr_world_hash(&saved[3]);
    }
    purr_world_free(&saved[3]);
    for (int way = 0; way < 2; way++) {
        uint32_t size = 0;
        uint8_t *delta;
        if (way == 0) {
            delta = purr_world_pack_delta(&world, base, NULL, 0, &size);
        } else {
            uint8_t *list = purr_world_hash_pages(&world, &s.list);
            uint8_t *lacks = malloc(LACKS);
            PURR_REQUIRE(list && lacks);
            s.lacks = purr_world_need_pages(base, list, s.list, lacks, LACKS);
            delta = purr_world_pack_delta(&world, NULL, lacks, s.lacks, &size);
            free(list);
            free(lacks);
        }
        PURR_REQUIRE(delta != NULL);
        PURR_REQUIRE(purr_world_unpack_delta(&made, base, delta, size));
        free(delta);
        PURR_CHECK(purr_world_hash(&made) == hash);
        for (int i = 0; i < ON; i++) {
            purr_world_tick(&made);
            PURR_CHECK(purr_world_hash(&made) == on[i]);
        }
        purr_world_free(&made);
        if (way == 0) s.near = size;
        else s.needed = size;
    }
    *out = s;
}

// A size, and the datagrams it goes in on a network that carries 1,200 bytes and on one that carries 800: a
// session cuts a world into parts 200 bytes under what the connection carries. No session is
// open here; the numbers are what its chunks_of comes to
static void say(const char *what, const uint32_t size)
{
    printf("        %-58s %9u bytes, %5u datagrams at 1,200 and %5u at 800\n", what, size, (size + 999u) / 1000u, (size + 599u) / 600u);
}

static void said(const char *when, const sent *s)
{
    printf("    %s:\n", when);
    say("the world packed", s->whole);
    say("as a delta of nothing", s->nothing);
    say("as a delta of a base both machines have", s->near);
    say("to a machine that says what it lacks", s->needed);
    say("...asked with a list of", s->list);
    say("...and answered with", s->lacks);
}

// For whoever asks what a delta takes to make and to read (SCENERY_DELTA_TIMES, which is how many runs when it's
// more than one), the least of the runs each, on one thread: the whole, as a machine with no world is sent it; what
// a machine lacks, as a session sends it (the world sized and its hashes listed, the list answered by the machine
// with `base`, the delta made of the answer and read on `base`); and a delta of a base both have. The other
// machine's base is `base` unpacked from its bytes, with pages of its own as a machine that was sent it has, so
// nothing is the same state by being the same memory. Before each, a world with no physics world is packed, which
// lets go of the bytes kept of the others' (purr_resident_pack): a session's machine comes to each with none kept
// but its own.
static void delta_times(const char *what, const purr_world *base)
{
    enum { LACKS = 1 << 16, STEPS = 8 };
    const char *asked = getenv("SCENERY_DELTA_TIMES");
    if (!asked) return;
    const int runs = atoi(asked) > 1 ? atoi(asked) : 9;
    static purr_world none;
    static purr_world theirs;
    double least[STEPS];
    for (int i = 0; i < STEPS; i++) least[i] = 1e9;
    uint8_t *lacks = malloc(LACKS);
    const uint32_t packed = purr_world_pack(base, NULL, 0);
    uint8_t *bytes = malloc(packed);
    purr_world_init(&none, DT);
    bool ok = lacks != NULL && bytes != NULL && purr_world_pack(base, bytes, packed) == packed && purr_world_unpack(&theirs, bytes, packed);
    free(bytes);
    const purr_world *mine = base; // The sender's own copy of a base both have
    base = &theirs;
    for (int run = 0; run < runs && ok; run++) {
        uint32_t size = 0;
        uint32_t list_size = 0;
        uint32_t let_go = 0;
        double took[STEPS];
        free(purr_world_pack_delta(&none, NULL, NULL, 0, &let_go));
        uint64_t t = purr_time_now_ns();
        uint8_t *delta = purr_world_pack_delta(&world, NULL, NULL, 0, &size);
        took[0] = (double)(purr_time_now_ns() - t) / 1e6;
        t = purr_time_now_ns();
        ok = ok && purr_world_unpack_delta(&made, NULL, delta, size);
        took[1] = (double)(purr_time_now_ns() - t) / 1e6;
        free(delta);
        purr_world_free(&made);

        free(purr_world_pack_delta(&none, NULL, NULL, 0, &let_go));
        t = purr_time_now_ns();
        (void)purr_world_pack(&world, NULL, 0);
        uint8_t *list = purr_world_hash_pages(&world, &list_size);
        took[2] = (double)(purr_time_now_ns() - t) / 1e6;
        t = purr_time_now_ns();
        const uint32_t lacks_size = purr_world_need_pages(base, list, list_size, lacks, LACKS);
        took[3] = (double)(purr_time_now_ns() - t) / 1e6;
        t = purr_time_now_ns();
        delta = purr_world_pack_delta(&world, NULL, lacks, lacks_size, &size);
        took[4] = (double)(purr_time_now_ns() - t) / 1e6;
        t = purr_time_now_ns();
        ok = ok && purr_world_unpack_delta(&made, base, delta, size);
        took[5] = (double)(purr_time_now_ns() - t) / 1e6;
        free(delta);
        free(list);
        purr_world_free(&made);

        free(purr_world_pack_delta(&none, NULL, NULL, 0, &let_go));
        t = purr_time_now_ns();
        delta = purr_world_pack_delta(&world, mine, NULL, 0, &size);
        took[6] = (double)(purr_time_now_ns() - t) / 1e6;
        t = purr_time_now_ns();
        ok = ok && purr_world_unpack_delta(&made, base, delta, size);
        took[7] = (double)(purr_time_now_ns() - t) / 1e6;
        free(delta);
        purr_world_free(&made);
        for (int i = 0; i < STEPS; i++) {
            if (took[i] < least[i]) least[i] = took[i];
        }
    }
    printf("    %s, ms: whole made %.3f, read %.3f | lacks: sized and listed %.3f, answered %.3f, made %.3f, read %.3f | of a base both "
           "have: made %.3f, read %.3f%s\n",
           what, least[0], least[1], least[2], least[3], least[4], least[5], least[6], least[7], ok ? "" : " (ONE WAS NOT READ)");
    purr_world_free(&none);
    purr_world_free(&theirs);
    free(lacks);
}

#if !SCENERY_3D
// For whoever asks why a delta of Box2D's match is as long as it is (SCENERY_IMAGE): the image of its world, which
// is a list in the match's heap, against a base's. Section by section: where each starts in the two, how many of
// its bytes are apart read at the same place in the list, which is how a delta of the heap's pages compares them,
// and how many read from each one's own start
enum { IMAGE_SECTIONS = 17, IMAGE_HEAD = 16 };

static uint8_t *image_of(const purr_world *w)
{
    const int32_t size = w->Box2D_Physics.size;
    uint8_t *bytes = malloc((size_t)size + 1u);
    for (int32_t at = 0; at < size;) {
        const int32_t left = (int32_t)PURR_LIST_CHUNK - at % (int32_t)PURR_LIST_CHUNK;
        const int32_t run = left < size - at ? left : size - at;
        memcpy(bytes + at, purr_list_read(&w->heap, w->Box2D_Physics.image, at, 1), (size_t)run);
        at += run;
    }
    return bytes;
}

static void image_apart(const char *what, const purr_world *base)
{
    if (!getenv("SCENERY_IMAGE")) return;
    const int32_t size = world.Box2D_Physics.size;
    const int32_t base_size = base->Box2D_Physics.size;
    printf("    the image %s: %d bytes, the base's %d\n", what, (int)size, (int)base_size);
    if (size < IMAGE_HEAD + 4 * IMAGE_SECTIONS || base_size < IMAGE_HEAD + 4 * IMAGE_SECTIONS) return;
    uint8_t *now = image_of(&world);
    uint8_t *was = image_of(base);
    int32_t starts[IMAGE_SECTIONS + 1];
    int32_t before[IMAGE_SECTIONS + 1];
    memcpy(starts, now + IMAGE_HEAD, 4 * IMAGE_SECTIONS);
    memcpy(before, was + IMAGE_HEAD, 4 * IMAGE_SECTIONS);
    starts[IMAGE_SECTIONS] = size;
    before[IMAGE_SECTIONS] = base_size;
    int64_t in_place = 0;
    int64_t from_start = 0;
    int32_t pages = 0;
    for (int32_t at = 0; at < size; at += 16384) {
        const int32_t n = size - at < 16384 ? size - at : 16384;
        pages += at + n > base_size || memcmp(now + at, was + at, (size_t)n) != 0;
    }
    for (int s = 0; s < IMAGE_SECTIONS; s++) {
        const int32_t length = starts[s + 1] - starts[s];
        const int32_t had = before[s + 1] - before[s];
        int32_t same_place = 0;
        int32_t own_start = 0;
        for (int32_t i = 0; i < length; i++) {
            same_place += starts[s] + i >= base_size || now[starts[s] + i] != was[starts[s] + i];
            own_start += i >= had || now[starts[s] + i] != was[before[s] + i];
        }
        in_place += same_place;
        from_start += own_start;
        if (same_place || own_start || starts[s] != before[s]) {
            printf("        section %2d at %8d (%8d bytes), the base's at %8d (%8d): %8d bytes apart in place, %8d from its own start\n", s,
                   (int)starts[s], (int)length, (int)before[s], (int)had, (int)same_place, (int)own_start);
        }
    }
    printf("        %lld bytes apart in place, in %d of %d pages of 16 KiB; %lld from each section's own start\n", (long long)in_place,
           (int)pages, (int)((size + 16383) / 16384), (long long)from_start);
    free(now);
    free(was);
}
#else
#define image_apart(what, base) ((void)(base))
#endif

static void on(const int ticks)
{
    for (int i = 0; i < ticks; i++) {
        purr_world_tick(&world);
        (void)purr_world_hash(&world);
    }
}

NAMED_TEST(scenery_as_a_delta)
{
    ONE_THREAD_UNDER_TSAN();
    enum { SCENERY = 4100, CRATES = 300, MOVING = 30, BACK = 20, SETTLE = 4000, QUIET = 10 };
    static purr_world start;
    begin(SCENERY, CRATES, true);
    purr_world_copy(&start, &world); // Before its first tick: no body, and no physics world
    on(MOVING - BACK);
    purr_world_copy(&saved[1], &world);
    on(BACK - 1);
    purr_world_copy(&saved[0], &world);
    on(1);
    PURR_REQUIRE(world.PHYSICS.moved);
    // The crates are moving, all of them: from the tick before, from twenty ticks before, and from nothing made
    sent moving, moving_older, moving_start, rest, rest_older;
    as_delta(&saved[0], &moving);
    as_delta(&saved[1], &moving_older);
    as_delta(&start, &moving_start);
    image_apart("with the crates moving, against the tick before's", &saved[0]);
    image_apart("with the crates moving, against the image of twenty ticks before", &saved[1]);
    delta_times("moving, of the tick before", &saved[0]);
    delta_times("moving, of twenty ticks before", &saved[1]);
    delta_times("moving, of the match before its first tick", &start);
#if SCENERY_3D && !defined(SCENERY_BEFORE) // (SCENERY_BEFORE: this file built in a tree from before the field went by what a base lacks, to time it)
    // What of the physics world's bytes a tick left different, by how they're cut: the pieces, those that differ
    // from the piece in the same place of the tick before, and their bytes
    static const uint32_t cut[] = {16384, 4096, 2048, 1024, 512};
    for (size_t i = 0; i < sizeof cut / sizeof cut[0]; i++) {
        uint32_t pieces, differ;
        uint64_t bytes;
        purr_resident_pieces(&world.Box3D_Physics.state, &saved[0].Box3D_Physics.state, cut[i], &pieces, &differ, &bytes);
        printf("    the physics world in pieces of %5u: %5u pieces, %4u of them another than the tick before's, %7llu bytes in those\n",
               (unsigned)cut[i], (unsigned)pieces, (unsigned)differ, (unsigned long long)bytes);
    }
#endif
    purr_world_copy(&saved[2], &world); // While they moved: a base older than everything the world at rest was left by
    int quiet = 0;
    int ticks = MOVING;
    for (; ticks < SETTLE && quiet < QUIET; ticks++) {
        on(1);
        quiet = world.PHYSICS.moved ? 0 : quiet + 1;
    }
    PURR_REQUIRE(quiet == QUIET);
    purr_world_copy(&saved[0], &world);
    on(1);
    PURR_REQUIRE(!world.PHYSICS.moved);
    as_delta(&saved[0], &rest);
    as_delta(&saved[2], &rest_older);
    image_apart("at rest, against the image of a tick in which the crates moved", &saved[2]);
    delta_times("at rest, of the tick before", &saved[0]);
    delta_times("at rest, of a tick in which the crates moved", &saved[2]);
    PURR_REQUIRE(moving.near && moving_older.near && moving_start.near && rest.near && rest_older.near); // Each was made
    printf("    %d pieces of scenery and %d crates; at rest after %d ticks\n", SCENERY, CRATES, ticks);
    said("with the crates moving, of the tick before", &moving);
    said("...of twenty ticks before", &moving_older);
    said("...of the match before its first tick", &moving_start);
    said("at rest, of the tick before", &rest);
    said("...of a tick in which the crates moved", &rest_older);
    // At rest a tick leaves the time and the tick's own counts, and nothing of a body or of the physics world
    PURR_CHECK(rest.near < 256u && rest.needed < 256u);
    // Moving, it's what moved: a small part of the world, from the tick before, and less than the whole from
    // twenty ticks before
    PURR_CHECK(moving.near * 8u < moving.nothing && moving.needed * 3u < moving.nothing);
#if SCENERY_3D
    // ...whose bytes Box3D's go by section, wherever each has come to lie
    PURR_CHECK(moving_older.near * 8u < moving_older.nothing && moving_older.needed * 8u < moving_older.nothing);
    PURR_CHECK(rest_older.near * 8u < rest_older.nothing && rest_older.needed * 8u < rest_older.nothing);
#else
    // Box2D's image is a list in the match's heap, which a delta compares page by page in place: twenty ticks in
    // which a section of the image outgrew its room moved every section after it, and most of the image goes.
    // Held to nothing here but being read
#endif
    // From a match with no physics world there's nothing to make it of: about the whole
    PURR_CHECK(moving_start.near > moving.nothing / 2u);
    purr_world_free(&start);
    end();
}
