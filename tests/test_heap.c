#include <stdlib.h>
#include <string.h>

#include "purr/grid.h"
#include "purr/list.h"
#include "purr/text.h"
#include "purr_test.h"

typedef struct fake_world {
    purr_text name;
    purr_text title;
    purr_heaps heap;
} fake_world;

static fake_world world;

// Where a heap's first block is: place 0 is no block's
#define HEAP_FIRST (UINT64_C(1) << PURR_HEAP_PAGE_SHIFT)

static bool reads(const purr_text t, const char *expected)
{
    const purr_str s = purr_text_view(t);
    return s.bytes == (int32_t)strlen(expected) && memcmp(s.ptr, expected, strlen(expected)) == 0;
}

static purr_str text(const char *s)
{
    return purr_str_from_cstr(s);
}

static void start(void)
{
    purr_heaps_free(&world.heap);
    memset(&world, 0, sizeof world);
    purr_text_use(&world.heap, NULL);
}

PURR_TEST(heap_blocks_are_reused_in_order)
{
    start();
    const uint64_t a = purr_heap_alloc(purr_heaps_of(&world.heap, 0u), 10);
    const uint64_t b = purr_heap_alloc(purr_heaps_of(&world.heap, 0u), 10);
    PURR_CHECK(a != 0 && b != 0 && a != b);
    purr_heap_release(purr_heaps_of(&world.heap, 0u), a);
    PURR_CHECK(purr_heap_alloc(purr_heaps_of(&world.heap, 0u), 10) != a); // Not until the flush
    purr_heaps_flush(&world.heap);
    const uint64_t c = purr_heap_alloc(purr_heaps_of(&world.heap, 0u), 10);
    PURR_CHECK(c == a);
}

PURR_TEST(heap_text_fields_own_their_text)
{
    start();
    const uint64_t mark = purr_scratch_mark();
    purr_text_set(&world.name, text("cat"), PURR_IN_MATCH);
    PURR_CHECK(reads(world.name, "cat"));
    PURR_CHECK(strcmp(purr_text_read(&world.heap, world.name).ptr, "cat") == 0);

    // A copy made before a change keeps the old text until the code running is done.
    const purr_text copy = world.name;
    purr_text_set(&world.name, text("dog"), PURR_IN_MATCH);
    PURR_CHECK(reads(world.name, "dog"));
    PURR_CHECK(reads(copy, "cat"));

    // Outside the world, text borrows: a copy in the scratch area.
    purr_text local = {0};
    purr_text_set(&local, text("bird"), PURR_IN_SCRATCH);
    PURR_CHECK(reads(local, "bird"));
    PURR_CHECK(purr_heaps_of(&world.heap, 0u)->pending != 0);
    purr_heaps_flush(&world.heap);
    PURR_CHECK(purr_heaps_of(&world.heap, 0u)->pending == 0);

    // A value copied into the world takes its own copy of borrowed text.
    world.title = purr_text_temp(text("fish"));
    purr_text_own(&world.title, PURR_IN_MATCH);
    purr_scratch_reset(mark);
    PURR_CHECK(reads(world.title, "fish"));

    purr_text_release(&world.title, PURR_IN_MATCH);
    PURR_CHECK(world.title.at == 0);
    purr_text_set(&world.name, PURR_STR_EMPTY, PURR_IN_MATCH);
    PURR_CHECK(reads(world.name, ""));
    purr_heaps_flush(&world.heap);
}

PURR_TEST(heap_grows_past_its_pages)
{
    start();
    purr_text_set(&world.name, text("kept"), PURR_IN_MATCH);
    const uint32_t size = 3u << PURR_HEAP_PAGE_SHIFT;
    char *big = malloc(size);
    memset(big, 'x', size);
    const purr_str huge = {big, (int32_t)size, (int32_t)size};
    purr_text_set(&world.title, huge, PURR_IN_MATCH);
    PURR_CHECK(purr_text_view(world.title).bytes == (int32_t)size);
    PURR_CHECK(reads(world.name, "kept"));
    PURR_CHECK(purr_heaps_of(&world.heap, 0u)->pages >= 5);
    for (int i = 0; i < 2000; i++) purr_heap_alloc(purr_heaps_of(&world.heap, 0u), 100);
    PURR_CHECK(purr_text_view(world.title).ptr[size - 1u] == 'x');
    free(big);
}

PURR_TEST(heap_starts_with_a_block_of_a_page)
{
    for (uint32_t places = 1; places <= 2; places++) {
        start();
        const uint32_t bytes = (places << PURR_HEAP_PAGE_SHIFT) - (uint32_t)sizeof(purr_block);
        const uint64_t block = purr_heap_alloc(purr_heaps_of(&world.heap, 0u), bytes);
        PURR_REQUIRE(block != 0);
        PURR_CHECK(purr_heaps_of(&world.heap, 0u)->pages == places + 1u);
        for (uint32_t i = 1; i < purr_heaps_of(&world.heap, 0u)->pages; i++) PURR_REQUIRE(purr_heaps_of(&world.heap, 0u)->page[i] != NULL);
        uint8_t *data = (uint8_t *)(purr_heap_write(purr_heaps_of(&world.heap, 0u), block) + 1);
        data[0] = 1;
        data[bytes - 1u] = 2;
        const uint64_t small = purr_heap_alloc(purr_heaps_of(&world.heap, 0u), 10);
        PURR_CHECK(small >= block + (places << PURR_HEAP_PAGE_SHIFT));
        PURR_REQUIRE(purr_heaps_of(&world.heap, 0u)->page[purr_heaps_of(&world.heap, 0u)->pages - 1u] != NULL);

        purr_heaps copy = {0};
        purr_heaps_copy(&copy, &world.heap);
        PURR_CHECK(purr_heaps_hash(1, &copy) == purr_heaps_hash(1, &world.heap));
        purr_heaps_free(&copy);

        const uint32_t size = purr_heaps_packed_size(&world.heap);
        uint8_t *packed = malloc(size);
        purr_writer w = {packed, size, 0, false, false};
        purr_heaps_pack(&world.heap, &w);
        PURR_CHECK(!w.overflow && w.size == size);
        purr_heaps back = {0};
        purr_reader r = {packed, size, 0, false};
        PURR_REQUIRE(purr_heaps_unpack(&back, &r));
        PURR_CHECK(purr_heaps_hash(1, &back) == purr_heaps_hash(1, &world.heap));
        const uint8_t *read = (const uint8_t *)(purr_heap_block(purr_heaps_of(&back, 0u), block) + 1);
        PURR_CHECK(read[0] == 1 && read[bytes - 1u] == 2);
        free(packed);
        purr_heaps_free(&back);

        purr_delta_writer d;
        purr_delta_begin(&d, false, NULL, 0, 42);
        purr_heaps_pack_delta(&world.heap, NULL, &d);
        uint32_t delta_size = 0;
        uint8_t *delta = purr_delta_end(&d, &delta_size);
        purr_delta_reader dr;
        uint64_t hash = 0;
        PURR_REQUIRE(purr_delta_open(&dr, delta, delta_size, false, &hash));
        PURR_REQUIRE(purr_heaps_unpack_delta(&back, NULL, &dr));
        PURR_CHECK(purr_heaps_hash(1, &back) == purr_heaps_hash(1, &world.heap));
        free(delta);
        purr_heaps_free(&back);
    }
}

PURR_TEST(heap_snapshots_share_until_changed)
{
    start();
    purr_text_set(&world.name, text("cat"), PURR_IN_MATCH);
    fake_world snapshot = {0};
    snapshot.name = world.name;
    purr_heaps_copy(&snapshot.heap, &world.heap);
    PURR_CHECK(purr_heaps_of(&snapshot.heap, 0u)->page[1] == purr_heaps_of(&world.heap, 0u)->page[1]);
    PURR_CHECK(purr_heaps_hash(1, &snapshot.heap) == purr_heaps_hash(1, &world.heap));

    purr_text_set(&world.name, text("dog"), PURR_IN_MATCH);
    purr_heaps_flush(&world.heap);
    PURR_CHECK(purr_heaps_of(&snapshot.heap, 0u)->page[1] != purr_heaps_of(&world.heap, 0u)->page[1]);
    PURR_CHECK(strcmp(purr_text_read(&snapshot.heap, snapshot.name).ptr, "cat") == 0);
    PURR_CHECK(strcmp(purr_text_read(&world.heap, world.name).ptr, "dog") == 0);
    PURR_CHECK(purr_heaps_hash(1, &snapshot.heap) != purr_heaps_hash(1, &world.heap));

    const uint32_t size = purr_heaps_packed_size(&world.heap);
    uint8_t *bytes = malloc(size);
    purr_writer w = {bytes, size, 0, false, false};
    purr_heaps_pack(&world.heap, &w);
    PURR_CHECK(!w.overflow && w.size == size);
    purr_heaps back = {0};
    purr_reader r = {bytes, size, 0, false};
    PURR_REQUIRE(purr_heaps_unpack(&back, &r));
    PURR_CHECK(purr_heaps_hash(1, &back) == purr_heaps_hash(1, &world.heap));
    PURR_CHECK(strcmp(purr_text_read(&back, world.name).ptr, "dog") == 0);
    free(bytes);
    purr_heaps_free(&back);
    purr_heaps_free(&snapshot.heap);
}

static bool all(const uint8_t *bytes, const uint32_t count, const uint8_t value)
{
    for (uint32_t i = 0; i < count; i++) {
        if (bytes[i] != value) return false;
    }
    return true;
}

PURR_TEST(pages_let_go_are_handed_out_again)
{
    purr_pages_free();
    // A new page of a size kept spare is one let go of, zeroed
    purr_page *spare = purr_page_new(4096);
    memset(purr_page_data(spare), 0xCD, 4096);
    purr_page_release(spare, 1);
    purr_page *fresh = purr_page_new(4096);
    PURR_CHECK(fresh == spare && fresh->refs == 1 && fresh->size == 4096 && fresh->hashed == UINT32_MAX);
    PURR_CHECK(all(purr_page_data(fresh), 4096, 0));

    purr_page *first = fresh;
    purr_page *from = purr_page_new(4096);
    memset(purr_page_data(first), 0xAB, 4096);
    purr_page_release(first, 1);
    memset(purr_page_data(from), 0x11, 4096);
    purr_page *copy = purr_page_copy(from, 1, 100);
    PURR_CHECK(copy == first);
    PURR_CHECK(copy->refs == 1 && copy->size == 4096 && copy->hashed == UINT32_MAX);
    const uint8_t *bytes = purr_page_data(copy);
    PURR_CHECK(all(bytes, 100, 0x11) && all(bytes + 100, 4096 - 100, 0));

    purr_page_release(copy, 1);
    from->refs = 2;
    purr_page *around = purr_page_own_copy_around(from, 1, 3000, 16, 1000);
    PURR_CHECK(around == first && from->refs == 1);
    bytes = purr_page_data(around);
    PURR_CHECK(all(bytes, 16, 0x11) && all(bytes + 100, 916, 0) && all(bytes + 1016, 3000 - 1016, 0x11));
    PURR_CHECK(all(bytes + 3000, 4096 - 3000, 0));
    purr_page_release(around, 1);
    from->refs = 2;
    around = purr_page_own_copy_around(from, 1, 3000, 2900, 5000);
    bytes = purr_page_data(around);
    PURR_CHECK(around == first && all(bytes, 2900, 0x11));

    purr_page *odd = purr_page_take(3000);
    odd->size = 3000;
    PURR_CHECK(odd != first);
    purr_page_give(odd);
    purr_page_release(around, 1);
    purr_page_release(from, 1);
    purr_pages_free();
}

PURR_TEST(heap_blocks_written_over_keep_the_rest)
{
    start();
    const uint64_t a = purr_heap_alloc(purr_heaps_of(&world.heap, 0u), 100);
    const uint64_t b = purr_heap_alloc(purr_heaps_of(&world.heap, 0u), 100);
    purr_block *block = purr_heap_write(purr_heaps_of(&world.heap, 0u), a);
    block->a = 7;
    memset(block + 1, 0x11, 100);
    block = purr_heap_write(purr_heaps_of(&world.heap, 0u), b);
    block->a = 9;
    memset(block + 1, 0x22, 100);
    PURR_REQUIRE(a >> PURR_HEAP_PAGE_SHIFT == b >> PURR_HEAP_PAGE_SHIFT);
    purr_heaps snapshot = {0};
    purr_heaps_copy(&snapshot, &world.heap);
    const purr_page *shared = purr_heaps_of(&world.heap, 0u)->page[a >> PURR_HEAP_PAGE_SHIFT];
    const uint32_t moves = purr_heaps_of(&world.heap, 0u)->moves;

    block = purr_heap_write_over(purr_heaps_of(&world.heap, 0u), a, 60);
    PURR_CHECK(purr_heaps_of(&world.heap, 0u)->page[a >> PURR_HEAP_PAGE_SHIFT] != shared && purr_heaps_of(&world.heap, 0u)->moves != moves);
    PURR_CHECK(block == purr_heap_block(purr_heaps_of(&world.heap, 0u), a) && block->a == 7);
    memset(block + 1, 0x33, 60);
    PURR_CHECK(all((const uint8_t *)(block + 1) + 60, 40, 0x11));
    const purr_block *other = purr_heap_block(purr_heaps_of(&world.heap, 0u), b);
    PURR_CHECK(other->a == 9 && all((const uint8_t *)(other + 1), 100, 0x22));
    PURR_CHECK(all((const uint8_t *)(purr_heap_block(purr_heaps_of(&snapshot, 0u), a) + 1), 100, 0x11));

    purr_heaps plain = {0};
    purr_heaps_copy(&plain, &snapshot);
    block = purr_heap_write(purr_heaps_of(&plain, 0u), a);
    memset(block + 1, 0x33, 60);
    PURR_CHECK(purr_heaps_hash(1, &plain) == purr_heaps_hash(1, &world.heap));
    PURR_CHECK(purr_heaps_hash(1, &plain) != purr_heaps_hash(1, &snapshot));

    const purr_page *own = purr_heaps_of(&world.heap, 0u)->page[a >> PURR_HEAP_PAGE_SHIFT];
    PURR_CHECK(purr_heap_write_over(purr_heaps_of(&world.heap, 0u), a, 100) == block || purr_heaps_of(&world.heap, 0u)->page[a >> PURR_HEAP_PAGE_SHIFT] == own);
    PURR_CHECK(purr_heaps_of(&world.heap, 0u)->page[a >> PURR_HEAP_PAGE_SHIFT] == own);
    purr_heaps_free(&plain);
    purr_heaps_free(&snapshot);
}

// ---------------------------------------------------------------------------
// A world's heaps (purr/heap.h): one for each owner, by the id in a `where`

// Three heaps: the world's own, and ids 7 and 900
static uint16_t three_slots[PURR_HEAP_IDS];
static const uint16_t three_ids[] = {0, 7, 900};
#define IN_SEVEN PURR_WHERE(PURR_IN_MATCH, 7u)
#define IN_NINE PURR_WHERE(PURR_IN_MATCH, 900u)

static void start_three(void)
{
    purr_heaps_free(&world.heap);
    memset(&world, 0, sizeof world);
    memset(three_slots, 0, sizeof three_slots);
    three_slots[7] = 1;
    three_slots[900] = 2;
    purr_heaps_shape(three_slots, three_ids, 3);
    purr_text_use(&world.heap, NULL);
}

static void end_three(fake_world *others[], const int count)
{
    for (int i = 0; i < count; i++) purr_heaps_free(&others[i]->heap);
    purr_heaps_free(&world.heap);
    purr_heaps_shape(NULL, NULL, 1); // One heap again, for the tests after
    memset(&world, 0, sizeof world);
}

PURR_TEST(heaps_keep_each_owners_blocks_apart)
{
    start_three();
    purr_text_set(&world.name, text("cat"), IN_SEVEN);
    purr_text_set(&world.title, text("captain"), IN_NINE);
    PURR_CHECK(reads(world.name, "cat") && reads(world.title, "captain"));
    // A handle says which heap its block is in, below its offset there
    PURR_CHECK(purr_handle_where(world.name.at) == IN_SEVEN && purr_handle_where(world.title.at) == IN_NINE);
    PURR_CHECK(purr_handle_world(world.name.at) == PURR_IN_MATCH && purr_handle_offset(world.name.at) == HEAP_FIRST);
    PURR_CHECK(purr_handle_offset(world.title.at) == HEAP_FIRST); // Each heap hands its own blocks out from its start
    PURR_CHECK(purr_heaps_of(&world.heap, 0u)->pages == 0 && purr_heaps_used(&world.heap) > 0);
    PURR_CHECK(purr_heaps_of(&world.heap, 7u) != purr_heaps_of(&world.heap, 900u) && purr_heaps_of(&world.heap, 0u) == purr_heaps_of(&world.heap, 0u));
    PURR_CHECK(purr_heaps_of(&world.heap, 7u)->pages != 0 && purr_heaps_of(&world.heap, 900u)->pages != 0);
    // An id the game hasn't is the world's own heap
    PURR_CHECK(purr_heaps_of(&world.heap, 8u) == purr_heaps_of(&world.heap, 0u));

    // A field's own text is the one in its `where`: another owner's is borrowed, so it's copied, and left where it was
    const purr_handle sevens = world.name.at;
    purr_text copy = world.name;
    purr_text_own(&copy, IN_NINE);
    PURR_CHECK(purr_handle_where(copy.at) == IN_NINE && reads(copy, "cat") && world.name.at == sevens);
    purr_text_release(&copy, IN_SEVEN); // Not seven's: nothing happens
    PURR_CHECK(copy.at != 0);
    purr_text_release(&copy, IN_NINE);
    PURR_CHECK(copy.at == 0 && purr_heaps_pending(&world.heap));
    purr_heaps_flush(&world.heap);
    PURR_CHECK(!purr_heaps_pending(&world.heap));

    // One heap's blocks come and go without the other's moving
    const uint64_t nines = purr_heap_hash(0, purr_heaps_of(&world.heap, 900u));
    for (int i = 0; i < 100; i++) purr_text_set(&world.name, text(i % 2 ? "a longer cat than before" : "cat"), IN_SEVEN);
    purr_heaps_flush(&world.heap);
    PURR_CHECK(purr_heap_hash(0, purr_heaps_of(&world.heap, 900u)) == nines && reads(world.title, "captain"));
    end_three(NULL, 0);
}

PURR_TEST(heaps_copy_hash_and_pack_every_owners)
{
    start_three();
    static fake_world snapshot, back;
    memset(&snapshot, 0, sizeof snapshot);
    memset(&back, 0, sizeof back);
    const uint64_t empty = purr_heaps_hash(0, &world.heap);
    purr_text_set(&world.name, text("cat"), IN_SEVEN);
    const uint64_t one = purr_heaps_hash(0, &world.heap);
    purr_text_set(&world.title, text("captain"), IN_NINE);
    const uint64_t two = purr_heaps_hash(0, &world.heap);
    PURR_CHECK(empty != one && one != two);

    // A snapshot shares every heap's pages, until one changes
    purr_heaps_copy(&snapshot.heap, &world.heap);
    snapshot.name = world.name;
    snapshot.title = world.title;
    PURR_CHECK(purr_heaps_hash(0, &snapshot.heap) == two && purr_heaps_pages_apart(&world.heap, &snapshot.heap) == 0);
    PURR_CHECK(purr_heaps_pages(&world.heap) == 2u);
    purr_text_set(&world.title, text("admiral"), IN_NINE);
    purr_heaps_flush(&world.heap);
    PURR_CHECK(purr_heaps_pages_apart(&world.heap, &snapshot.heap) == 1u); // Nine's page alone
    PURR_CHECK(purr_heaps_hash(0, &snapshot.heap) == two && purr_heaps_hash(0, &world.heap) != two);
    PURR_CHECK(strcmp(purr_text_read(&snapshot.heap, snapshot.title).ptr, "captain") == 0);
    PURR_CHECK(strcmp(purr_text_read(&world.heap, world.title).ptr, "admiral") == 0);

    // As bytes: the heaps that handed anything out, with their ids
    const uint32_t size = purr_heaps_packed_size(&world.heap);
    uint8_t *bytes = malloc(size);
    purr_writer w = {bytes, size, 0, false, false};
    purr_heaps_pack(&world.heap, &w);
    PURR_REQUIRE(!w.overflow && w.size == size);
    purr_reader r = {bytes, size, 0, false};
    PURR_REQUIRE(purr_heaps_unpack(&back.heap, &r) && r.at == size);
    PURR_CHECK(purr_heaps_hash(0, &back.heap) == purr_heaps_hash(0, &world.heap));
    PURR_CHECK(strcmp(purr_text_read(&back.heap, world.title).ptr, "admiral") == 0);
    PURR_CHECK(strcmp(purr_text_read(&back.heap, world.name).ptr, "cat") == 0);

    // A game without one of the owners leaves its heap out: nothing of it is left to say where its blocks are
    purr_heaps_free(&back.heap);
    three_slots[900] = 0;
    static const uint16_t two_ids[] = {0, 7};
    purr_heaps_shape(three_slots, two_ids, 2);
    r = (purr_reader){bytes, size, 0, false};
    PURR_REQUIRE(purr_heaps_unpack(&back.heap, &r) && r.at == size);
    PURR_CHECK(strcmp(purr_text_read(&back.heap, world.name).ptr, "cat") == 0 && purr_heaps_pages(&back.heap) == 1u);
    purr_heaps_free(&back.heap);
    three_slots[900] = 2;
    purr_heaps_shape(three_slots, three_ids, 3);
    // ...and bytes that aren't a world's heaps are refused: a heap twice, or id 0 among the others
    memcpy(bytes + purr_heap_packed_size(purr_heaps_of(&world.heap, 0u)) + sizeof(uint32_t), &(uint32_t){0}, sizeof(uint32_t));
    r = (purr_reader){bytes, size, 0, false};
    PURR_CHECK(!purr_heaps_unpack(&back.heap, &r));
    free(bytes);
    fake_world *others[] = {&snapshot, &back};
    end_three(others, 2);
}

PURR_TEST(heaps_deltas_carry_only_the_heaps_that_changed)
{
    start_three();
    static fake_world base, back_base, back;
    memset(&base, 0, sizeof base);
    memset(&back_base, 0, sizeof back_base);
    memset(&back, 0, sizeof back);
    purr_text_set(&world.name, text("cat"), IN_SEVEN);
    purr_text_set(&world.title, text("captain"), IN_NINE);
    purr_heaps_copy(&base.heap, &world.heap);
    purr_heaps_copy(&back_base.heap, &world.heap);

    // Nothing changed: the delta says so in a few bytes, and the heaps are the base's
    purr_delta_writer d;
    purr_delta_begin(&d, true, NULL, 0, 42);
    purr_heaps_pack_delta(&world.heap, &base.heap, &d);
    uint32_t same_size = 0;
    uint8_t *same = purr_delta_end(&d, &same_size);
    purr_delta_reader in;
    uint64_t hash = 0;
    PURR_REQUIRE(purr_delta_open(&in, same, same_size, true, &hash) && hash == 42);
    PURR_REQUIRE(purr_heaps_unpack_delta(&back.heap, &back_base.heap, &in));
    PURR_CHECK(purr_heaps_hash(0, &back.heap) == purr_heaps_hash(0, &world.heap));
    PURR_CHECK(purr_heaps_pages_apart(&back.heap, &back_base.heap) == 0);
    purr_heaps_free(&back.heap);

    // One owner's changed: only its heap is in the delta
    purr_text_set(&world.title, text("admiral of the fleet, with a longer title than a captain's"), IN_NINE);
    purr_heaps_flush(&world.heap);
    purr_delta_begin(&d, true, NULL, 0, 42);
    purr_heaps_pack_delta(&world.heap, &base.heap, &d);
    uint32_t size = 0;
    uint8_t *bytes = purr_delta_end(&d, &size);
    PURR_CHECK(size > same_size);
    PURR_REQUIRE(purr_delta_open(&in, bytes, size, true, &hash));
    PURR_REQUIRE(purr_heaps_unpack_delta(&back.heap, &back_base.heap, &in));
    PURR_CHECK(purr_heaps_hash(0, &back.heap) == purr_heaps_hash(0, &world.heap));
    PURR_CHECK(strcmp(purr_text_read(&back.heap, world.title).ptr, "admiral of the fleet, with a longer title than a captain's") == 0);
    PURR_CHECK(strcmp(purr_text_read(&back.heap, world.name).ptr, "cat") == 0);
    PURR_CHECK(purr_heaps_pages_apart(&back.heap, &back_base.heap) == 2u); // Nine's place it left and its new one
    PURR_CHECK(purr_heaps_of(&back.heap, 7u)->page[1] == purr_heaps_of(&back_base.heap, 7u)->page[1]); // Seven's is the base's

    // With no base, every heap that handed anything out
    purr_heaps_free(&back.heap);
    purr_delta_begin(&d, false, NULL, 0, 42);
    purr_heaps_pack_delta(&world.heap, NULL, &d);
    uint32_t whole_size = 0;
    uint8_t *whole = purr_delta_end(&d, &whole_size);
    PURR_REQUIRE(purr_delta_open(&in, whole, whole_size, false, &hash));
    PURR_REQUIRE(purr_heaps_unpack_delta(&back.heap, NULL, &in));
    PURR_CHECK(purr_heaps_hash(0, &back.heap) == purr_heaps_hash(0, &world.heap));
    free(whole);
    free(bytes);
    free(same);
    fake_world *others[] = {&base, &back_base, &back};
    end_three(others, 3);
}

// ---------------------------------------------------------------------------
// A heap in runs (purr/heap.h): a system's entities in runs, each run's blocks
// in a heap of its own within its owner's

#define SEVEN_RUN(run) (IN_SEVEN | (uint32_t)(run) << PURR_WHERE_RUN_SHIFT)

static purr_heap *seven(const uint32_t run)
{
    return purr_heaps_of(&world.heap, 7u | run << PURR_HEAP_ID_BITS);
}

PURR_TEST(heap_runs_hand_out_their_own_blocks)
{
    start_three();
    // What a run's code makes in an owner's memory is in that run's heap, from its start, and says so
    uint32_t was = purr_heap_run_enter(3u);
    PURR_CHECK(PURR_WHERE_RUN(PURR_IN_MATCH, 7u) == SEVEN_RUN(3));
    purr_text_set(&world.name, text("cat"), PURR_WHERE_RUN(PURR_IN_MATCH, 7u));
    purr_heap_run_leave(was);
    PURR_CHECK(PURR_WHERE_RUN(PURR_IN_MATCH, 7u) == IN_SEVEN); // Outside runs: the owner's first
    PURR_CHECK(purr_handle_where(world.name.at) == SEVEN_RUN(3) && purr_handle_offset(world.name.at) == HEAP_FIRST);
    PURR_CHECK(purr_handle_in(world.name.at, IN_SEVEN) && !purr_handle_in(world.name.at, IN_NINE) && !purr_handle_in(world.name.at, PURR_IN_MATCH));
    PURR_CHECK(seven(0)->pages == 0 && seven(3)->pages != 0 && seven(3)->run == 3u && seven(3)->base == seven(0));
    purr_text_set(&world.title, text("dog"), IN_SEVEN);
    PURR_CHECK(purr_handle_offset(world.title.at) == HEAP_FIRST && world.title.at != world.name.at);
    PURR_CHECK(reads(world.name, "cat") && reads(world.title, "dog"));
    const purr_handle threes = world.name.at;

    // Another run's row lets go of it: run 3's heap is as it was, nothing of it read or written, and run 5's keeps
    // the block's run and offset until the runs join, when it's checked and back in run 3's heap
    was = purr_heap_run_enter(5u);
    const purr_text old = world.name;
    purr_text_set(&world.name, text("a bird"), PURR_WHERE_RUN(PURR_IN_MATCH, 7u));
    PURR_CHECK(purr_handle_where(world.name.at) == SEVEN_RUN(5) && reads(world.name, "a bird") && reads(old, "cat"));
    PURR_CHECK(seven(3)->pending == 0 && seven(3)->taken == 32u && seven(5)->away == 1 && seven(5)->held_count == 1);
    purr_heap_flush(seven(5));
    PURR_CHECK(seven(5)->away == 0 && seven(5)->held_count == 1 && seven(3)->taken == 32u);
    PURR_CHECK(reads(old, "cat")); // Not written in run 3's page: the join frees it
    purr_heap_run_leave(was);
    purr_heap_runs_join(seven(0));
    PURR_CHECK(seven(5)->held_count == 0 && seven(3)->taken == 0 && seven(3)->pages == 0); // Its page went with its one block
    was = purr_heap_run_enter(3u);
    purr_text again = {0};
    purr_text_set(&again, text("cow"), PURR_WHERE_RUN(PURR_IN_MATCH, 7u));
    purr_heap_run_leave(was);
    PURR_CHECK(again.at == threes && reads(again, "cow"));

    // Outside runs, a block goes back to the heap of the run it was made in, at the owner's flush
    purr_text_release(&again, IN_SEVEN);
    purr_text_release(&world.name, IN_SEVEN);
    PURR_CHECK(again.at == 0 && world.name.at == 0 && purr_heaps_pending(&world.heap) && seven(0)->pending == 0);
    purr_heaps_flush(&world.heap);
    PURR_CHECK(!purr_heaps_pending(&world.heap) && seven(3)->pages == 0 && seven(5)->pages == 0 && seven(0)->taken == 32u);
    PURR_CHECK(reads(world.title, "dog"));
    end_three(NULL, 0);
}

PURR_TEST(heap_runs_move_a_list_in_chunks_whole)
{
    start_three();
    purr_list l = {0};
    uint32_t was = purr_heap_run_enter(1u);
    for (int32_t i = 0; i < 6000; i++) *(int32_t *)purr_list_add(&l, sizeof(int32_t), PURR_WHERE_RUN(PURR_IN_MATCH, 7u)) = i;
    purr_heap_flush(seven(1));
    purr_heap_run_leave(was);
    purr_heap_runs_join(seven(0));
    PURR_CHECK(purr_handle_where(l.at) == SEVEN_RUN(1) && (purr_block_at(l.at)->b & PURR_LIST_CHUNKED));
    const uint64_t ones = seven(1)->most;

    // Written and cut where it is from another run, and added to within its room
    was = purr_heap_run_enter(2u);
    const purr_handle at = l.at;
    *(int32_t *)purr_list_at_mut(l, 10, sizeof(int32_t)) = -10;
    purr_list_resize(&l, 5990, sizeof(int32_t), PURR_WHERE_RUN(PURR_IN_MATCH, 7u));
    *(int32_t *)purr_list_add(&l, sizeof(int32_t), PURR_WHERE_RUN(PURR_IN_MATCH, 7u)) = 5990;
    PURR_CHECK(l.at == at && seven(2)->pages == 0);
    // More chunks: they'd be run 2's, which a block in run 1's heap can't list. The list moves there whole
    for (int32_t i = 5991; i < 12000; i++) *(int32_t *)purr_list_add(&l, sizeof(int32_t), PURR_WHERE_RUN(PURR_IN_MATCH, 7u)) = i;
    PURR_CHECK(purr_handle_where(l.at) == SEVEN_RUN(2) && seven(1)->most == ones && seven(2)->away != 0);
    purr_heap_flush(seven(2));
    purr_heap_run_leave(was);
    purr_heap_runs_join(seven(0));
    bool same = purr_list_count(l) == 12000;
    for (int32_t i = 0; same && i < 12000; i++) same = *(const int32_t *)purr_list_at(l, i, sizeof(int32_t)) == (i == 10 ? -10 : i);
    PURR_CHECK(same);

    // Run 1's blocks are its own again: the same list made there takes no more of its heap
    purr_list second = {0};
    was = purr_heap_run_enter(1u);
    for (int32_t i = 0; i < 6000; i++) *(int32_t *)purr_list_add(&second, sizeof(int32_t), PURR_WHERE_RUN(PURR_IN_MATCH, 7u)) = i;
    purr_heap_flush(seven(1));
    purr_heap_run_leave(was);
    purr_heap_runs_join(seven(0));
    PURR_CHECK(seven(1)->most == ones && purr_list_count(second) == 6000);
    // Outside runs, one that needs more chunks moves to the owner's first heap
    for (int32_t i = 6000; i < 12000; i++) *(int32_t *)purr_list_add(&second, sizeof(int32_t), IN_SEVEN) = i;
    purr_heaps_flush(&world.heap);
    PURR_CHECK(purr_handle_where(second.at) == IN_SEVEN && *(const int32_t *)purr_list_at(second, 11999, sizeof(int32_t)) == 11999);
    purr_list_release(&second, IN_SEVEN);
    purr_list_release(&l, IN_SEVEN);
    purr_heaps_flush(&world.heap);
    PURR_CHECK(!purr_heaps_pending(&world.heap));
    end_three(NULL, 0);
}

// Grid2<int>: chunks of 64 by 64, a page each
static const purr_grid_shape grid_ints = {4u, 2u, {6u, 6u, 0u}, NULL};

static int32_t grid_cell(const purr_grid g, const int32_t x, const int32_t y)
{
    const int32_t *c = purr_grid_peek(g, x, y, 0, &grid_ints);
    return c ? *c : 0;
}

static void grid_put(purr_grid *g, const int32_t x, const int32_t y, const int32_t v, const uint32_t where)
{
    int32_t *c = purr_grid_poke(g, x, y, 0, &grid_ints, v != 0, where);
    if (c) *c = v;
}

// Cells read and written through one cache, in no order, among writes past it, clears and snapshots of the world, are
// what a plain table says they are, and every snapshot stays as it was taken
static void grid_cache_against_table(const purr_grid_shape *s, const int32_t side, const int32_t deep, const bool sized)
{
    enum { MOST = 160 * 160 };
    static uint8_t table[MOST], kept_table[MOST];
    PURR_REQUIRE(side * side * deep <= MOST);
    start_three();
    purr_grid g = {0}, kept = {0};
    if (sized) purr_grid_set(&g, purr_grid_new(s->dims, side / 2, side / 2, deep > 1 ? deep / 2 : 0), s, IN_SEVEN);
    static purr_heaps snapshot;
    memset(table, 0, sizeof table);
    purr_grid_cache cache[2];
    memset(cache, 0xA5, sizeof cache); // What's held stays unset, and is never read before it's set
    purr_grid_caches_none(cache, 2u);
    uint32_t seed = 12345u;
    bool same = true;
    int32_t at[3] = {0, 0, 0};
    for (int32_t step = 0; step < 60000; step++) {
        seed = seed * 1664525u + 1013904223u;
        const uint32_t roll = seed >> 8;
        // Near the last cell, as a loop over the cells around one is, or anywhere
        for (int k = 0; k < 3; k++) {
            const int32_t across = k == 2 ? deep : side;
            at[k] = roll & 4096u ? (at[k] + (int32_t)(roll >> (k * 2) & 3u) + across - 1) % across : (int32_t)((roll >> (k * 5)) % (uint32_t)across);
        }
        const int32_t x = at[0] - side / 2, y = at[1] - side / 2, z = deep > 1 ? at[2] - deep / 2 : 0;
        const bool in = !sized || (x >= 0 && y >= 0 && z >= 0);
        uint8_t *const want = &table[(at[2] * side + at[1]) * side + at[0]];
        if (roll % 3u == 0u) { // Zero now and then, which makes no chunk
            const uint8_t v = roll & 64u ? (uint8_t)(roll >> 4) : 0u;
            uint8_t *c = roll % 7u ? purr_grid_cached_poke(&cache[0], &g, x, y, z, s, v != 0u, IN_SEVEN)
                                   : purr_grid_poke(&g, x, y, z, s, v != 0u, IN_SEVEN);
            same = same && (in ? c || !v : !c);
            if (c) *c = v;
            if (in) *want = v;
        }
        const uint8_t *c = purr_grid_cached_peek(&cache[0], g, x, y, z, s);
        same = same && (c ? *c : 0u) == *want;
        if (step % 2003 == 2002) {
            purr_grid_clear(&g, s, IN_SEVEN);
            memset(table, 0, sizeof table);
        }
        if (step % 977 == 976) {
            purr_heaps_flush(&world.heap);
            purr_heaps_copy(&snapshot, &world.heap);
            purr_grid_caches_none(cache, 2u); // Snapshots are taken while no function runs, so none keeps a cache past one
            kept = g;
            memcpy(kept_table, table, sizeof table);
        }
        if (step % 977 == 500 && step > 977) {
            purr_text_use(&snapshot, NULL);
            bool as_taken = true;
            for (int32_t i = 0; i < side * side * deep; i++) {
                const uint8_t *was = purr_grid_cached_peek(&cache[1], kept, i % side - side / 2, i / side % side - side / 2,
                                                           deep > 1 ? i / side / side - deep / 2 : 0, s);
                as_taken = as_taken && (was ? *was : 0u) == kept_table[i];
            }
            PURR_CHECK(as_taken);
            purr_text_use(&world.heap, NULL);
            purr_grid_caches_none(cache, 2u); // ...nor past code running with another world
        }
    }
    PURR_CHECK(same);
    purr_grid_release(&g, s, IN_SEVEN);
    purr_heaps_flush(&world.heap);
    purr_heaps_free(&snapshot);
    end_three(NULL, 0);
}

PURR_TEST(heap_grid_caches_read_as_the_grid)
{
    grid_cache_against_table(&(purr_grid_shape){1u, 2u, {3u, 3u, 0u}, NULL}, 160, 1, false); // Chunks of 64 bytes, many in a page
    grid_cache_against_table(&(purr_grid_shape){1u, 2u, {6u, 6u, 0u}, NULL}, 160, 1, false);
    grid_cache_against_table(&(purr_grid_shape){1u, 3u, {2u, 2u, 2u}, NULL}, 28, 28, false);
    grid_cache_against_table(&(purr_grid_shape){1u, 3u, {5u, 5u, 4u}, NULL}, 28, 28, true); // A page of its own each
}

PURR_TEST(heap_runs_move_a_grid_whole)
{
    start_three();
    purr_grid g = {0};
    uint32_t was = purr_heap_run_enter(1u);
    grid_put(&g, 1, 2, 12, PURR_WHERE_RUN(PURR_IN_MATCH, 7u));
    grid_put(&g, 100, 3, 13, PURR_WHERE_RUN(PURR_IN_MATCH, 7u));
    grid_put(&g, -5, -70, 14, PURR_WHERE_RUN(PURR_IN_MATCH, 7u));
    purr_heap_flush(seven(1));
    purr_heap_run_leave(was);
    purr_heap_runs_join(seven(0));
    PURR_CHECK(purr_handle_where(g.at) == SEVEN_RUN(1) && purr_grid_dir_of(g)->records == 3u);
    const uint64_t ones = seven(1)->most;

    // From another run: cells of its chunks written where they are, and zero where it has none makes none
    was = purr_heap_run_enter(2u);
    const purr_handle at = g.at;
    grid_put(&g, 1, 3, 15, PURR_WHERE_RUN(PURR_IN_MATCH, 7u));
    grid_put(&g, 500, 500, 0, PURR_WHERE_RUN(PURR_IN_MATCH, 7u));
    PURR_CHECK(g.at == at && seven(2)->pages == 0 && grid_cell(g, 1, 3) == 15 && purr_grid_dir_of(g)->records == 3u);
    // ...through a cache too, which holds the grid's own heap
    purr_grid_cache cache = {0};
    *(int32_t *)purr_grid_cached_poke(&cache, &g, 2, 3, 0, &grid_ints, true, PURR_WHERE_RUN(PURR_IN_MATCH, 7u)) = 16;
    PURR_CHECK(g.at == at && cache.heap == seven(1) && purr_grid_cache_holds(&cache, at, 0, 0, 0) && cache.held[0].written);
    // A chunk it hasn't: run 2's rows make blocks in run 2's heap alone, and a directory names its chunks by their
    // offsets in its own, so the grid moves there whole, every cell with it. Run 1's blocks wait for the join
    grid_put(&g, 200, 200, 17, PURR_WHERE_RUN(PURR_IN_MATCH, 7u));
    PURR_CHECK(purr_handle_where(g.at) == SEVEN_RUN(2) && seven(1)->most == ones && seven(2)->away != 0);
    PURR_CHECK(purr_grid_dir_of(g)->records == 4u && grid_cell(g, 1, 2) == 12 && grid_cell(g, 100, 3) == 13);
    PURR_CHECK(grid_cell(g, -5, -70) == 14 && grid_cell(g, 1, 3) == 15 && grid_cell(g, 2, 3) == 16 && grid_cell(g, 200, 200) == 17);
    PURR_CHECK(!purr_grid_cache_holds(&cache, g.at, 0, 0, 0)); // The grid it held is gone
    purr_heap_flush(seven(2));
    purr_heap_run_leave(was);
    purr_heap_runs_join(seven(0));
    PURR_CHECK(!seven(2)->away && !seven(2)->held_count && !seven(1)->pending);

    // Run 1's blocks are its own again: the same grid made there takes no more of its heap
    purr_grid again = {0};
    was = purr_heap_run_enter(1u);
    grid_put(&again, 1, 2, 1, PURR_WHERE_RUN(PURR_IN_MATCH, 7u));
    grid_put(&again, 100, 3, 1, PURR_WHERE_RUN(PURR_IN_MATCH, 7u));
    grid_put(&again, -5, -70, 1, PURR_WHERE_RUN(PURR_IN_MATCH, 7u));
    purr_heap_flush(seven(1));
    purr_heap_run_leave(was);
    purr_heap_runs_join(seven(0));
    PURR_CHECK(seven(1)->most == ones && grid_cell(again, -5, -70) == 1);

    // Outside runs, a chunk it hasn't is made in its own heap, whichever run's that is
    const purr_handle twos = g.at;
    grid_put(&g, -300, 0, 18, IN_SEVEN);
    PURR_CHECK(g.at == twos && grid_cell(g, -300, 0) == 18 && seven(0)->pages == 0);

    // A parallel loop from run 3: its steps read the grid where it is, and its end makes the chunks they wrote in
    // run 3's heap, the grid moved there first
    purr_grid sized = {0};
    was = purr_heap_run_enter(1u);
    purr_grid_set(&sized, purr_grid_new(2u, 128, 64, 0), &grid_ints, PURR_WHERE_RUN(PURR_IN_MATCH, 7u));
    grid_put(&sized, 3, 4, 34, PURR_WHERE_RUN(PURR_IN_MATCH, 7u));
    purr_heap_flush(seven(1));
    purr_heap_run_leave(was);
    purr_heap_runs_join(seven(0));
    PURR_CHECK(purr_handle_where(sized.at) == SEVEN_RUN(1) && purr_grid_dir_of(sized)->records == 1u);
    was = purr_heap_run_enter(3u);
    purr_par_loop loop;
    const int32_t block[3] = {1, 1, 1}, offset[3] = {0, 0, 0};
    purr_par_begin(&loop, &sized, &grid_ints, PURR_WHERE_RUN(PURR_IN_MATCH, 7u), block, offset);
    PURR_CHECK(loop.tasks == 2u);
    purr_par_cache step = {{0, 0, 0}, NULL};
    *(int32_t *)purr_par_cell(&loop, &step, 70, 5, 0) = 75;
    *(int32_t *)purr_par_cell(&loop, &step, 3, 5, 0) = 35;
    purr_par_end(&loop);
    PURR_CHECK(purr_handle_where(sized.at) == SEVEN_RUN(3) && purr_grid_dir_of(sized)->records == 2u);
    PURR_CHECK(grid_cell(sized, 3, 4) == 34 && grid_cell(sized, 3, 5) == 35 && grid_cell(sized, 70, 5) == 75);
    purr_heap_flush(seven(3));
    purr_heap_run_leave(was);
    purr_heap_runs_join(seven(0));

    // Let go of outside runs: each through its own heap, and the owner's flush finds them
    purr_grid_release(&g, &grid_ints, IN_SEVEN);
    purr_grid_release(&again, &grid_ints, IN_SEVEN);
    purr_grid_release(&sized, &grid_ints, IN_SEVEN);
    PURR_CHECK(!g.at && !again.at && !sized.at && purr_heaps_pending(&world.heap));
    purr_heaps_flush(&world.heap);
    PURR_CHECK(!purr_heaps_pending(&world.heap));
    end_three(NULL, 0);
}

PURR_TEST(heap_runs_pages_keep_their_references_until_the_join)
{
    start_three();
    static fake_world snapshot;
    purr_text_set(&world.name, text("cat"), IN_SEVEN);
    purr_text_set(&world.title, text("captain"), IN_SEVEN);
    purr_heaps_copy(&snapshot.heap, &world.heap);
    const uint64_t before = purr_heaps_hash(0, &snapshot.heap);
    purr_page *shared = seven(0)->page[1];
    const uint32_t refs = shared->refs;
    PURR_CHECK(refs == 2u);

    // A run writes a block of the page: the heap gets a copy, and the page keeps the heap's reference, so a
    // thread that read it from the table a moment ago still sees a page that isn't the heap's to write
    const uint32_t was = purr_heap_run_enter(4u);
    purr_block_write(world.name.at)->b = 3u;
    PURR_CHECK(seven(0)->page[1] != shared && shared->refs == refs && seven(0)->retired_count == 1u);
    purr_block_write(world.title.at)->b = 7u; // The copy is the heap's own: written where it is
    PURR_CHECK(seven(0)->retired_count == 1u && seven(0)->page[1]->refs == 1u);
    purr_heap_run_leave(was);
    purr_heap_runs_join(seven(0));
    PURR_CHECK(shared->refs == 1u && seven(0)->retired_count == 0u);
    PURR_CHECK(purr_heaps_hash(0, &snapshot.heap) == before && reads(world.name, "cat"));
    PURR_CHECK(purr_heaps_pages_apart(&world.heap, &snapshot.heap) == 1u);
    fake_world *others[] = {&snapshot};
    end_three(others, 1);
}

PURR_TEST(heap_runs_copy_hash_and_pack_with_their_owner)
{
    start_three();
    static fake_world other, snapshot, back, base, back_base;
    uint32_t was = purr_heap_run_enter(6u);
    purr_text_set(&world.name, text("cat"), PURR_WHERE_RUN(PURR_IN_MATCH, 7u));
    purr_heap_run_leave(was);
    purr_text_set(&world.title, text("captain"), IN_NINE);
    // The same text in the owner's first heap is another world: a handle says the run
    purr_text_use(&other.heap, NULL);
    purr_text_set(&other.name, text("cat"), IN_SEVEN);
    purr_text_set(&other.title, text("captain"), IN_NINE);
    purr_text_use(&world.heap, NULL);
    const uint64_t hash = purr_heaps_hash(0, &world.heap);
    PURR_CHECK(hash != purr_heaps_hash(0, &other.heap) && purr_heaps_used(&world.heap) == purr_heaps_used(&other.heap));
    PURR_CHECK(purr_heaps_pages(&world.heap) == 2u);

    purr_heaps_copy(&snapshot.heap, &world.heap);
    PURR_CHECK(purr_heaps_hash(0, &snapshot.heap) == hash && purr_heaps_pages_apart(&world.heap, &snapshot.heap) == 0);
    PURR_CHECK(strcmp(purr_text_read(&snapshot.heap, world.name).ptr, "cat") == 0);

    const uint32_t packed = purr_heaps_packed_size(&world.heap);
    uint8_t *bytes = malloc(packed);
    purr_writer w = {bytes, packed, 0, false, false};
    purr_heaps_pack(&world.heap, &w);
    PURR_REQUIRE(!w.overflow && w.size == packed);
    purr_reader r = {bytes, packed, 0, false};
    PURR_REQUIRE(purr_heaps_unpack(&back.heap, &r) && r.at == packed);
    PURR_CHECK(purr_heaps_hash(0, &back.heap) == hash && strcmp(purr_text_read(&back.heap, world.name).ptr, "cat") == 0);
    r = (purr_reader){bytes, packed, 0, false};
    PURR_REQUIRE(purr_heaps_unpack(&back_base.heap, &r));
    free(bytes);
    purr_heaps_free(&back.heap);

    // A delta has the run's heap that changed, and the rest are the base's
    purr_heaps_copy(&base.heap, &world.heap);
    was = purr_heap_run_enter(6u);
    purr_text_set(&world.name, text("a cat with a longer name"), PURR_WHERE_RUN(PURR_IN_MATCH, 7u));
    purr_heap_flush(seven(6));
    purr_heap_run_leave(was);
    purr_heap_runs_join(seven(0));
    purr_delta_writer d;
    purr_delta_begin(&d, true, NULL, 0, 42);
    purr_heaps_pack_delta(&world.heap, &base.heap, &d);
    uint32_t size = 0;
    uint8_t *delta = purr_delta_end(&d, &size);
    purr_delta_reader in;
    uint64_t said = 0;
    PURR_REQUIRE(purr_delta_open(&in, delta, size, true, &said) && said == 42);
    PURR_REQUIRE(purr_heaps_unpack_delta(&back.heap, &back_base.heap, &in));
    PURR_CHECK(purr_heaps_hash(0, &back.heap) == purr_heaps_hash(0, &world.heap));
    PURR_CHECK(strcmp(purr_text_read(&back.heap, world.name).ptr, "a cat with a longer name") == 0);
    PURR_CHECK(strcmp(purr_text_read(&back.heap, world.title).ptr, "captain") == 0);
    PURR_CHECK(purr_heaps_pages_apart(&back.heap, &back_base.heap) == 2u); // Run 6's place it left and its new one
    PURR_CHECK(purr_heaps_of(&back.heap, 900u)->page[1] == purr_heaps_of(&back_base.heap, 900u)->page[1]); // Nine's is the base's
    free(delta);

    // A snapshot with no runs taken over one that has them leaves none
    purr_heaps_copy(&snapshot.heap, &other.heap);
    PURR_CHECK(purr_heaps_hash(0, &snapshot.heap) == purr_heaps_hash(0, &other.heap));
    fake_world *others[] = {&other, &snapshot, &back, &base, &back_base};
    end_three(others, 5);
}

// One owner's heap kept as it is (purr_heaps_keep), for reading what it held while the world's goes on: its
// blocks read through the fourth `where` (PURR_IN_VERIFIED), the other owners' not kept at all.
PURR_TEST(heaps_keep_one_owners_heap)
{
    start_three();
    static fake_world kept;
    memset(&kept, 0, sizeof kept);
    purr_text_set(&world.name, text("cat"), IN_SEVEN);
    purr_text_set(&world.title, text("captain"), IN_NINE);
    purr_heaps_flush(&world.heap);
    purr_heaps_keep(&kept.heap, &world.heap, 7u);
    PURR_CHECK(purr_heap_hash(0, purr_heaps_of(&kept.heap, 7u)) == purr_heap_hash(0, purr_heaps_of(&world.heap, 7u)));
    PURR_CHECK(purr_heaps_of(&kept.heap, 900u)->pages == 0 && purr_heaps_pages(&kept.heap) == 1u);
    // What a value read then names is the kept heap's block, whatever the world's becomes
    const purr_text was = {purr_confirmed(world.name.at)};
    purr_text_use_verified(&kept.heap);
    purr_text_set(&world.name, text("a longer cat than before"), IN_SEVEN);
    purr_text_set(&world.title, text("admiral"), IN_NINE);
    purr_heaps_flush(&world.heap);
    PURR_CHECK(reads(was, "cat") && reads(world.name, "a longer cat than before"));
    PURR_CHECK(strcmp(purr_text_read(&kept.heap, (purr_text){purr_handle_of(IN_SEVEN, purr_handle_offset(was.at))}).ptr, "cat") == 0);
    // Made the world's own, it's a copy
    purr_text copy = was;
    purr_text_own(&copy, IN_NINE);
    PURR_CHECK(purr_handle_where(copy.at) == IN_NINE && reads(copy, "cat"));
    purr_text_release(&copy, IN_NINE);
    // Kept again, it's the heap as it is now; freed, the world's pages are its own
    purr_heaps_keep(&kept.heap, &world.heap, 7u);
    const purr_text now = {purr_confirmed(world.name.at)};
    PURR_CHECK(reads(now, "a longer cat than before"));
    purr_text_use_verified(NULL);
    purr_heaps_free(&kept.heap);
    purr_text_set(&world.name, text("dog"), IN_SEVEN);
    PURR_CHECK(reads(world.name, "dog"));
    // A world with no heaps yet keeps nothing
    static fake_world empty;
    memset(&empty, 0, sizeof empty);
    purr_heaps_keep(&kept.heap, &empty.heap, 7u);
    PURR_CHECK(kept.heap.all == NULL);
    end_three(NULL, 0);
}


// ---------------------------------------------------------------------------
// Places (purr/heap.h): what a heap hands out goes in the lowest places that
// have room, so one that held much and holds little is small again, and where
// it puts a block depends on what it holds alone, so a copy, its bytes and a
// delta of it go on as it does.

static uint8_t *packed_heaps(const purr_heaps *hs, uint32_t *size)
{
    *size = purr_heaps_packed_size(hs);
    uint8_t *bytes = malloc(*size);
    purr_writer w = {bytes, *size, 0, false, false};
    purr_heaps_pack(hs, &w);
    PURR_CHECK(!w.overflow && w.size == *size);
    return bytes;
}

static bool same_packed(const purr_heaps *a, const purr_heaps *b)
{
    uint32_t a_size, b_size;
    uint8_t *a_bytes = packed_heaps(a, &a_size), *b_bytes = packed_heaps(b, &b_size);
    const bool same = a_size == b_size && memcmp(a_bytes, b_bytes, a_size) == 0;
    free(a_bytes);
    free(b_bytes);
    return same;
}

// `hs` read back from its bytes into `back` (empty).
static bool unpacks(const purr_heaps *hs, purr_heaps *back)
{
    uint32_t size = 0;
    uint8_t *bytes = packed_heaps(hs, &size);
    purr_reader r = {bytes, size, 0, false};
    const bool ok = purr_heaps_unpack(back, &r) && r.at == size;
    free(bytes);
    return ok;
}

// A delta of `now` from `base`, read back over `read_base` (the same heaps as `base`) into `back` (empty).
static bool delta_into(const purr_heaps *now, const purr_heaps *base, const purr_heaps *read_base, purr_heaps *back)
{
    purr_delta_writer d;
    purr_delta_begin(&d, base != NULL, NULL, 0, 42);
    purr_heaps_pack_delta(now, base, &d);
    uint32_t size = 0;
    uint8_t *delta = purr_delta_end(&d, &size);
    purr_delta_reader dr;
    uint64_t hash = 0;
    const bool ok = purr_delta_open(&dr, delta, size, base != NULL, &hash) && purr_heaps_unpack_delta(back, read_base, &dr);
    free(delta);
    return ok;
}

// A block's first bytes say which block it is.
static void fill_block(purr_heaps *hs, const uint64_t block, const uint32_t bytes, const uint32_t which)
{
    uint8_t *data = (uint8_t *)(purr_heap_write(purr_heaps_of(hs, 0u), block) + 1);
    for (uint32_t i = 0; i < bytes; i++) data[i] = (uint8_t)(which * 31u + i * 7u + 1u);
}

static bool block_filled(const purr_heaps *hs, const uint64_t block, const uint32_t bytes, const uint32_t which)
{
    const uint8_t *data = (const uint8_t *)(purr_heap_block(purr_heaps_of((purr_heaps *)(uintptr_t)hs, 0u), block) + 1);
    for (uint32_t i = 0; i < bytes; i++) {
        if (data[i] != (uint8_t)(which * 31u + i * 7u + 1u)) return false;
    }
    return true;
}

static bool block_zero(const purr_heaps *hs, const uint64_t block, const uint32_t bytes)
{
    const uint8_t *data = (const uint8_t *)(purr_heap_block(purr_heaps_of((purr_heaps *)(uintptr_t)hs, 0u), block) + 1);
    for (uint32_t i = 0; i < bytes; i++) {
        if (data[i]) return false;
    }
    return true;
}

static purr_heap *first_heap(purr_heaps *hs)
{
    return purr_heaps_of(hs, 0u);
}

static const uint32_t mixed_sizes[] = {24, 100, 1000, 4000, 9000, 40000, 24, 200};
#define MIXED_SIZES (sizeof mixed_sizes / sizeof mixed_sizes[0])

PURR_TEST(heap_that_held_much_and_holds_little_is_small_again)
{
    enum { BLOCKS = 3000, KEPT = 32 };
    purr_heaps hs = {0}, fresh = {0}, empty = {0};
    static uint64_t at[BLOCKS];
    for (uint32_t i = 0; i < BLOCKS; i++) {
        at[i] = purr_heap_alloc(first_heap(&hs), mixed_sizes[i % MIXED_SIZES]);
        fill_block(&hs, at[i], 24, i);
        if (i < KEPT) {
            PURR_REQUIRE(purr_heap_alloc(first_heap(&fresh), mixed_sizes[i % MIXED_SIZES]) == at[i]);
            fill_block(&fresh, at[i], 24, i);
        }
    }
    const uint32_t most_pages = purr_heaps_pages(&hs), most_packed = purr_heaps_packed_size(&hs);
    PURR_CHECK(most_pages > 1000u && most_packed > 1000u * 16384u);
    // A snapshot from then keeps every block
    purr_heaps before = {0};
    purr_heaps_copy(&before, &hs);
    const uint64_t before_hash = purr_heaps_hash(1, &before);

    // The ones made last let go of, the last first: what's left is what a heap that only ever had those has
    for (uint32_t i = BLOCKS; i-- > KEPT;) purr_heap_release(first_heap(&hs), at[i]);
    PURR_CHECK(purr_heaps_pages(&hs) == most_pages); // Released, not yet freed
    purr_heaps_flush(&hs);
    purr_heaps_settle(&hs);
    PURR_CHECK(purr_heaps_pages(&hs) == purr_heaps_pages(&fresh) && purr_heaps_gone(&hs) == 0);
    PURR_CHECK(purr_heaps_hash(1, &hs) == purr_heaps_hash(1, &fresh) && same_packed(&hs, &fresh));
    PURR_CHECK(purr_heaps_packed_size(&hs) < most_packed / 20u);
    for (uint32_t i = 0; i < KEPT; i++) PURR_CHECK(block_filled(&hs, at[i], 24, i));
    PURR_CHECK(purr_heaps_hash(1, &before) == before_hash);
    for (uint32_t i = 0; i < BLOCKS; i += 97u) PURR_CHECK(block_filled(&before, at[i], 24, i));

    // Taken again in another order, and let go of in any: the pages left are the few the kept blocks are in
    for (uint32_t i = KEPT; i < BLOCKS; i++) {
        at[i] = purr_heap_alloc(first_heap(&hs), mixed_sizes[(i * 7u) % MIXED_SIZES]);
        PURR_CHECK(block_zero(&hs, at[i], 24));
    }
    for (uint32_t i = KEPT; i < BLOCKS; i++) purr_heap_release(first_heap(&hs), at[(i * 1543u) % (BLOCKS - KEPT) + KEPT]);
    purr_heaps_flush(&hs);
    PURR_CHECK(purr_heaps_pages(&hs) == purr_heaps_pages(&fresh));
    PURR_CHECK(purr_heaps_packed_size(&hs) < most_packed / 20u);
    for (uint32_t i = 0; i < KEPT; i++) PURR_CHECK(block_filled(&hs, at[i], 24, i));

    // Everything let go of: an empty heap, as one that never had anything
    for (uint32_t i = 0; i < KEPT; i++) purr_heap_release(first_heap(&hs), at[i]);
    purr_heaps_flush(&hs);
    purr_heaps_settle(&hs);
    (void)first_heap(&empty);
    PURR_CHECK(first_heap(&hs)->pages == 0 && purr_heaps_pages(&hs) == 0 && first_heap(&hs)->taken == 0);
    PURR_CHECK(purr_heaps_hash(1, &hs) == purr_heaps_hash(1, &empty) && same_packed(&hs, &empty));
    PURR_CHECK(purr_heaps_hash(1, &before) == before_hash && block_filled(&before, at[0], 24, 0));
    // ...which hands out from its start again
    PURR_CHECK(purr_heap_alloc(first_heap(&hs), 24) == HEAP_FIRST);
    purr_heaps_free(&before);
    purr_heaps_free(&hs);
    purr_heaps_free(&fresh);
    purr_heaps_free(&empty);
}

PURR_TEST(heap_read_from_bytes_gives_back_the_pages_it_came_with)
{
    enum { BLOCKS = 2000 };
    purr_heaps hs = {0}, back = {0}, from_delta = {0};
    static uint64_t at[BLOCKS];
    for (uint32_t i = 0; i < BLOCKS; i++) {
        at[i] = purr_heap_alloc(first_heap(&hs), mixed_sizes[i % MIXED_SIZES]);
        fill_block(&hs, at[i], 24, i);
    }
    PURR_REQUIRE(unpacks(&hs, &back) && delta_into(&hs, NULL, NULL, &from_delta));
    PURR_CHECK(purr_heaps_hash(1, &back) == purr_heaps_hash(1, &hs) && purr_heaps_hash(1, &from_delta) == purr_heaps_hash(1, &hs));
    PURR_CHECK(purr_heaps_used(&back) == purr_heaps_used(&hs));
    purr_heaps *all[] = {&hs, &back, &from_delta};
    for (uint32_t k = 0; k < 3; k++) {
        for (uint32_t i = 10; i < BLOCKS; i++) purr_heap_release(first_heap(all[k]), at[i]);
        purr_heaps_flush(all[k]);
        purr_heaps_settle(all[k]);
    }
    PURR_CHECK(purr_heaps_pages(&hs) < 40u);
    for (uint32_t k = 1; k < 3; k++) {
        PURR_CHECK(purr_heaps_pages(all[k]) == purr_heaps_pages(&hs) && same_packed(all[k], &hs));
        PURR_CHECK(purr_heaps_hash(1, all[k]) == purr_heaps_hash(1, &hs));
        for (uint32_t i = 0; i < 10; i++) PURR_CHECK(block_filled(all[k], at[i], 24, i));
    }
    const uint64_t next = purr_heap_alloc(first_heap(&hs), 4000);
    PURR_CHECK(purr_heap_alloc(first_heap(&back), 4000) == next && purr_heap_alloc(first_heap(&from_delta), 4000) == next);
    purr_heaps_free(&hs);
    purr_heaps_free(&back);
    purr_heaps_free(&from_delta);
}

// The size class of a block with room for `bytes`.
static uint32_t class_of(const uint32_t bytes)
{
    uint32_t c = 0;
    while (((uint64_t)16 << c) < (uint64_t)bytes + sizeof(purr_block)) c++;
    return c;
}

// The block the policy says one of `bytes` is, worked out from what's at each place: in the lowest page of its
// class with one to spare (the last of its blocks freed, else the next it hasn't made), else in the lowest free
// place (the lowest run of them for a block of several), else at the end.
static uint64_t expected_block(const purr_heap *h, const uint32_t bytes)
{
    const uint32_t c = class_of(bytes);
    const uint32_t end = h->pages ? h->pages : 1u;
    if (c >= PURR_HEAP_SMALL) {
        const uint32_t count = 1u << (c - PURR_HEAP_SMALL);
        for (uint32_t i = 1; i < h->pages; i++) {
            uint32_t k = 0;
            while (k < count && i + k < h->pages && h->place[i + k].kind == PURR_PLACE_FREE) k++;
            if (k == count) return (uint64_t)i << PURR_HEAP_PAGE_SHIFT;
        }
        return (uint64_t)end << PURR_HEAP_PAGE_SHIFT;
    }
    for (uint32_t i = 1; i < h->pages; i++) {
        const purr_heap_place pl = h->place[i];
        if (pl.kind != 1u + c || pl.out == 1u << (PURR_HEAP_PAGE_SHIFT - c - 4u)) continue;
        const uint32_t index = pl.free ? pl.free - 1u : pl.made;
        return (uint64_t)i << PURR_HEAP_PAGE_SHIFT | (uint64_t)index << (c + 4u);
    }
    for (uint32_t i = 1; i < h->pages; i++) {
        if (h->place[i].kind == PURR_PLACE_FREE) return (uint64_t)i << PURR_HEAP_PAGE_SHIFT;
    }
    return (uint64_t)end << PURR_HEAP_PAGE_SHIFT;
}

// What holds of any heap once its blocks are freed: no page of a class's without a block out, the last place
// not free, a page at every place in use and none at a free one, and what's handed out the bytes of the blocks
// held.
static bool heap_holds_together(const purr_heap *h, const uint64_t taken)
{
    if (h->taken != taken || h->pages == 1u || (h->pages && h->place[h->pages - 1u].kind == PURR_PLACE_FREE)) return false;
    for (uint32_t i = 1; i < h->pages; i++) {
        const purr_heap_place pl = h->place[i];
        if (pl.kind - 1u < PURR_HEAP_SMALL && !pl.out) return false;
        if ((pl.kind == PURR_PLACE_FREE) != (h->page[i] == NULL)) return false;
    }
    return true;
}

PURR_TEST(heap_hands_out_the_lowest_places_and_its_copies_go_on_the_same)
{
    enum { MOST = 1500, STEPS = 24000, TWINS = 3 };
    static const uint32_t sizes[] = {0, 24, 200, 1000, 4000, 4000, 9000, 16368, 40000, 100000};
    purr_heaps hs = {0}, twins[TWINS] = {{0}}, kept = {0};
    static uint64_t at[MOST];
    static uint32_t which[MOST], size_of[MOST];
    uint32_t held = 0, state = 777u, most_pages = 0, least_after = UINT32_MAX;
    uint64_t taken = 0, kept_hash = 0;
    bool twinned = false;
    for (uint32_t step = 0; step < STEPS; step++) {
        state = state * 1664525u + 1013904223u;
        const uint32_t roll = state >> 8;
        // Waves: it fills, empties nearly, and fills again
        const bool grow = held == 0 || (held < MOST && ((step / 4000u) & 1u ? roll % 10u < 3u : roll % 10u < 7u));
        if (grow) {
            const uint32_t bytes = sizes[(roll >> 4) % (sizeof sizes / sizeof sizes[0])];
            const uint64_t expected = expected_block(first_heap(&hs), bytes);
            at[held] = purr_heap_alloc(first_heap(&hs), bytes);
            PURR_REQUIRE(at[held] == expected);
            for (uint32_t k = 0; twinned && k < TWINS; k++) PURR_REQUIRE(purr_heap_alloc(first_heap(&twins[k]), bytes) == at[held]);
            PURR_CHECK(block_zero(&hs, at[held], bytes));
            const uint32_t marked = bytes < 24u ? bytes : 24u;
            fill_block(&hs, at[held], marked, step);
            for (uint32_t k = 0; twinned && k < TWINS; k++) fill_block(&twins[k], at[held], marked, step);
            size_of[held] = (uint32_t)16 << class_of(bytes);
            taken += size_of[held];
            which[held++] = step;
        } else {
            const uint32_t i = (roll >> 4) % held;
            PURR_CHECK(block_filled(&hs, at[i], size_of[i] > 40u ? 24u : 0u, which[i]));
            purr_heap_release(first_heap(&hs), at[i]);
            for (uint32_t k = 0; twinned && k < TWINS; k++) purr_heap_release(first_heap(&twins[k]), at[i]);
            taken -= size_of[i];
            at[i] = at[--held];
            which[i] = which[held];
            size_of[i] = size_of[held];
        }
        if (step % 5u == 4u) { // A tick's end
            purr_heaps_flush(&hs);
            purr_heaps_settle(&hs);
            for (uint32_t k = 0; twinned && k < TWINS; k++) {
                purr_heaps_flush(&twins[k]);
                purr_heaps_settle(&twins[k]);
            }
            PURR_REQUIRE(heap_holds_together(first_heap(&hs), taken));
            if (purr_heaps_pages(&hs) > most_pages) most_pages = purr_heaps_pages(&hs);
            if (step > 6000u && (step / 4000u) & 1u && purr_heaps_pages(&hs) < least_after) least_after = purr_heaps_pages(&hs);
        }
        if (step % 1000u == 999u) {
            // Its twins again: a snapshot, its bytes read back, and a delta from the snapshot kept last read over
            // that snapshot's bytes. Each goes on as it does
            const uint64_t hash = purr_heaps_hash(1, &hs);
            for (uint32_t k = 0; twinned && k < TWINS; k++) {
                PURR_CHECK(purr_heaps_hash(1, &twins[k]) == hash && same_packed(&twins[k], &hs));
            }
            if (kept_hash) PURR_CHECK(purr_heaps_hash(1, &kept) == kept_hash);
            purr_heaps kept_back = {0};
            PURR_REQUIRE(!kept_hash || unpacks(&kept, &kept_back));
            for (uint32_t k = 0; k < TWINS; k++) purr_heaps_free(&twins[k]);
            purr_heaps_copy(&twins[0], &hs);
            PURR_REQUIRE(unpacks(&hs, &twins[1]));
            PURR_REQUIRE(delta_into(&hs, kept_hash ? &kept : NULL, kept_hash ? &kept_back : NULL, &twins[2]));
            purr_heaps_free(&kept_back);
            for (uint32_t k = 0; k < TWINS; k++) PURR_REQUIRE(purr_heaps_hash(1, &twins[k]) == hash);
            purr_heaps_copy(&kept, &hs);
            kept_hash = hash;
            twinned = true;
        }
    }
    // It grew, and gave back most of it when it held little
    PURR_CHECK(most_pages > 300u && least_after < most_pages / 4u);
    for (uint32_t i = 0; i < held; i++) PURR_CHECK(block_filled(&hs, at[i], size_of[i] > 40u ? 24u : 0u, which[i]));
    PURR_CHECK(purr_heaps_hash(1, &kept) == kept_hash);
    for (uint32_t k = 0; k < TWINS; k++) purr_heaps_free(&twins[k]);
    purr_heaps_free(&kept);
    purr_heaps_free(&hs);
}

// The bytes of a page in a heap's packed bytes: a class's page's free blocks as their numbers, then the blocks out.
static uint32_t page_packed(const purr_heap *h, const uint32_t at)
{
    const purr_heap_place pl = h->place[at];
    if (pl.kind - 1u >= PURR_HEAP_SMALL) return purr_heap_page_used(h, h->page[at]);
    return (uint32_t)(pl.made - pl.out) * 2u + ((uint32_t)pl.out << (pl.kind + 3u));
}

// One heap's bytes as purr_heap_pack has them, and where its places start in them.
static uint8_t *one_heap_bytes(const purr_heap *h, uint32_t *size, uint32_t *places_at)
{
    *size = purr_heap_packed_size(h);
    uint8_t *bytes = malloc(*size);
    purr_writer w = {bytes, *size, 0, false, false};
    purr_heap_pack(h, &w);
    PURR_CHECK(!w.overflow && w.size == *size);
    uint32_t pages_bytes = 0;
    for (uint32_t i = 1; i < h->pages; i++) {
        if (h->page[i] && h->page[i]->first == i) pages_bytes += page_packed(h, i);
    }
    *places_at = *size - pages_bytes - h->pages * (uint32_t)sizeof(purr_heap_place);
    return bytes;
}

static bool one_heap_unpacks(const uint8_t *bytes, const uint32_t size)
{
    purr_heap h = {0};
    purr_reader r = {bytes, size, 0, false};
    const bool ok = purr_heap_unpack(&h, &r) && r.at == size;
    if (ok) { // Whatever it took for a heap is one: blocks come and go in it
        uint64_t got[64];
        for (uint32_t i = 0; i < 64; i++) got[i] = purr_heap_alloc(&h, (i * 97u) % 5000u);
        for (uint32_t i = 0; i < 64; i += 2) purr_heap_release(&h, got[i]);
        purr_heap_flush(&h);
        purr_heap_settle(&h);
    }
    purr_heap_free(&h);
    return ok;
}

// How many of its spoilt bytes the test below tries: one thread does it all, so TSan has nothing to see in it, and all
// of them were six and a half of the suite's fourteen minutes there
#if defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define SPOILT_EACH 20u
#endif
#endif
#ifndef SPOILT_EACH
#define SPOILT_EACH 1u
#endif

PURR_TEST(heap_bytes_that_arent_a_heap_are_refused)
{
    purr_heaps hs = {0};
    purr_heap *h = first_heap(&hs);
    static uint64_t at[400];
    for (uint32_t i = 0; i < 400; i++) at[i] = purr_heap_alloc(h, mixed_sizes[i % MIXED_SIZES]);
    for (uint32_t i = 0; i < 399; i += 3) purr_heap_release(h, at[i]); // Free blocks in pages that stay
    purr_heap_flush(h);
    purr_heap_release(h, at[1]); // And two waiting to be freed
    purr_heap_release(h, at[4]);
    uint32_t size = 0, places_at = 0;
    uint8_t *bytes = one_heap_bytes(h, &size, &places_at);
    PURR_REQUIRE(one_heap_unpacks(bytes, size));
    uint8_t *spoilt = malloc(size);
    const uint32_t pages = h->pages;
    purr_heap_place *places = (purr_heap_place *)(void *)(spoilt + places_at);
    // A class's page with free blocks, and where its bytes are
    uint32_t paged = 0, bytes_at = places_at + pages * (uint32_t)sizeof(purr_heap_place), page_bytes_at = 0;
    for (uint32_t i = 1; i < pages; i++) {
        if (!h->page[i] || h->page[i]->first != i) continue;
        if (!paged && h->place[i].kind - 1u < PURR_HEAP_SMALL && h->place[i].free) {
            paged = i;
            page_bytes_at = bytes_at;
        }
        bytes_at += page_packed(h, i);
    }
    PURR_REQUIRE(paged && bytes_at == size);
    const purr_heap_place was = h->place[paged];
    uint32_t refused = 0, tried = 0;
#define SPOIL(change)                                                                                                  \
    do {                                                                                                               \
        memcpy(spoilt, bytes, size);                                                                                   \
        change;                                                                                                        \
        tried++;                                                                                                       \
        refused += !one_heap_unpacks(spoilt, size);                                                                    \
    } while (0)
    SPOIL(memcpy(spoilt + places_at - 4u, &(uint32_t){1u}, 4u));          // A heap of place 0 alone
    SPOIL(memcpy(spoilt + places_at - 4u, &(uint32_t){UINT32_MAX}, 4u)); // More places than bytes
    SPOIL(memcpy(spoilt + places_at - 4u, &(uint32_t){pages + 1u}, 4u)); // ...or one more
    SPOIL(places[0].kind = 1u);                                            // Place 0 a page
    SPOIL(places[paged].kind = (uint8_t)(PURR_HEAP_SMALL + 1u));           // No kind
    SPOIL(places[paged].kind = 14u);
    SPOIL(places[paged].kind = PURR_PLACE_MORE); // Another's place, alone
    SPOIL(places[paged].kind = 255u);
    SPOIL(places[paged].out = (uint16_t)(was.made + 1u)); // More out than made
    SPOIL(places[paged].out = 0u);                        // A page with none out
    SPOIL(places[paged].made = (uint16_t)((1u << PURR_HEAP_PAGE_SHIFT) / (16u << (was.kind - 1u)) + 1u));
    SPOIL(places[paged].free = (uint16_t)(was.made + 1u)); // A free block past what's made
    SPOIL(places[paged].free = 0u);                        // Free blocks with no list
    SPOIL(places[paged].shift = 1u);
    SPOIL(places[pages - 1u] = (purr_heap_place){0});                         // The last place free
    const purr_heap_place past = {PURR_PLACE_BLOCK, 12u, 0, 0, 0};
    SPOIL(places[paged] = past); // A block past the heap's end
    // Its free blocks' numbers: none, one past what's made, another first than its place's, one twice
    PURR_REQUIRE(was.made - was.out >= 2u);
    uint16_t second = 0;
    memcpy(&second, bytes + page_bytes_at + 2u, 2u);
    SPOIL(memcpy(spoilt + page_bytes_at, &(uint16_t){0}, 2u));
    SPOIL(memcpy(spoilt + page_bytes_at, &(uint16_t){(uint16_t)(was.made + 1u)}, 2u));
    SPOIL(memcpy(spoilt + page_bytes_at, &second, 2u));
    SPOIL(memcpy(spoilt + page_bytes_at + 2u, &(uint16_t){was.free}, 2u));
    // The blocks waiting to be freed: one past the heap's places, one not where a block starts, one that's free
    SPOIL(memcpy(spoilt + places_at - 12u, &(uint64_t){(uint64_t)pages << PURR_HEAP_PAGE_SHIFT}, 8u));
    SPOIL(memcpy(spoilt + places_at - 12u, &(uint64_t){at[4] + 16u}, 8u));
    SPOIL(memcpy(spoilt + places_at - 12u, &(uint64_t){((uint64_t)paged << PURR_HEAP_PAGE_SHIFT) + ((uint64_t)(was.free - 1u) << (was.kind + 3u))}, 8u));
    PURR_CHECK(refused == tried);
    // Cut anywhere
    bool cut_refused = true;
    for (uint32_t cut = 0; cut < size; cut += (cut < places_at + 64u ? 1u : 61u) * SPOILT_EACH) {
        purr_heap cut_heap = {0};
        purr_reader r = {bytes, cut, 0, false};
        cut_refused &= !purr_heap_unpack(&cut_heap, &r);
        purr_heap_free(&cut_heap);
    }
    PURR_CHECK(cut_refused);
    // Any bit at all: refused or a heap, and never anything else (ASan and the heap's own use say)
    uint32_t state = 99u;
    for (uint32_t i = 0; i < 3000u / SPOILT_EACH; i++) {
        memcpy(spoilt, bytes, size);
        state = state * 1664525u + 1013904223u;
        const uint32_t where = i % 2u ? places_at + (state >> 8) % (pages * (uint32_t)sizeof(purr_heap_place)) : (state >> 8) % size;
        spoilt[where] ^= (uint8_t)(1u << (state >> 4 & 7u));
        (void)one_heap_unpacks(spoilt, size);
    }
    // And a delta from nothing, spoilt the same way
    purr_delta_writer d;
    purr_delta_begin(&d, false, NULL, 0, 42);
    purr_heaps_pack_delta(&hs, NULL, &d);
    uint32_t delta_size = 0;
    uint8_t *delta = purr_delta_end(&d, &delta_size);
    for (uint32_t i = 0; i < 3000u / SPOILT_EACH; i++) {
        uint8_t *copy = malloc(delta_size);
        memcpy(copy, delta, delta_size);
        state = state * 1664525u + 1013904223u;
        copy[(state >> 8) % delta_size] ^= (uint8_t)(1u << (state >> 4 & 7u));
        purr_delta_reader dr;
        uint64_t hash = 0;
        purr_heaps back = {0};
        if (purr_delta_open(&dr, copy, delta_size, false, &hash) && purr_heaps_unpack_delta(&back, NULL, &dr)) {
            const uint64_t got = purr_heap_alloc(first_heap(&back), 100);
            purr_heap_release(first_heap(&back), got);
            purr_heaps_flush(&back);
        }
        purr_heaps_free(&back);
        free(copy);
    }
    free(delta);
#undef SPOIL
    free(spoilt);
    free(bytes);
    purr_heaps_free(&hs);
}

// ---------------------------------------------------------------------------
// Lines written (purr/page.h): where a page was written between the hash it
// had before and the one it has, for code that keeps something worked out
// from a few of its bytes (a projection's check of its rows' blocks).

#define LINES_PAGE (1u << PURR_HEAP_PAGE_SHIFT)

PURR_TEST(page_lines_say_where_it_was_written)
{
    // 64 lines of a page's size
    PURR_CHECK(purr_page_lines(LINES_PAGE, 0u, 1u) == 1u);
    PURR_CHECK(purr_page_lines(LINES_PAGE, 255u, 2u) == 3u);
    PURR_CHECK(purr_page_lines(LINES_PAGE, 256u, 256u) == 2u);
    PURR_CHECK(purr_page_lines(LINES_PAGE, LINES_PAGE / 2u, LINES_PAGE / 2u) == UINT64_MAX << 32);
    PURR_CHECK(purr_page_lines(LINES_PAGE, LINES_PAGE - 100u, 5000u) == UINT64_C(1) << 63);
    PURR_CHECK(purr_page_lines(LINES_PAGE, 0u, 0u) == 0u);
    PURR_CHECK(purr_page_lines(3000u, 0u, 1u) == PURR_PAGE_ALL_LINES); // Not a power of two: any write is all of it
    PURR_CHECK(purr_page_lines(32u, 0u, 1u) == PURR_PAGE_ALL_LINES);
    PURR_CHECK(purr_page_lines(32768u, 512u, 32u) == 2u);

    // A new page: nothing says what it was
    purr_page *p = purr_page_new(LINES_PAGE);
    uint8_t *data = purr_page_data(p);
    const uint64_t first = purr_page_hash(p, LINES_PAGE);
    PURR_CHECK(p->wrote == PURR_PAGE_ALL_LINES && !purr_page_same_since(p, p->before, 0u, 16u));
    PURR_CHECK(purr_page_same_since(p, first, 0u, LINES_PAGE) && !purr_page_same_since(p, first + 1u, 0u, 16u));

    // Written where it says, the rest is what it was
    purr_page_wrote(p, 1000u, 10u);
    data[1000] = 1;
    PURR_CHECK(!purr_page_same_since(p, first, 0u, 16u)); // Nothing's said until it's hashed again
    const uint64_t second = purr_page_hash(p, LINES_PAGE);
    PURR_CHECK(second != first && p->before == first && p->wrote == purr_page_lines(LINES_PAGE, 1000u, 10u));
    PURR_CHECK(purr_page_same_since(p, first, 0u, 768u) && !purr_page_same_since(p, first, 768u, 512u));
    PURR_CHECK(purr_page_same_since(p, first, 1280u, LINES_PAGE - 1280u) && purr_page_same_since(p, second, 0u, LINES_PAGE));
    PURR_CHECK(purr_page_lines_same_since(p, first, ~purr_page_lines(LINES_PAGE, 768u, 512u)));

    // A write that only makes it out of date says all of it
    data[5] = 9;
    p->hashed = UINT32_MAX;
    const uint64_t third = purr_page_hash(p, LINES_PAGE);
    PURR_CHECK(p->before == second && p->wrote == PURR_PAGE_ALL_LINES && !purr_page_same_since(p, second, 9000u, 16u));
    // ...and so does purr_page_dirty, which may say it of a page already said to be written somewhere
    purr_page_wrote(p, 64u, 1u);
    purr_page_dirty(p);
    data[9000] = 2;
    const uint64_t fourth = purr_page_hash(p, LINES_PAGE);
    PURR_CHECK(p->before == third && p->wrote == PURR_PAGE_ALL_LINES);
    // Hashed again for as many bytes: nothing changes
    PURR_CHECK(purr_page_hash(p, LINES_PAGE) == fourth && p->before == third);
    // Hashed for fewer, with nothing written: the bytes are those of the hash before
    const uint64_t shorter = purr_page_hash(p, LINES_PAGE / 2u);
    PURR_CHECK(shorter != fourth && p->before == fourth && p->wrote == 0u);

    // A copy has its source's hash and the lines written of it since, and those it doesn't copy
    purr_page_wrote(p, 4096u, 1u);
    data[4096] = 3;
    purr_page *copy = purr_page_copy(p, 1u, LINES_PAGE / 2u);
    PURR_CHECK(copy->hash == shorter && copy->written == (purr_page_lines(LINES_PAGE, 4096u, 1u) | (UINT64_MAX << 32)));
    purr_page_wrote(copy, 300u, 1u);
    ((uint8_t *)purr_page_data(copy))[300] = 4;
    (void)purr_page_hash(copy, LINES_PAGE);
    PURR_CHECK(copy->before == shorter && copy->wrote == (purr_page_lines(LINES_PAGE, 4096u, 1u) | purr_page_lines(LINES_PAGE, 300u, 1u)
                                                          | (UINT64_MAX << 32)));
    purr_page_release(copy, 1u);

    // Owned to write: where it says (purr_page_own_for), or all of it (purr_page_own), copied or not
    (void)purr_page_hash(p, LINES_PAGE);
    p->refs = 2u;
    purr_page *mine = purr_page_own_for(p, 1u, LINES_PAGE, 2048u, 100u);
    PURR_CHECK(mine != p && p->refs == 1u && mine->written == purr_page_lines(LINES_PAGE, 2048u, 100u));
    purr_page *again = purr_page_own_for(mine, 1u, LINES_PAGE, 8192u, 1u);
    PURR_CHECK(again == mine && mine->written == (purr_page_lines(LINES_PAGE, 2048u, 100u) | purr_page_lines(LINES_PAGE, 8192u, 1u)));
    PURR_CHECK(purr_page_own(mine, 1u, LINES_PAGE) == mine && mine->written == PURR_PAGE_ALL_LINES);
    purr_page_release(mine, 1u);
    p->refs = 2u;
    mine = purr_page_own(p, 1u, LINES_PAGE);
    PURR_CHECK(mine != p && mine->written == PURR_PAGE_ALL_LINES);
    purr_page_release(mine, 1u);

    // A copy written around bytes about to be written over: those, and what isn't kept
    (void)purr_page_hash(p, LINES_PAGE);
    p->refs = 2u;
    purr_page *around = purr_page_own_copy_around(p, 1u, 12000u, 1024u, 2048u);
    PURR_CHECK(around->written == (purr_page_lines(LINES_PAGE, 1024u, 2048u) | purr_page_lines(LINES_PAGE, 12000u, LINES_PAGE - 12000u)));
    purr_page_release(around, 1u);
    purr_page_release(p, 1u);
}

// What a test kept of each place of a heap (single places only): the hash its page had when the tick hashed it,
// the bytes in use then, and those bytes
typedef struct kept_place {
    uint64_t hash;
    uint32_t used;
    uint8_t bytes[LINES_PAGE];
} kept_place;

#define KEPT_PLACES 640u

// Every single place's page that hashes to what was kept of the place, now or the hash before, is the bytes kept
// there in every line it doesn't say was written in between (false where not): how many said some lines and not all
static uint32_t lines_hold(const purr_heap *h, const kept_place *kept, bool *held)
{
    uint32_t told = 0;
    for (uint32_t i = 1; i < h->pages && i < KEPT_PLACES; i++) {
        const purr_page *p = h->page[i];
        const kept_place *k = &kept[i];
        if (!p || p->first != i || p->size != LINES_PAGE || !k->hash) continue;
        uint64_t wrote;
        if (p->hash == k->hash) wrote = 0;
        else if (p->before == k->hash) wrote = p->wrote;
        else continue;
        if (wrote && wrote != PURR_PAGE_ALL_LINES) told++;
        const uint8_t *now = purr_page_data(p);
        for (uint32_t line = 0; line < 64u; line++) {
            const uint32_t from = line * (LINES_PAGE / 64u), to = from + LINES_PAGE / 64u < k->used ? from + LINES_PAGE / 64u : k->used;
            if (wrote >> line & 1u || from >= to) continue;
            if (memcmp(now + from, k->bytes + from, to - from) != 0) *held = false;
        }
    }
    return told;
}

// ...and keeps them as they are now (the heap hashed)
static void lines_keep(const purr_heap *h, kept_place *kept)
{
    for (uint32_t i = 1; i < KEPT_PLACES; i++) {
        const purr_page *p = i < h->pages ? h->page[i] : NULL;
        if (!p || p->first != i || p->size != LINES_PAGE) {
            kept[i].hash = 0;
            continue;
        }
        kept[i].hash = p->hash;
        kept[i].used = purr_heap_page_used(h, p);
        memcpy(kept[i].bytes, purr_page_data(p), LINES_PAGE);
    }
}

// The blocks a model of a world holds: their offsets and sizes
typedef struct lines_blocks {
    uint64_t at[1200];
    uint32_t bytes[1200];
    uint32_t count;
} lines_blocks;

static uint32_t lines_roll(uint32_t *state)
{
    *state = *state * 1664525u + 1013904223u;
    return *state >> 8;
}

// Writes `bytes` from `from` of a block's payload with numbers of `seed`
static void lines_fill(uint8_t *payload, const uint32_t from, const uint32_t bytes, const uint32_t seed)
{
    for (uint32_t i = 0; i < bytes; i++) payload[from + i] = (uint8_t)(seed * 131u + i * 17u + 3u);
}

PURR_TEST(heap_pages_say_which_lines_were_written)
{
    static const uint32_t sizes[] = {0, 8, 24, 40, 100, 200, 500, 1000, 3000, 8000, 16368, 40000};
    kept_place *kept = calloc(KEPT_PLACES, sizeof *kept);
    static lines_blocks blocks, old_blocks;
    PURR_REQUIRE(kept != NULL);
    purr_heaps hs = {0}, snapshot = {0}, old = {0};
    blocks.count = old_blocks.count = 0;
    uint32_t state = 4242u, told = 0, copies_written = 0, ran = 0;
    bool held = true;
    for (uint32_t tick = 0; tick < 400u; tick++) {
        purr_heap *h = first_heap(&hs);
        const bool in_runs = tick % 7u == 3u;
        const uint32_t was = in_runs ? purr_heap_run_enter(1u) : 0u;
        for (uint32_t op = 0; op < 24u; op++) {
            const uint32_t roll = lines_roll(&state);
            const uint32_t what = roll % 10u;
            if (!in_runs && op == 12u && tick % 4u == 1u) {
                // In the middle of a tick: a snapshot (whose pages, written and not hashed since, the rest of the tick
                // copies), or a row's end, whose blocks let go are free for the next (its places' pages taken again)
                if (tick % 8u == 1u) purr_heaps_copy(&snapshot, &hs);
                else purr_heaps_flush(&hs);
            }
            if (!in_runs && (what < 3u || !blocks.count) && blocks.count < 1200u) { // A block
                const uint32_t bytes = sizes[(roll >> 4) % (sizeof sizes / sizeof sizes[0])];
                blocks.at[blocks.count] = purr_heap_alloc(h, bytes);
                blocks.bytes[blocks.count++] = bytes;
            } else if (!in_runs && what == 3u) { // One let go
                const uint32_t i = (roll >> 4) % blocks.count;
                purr_heap_release(h, blocks.at[i]);
                blocks.at[i] = blocks.at[--blocks.count];
                blocks.bytes[i] = blocks.bytes[blocks.count];
            } else if (!in_runs && what == 4u) { // Written over, as a big list's chunk is
                const uint32_t i = (roll >> 4) % blocks.count;
                if (!blocks.bytes[i]) continue;
                uint8_t *payload = (uint8_t *)(purr_heap_write_over(h, blocks.at[i], blocks.bytes[i]) + 1);
                lines_fill(payload, 0u, blocks.bytes[i], roll);
                copies_written++;
            } else { // A part of one written, through its start or a place inside it
                const uint32_t i = (roll >> 4) % blocks.count, bytes = blocks.bytes[i];
                if (!bytes) continue;
                const uint32_t from = (roll >> 2) % bytes, count = 1u + (roll >> 11) % (bytes - from < 64u ? bytes - from : 64u);
                const uint64_t inside = what == 9u ? (uint64_t)(from & ~15u) : 0u; // (Offsets in 16 bytes, past the header)
                uint8_t *at = (uint8_t *)purr_heap_write(h, blocks.at[i] + inside) - inside + sizeof(purr_block);
                lines_fill(at, from, count, roll);
                ran += in_runs;
            }
        }
        if (in_runs) {
            purr_heap_run_leave(was);
            purr_heap_runs_join(h);
        }
        purr_heaps_flush(&hs);
        purr_heaps_settle(&hs);
        // A snapshot shares its pages, so the next tick's writes copy them: taken before the hash too, so a copy
        // is of a page written since its hash
        if (tick % 3u == 0u) purr_heaps_copy(&snapshot, &hs);
        (void)purr_heaps_hash(0, &hs);
        if (tick % 3u != 0u) purr_heaps_copy(&snapshot, &hs);
        told += lines_hold(first_heap(&hs), kept, &held);
        PURR_REQUIRE(held);
        // Now and then the world is another that holds the same: read from its bytes, or a delta of it read over a
        // copy; or one from ticks before (a rollback), whose pages are older ones
        if (tick % 50u == 20u) {
            purr_heaps_free(&old);
            purr_heaps_copy(&old, &hs);
            old_blocks = blocks;
        } else if (tick % 50u == 35u) {
            purr_heaps_free(&hs);
            purr_heaps_copy(&hs, &old);
            blocks = old_blocks;
        } else if (tick % 50u == 40u) {
            purr_heaps back = {0};
            PURR_REQUIRE(unpacks(&hs, &back));
            purr_heaps_free(&hs);
            hs = back;
        } else if (tick % 50u == 45u) {
            purr_heaps back = {0};
            PURR_REQUIRE(delta_into(&hs, &snapshot, &snapshot, &back));
            purr_heaps_free(&hs);
            hs = back;
        }
        if (tick % 50u >= 35u && tick % 50u <= 45u && tick % 5u == 0u) {
            (void)purr_heaps_hash(0, &hs);
            told += lines_hold(first_heap(&hs), kept, &held);
            PURR_REQUIRE(held);
        }
        lines_keep(first_heap(&hs), kept);
    }
    // It said something of use most ticks
    PURR_CHECK(told > 2000u && copies_written > 100u && ran > 100u);
    purr_heaps_free(&hs);
    purr_heaps_free(&snapshot);
    purr_heaps_free(&old);
    free(kept);
}

// A page whose blocks all went, taken again in the same tick for a block of another place (purr_heap.dropped): its
// bytes are another page's, which it says of all of it
PURR_TEST(heap_page_taken_again_says_all_its_lines)
{
    purr_heaps hs = {0}, snapshot = {0};
    purr_heap *h = first_heap(&hs);
    const uint64_t kept_block = purr_heap_alloc(h, 3000);
    const uint64_t first = purr_heap_alloc(h, 1000), a = purr_heap_alloc(h, 1000); // (The second 1 KiB into its page)
    fill_block(&hs, a, 1000, 1);
    fill_block(&hs, kept_block, 3000, 2);
    (void)purr_heaps_hash(0, &hs);
    purr_heaps_copy(&snapshot, &hs);
    const purr_page *before = h->page[a >> PURR_HEAP_PAGE_SHIFT];
    const uint64_t kept = before->hash;
    // Its page is written (a copy, the world's own), then its one block goes: the page goes with it, kept for the next
    fill_block(&hs, a, 1000, 3);
    purr_heap_release(h, first);
    purr_heap_release(h, a);
    purr_heaps_flush(&hs);
    PURR_CHECK(h->dropped_count == 1u && !h->page[a >> PURR_HEAP_PAGE_SHIFT]);
    // ...which a block of another size takes, written where it is
    const uint64_t b = purr_heap_alloc(h, 100);
    PURR_CHECK(b >> PURR_HEAP_PAGE_SHIFT == a >> PURR_HEAP_PAGE_SHIFT && h->dropped_count == 0u);
    fill_block(&hs, b, 8, 4);
    (void)purr_heaps_hash(0, &hs);
    const purr_page *now = h->page[b >> PURR_HEAP_PAGE_SHIFT];
    PURR_CHECK(now->hash != kept);
    PURR_CHECK(now->before != kept || now->wrote == PURR_PAGE_ALL_LINES);
    // The block that was there isn't as it was, whatever lines a write said
    PURR_CHECK((a & (LINES_PAGE - 1u)) == 1024u && !purr_page_same_since(now, kept, 1024u, 1024u));
    purr_heaps_settle(&hs);
    purr_heaps_free(&hs);
    purr_heaps_free(&snapshot);
}

// Copying over an existing heap snapshot preserves shared pages, releases replaced ones, and handles growing,
// shrinking, and multi-place pages without leaking or corrupting references.
PURR_TEST(heap_copy_over_existing_handles_shared_replaced_and_multi_place_pages)
{
    purr_heaps a = {0}, b = {0};
    purr_heap *ha = first_heap(&a);
    const uint64_t s0 = purr_heap_alloc(ha, 100);
    const uint64_t big = purr_heap_alloc(ha, 40000); // Multi-place page (3+ places)
    const uint64_t s1 = purr_heap_alloc(ha, 200);
    fill_block(&a, s0, 100, 1);
    fill_block(&a, big, 40000, 2);
    fill_block(&a, s1, 200, 3);
    const uint64_t h0 = purr_heaps_hash(0, &a);

    purr_heaps_copy(&b, &a);
    PURR_CHECK(purr_heaps_hash(0, &b) == h0);
    // Copying again when pages are identical leaves refcounts exact (2 per place).
    purr_heaps_copy(&b, &a);
    PURR_CHECK(purr_heaps_hash(0, &b) == h0);
    const uint32_t big_p = (uint32_t)(big >> PURR_HEAP_PAGE_SHIFT);
    PURR_REQUIRE(ha->page[big_p] && ha->page[big_p] == first_heap(&b)->page[big_p]);

    // Mutate one small page and add more pages so `a` grows past `b`, then copy into `b`.
    fill_block(&a, s0, 100, 9);
    const uint64_t extra = purr_heap_alloc(ha, 50000);
    fill_block(&a, extra, 50000, 4);
    const uint64_t h1 = purr_heaps_hash(0, &a);
    purr_heaps_copy(&b, &a);
    PURR_CHECK(purr_heaps_hash(0, &b) == h1);
    PURR_CHECK(block_filled(&b, s0, 100, 9) && block_filled(&b, big, 40000, 2) && block_filled(&b, extra, 50000, 4));

    // Shrink `a` back down (releasing `extra` and `big`), then copy into `b` so `b`'s tail pages are released.
    purr_heap_release(ha, extra);
    purr_heap_release(ha, big);
    purr_heaps_flush(&a);
    purr_heaps_settle(&a);
    const uint64_t h2 = purr_heaps_hash(0, &a);
    purr_heaps_copy(&b, &a);
    PURR_CHECK(purr_heaps_hash(0, &b) == h2);
    PURR_CHECK(block_filled(&b, s0, 100, 9) && block_filled(&b, s1, 200, 3));

    purr_heaps_free(&a);
    purr_heaps_free(&b);
}

// A world's heaps are copied where either world ever used one: with many owners, of which few have anything, worlds copied
// to and fro have what the one they're a copy of has, also where it has less, and where the heap is a run's alone
PURR_TEST(heaps_of_many_owners_copied_to_and_fro)
{
    enum { WORLDS = 3, OWNERS = 21, MOST = 24 };
    static uint16_t slots[PURR_HEAP_IDS], ids[OWNERS];
    memset(slots, 0, sizeof slots);
    for (uint32_t i = 0; i < OWNERS; i++)
    {
        ids[i] = (uint16_t)(i * 190u);
        slots[ids[i]] = (uint16_t)i;
    }
    purr_heaps_shape(slots, ids, OWNERS);
    typedef struct had { uint64_t block; uint32_t id, bytes, which; } had;
    static had has[WORLDS][MOST];
    uint32_t count[WORLDS] = {0}, state = 88172645u;
    purr_heaps w[WORLDS] = {0};
    for (uint32_t step = 0; step < 6000u; step++)
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        const uint32_t k = state % WORLDS, what = (state >> 4) % 8u, from = (state >> 8) % WORLDS;
        if (what < 3u)
        {
            purr_heaps_copy(&w[k], &w[from]);
            memcpy(has[k], has[from], sizeof has[k]);
            count[k] = count[from];
            PURR_REQUIRE(purr_heaps_hash(0, &w[k]) == purr_heaps_hash(0, &w[from]));
        }
        else if (what < 5u && count[k] < MOST)
        {
            const uint32_t run = (state >> 12) % 4u ? 0u : 1u + (state >> 14) % (PURR_HEAP_RUNS - 1u);
            had *const one = &has[k][count[k]++];
            *one = (had){0, ids[(state >> 18) % OWNERS] | run << PURR_HEAP_ID_BITS, 8u + (state >> 24), step};
            one->block = purr_heap_alloc(purr_heaps_of(&w[k], one->id), one->bytes);
            memset(purr_heap_write(purr_heaps_of(&w[k], one->id), one->block) + 1, (int)(one->which & 255u), one->bytes);
        }
        else if (what == 5u && count[k])
        {
            const uint32_t at = (state >> 12) % count[k];
            purr_heap_release(purr_heaps_of(&w[k], has[k][at].id), has[k][at].block);
            has[k][at] = has[k][--count[k]];
            purr_heaps_flush(&w[k]);
        }
        else if (what == 6u)
            purr_heaps_settle(&w[k]);
        else if (what == 7u && (state >> 12) % 8u == 0u)
        {
            purr_heaps_free(&w[k]);
            count[k] = 0;
        }
        for (uint32_t i = 0; i < count[k]; i++)
        {
            const uint8_t *const at = (const uint8_t *)(purr_heap_block(purr_heaps_of(&w[k], has[k][i].id), has[k][i].block) + 1);
            PURR_REQUIRE(at[0] == (uint8_t)has[k][i].which && at[has[k][i].bytes - 1u] == (uint8_t)has[k][i].which);
        }
    }
    for (uint32_t k = 0; k < WORLDS; k++) purr_heaps_free(&w[k]);
    purr_heaps_shape(NULL, NULL, 1);
}
