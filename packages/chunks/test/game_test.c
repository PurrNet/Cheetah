#include <string.h>

#include "game.h"
#include "purr_test.h"

// Two viewers (game.purr: radius 1 on x and z, so 3 by 3 chunks each, linger 5 ticks) moved by the host: which
// chunks there are, who each is for, what the game heard, and what it put in them.

#define A 1  // player 0's bit in an Audience
#define B 2  // player 1's

static purr_world w;

static void start(purr_float3 a, purr_float3 b, int dimension_b)
{
    purr_world_init(&w, 1.0f / 60.0f);
    w.Control.a = a;
    w.Control.b = b;
    w.Control.dimensionB = dimension_b;
    purr_world_tick(&w);
    purr_world_tick(&w);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&w);
}

typedef struct tally { int chunks, only_a, only_b, both, nobody, trees; } tally;

static tally count(void)
{
    tally t = {0};
    for (uint32_t i = 0; i < w.entities.next_unused; i++)
    {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (purr_entity_is_null(e)) continue;
        if (purr_has_Tree(&w, e)) t.trees++;
        if (!purr_has_Chunks_Chunk(&w, e)) continue;
        const Chunks_Chunk c = purr_get_Chunks_Chunk(&w, e);
        PURR_CHECK(purr_get_Visibility(&w, e).group.id == c.group.id); // the chunk itself is seen as it is
        t.chunks++;
        if (c.audience.players == A) t.only_a++;
        else if (c.audience.players == B) t.only_b++;
        else if (c.audience.players == (A | B)) t.both++;
        else if (c.audience.players == 0) t.nobody++;
    }
    return t;
}

PURR_TEST(chunks_plain_viewer_needs_a_position)
{
    start((purr_float3){0}, (purr_float3){0}, 0);
    PURR_CHECK(count().both == 9 && w.Control.loadings == 9); // only the two walkers
    w.Control.placeViewer = true;
    ticks(3);
    PURR_CHECK(count().only_a == 3 && w.Control.loadings == 12 && count().trees == 12);
}

// Saved worlds are kept under these names: they can't change
PURR_TEST(chunks_have_the_names_saved_worlds_have)
{
    start((purr_float3){0}, (purr_float3){1000, 0, 0}, 0);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&w.heap, w.Control.key)), "chunk:-1,0,25:7") == 0);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&w.heap, w.Control.corner)), "chunk:-1,0,-1:0") == 0);
}

PURR_TEST(chunks_each_player_gets_the_chunks_near_them)
{
    start((purr_float3){0, 0, 0}, (purr_float3){1000, 0, 0}, 0);
    tally t = count();
    PURR_CHECK(t.chunks == 18 && t.only_a == 9 && t.only_b == 9);
    PURR_CHECK(w.Control.loadings == 18 && t.trees == 18); // the game filled each one once
    ticks(30);
    PURR_CHECK(count().chunks == 18 && w.Control.loadings == 18 && w.Control.unloadings == 0);
}

PURR_TEST(chunks_two_players_near_one_chunk_share_it)
{
    start((purr_float3){0, 0, 0}, (purr_float3){20, 0, 0}, 0); // a chunk apart on x: 6 chunks seen by both
    tally t = count();
    PURR_CHECK(t.chunks == 12 && t.both == 6 && t.only_a == 3 && t.only_b == 3);
}

PURR_TEST(chunks_nobody_near_linger_then_go)
{
    start((purr_float3){0, 0, 0}, (purr_float3){1000, 0, 0}, 0);
    w.Control.b = (purr_float3){8, 0, 8}; // B walks over to A's chunk
    ticks(1);
    tally t = count();
    PURR_CHECK(t.chunks == 18 && t.both == 9 && t.nobody == 9); // B's old ones are nobody's, still kept
    ticks(3);
    PURR_CHECK(count().chunks == 18 && w.Control.unloadings == 0); // four ticks nobody's
    ticks(1);
    PURR_CHECK(w.Control.unloadings == 9 && count().chunks == 18); // the fifth: told first
    ticks(1);
    t = count();
    PURR_CHECK(t.chunks == 9 && t.both == 9 && w.Control.unloadings == 9); // then gone
    PURR_CHECK(w.Control.loadings == 18);
}

PURR_TEST(chunks_a_player_who_comes_back_keeps_them)
{
    start((purr_float3){0, 0, 0}, (purr_float3){1000, 0, 0}, 0);
    w.Control.b = (purr_float3){0, 0, 0};
    ticks(3);
    w.Control.b = (purr_float3){1000, 0, 0};
    ticks(10);
    tally t = count();
    PURR_CHECK(t.chunks == 18 && t.only_b == 9 && w.Control.unloadings == 0 && w.Control.loadings == 18);
}

PURR_TEST(chunks_dimensions_are_worlds_apart)
{
    start((purr_float3){0, 0, 0}, (purr_float3){0, 0, 0}, 1); // the same place, another dimension
    tally t = count();
    PURR_CHECK(t.chunks == 18 && t.only_a == 9 && t.only_b == 9 && t.both == 0);
}
