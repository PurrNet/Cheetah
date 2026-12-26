// A mesh resized without cooking it again (moved_mesh.purr): a MeshCollider's moveScale is Box3D's own scale of the one it
// cooked, so what's met of it is what's met of one cooked at that scale, the match's geometry holds one mesh however often
// it's another, and the match is the same, tick by tick, where C's world is made again from its image before every tick.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "box3d/box3d.h"
#include "moved_mesh.h"
#include "purr/math.h"
#include "purr_test.h"

// bridge.c
void b3t_forget(void);

#define DT (1.0f / 60.0f)

enum { TICKS = 150 };

static uint64_t hashes[TICKS];

static void play(purr_world *w, const bool again)
{
    b3t_forget();
    purr_world_init(w, DT);
    for (int i = 0; i < TICKS; i++) {
        if (again) b3t_forget(); // C's world made from the match's image
        purr_world_tick(w);
        const uint64_t hash = purr_world_hash(w);
        if (!again) hashes[i] = hash;
        else PURR_CHECK(hashes[i] == hash);
    }
}

PURR_TEST(box3d_moved_mesh_is_as_one_cooked_at_its_scale)
{
    static purr_world w;
    b3t_forget();
    purr_world_init(&w, DT);
    int least = 81, most = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        if (i == 0) continue; // The decks are made at the end of the first
        const Seen seen = w.Seen;
        if (!seen.met || seen.apart)
            printf("  tick %d: at (%g %g %g) %d rays met it, %d otherwise than one cooked so\n", i, (double)seen.scale.x, (double)seen.scale.y,
                   (double)seen.scale.z, seen.met, seen.apart);
        PURR_CHECK(seen.apart == 0);
        if (seen.met < least) least = seen.met;
        if (seen.met > most) most = seen.met;
    }
    PURR_CHECK(most >= least + 8); // It did grow and shrink
    purr_world_free(&w);
}

// Every mesh cooked stays in the match's geometry: a deck that's cooked again at each scale takes more of it each tick, and
// one by its moveScale none
PURR_TEST(box3d_moved_mesh_takes_no_more_room)
{
    static purr_world w;
    b3t_forget();
    purr_world_init(&w, DT);
    int32_t shapes = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        if (i == 1) shapes = w.Box3D_Physics.shapes;
    }
    // A shape's made once, but for the cooked deck's: once more each tick
    PURR_CHECK(w.Box3D_Physics.shapes == shapes + TICKS - 2);
    purr_world_free(&w);
}

PURR_TEST(box3d_moved_mesh_replays)
{
    static purr_world a, b;
    play(&a, false);
    play(&b, true);
    purr_world_free(&a);
    purr_world_free(&b);
}
