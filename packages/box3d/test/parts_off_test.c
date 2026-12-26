// A part whose entity is off is out of its body, which goes on without it, and back in when it's on again (parts_off.purr):
// Unity's child object with a collider, turned off under a Rigidbody. A shape the game itself has off stays off. A part of
// a body that's off is out with it, and stays out while it's off itself. Set back to a snapshot, it plays the same.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "parts_off.h"
#include "purr_test.h"

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
void b3t_keep(bool on);

static void start(purr_world *w)
{
    b3t_check(true, true);
    b3t_forget();
    b3t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
}

PURR_TEST(box3d_a_part_that_is_off_is_out_of_its_body)
{
    // What the rays find after a tick
    static const int seen[][2] = {
        {9, 7},             // All but the box that's off
        {11, 5}, {13, 7}, // The near part off, and on
        {15, 3}, {17, 7}, // The far one: its box is as it was
        {19, 0},            // The car, and the parts with it
        {21, 1},            // The car alone
        {23, 3}, {25, 7}, // ...the near part, the far one
    };
    purr_world w = {0};
    start(&w);
    for (int i = 0; i < (int)(sizeof seen / sizeof *seen); i++) {
        while (w.Parts.tick < seen[i][0]) {
            purr_world_tick(&w);
            (void)purr_world_hash(&w);
        }
        if (w.Parts.seen != seen[i][1]) printf("    tick %d: rays find %d, not %d\n", (int)w.Parts.tick, (int)w.Parts.seen, seen[i][1]);
        PURR_CHECK(w.Parts.seen == seen[i][1]);
        int on = 0;
        for (int bits = seen[i][1]; bits; bits >>= 1) on += bits & 1;
        if (w.Parts.swept != on) printf("    tick %d: %d shapes swept, not %d\n", (int)w.Parts.tick, (int)w.Parts.swept, on);
        PURR_CHECK(w.Parts.swept == on); // A sweep of the car casts the shapes that are on
        if (i < 2) PURR_CHECK(w.Parts.parted == i); // What lay on the near part parted from it
    }
    purr_world_free(&w);
}

// Played again from a snapshot of each tick, with what the package kept, without, and with C's world made again
PURR_TEST(box3d_parts_off_replay)
{
    enum { TICKS = 28 };
    static uint64_t went[TICKS];
    static purr_world saved[TICKS];
    purr_world w = {0};
    start(&w);
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        purr_world_copy(&saved[i], &w);
    }
    for (int way = 0; way < 3; way++) {
        b3t_keep(way != 1);
        for (int from = 0; from < TICKS - 1; from++) {
            purr_world_copy(&w, &saved[from]);
            for (int i = from + 1; i < TICKS; i++) {
                if (way == 2) b3t_forget();
                purr_world_tick(&w);
                if (purr_world_hash(&w) != went[i]) printf("    way %d from %d: tick %d came out different\n", way, from + 1, i + 1);
                PURR_REQUIRE(purr_world_hash(&w) == went[i]);
            }
        }
    }
    b3t_keep(true);
    for (int i = 0; i < TICKS; i++) purr_world_free(&saved[i]);
    purr_world_free(&w);
}
