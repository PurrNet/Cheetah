#include <string.h>

#include "game.h"
#include "purr_test.h"

#ifdef OWNED
enum { owned = 1 };
#else
enum { owned = 0 };
#endif
#ifdef WALKS
enum { walks = 1 }; // The match reads what is under something
#else
enum { walks = 0 };
#endif

static purr_world start, p, q;

static Order put(const int of, const int under)
{
    return (Order){.what = What_Put, .of = of, .under = under};
}

static void tick(purr_world *w, const Order one, const Order other)
{
    w->Orders.all.at[0] = one;
    w->Orders.all.at[1] = other;
    purr_world_tick(w);
}

// Whether a predicted tick that did `guess` is kept where the confirmed one did `one` and then `other`
static bool kept(const Order guess, const Order one, const Order other)
{
    const purr_player_id me = purr_player_from_index(0);
    purr_player_set near = {0};
    purr_world_copy(&q, &start);
    purr_world_copy(&p, &q);
    (void)purr_game_api.predict_far(&p, me, &near);
    tick(&p, guess, (Order){0});
    tick(&q, one, other);
    return purr_game_api.near_same(&p, &q, &near, me);
}

PURR_TEST(predict_kept_links)
{
    const Order nothing = {0};
    purr_world_init(&start, 1.0f / 60.0f);
    for (int k = 0; k < 2; k++) purr_game_api.player_joined(&start, purr_player_from_index((uint32_t)k));
    tick(&start, nothing, nothing);
    tick(&start, nothing, nothing);
    PURR_CHECK(kept(nothing, nothing, nothing)); // (What isn't the first player's can stay on what is)
    // Who of what's far is under whom
    PURR_CHECK(kept(nothing, put(13, 12), nothing));
    PURR_CHECK(kept(nothing, put(13, 12), put(12, 14)));
    PURR_CHECK(kept(put(13, 12), put(13, 14), nothing));
    // ...beside something near too, unless the match may look there. With a range nothing near is under something far
    PURR_CHECK(kept(nothing, put(13, 10), nothing) == !(owned && walks));
    PURR_CHECK(kept(nothing, put(11, -1), nothing) == !(owned && walks));
    // What came under something near, or left it
    PURR_CHECK(!kept(nothing, put(13, 0), nothing));
    PURR_CHECK(!kept(nothing, put(13, 5), nothing));
    PURR_CHECK(!kept(nothing, put(5, 13), nothing));
    PURR_CHECK(!kept(nothing, put(5, -1), nothing));
    PURR_CHECK(!kept(nothing, put(5, 4), nothing));
    PURR_CHECK(!kept(put(5, 4), nothing, nothing));
    // ...though the predicted tick put it there too: it wasn't predicted until then
    PURR_CHECK(!kept(put(13, 0), put(13, 0), nothing));
    PURR_CHECK(!kept(put(13, 5), put(13, 5), nothing));
    PURR_CHECK(kept(put(5, 4), put(5, 4), nothing));
    // The order under something near
    PURR_CHECK(!kept(nothing, put(5, -1), put(5, 0)));
    // What's another player's, on what is the first one's
    PURR_CHECK(kept(nothing, put(18, 12), nothing) == (owned && !walks));
    PURR_CHECK(kept(nothing, (Order){.what = What_Destroy, .of = 18}, nothing) == (owned && !walks));
    purr_world *const all[] = {&start, &p, &q};
    for (int i = 0; i < 3; i++) purr_world_free(all[i]);
}
