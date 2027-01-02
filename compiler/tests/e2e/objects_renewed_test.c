#include "game.h"
#include "purr_test.h"

PURR_TEST(a_list_is_copied_where_another_has_it)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    uint32_t solo = 0;
    for (int i = 1; i <= 3; i++) {
        purr_world_tick(&w);
        PURR_CHECK(w.Bag.alone == 10 + 1 + i);
        if (i == 1) solo = w.Bag.solo.id;
        PURR_CHECK(w.Bag.solo.id == solo); // (No new one is made)
        PURR_CHECK(w.Bag.place == 32);
        PURR_CHECK(w.Bag.local == 54);
        PURR_CHECK(w.Bag.caller == 65);
        PURR_CHECK(w.Bag.late == 67);
        PURR_CHECK(w.Bag.handed == 10);
        PURR_CHECK(w.Bag.named == 20);
        PURR_CHECK(w.Bag.loop == 36);
        PURR_CHECK(w.Bag.fresh == 87);
        PURR_CHECK(w.Bag.inside == 98);
        PURR_CHECK(w.Bag.key == 21);
        PURR_CHECK(w.After.alone == 8);
        PURR_CHECK(w.After.place == 98);
        PURR_CHECK(w.After.own == 4 * i);
        PURR_CHECK(w.After.many == 4);
    }
    purr_world_free(&w);
}
