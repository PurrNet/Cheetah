#include "game.h"
#include "purr/embed_game.h"
#include "purr/inspect.h"
#include "purr_test.h"

extern const purr_embed_game purr_game_embed;
extern const purr_layout purr_game_layout;

static purr_world shown[3], sure[3]; // Three shards' worlds, as predicted and as confirmed
static purr_world before[2];         // ...and two of them a tick ago
static purr_local local;
static purr_views views;
static purr_packet packet;
static purr_entity ball;

static void put(purr_world *w, const float x)
{
    Ball value = purr_get_Ball(w, ball);
    value.position.x = x;
    PURR_REQUIRE(purr_set_Ball(w, ball, value));
}

// The ball is a copy of another shard's there
static void make_copy(purr_world *w, const int32_t source)
{
    const uint8_t has = 1u;
    const purr_ghost of = {source};
    const uint32_t row = purr_entity_location(&w->entities, ball).row, column = purr_column_arch0_Ball_purr_ghost;
    purr_table_scatter(&w->arch0_Ball, &purr_columns_arch0_Ball, row, column - 1u, 1u, 1u, &has);
    purr_table_scatter(&w->arch0_Ball, &purr_columns_arch0_Ball, row, column, 1u, 4u, &of);
    PURR_REQUIRE(purr_has_purr_ghost(w, ball) && purr_get_purr_ghost(w, ball).source == source);
}

// A frame and a packet of `first`'s world and the other two's, each confirmed up to its own tick
static void draw(const uint32_t first, const int32_t ticks[3])
{
    purr_view_worlds more[2];
    uint32_t n = 0;
    for (uint32_t i = 0; i < 3; i++) {
        sure[i].Time.tick = ticks[i];
        if (i != first) more[n++] = (purr_view_worlds){.current = &shown[i], .alpha = 1.0f, .verified = &sure[i], .verified_alpha = 1.0f};
    }
    const purr_entity who = ball;
    local.Seen = (Seen){.who = who};
    purr_frame_shards(more, n);
    purr_frame(&shown[first], NULL, 1.0f, &sure[first], NULL, 1.0f, &local, &views);
    purr_frame_shards(more, n);
    packet.far_world = &sure[first];
    packet.far_alpha = 1.0f;
    purr_game_embed.view(&shown[first], NULL, 1.0f, &local, 0u, &packet);
}

// The packet has the ball once, where `x` says
static void check_packet(const float x)
{
    uint32_t at = 0, balls = 0;
    for (purr_packet_part part; purr_packet_next(packet.bytes, packet.size, &at, &part);) {
        if (part.kind != PURR_PACKET_COMPONENT || strcmp(purr_game_layout.types[part.type].name, "Ball") != 0) continue;
        for (uint32_t i = 0; i < part.count; i++, balls++) {
            Ball value;
            memcpy(&value, part.values + (size_t)i * part.stride, sizeof value);
            PURR_CHECK(value.position.x == x);
        }
    }
    PURR_CHECK(balls == 1u);
}

// Drawn once, as shard `of`'s world has it, and read from there whoever asks
static void check(const int32_t of)
{
    const Seen *const s = &local.Seen;
    PURR_CHECK(s->drawn == 1 && s->x == (float)(of * 10 + 10) && s->of == of);
    PURR_CHECK(s->rows == 1 && s->rowX == s->x);
    PURR_CHECK(s->there && s->got == s->x && s->owner == of);
    PURR_CHECK(s->sure == 1 && s->sureX == (float)(of * 10 + 15));
    check_packet(s->x);
}

static void start(void)
{
    purr_local_init(&local);
    purr_world_init(&shown[0], 1.0f / 30.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&shown[0]);
    for (uint32_t slot = 0; slot < shown[0].entities.next_unused; slot++) {
        const purr_entity e = purr_entity_in_slot(&shown[0].entities, slot);
        if (!purr_entity_is_null(e) && purr_has_Ball(&shown[0], e)) ball = e;
    }
    PURR_REQUIRE(!purr_entity_is_null(ball));
    for (int i = 2; i >= 0; i--) {
        if (i) purr_world_copy(&shown[i], &shown[0]);
        purr_world_copy(&sure[i], &shown[0]);
        put(&shown[i], (float)(i * 10 + 10));
        put(&sure[i], (float)(i * 10 + 15));
        shown[i].purr_shard_state.shard = sure[i].purr_shard_state.shard = i + 1;
    }
}

static void stop(void)
{
    purr_packet_free(&packet);
    purr_local_free(&local);
    for (int i = 0; i < 3; i++) {
        purr_world_free(&shown[i]);
        purr_world_free(&sure[i]);
    }
}

// Of worlds that own the same thing, the one confirmed the furthest draws it, whichever one the frame is of
PURR_TEST(one_world_draws_what_several_own)
{
    start();
    for (uint32_t first = 0; first < 3; first++) {
        draw(first, (const int32_t[]){9, 7, 8});
        check(0);
        draw(first, (const int32_t[]){7, 9, 8});
        check(1);
        draw(first, (const int32_t[]){7, 8, 9});
        check(2);
    }
    // At the same tick, the frame's own, and then the others in their order
    for (uint32_t first = 0; first < 3; first++) {
        draw(first, (const int32_t[]){9, 9, 9});
        check((int32_t)first);
    }
    draw(0, (const int32_t[]){7, 9, 9});
    check(1);
    // The one confirmed the furthest hasn't got it: of the two that have, the later
    PURR_REQUIRE(purr_entity_destroy(&shown[2].entities, ball) && purr_entity_destroy(&sure[2].entities, ball));
    draw(2, (const int32_t[]){7, 8, 9});
    check(1);
    draw(2, (const int32_t[]){8, 7, 9});
    check(0);
    stop();
}

// What came from another shard since the tick before is between where that one had it and where it is now: the copy its
// new shard had is as old as the other's last word of it
PURR_TEST(what_just_came_is_drawn_from_where_it_was)
{
    start();
    for (int i = 0; i < 2; i++) purr_world_copy(&before[i], &shown[i]);
    put(&before[0], 0.0f);
    put(&before[1], 16.0f);
    put(&shown[0], 20.0f);
    make_copy(&before[0], 2);
    make_copy(&shown[1], 1);
    const purr_entity who = ball;
    for (uint32_t first = 0; first < 2; first++) {
        const purr_view_worlds more = {.current = &shown[!first], .previous = &before[!first], .alpha = 0.5f, .verified = &sure[!first], .verified_alpha = 1.0f};
        local.Seen = (Seen){.who = who};
        purr_frame_shards(&more, 1u);
        purr_frame(&shown[first], &before[first], 0.5f, &sure[first], NULL, 1.0f, &local, &views);
        PURR_CHECK(local.Seen.drawn == 1 && local.Seen.x == 18.0f);
        PURR_CHECK(local.Seen.rows == 1 && local.Seen.rowX == 18.0f);
        PURR_CHECK(local.Seen.there && local.Seen.got == 20.0f && local.Seen.owner == 0); // (Get has the tick's)
        purr_frame_shards(&more, 1u);
        packet.far_world = &sure[first];
        packet.far_alpha = 1.0f;
        purr_game_embed.view(&shown[first], &before[first], 0.5f, &local, 0u, &packet);
        check_packet(18.0f);
    }
    for (int i = 0; i < 2; i++) purr_world_free(&before[i]);
    stop();
}
