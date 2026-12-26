// A body's capsule, polygon, segment and chain are looked at where their rows were written, and leaving the
// others alone changes nothing (packages/box2d/others.inc). shapes.purr is the level: static bodies with one
// of the four each, one in ten with a CollisionFilter, parts hung on some, and everything code can do to one.
//
// What's kept is the process's own memory, outside the match, so the one way it can be wrong is by leaving
// alone a shape that had something to do: the match then comes out different from one in which every shape is
// looked at every tick, which is the package as it was (b2t_keep). The first test plays one script both ways,
// in a world with parts and in one without, and compares every tick. The second holds the script's ticks to
// the numbers they came to before any shape was left alone (the package at 4823b94, built with this file and
// SHAPES_BEFORE): a look that's owed is made as it was, in the order it was, and what it leaves in the match's
// heap lies where it lay.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "shapes.h"
#include "purr/jobs.h"
#include "purr/net.h"
#include "purr/profile.h"
#include "purr/time.h"
#include "purr_test.h"

void b2t_forget(void);
void b2t_keep(bool on);
int32_t b2t_kept(void);
int32_t b2t_looked(void);
int32_t b2t_followed(void);
#ifdef SHAPES_BEFORE
// The package before others.inc: nothing to count
static int32_t b2t_owed(void) { return 0; }
static int32_t b2t_asked(void) { return 0; }
#else
int32_t b2t_owed(void);  // Rows found owed a look, with runs kept (others.inc)
int32_t b2t_asked(void); // ...of this many asked about
#endif

#define DT (1.0f / 60.0f)

// The pieces by kind: every fourth is a capsule, the one after it a polygon, then a segment, then a chain; and
// the tenth of each kind has a CollisionFilter (shapes.purr, Build)
#define CAPSULE(n) (4 * (n))
#define POLYGON(n) (4 * (n) + 1)
#define SEGMENT(n) (4 * (n) + 2)
#define CHAIN(n) (4 * (n) + 3)
#define LONGEST 900000

static purr_world world;
static purr_world last;     // The tick before, kept as a session keeps one of every tick
static purr_world saved[4]; // A match's earlier ticks, to set it back to

enum { MOST = 900, WAYS = 2, WORLDS = 2 };
static uint64_t went[WORLDS][WAYS][MOST];
static int count[WORLDS][WAYS];
static int level, playing;
static int did[MOST][2]; // What each tick had done in it, and to which piece, for what's said of one that differs

// A tick in which the host has `edit` done to the piece `which` (shapes.purr), kept and hashed after it as a
// match's ticks are: the hash is what makes the rows' pages, and their lists', say what they hold
static void step(const int edit, const int which)
{
    world.Plan.edit = edit;
    world.Plan.which = which;
    purr_world_tick(&world);
    purr_world_copy(&last, &world);
    PURR_REQUIRE(count[level][playing] < MOST);
    did[count[level][playing]][0] = edit;
    did[count[level][playing]][1] = which;
    went[level][playing][count[level][playing]++] = purr_world_hash(&world);
}

static void quiet(const int ticks)
{
    for (int i = 0; i < ticks; i++) step(0, 0);
}

// The same thing done to a piece of each kind, each followed by ticks in which nothing is
static void each(const int edit, const int n, const int ticks)
{
    step(edit, CAPSULE(n));
    quiet(ticks);
    step(edit, POLYGON(n));
    quiet(ticks);
    step(edit, SEGMENT(n));
    quiet(ticks);
    step(edit, CHAIN(n));
    quiet(ticks);
}

// Everything that can happen to a piece, each followed by ticks in which nothing does, so that its run is kept
// again before the next; and the match set back to a tick from before a change, which has to be made again
static void play(void)
{
    quiet(12);
    // A shape's fields, before the step: another shape and the one it was (for a polygon and a chain, a point
    // set where it is, which leaves the row holding what it held), its material, a sensor and not (a chain: a
    // loop and not), in the first chunk of its rows, in the second, and with a filter
    each(1, 20, 3);
    each(2, 20, 3);
    each(3, 21, 2);
    each(4, 22, 2);
    each(4, 22, 2);
    each(1, 1200, 3);
    each(1, 29, 3);
    // No shape: it goes. Another way of being none: nothing changes. And a shape again
    each(5, 23, 3);
    each(6, 23, 2);
    step(2, CAPSULE(23));
    quiet(3);
    step(7, POLYGON(23));
    quiet(3);
    step(7, SEGMENT(23));
    quiet(3);
    step(7, CHAIN(23));
    quiet(3);
    // Other points in another place, one point more, a polygon that's rounder
    step(7, POLYGON(24));
    quiet(3);
    step(7, CHAIN(24));
    quiet(3);
    step(8, POLYGON(25));
    quiet(3);
    step(8, CHAIN(25));
    quiet(3);
    step(9, POLYGON(26));
    quiet(3);
    // A point far along the chain whose points are in more places than one
    step(10, LONGEST);
    quiet(3);
    // Its filter
    each(11, 29, 3);
    each(12, 39, 3);
    // Written after the step, so the tick is kept with a shape that isn't what Box2D has. The next tick's look
    // changes the shape; then its run is kept. Set back to the tick that was kept, the look has to be made
    // again: the rows are what they were then, and so is the record that isn't theirs yet
    step(13, CAPSULE(30));
    purr_world_copy(&saved[0], &world);
    quiet(4);
    purr_world_copy(&world, &saved[0]);
    quiet(4);
    step(13, POLYGON(30));
    purr_world_copy(&saved[0], &world);
    quiet(4);
    purr_world_copy(&world, &saved[0]);
    quiet(4);
    step(13, SEGMENT(30));
    quiet(3);
    step(13, CHAIN(30));
    purr_world_copy(&saved[0], &world);
    quiet(4);
    for (int i = 0; i < 3; i++) {
        purr_world_copy(&world, &saved[0]);
        quiet(3);
    }
    // ...and with a change that takes the shape away, and one that brings it back
    each(14, 31, 3);
    each(15, 31, 3);
    step(13, CAPSULE(31));
    quiet(3);
    // Its body: moved, another type and back
    each(20, 40, 3);
    each(21, 41, 2);
    each(21, 41, 3);
    // A body that moves has no chain: the chain goes, nothing is found to do while the body moves, and the chain
    // comes again when the body is still, which no row of its run says (the body's type is none of the shape's)
    step(22, CHAIN(42));
    quiet(4);
    step(22, CHAIN(42));
    quiet(4);
    step(22, CAPSULE(42));
    quiet(3);
    step(22, CAPSULE(42));
    quiet(3);
    // Its Body put back as new, before the step and after it: the body it had is nobody's, and goes
    each(23, 43, 3);
    each(25, 44, 3);
    // Another piece's Body written over its own, before the step and after it: its shape is on the body it had
    each(24, 45, 3);
    each(26, 46, 3);
    // Its entity: gone; in another archetype and back, with ticks between and without; with a filter and
    // without it; without its shape, and with another
    each(31, 50, 3);
    each(32, 51, 3);
    each(33, 51, 3);
    step(32, CAPSULE(52));
    step(33, CAPSULE(52));
    quiet(3);
    step(32, POLYGON(52));
    step(33, POLYGON(52));
    quiet(3);
    each(34, 53, 3);
    each(35, 53, 3);
    each(36, 54, 3);
    each(37, 54, 3);
    step(36, POLYGON(56));
    step(37, POLYGON(56));
    quiet(3);
    // Two pieces go in one tick, and more come, a piece a tick and then none
    step(30, CAPSULE(57));
    quiet(2);
    step(38, 0);
    quiet(3);
    step(38, 0);
    step(38, 0);
    step(38, 0);
    step(38, 0);
    quiet(3);
    // A shape that's none leaves an entry with no shape in it, which a tick with a change takes away: a piece
    // comes, and the entry of a piece in a run that was found all right before has to be found
    step(5, CAPSULE(60));
    quiet(3);
    step(38, 0);
    quiet(3);
    step(5, POLYGON(60));
    quiet(3);
    purr_world_copy(&saved[1], &world);
    step(38, 0);
    quiet(2);
    step(38, 0);
    quiet(3);
    purr_world_copy(&world, &saved[1]);
    quiet(2);
    step(38, 0);
    quiet(3);
    step(5, CHAIN(60));
    quiet(2);
    step(31, SEGMENT(60));
    quiet(3);
    // Set back across one that went and one that came, and then another way from there
    purr_world_copy(&saved[2], &world);
    step(31, CAPSULE(61));
    step(38, 0);
    quiet(3);
    purr_world_copy(&world, &saved[2]);
    quiet(2);
    step(1, POLYGON(61));
    quiet(3);
    step(13, CHAIN(61));
    purr_world_copy(&world, &saved[2]);
    step(13, CHAIN(61));
    quiet(4);
    // The parts, last: a world with none looks at what changed alone in a tick with a change, until it has one.
    // A part's shape is another; a part goes; a piece with a part has its shape changed, its Body put back as new
    // (its shapes and its part's are made again, by turns), and goes from under its part
    step(43, 0);
    quiet(3);
    step(43, 3);
    quiet(3);
    step(42, 4);
    quiet(3);
    step(1, CAPSULE(2));
    quiet(3);
    step(23, POLYGON(2));
    quiet(3);
    step(23, CHAIN(2));
    quiet(3);
    step(31, SEGMENT(2));
    quiet(3);
    // A part comes to a piece, of the piece's kind and of another: its shape is looked at with the bodies'
    step(40, CAPSULE(70));
    quiet(3);
    step(41, CAPSULE(71));
    quiet(3);
    step(41, POLYGON(70));
    quiet(3);
    step(1, CAPSULE(70));
    quiet(3);
    step(43, CAPSULE(70));
    quiet(3);
    step(43, POLYGON(70));
    quiet(3);
    step(38, 0);
    quiet(3);
    step(42, CAPSULE(70));
    quiet(3);
    step(31, POLYGON(70));
    quiet(4);
    // A part with a box comes, the first there is, and in the tick its box is made the longest chain has a point
    // written: it comes after every part, so the look it's owed is still owed when the chains' parts have gone
    // by, and is made before the part's box as every chain's look was
    step(44, CAPSULE(72));
    step(10, LONGEST);
    quiet(3);
}

// A match of `pieces` pieces, the first `parts` of them with a part, with what has nothing to do left alone or,
// as before any of it was, every shape looked at every tick
static void begin(const int pieces, const int parts, const int crates, const bool keep)
{
    b2t_forget();
    b2t_keep(keep);
    purr_world_init(&world, DT);
    world.Plan.pieces = pieces;
    world.Plan.parts = parts;
    world.Plan.circles = crates > 0; // The levels that are played, not the one that's timed
    world.Plan.crates = crates;
    world.Plan.longest = true;
}

static void end(void)
{
    purr_world_free(&world);
    purr_world_free(&last);
    for (int i = 0; i < 4; i++) purr_world_free(&saved[i]);
    b2t_keep(true);
}

enum { PIECES = 5000, PARTS = 600, CRATES = 16 };

// What the script's ticks come to, one after another, in the world with parts and in the one with none: the
// numbers they came to with the package as it was at 4823b94, before any of these shapes was left alone, on
// Windows and on the web
#define WITH_PARTS_HASH UINT64_C(0xdf34ae3100e933f5)
#define NO_PARTS_HASH UINT64_C(0x48d452e6d1dbfabf)

PURR_TEST(box2d_shapes_left_alone_change_nothing)
{
    static const char *const ways[WAYS] = {"what has nothing to do left alone", "every shape looked at"};
    static const char *const levels[WORLDS] = {"with parts", "with no part"};
    int32_t owed[WORLDS][WAYS];
    int32_t asked[WORLDS][WAYS];
    int32_t followed[WORLDS][WAYS];
    uint64_t sequence[WORLDS][WAYS];
    for (level = 0; level < WORLDS; level++) {
        for (playing = 0; playing < WAYS; playing++) {
            count[level][playing] = 0;
            begin(PIECES, level == 0 ? PARTS : 0, CRATES, playing == 0);
            play();
            owed[level][playing] = b2t_owed();
            asked[level][playing] = b2t_asked();
            followed[level][playing] = b2t_followed();
            sequence[level][playing] = purr_hash_more(PURR_HASH_START, went[level][playing],
                                                      (size_t)count[level][playing] * sizeof went[level][playing][0]);
            end();
        }
        printf("    %s: %d ticks came to %016llx; %d shapes were looked at of %d asked about, where every one is looked at every "
               "tick otherwise (%d shapes a tick); %d ticks with a change looked at what changed alone\n",
               levels[level], count[level][0], (unsigned long long)sequence[level][0], (int)owed[level][0], (int)asked[level][0],
               PIECES + CRATES + 1, (int)followed[level][0]);
        PURR_REQUIRE(count[level][0] > 400 && count[level][1] == count[level][0]);
        int first = -1;
        for (int i = 0; i < count[level][0] && first < 0; i++) {
            if (went[level][0][i] != went[level][1][i]) first = i;
        }
        if (first >= 0) {
            printf("    tick %d (edit %d of piece %d) came out %016llx with %s and %016llx with %s\n", first, did[first][0], did[first][1],
                   (unsigned long long)went[level][0][first], ways[0], (unsigned long long)went[level][1][first], ways[1]);
        }
        PURR_CHECK(first < 0);
    }
#ifndef SHAPES_BEFORE
    // It's a test of something. Every shape is owed a look in the tick it's made, and a few hundred since; and
    // most ticks asked about no row at all, where each asked about every one before
    for (level = 0; level < WORLDS; level++) {
        PURR_CHECK(owed[level][0] >= PIECES + CRATES + 1 && owed[level][0] < PIECES + CRATES + 1 + 2 * count[level][0]);
        PURR_CHECK(asked[level][0] < (PIECES / 4) * count[level][0]);
        PURR_CHECK(owed[level][1] == 0 && asked[level][1] == 0);
    }
    // With no part in the world, a tick in which an entity came, went or changed what it has looks at what
    // changed alone, as it does in a world of boxes: it went through every entity's shapes while the world had
    // a capsule, a polygon, a segment or a chain in it. With a part it does still
    PURR_CHECK(followed[1][0] >= 20 && followed[1][1] == 0);
    PURR_CHECK(followed[0][0] == 0 && followed[0][1] == 0);
#endif
    PURR_CHECK(sequence[0][0] == WITH_PARTS_HASH);
    PURR_CHECK(sequence[1][0] == NO_PARTS_HASH);
}

#ifndef SHAPES_BEFORE
// What a tick looks at: nothing, in a world at rest, and the run a shape was written in, in a tick that wrote one
PURR_TEST(box2d_shapes_are_looked_at_where_written)
{
    level = 0;
    playing = 0;
    count[0][0] = 0;
    begin(PIECES, 0, CRATES, true);
    quiet(2); // Made, and each looked at once
    PURR_CHECK(b2t_owed() == PIECES + CRATES + 1);
    quiet(10);
    // The crates fall and lie, and nothing is asked of a shape: not of the crates', whose bodies move and
    // whose shapes are as they were
    int32_t owed = b2t_owed();
    int32_t asked = b2t_asked();
    int32_t left = b2t_kept();
    quiet(60);
    printf("    60 ticks at rest: %d shapes looked at, %d asked about, %d runs of rows left alone\n", (int)(b2t_owed() - owed),
           (int)(b2t_asked() - asked), (int)(b2t_kept() - left));
    PURR_CHECK(b2t_owed() == owed);
    PURR_CHECK(b2t_asked() == asked);
    // Two chunks of each kind without a filter and one with, and the crates' two: fourteen runs of shapes a tick
    PURR_CHECK(b2t_kept() - left >= 60 * 14);
    // One shape written: one look, and no more rows asked about than its run has, with the runs whose points
    // lie in a page of the match's heap that the look wrote (a polygon's and a chain's: a page is another
    // version when anything in it is written)
    static const int edits[][2] = {{1, CAPSULE(20)}, {1, POLYGON(20)},   {1, SEGMENT(20)}, {1, CHAIN(20)}, {1, CAPSULE(1200)},
                                   {1, POLYGON(29)}, {11, SEGMENT(29)}, {10, LONGEST},    {7, POLYGON(24)}, {13, CHAIN(30)}};
    for (size_t e = 0; e < sizeof edits / sizeof edits[0]; e++) {
        owed = b2t_owed();
        asked = b2t_asked();
        step(edits[e][0], edits[e][1]);
        quiet(1); // What's written after the step is found by the next tick's look
        const int32_t looked = b2t_owed() - owed;
        const int32_t rows = b2t_asked() - asked;
        owed = b2t_owed();
        asked = b2t_asked();
        quiet(4);
        printf("    edit %d of piece %d: %d looked at, %d asked about; in the four ticks after, %d and %d\n", edits[e][0], edits[e][1],
               (int)looked, (int)rows, (int)(b2t_owed() - owed), (int)(b2t_asked() - asked));
        PURR_CHECK(looked == 1);
        PURR_CHECK(rows >= 1 && rows <= PIECES);
        PURR_CHECK(b2t_owed() == owed);
    }
    // Fields no shape can be made of: one look, which drops the shape, and none after. A row with no shape
    // recorded is asked only whether one would be made, and of these none would: their runs are kept as the
    // others are, and a tick at rest asks about no row
    static const int none[] = {CAPSULE(40), POLYGON(40), SEGMENT(40), CHAIN(40), CAPSULE(1210)};
    for (size_t e = 0; e < sizeof none / sizeof none[0]; e++) {
        owed = b2t_owed();
        step(5, none[e]);
        quiet(1);
        PURR_CHECK(b2t_owed() - owed == 1);
        step(6, none[e]); // ...and written again, into another way of being none: asked about, and owed nothing
        quiet(1);
        PURR_CHECK(b2t_owed() - owed == 1);
    }
    quiet(4);
    owed = b2t_owed();
    asked = b2t_asked();
    left = b2t_kept();
    quiet(20);
    printf("    with five shapes that can't be made, 20 ticks at rest: %d shapes looked at, %d asked about, %d runs left alone\n",
           (int)(b2t_owed() - owed), (int)(b2t_asked() - asked), (int)(b2t_kept() - left));
    PURR_CHECK(b2t_owed() == owed);
    PURR_CHECK(b2t_asked() == asked);
    PURR_CHECK(b2t_kept() - left >= 20 * 14);
    end();
}
#endif

#ifndef SHAPES_BEFORE
int32_t b2t_hull(const purr_float2 *points, int32_t count, float radius, bool kept, float *out);

// Whether the polygon kept for some points is the one they come to with nothing kept, bit for bit
static bool hull_as_made(const purr_float2 *points, const int32_t corners, const float radius)
{
    float kept[35] = {0};
    float made[35] = {0};
    const int32_t k = b2t_hull(points, corners, radius, true, kept);
    const int32_t m = b2t_hull(points, corners, radius, false, made);
    return k == m && (m == 0 || memcmp(kept, made, sizeof made) == 0);
}

// A polygon's hull is kept under its points and its radius (colliders.inc), in a table with fewer places than
// this asks about. So places are asked for other points than they hold, for the same points with another
// radius, and for points that make no polygon where some that do were kept: what comes back each time is what
// the points come to with nothing kept. Each is asked twice round, the second time after its place went to
// whatever was asked for later.
PURR_TEST(box2d_polygon_hulls_kept_are_the_ones_made)
{
    enum { SETS = 12000, RADII = 6000, ROUNDS = 2 };
    static const purr_float2 around[8] = {{1, 0}, {0.7f, 0.7f}, {0, 1}, {-0.7f, 0.7f}, {-1, 0}, {-0.7f, -0.7f}, {0, -1}, {0.7f, -0.7f}};
    static purr_float2 sets[SETS][8];
    uint32_t dice = 12345u;
    int none = 0;
    for (int i = 0; i < SETS; i++) {
        const int corners = 3 + i % 6;
        // Points around a circle, each its own way off it; every sixteenth set in a line, which is no polygon
        for (int k = 0; k < corners; k++) {
            dice = dice * 1664525u + 1013904223u;
            const float off = 0.5f + (float)(dice >> 8 & 0xffffu) / 65536.0f;
            const purr_float2 to = around[k * 8 / corners];
            sets[i][k] = i % 16 == 15 ? (purr_float2){(float)k * off, 0} : (purr_float2){off * to.x, off * to.y};
        }
        float made[35];
        none += b2t_hull(sets[i], corners, 0.01f, false, made) == 0;
    }
    PURR_CHECK(none >= SETS / 16 && none < SETS / 4);
    int wrong = 0;
    for (int round = 0; round < ROUNDS; round++) {
        for (int i = 0; i < SETS; i++) wrong += !hull_as_made(sets[i], 3 + i % 6, 0.01f);
    }
    PURR_CHECK(wrong == 0);
    for (int round = 0; round < ROUNDS; round++) {
        for (int i = 0; i < RADII; i++) wrong += !hull_as_made(sets[0], 3, (float)i * 0.0001f);
    }
    PURR_CHECK(wrong == 0);
    // Not a polygon by its count or its radius, whatever is kept
    PURR_CHECK(hull_as_made(sets[0], 2, 0.01f) && hull_as_made(sets[0], 9, 0.01f) && hull_as_made(sets[0], 3, -1.0f));
}
#endif

// What the shapes cost a tick, the least of `ticks` of them: the package's systems, with what has nothing to do
// left alone and with every shape looked at as before. Nothing is checked of the times, which are the
// machine's, but what they come of.
static double timed(const int ticks, const int edit, const int which, double *shapes, double *parted)
{
    static purr_profile profile;
    purr_jobs jobs = {.threads = 1, .profile = &profile};
    double least = 1e9;
    *shapes = 1e9;
    *parted = 1e9;
    for (int i = 0; i < ticks; i++) {
        world.Plan.edit = edit;
        world.Plan.which = which;
        purr_profile_clear(&profile);
        purr_world_tick_on(&world, &jobs);
        purr_world_copy(&last, &world);
        (void)purr_world_hash(&world);
        double package = 0;
        double of = 0;
        double parts = 0;
        for (uint32_t s = 0; s < profile.systems.count; s++) {
            const purr_profile_time *t = &profile.systems.items[s];
            if (strncmp(t->name, "Box2D.", 6)) continue;
            package += t->total;
            // The systems that have these shapes to look at: the ones that say which bodies are owed a look, the
            // parts' (which make the looks owed before each part), and the ones that make the looks still owed
            // after a kind's last part, which are the parts' boxes' and circles' (the level has none) and
            // RecordFixtures. Before any shape was left alone they were one system a kind, and RecordFixtures
            // put down the floor's box.
            static const char *const kinds[4] = {"Capsules", "Polygons", "Segments", "Chain"};
            static const char *const whose[3] = {"Box2D.Attach", "Box2D.AttachFiltered", "Box2D.AttachPart"};
            bool part = false;
            bool shape = !strcmp(t->name, "Box2D.AttachPartBoxes") || !strcmp(t->name, "Box2D.AttachPartCircles")
                         || !strcmp(t->name, "Box2D.RecordFixtures");
            for (int w = 0; w < 3; w++) {
                const size_t n = strlen(whose[w]);
                for (int k = 0; k < 4 && !strncmp(t->name, whose[w], n); k++) {
                    if (strcmp(t->name + n, kinds[k])) continue;
                    shape = true;
                    part = w == 2;
                }
            }
            if (part) parts += t->total;
            if (shape) of += t->total;
        }
        // Where it goes, for whoever asks (SHAPES_SYSTEMS): each of the package's systems in a tick taken alone,
        // which the level's first four are
        if (ticks == 1 && getenv("SHAPES_SYSTEMS")) {
            for (uint32_t s = 0; s < profile.systems.count; s++) {
                const purr_profile_time *t = &profile.systems.items[s];
                if (!strncmp(t->name, "Box2D.", 6) && t->total >= 0.0005) printf("            %-32s %.4f ms\n", t->name, t->total);
            }
            printf("            the package's systems together   %.4f ms\n", package);
        }
        if (package < least) least = package;
        if (of < *shapes) *shapes = of;
        if (parts < *parted) *parted = parts;
    }
    return least;
}

PURR_TEST(box2d_shapes_cost)
{
    enum { MANY = 10000, HUNG = 2000, TICKS = 100 };
    level = 0;
    playing = 0;
    // With what has nothing to do left alone, and with every shape looked at as before; and each with parts hung on
    // the first 2,000 pieces, which are looked at every tick either way
    for (int keep = 1; keep >= 0; keep--) {
        for (int parts = 0; parts <= HUNG; parts += HUNG) {
            count[0][0] = 0;
            begin(MANY, parts, 0, keep == 1);
            // The level being made: the tick that spawns it, the one that makes its bodies and its shapes, and the
            // two after, each once
            double made[4], made_parts;
            for (int i = 0; i < 4; i++) (void)timed(1, 0, 0, &made[i], &made_parts);
            quiet(4);
            const int32_t asked = b2t_asked();
            double shapes, shapes_one, parted, parted_one;
            const double rest = timed(TICKS, 0, 0, &shapes, &parted);
            const int32_t at_rest = b2t_asked() - asked;
            // ...and with one capsule written every tick, there and back
            const double one = timed(TICKS, 13, CAPSULE(3000), &shapes_one, &parted_one);
            printf("    %s, %d parts: %d shapes at rest take the package's systems %.4f ms a tick, %.4f of it the systems for these "
                   "shapes, %.4f of that the parts'; with one capsule written every tick, %.4f and %.4f; the systems for these shapes in "
                   "the level's first four ticks, %.4f, %.4f, %.4f and %.4f\n",
                   keep ? "left alone" : "every shape looked at", parts, MANY + 1, rest, shapes, parted, one, shapes_one, made[0], made[1],
                   made[2], made[3]);
            if (keep) PURR_CHECK(at_rest == 0);
            end();
        }
    }
}
