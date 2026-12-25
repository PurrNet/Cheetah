#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_views views;
static purr_local local;

static bool is(const purr_text field, const char *expected)
{
    const purr_str s = purr_text_read(&local.heap, field);
    const bool same = (size_t)s.bytes == strlen(expected) && memcmp(s.ptr, expected, (size_t)s.bytes) == 0;
    if (!same) printf("    got      \"%.*s\"\n    expected \"%s\"\n", (int)s.bytes, s.ptr, expected);
    return same;
}

static void frame(const purr_world *drawn, const purr_world *confirmed)
{
    purr_frame(drawn, NULL, 1.0f, confirmed, NULL, 1.0f, &local, &views);
}

// A world's bytes, to tell that reading it changed nothing of it.
static uint8_t *packed(const purr_world *w, uint32_t *size)
{
    *size = purr_world_pack(w, NULL, 0);
    uint8_t *bytes = malloc(*size);
    purr_world_pack(w, bytes, *size);
    return bytes;
}

// What Read gives of pack 1 after 2 ticks, and after 5
#define PACK_2 "pack 1 at 2|2:3:2|item 1=1,item 2=2,|tag 1,tag 2,1:0|2:20:0:0:33|name 1=1,name 2=2,2:0|slot 2=4:|seen 1,seen 2,2:1:0"
#define PACK_5                                                                                                                  \
    "pack 1 at 5|5:15:5|item 1=1,item 2=2,item 3=3,item 4=4,item 5=5,|tag 1,tag 2,tag 3,tag 4,tag 5,1:1|5:20:50:1:165|"        \
    "name 1=1,name 2=2,name 3=3,name 4=4,name 5=5,2:1|slot 2=4:slot 5|seen 1,seen 2,seen 3,seen 4,seen 5,5:1:1"
#define BOARD_2 "board at 2|3|note 1,note 2,|2:0:3"
#define BOARD_5 "board at 5|15|note 1,note 2,note 3,note 4,note 5,|2:5:15"

// Two worlds that went on for different numbers of ticks: each view reads
// both, and each world's text, lists, maps, sets and grid from its own heap.
PURR_TEST(verified_heap_reads_the_confirmed_world_beside_the_drawn_one)
{
    static purr_world drawn, confirmed;
    purr_world_init(&drawn, 1.0f);
    purr_world_init(&confirmed, 1.0f);
    for (int i = 0; i < 5; i++) purr_world_tick(&drawn);
    for (int i = 0; i < 2; i++) purr_world_tick(&confirmed);
    uint32_t size, size_after;
    uint8_t *before = packed(&confirmed, &size);
    const uint64_t hash = purr_world_hash(&confirmed), drawn_hash = purr_world_hash(&drawn);

    purr_local_init(&local);
    frame(&drawn, &confirmed);
    PURR_CHECK(is(local.Probe.drawn, PACK_5));
    PURR_CHECK(is(local.Probe.sure, PACK_2));
    PURR_CHECK(is(local.Probe.copied, "pack 1 at 2|item 2|11|item 1|tag 2|slot 1"));
    PURR_CHECK(is(local.Probe.only, "pack 1 at 2:item 1=1,item 2=2,tag 1,tag 2,;pack 2 at 2:item 1=1,item 2=2,tag 1,tag 2,;"));
    PURR_CHECK(is(local.Probe.board, BOARD_5));
    PURR_CHECK(is(local.Probe.sureBoard, BOARD_2));
    PURR_CHECK(local.Probe.grown == 500 + 2 + 1000); // The confirmed scores 1 and 2, changed in a copy
    PURR_CHECK(purr_scratch_mark() == 0);            // The copies a frame made are gone with it

    // Reading changed neither world
    uint8_t *after = packed(&confirmed, &size_after);
    PURR_CHECK(size_after == size && memcmp(before, after, size) == 0);
    PURR_CHECK(purr_world_hash(&confirmed) == hash && purr_world_hash(&drawn) == drawn_hash);
    free(before);
    free(after);

    // The confirmed world goes on: views read it as it is now, and what one put in local state is as it was
    for (int i = 0; i < 3; i++) purr_world_tick(&confirmed);
    purr_world_tick(&drawn);
    frame(&drawn, &confirmed);
    PURR_CHECK(is(local.Probe.sure, PACK_5));
    PURR_CHECK(is(local.Probe.sureBoard, BOARD_5));
    PURR_CHECK(is(local.Probe.keptLabel, "pack 1 at 2"));
    PURR_REQUIRE(purr_list_read_count(&local.heap, local.Probe.kept) == 2);
    const Item *kept = purr_list_read(&local.heap, local.Probe.kept, 1, sizeof(Item));
    PURR_CHECK(kept->count == 2 && is(kept->name, "item 2"));
    PURR_CHECK(local.Probe.grown == 500 + 2 + 3 + 4 + 5 + 1000);
    PURR_CHECK(purr_scratch_mark() == 0);

    purr_local_free(&local);
    purr_world_free(&drawn);
    purr_world_free(&confirmed);
}

// A confirmed world that's a snapshot of the drawn one from ticks ago, as a
// client's is: they share pages, and each is still read as itself.
PURR_TEST(verified_heap_reads_a_snapshot_as_it_was)
{
    static purr_world drawn, confirmed;
    purr_world_init(&drawn, 1.0f);
    for (int i = 0; i < 2; i++) purr_world_tick(&drawn);
    purr_world_copy(&confirmed, &drawn);
    for (int i = 0; i < 3; i++) purr_world_tick(&drawn);
    purr_local_init(&local);
    frame(&drawn, &confirmed);
    PURR_CHECK(is(local.Probe.drawn, PACK_5));
    PURR_CHECK(is(local.Probe.sure, PACK_2));
    PURR_CHECK(is(local.Probe.board, BOARD_5));
    PURR_CHECK(is(local.Probe.sureBoard, BOARD_2));
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_local_free(&local);
    purr_world_free(&drawn);
    purr_world_free(&confirmed);
}

// One world and no server: it's the confirmed one too.
PURR_TEST(verified_heap_one_world)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 5; i++) purr_world_tick(&world);
    purr_local_init(&local);
    frame(&world, NULL);
    PURR_CHECK(is(local.Probe.drawn, PACK_5));
    PURR_CHECK(is(local.Probe.sure, PACK_5));
    PURR_CHECK(is(local.Probe.sureBoard, BOARD_5));
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_local_free(&local);
    purr_world_free(&world);
}

PURR_TEST(verified_custom_interpolation_reads_each_endpoint_heap)
{
    purr_world lower = {0}, upper = {0}, prediction = {0};
    purr_local seen = {0};
    purr_world_init(&lower, 1.0f);
    for (int i = 0; i < 2; i++) purr_world_tick(&lower);
    purr_world_copy(&upper, &lower);
    for (int i = 0; i < 3; i++) purr_world_tick(&upper);
    purr_world_copy(&prediction, &upper);
    for (int i = 0; i < 3; i++) purr_world_tick(&prediction);
    const uint64_t low_hash = purr_world_hash(&lower), upper_hash = purr_world_hash(&upper);
    purr_local_init(&seen);
    purr_frame(&prediction, &upper, 0.5f, &upper, &lower, 0.25f, &seen, &views);
    PURR_CHECK(seen.Probe.confirmedSample == 2.75f && seen.Probe.mixedSample == 2.75f);
    PURR_CHECK(seen.Probe.querySample == 2.75f && seen.Probe.singletonSample == 2.75f);
    PURR_CHECK(seen.Probe.predictedSample == 6.5f && seen.Probe.gridSample == 2.75f);
    purr_text_use(&prediction.heap, &seen.heap);
    const purr_str label = purr_text_read(&seen.heap, seen.Probe.interpolatedLabel);
    PURR_CHECK(label.bytes == 3 && memcmp(label.ptr, "2:5", 3) == 0);
    PURR_CHECK(purr_world_hash(&lower) == low_hash && purr_world_hash(&upper) == upper_hash);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_local_free(&seen); purr_world_free(&prediction); purr_world_free(&upper); purr_world_free(&lower);
}
