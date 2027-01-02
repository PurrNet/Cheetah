#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_order)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Saw.put == 1 && world.Saw.put_was == 9);
    PURR_CHECK(world.Saw.added == 1 && world.Saw.added_was == 109);
    PURR_CHECK(purr_str_eq(purr_text_view(world.Saw.named), purr_str_from_cstr("")) && purr_str_eq(purr_text_view(world.Saw.named_was), purr_str_from_cstr("n9")));
    PURR_CHECK(purr_str_eq(purr_text_view(world.Saw.named_row), purr_str_from_cstr("x01,")));
    PURR_CHECK(world.Saw.item == 7 && world.Saw.item_was == 50);
    PURR_CHECK(world.Saw.grown == 4 && world.Saw.grown_was == 4);
    PURR_CHECK(world.Saw.hit == 1 && world.Saw.hit_was == 60);
    PURR_CHECK(world.Saw.row == 1 && world.Saw.row_was == 6);
    PURR_CHECK(world.Saw.given == 30 && world.Saw.given_was == 5);
    PURR_CHECK(world.Saw.list == 3 && world.Saw.list_was == 4);
    PURR_CHECK(world.Saw.key == 0 && world.Saw.key_was == 8);
    PURR_CHECK(world.Saw.deep == 12);
    PURR_CHECK(world.Saw.both == 111);
    PURR_CHECK(world.Saw.stepped == 7);
    PURR_CHECK(world.Saw.referred == 106 && world.Saw.referred_item == 41 && world.Saw.referred_was == 103);
    PURR_CHECK(world.Saw.referred_moved == 1007 && world.Saw.referred_whole == 341);
    PURR_CHECK(purr_str_eq(purr_text_view(world.Saw.referred_name), purr_str_from_cstr("n!1")));
    PURR_CHECK(world.Saw.lines == 21020);
    PURR_CHECK(world.Saw.lines_list == 6005);
    purr_world_free(&world);
}
