#include <string.h>

#include "game.h"
#include "purr_test.h"

#ifdef OWNED
enum { owned = 1 };
#else
enum { owned = 0 };
#endif

enum { MINE = 0, MINE_TOO, FAR_A, FAR_B, FAR_C, EDGE, LATER = 40 };

static purr_world start, p, q;
static const Order nothing;

static Order order(const int what, const int of, const int until)
{
    return (Order){.what = what, .of = of, .until = until};
}

static Order nap(const int of) { return order(of < FAR_A || of == EDGE ? What_Nap : What_NapFar, of, LATER); }
static Order chore(const int of) { return order(What_Chore, of, LATER); }
static Order stop(const int of) { return order(What_Stop, of, 0); }

static void tick(purr_world *w, const Order one, const Order two, const Order three)
{
    w->Orders.all.at[0] = one;
    w->Orders.all.at[1] = two;
    w->Orders.all.at[2] = three;
    purr_world_tick(w);
}

typedef struct orders { Order first[3], second; } orders;
#define DO(...) ((orders){.first = {__VA_ARGS__}})
#define DO_IN_TURN(one, other) ((orders){.first = {one}, .second = other})

// Whether the last of three predicted ticks is kept, which did `guess` where the confirmed ones did `was`
static bool kept(const orders guess, const orders was)
{
    const purr_player_id me = purr_player_from_index(0);
    purr_player_set near = {0};
    purr_world_copy(&q, &start);
    purr_world_copy(&p, &q);
    (void)purr_game_api.predict_far(&p, me, &near);
    tick(&p, guess.first[0], guess.first[1], guess.first[2]);
    tick(&q, was.first[0], was.first[1], was.first[2]);
    tick(&p, guess.second, nothing, nothing);
    tick(&q, was.second, nothing, nothing);
    tick(&p, nothing, nothing, nothing); // What was stopped is gone
    tick(&q, nothing, nothing, nothing);
    return purr_game_api.near_same(&p, &q, &near, me);
}

PURR_TEST(predict_kept_tasks)
{
    const int edge = !owned; // Near with a range, and it may wait there
    purr_world_init(&start, 1.0f / 60.0f);
    for (int k = 0; k < 2; k++) purr_game_api.player_joined(&start, purr_player_from_index((uint32_t)k));
    tick(&start, nothing, nothing, nothing);
    tick(&start, nap(FAR_A), nap(MINE), nap(FAR_B)); // Each between two of what's far
    tick(&start, chore(FAR_A), chore(MINE_TOO), order(What_Toll, 0, LATER));
    PURR_CHECK(kept(DO(0), DO(0)));
    // What's far starts some, and has them stopped: its last one's place goes to one that is near
    PURR_CHECK(kept(DO(0), DO(nap(FAR_A))));
    PURR_CHECK(kept(DO(0), DO(stop(FAR_A))));
    PURR_CHECK(kept(DO(0), DO(stop(FAR_A), nap(FAR_B), chore(FAR_C))));
    PURR_CHECK(kept(DO(0), DO(order(What_Destroy, FAR_A, 0))));
    PURR_CHECK(kept(DO(0), DO(order(What_Birth, 0, LATER))));
    // ...and what's near does the same in both, before or after it
    PURR_CHECK(kept(DO(nap(MINE)), DO(nap(MINE), nap(FAR_A))));
    PURR_CHECK(kept(DO(nothing, nap(MINE)), DO(nap(FAR_A), nap(MINE))));
    PURR_CHECK(kept(DO(nap(MINE), chore(MINE_TOO)), DO(nap(MINE), nap(FAR_A), chore(MINE_TOO))));
    PURR_CHECK(kept(DO(nothing, stop(MINE), nap(MINE_TOO)), DO(nap(FAR_A), stop(MINE), nap(MINE_TOO))));
    PURR_CHECK(kept(DO(nothing, order(What_Toll, 0, LATER)), DO(nap(FAR_A), order(What_Toll, 0, LATER))));
    // What's near otherwise: one more, one fewer, another time, another's
    PURR_CHECK(!kept(DO(0), DO(nap(MINE))));
    PURR_CHECK(!kept(DO(nap(MINE)), DO(0)));
    PURR_CHECK(!kept(DO(0), DO(stop(MINE))));
    PURR_CHECK(!kept(DO(stop(MINE)), DO(0)));
    PURR_CHECK(!kept(DO(nap(MINE)), DO(order(What_Nap, MINE, LATER + 1))));
    PURR_CHECK(!kept(DO(nap(MINE)), DO(nap(MINE_TOO))));
    PURR_CHECK(!kept(DO(nap(MINE)), DO(chore(MINE))));
    PURR_CHECK(!kept(DO(0), DO(order(What_Toll, 0, LATER))));
    PURR_CHECK(!kept(DO(order(What_Toll, 0, LATER)), DO(0)));
    // The same ones, which go on in another order
    PURR_CHECK(!kept(DO_IN_TURN(nap(MINE), chore(MINE)), DO_IN_TURN(chore(MINE), nap(MINE))));
    PURR_CHECK(!kept(DO_IN_TURN(nap(MINE), nap(MINE_TOO)), DO_IN_TURN(nap(MINE_TOO), nap(MINE))));
    PURR_CHECK(!kept(DO_IN_TURN(nap(MINE), order(What_Toll, 0, LATER)), DO_IN_TURN(order(What_Toll, 0, LATER), nap(MINE))));
    // ...as one that was stopped and started again does
    PURR_CHECK(!kept(DO(0), DO(stop(MINE), nap(MINE))));
    PURR_CHECK(!kept(DO(stop(MINE), nap(MINE)), DO(0)));
    // At the edge its own tasks may differ as its values may, but not how many it has
    PURR_CHECK(kept(DO(nothing, nap(EDGE)), DO(nap(FAR_A), order(What_Nap, EDGE, LATER + 1))));
    PURR_CHECK(kept(DO(nothing, nap(EDGE)), DO(nap(FAR_A))) == !edge);
    purr_world *const all[] = {&start, &p, &q};
    for (int i = 0; i < 3; i++) purr_world_free(all[i]);
}
