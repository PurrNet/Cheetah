#include <stdlib.h>
#include <string.h>

#include "purr/resident.h"
#include "purr_test.h"

#if __has_feature(address_sanitizer)
#include <sanitizer/asan_interface.h>
#endif

// Resident state (purr/resident.h): the arena a library allocates from, what
// a commit keeps of it and what a restore brings back, and the field's own
// functions. No library here: the test stands in for one.

static purr_arena *arena_of(const char *name)
{
    purr_resident_kind k = {.name = name};
    return purr_resident_arena(purr_resident_register(&k));
}

static void fill(uint8_t *p, const size_t size, uint32_t dice)
{
    for (size_t i = 0; i < size; i++) {
        dice = dice * 1664525u + 1013904223u;
        p[i] = (uint8_t)(dice >> 24);
    }
}

static bool filled(const uint8_t *p, const size_t size, uint32_t dice)
{
    for (size_t i = 0; i < size; i++) {
        dice = dice * 1664525u + 1013904223u;
        if (p[i] != (uint8_t)(dice >> 24)) return false;
    }
    return true;
}

PURR_TEST(resident_arena_hands_out_aligned_blocks_and_takes_them_back)
{
    purr_arena *a = arena_of("blocks");
    const size_t sizes[] = {1, 40, 64, 65, 100, 1000, 4096, 8192, 8193, 16384, 100000, 1u << 20};
    void *blocks[12];
    for (int i = 0; i < 12; i++) {
        blocks[i] = purr_arena_alloc(a, sizes[i]);
        PURR_REQUIRE(blocks[i]);
        PURR_CHECK(purr_arena_holds(a, blocks[i]));
        PURR_CHECK(((uintptr_t)blocks[i] & 63u) == 0);
        if (sizes[i] > PURR_ARENA_PAGE / 2) PURR_CHECK(((uintptr_t)blocks[i] & (PURR_ARENA_PAGE - 1u)) == 0);
        fill(blocks[i], sizes[i], (uint32_t)i + 1u);
    }
    for (int i = 0; i < 12; i++) PURR_CHECK(filled(blocks[i], sizes[i], (uint32_t)i + 1u));
    const uint32_t used = purr_arena_pages(a);
    purr_arena_free(a, blocks[11], sizes[11]);
    PURR_CHECK(purr_arena_pages(a) < used);
    purr_arena_free(a, blocks[1], sizes[1]);
    void *again = purr_arena_alloc(a, 40);
    PURR_CHECK(again == blocks[1]);
    uint8_t *r = purr_arena_realloc(a, blocks[5], sizes[5], 5000);
    PURR_CHECK(filled(r, sizes[5], 6u));
    purr_arena_free(a, r, 5000);
    void *x = purr_arena_alloc(a, 3 * PURR_ARENA_PAGE), *y = purr_arena_alloc(a, 3 * PURR_ARENA_PAGE),
         *z = purr_arena_alloc(a, 3 * PURR_ARENA_PAGE);
    void *after = purr_arena_alloc(a, PURR_ARENA_PAGE);
    purr_arena_free(a, x, 3 * PURR_ARENA_PAGE);
    purr_arena_free(a, z, 3 * PURR_ARENA_PAGE);
    purr_arena_free(a, y, 3 * PURR_ARENA_PAGE);
    void *big = purr_arena_alloc(a, 9 * PURR_ARENA_PAGE);
    PURR_CHECK(big == x);
    purr_arena_free(a, big, 9 * PURR_ARENA_PAGE);
    purr_arena_free(a, after, PURR_ARENA_PAGE);
    PURR_CHECK(purr_arena_holds(a, purr_arena_user(a)));
}

PURR_TEST(resident_commits_what_was_touched_and_restores_it)
{
    purr_arena *a = arena_of("states");
    purr_resident r1 = {0}, r2 = {0}, r3 = {0};
    enum { N = 6 };
    uint8_t *blocks[N];
    for (int i = 0; i < N; i++) blocks[i] = purr_arena_alloc(a, 3000);
    for (int i = 0; i < N; i++) fill(blocks[i], 3000, 10u + (uint32_t)i);
    memcpy(purr_arena_user(a), "one", 4);
    purr_arena_commit(a, &r1, 1, 101);
    PURR_CHECK(r1.stamp == 1 && r1.digest == 101 && r1.kind == purr_resident_kind_of("states"));
    PURR_CHECK(purr_arena_stamp(a) == 1);
    PURR_CHECK(purr_arena_differs(a, &r1) == -1);
    PURR_REQUIRE(r1.pages && r1.pages->count == purr_arena_pages(a));

    purr_resident_copy(&r2, &r1);
    PURR_CHECK(r2.pages == r1.pages && r1.pages->refs == 2);

    fill(blocks[2], 3000, 99u);
    purr_arena_touch(a, blocks[2], 3000);
    memcpy(purr_arena_user(a), "two", 4);
    purr_arena_commit(a, &r1, 2, 102);
    PURR_CHECK(r1.pages != r2.pages && r2.pages->refs == 1 && r1.pages->refs == 1);
    PURR_CHECK(r2.stamp == 1 && r1.stamp == 2);
    PURR_CHECK(purr_arena_differs(a, &r1) == -1);
    uint32_t shared = 0, apart = 0;
    for (uint32_t p = 0; p < r2.pages->count; p++) {
        if (r1.pages->page[p] == r2.pages->page[p]) shared++;
        else apart++;
    }
    PURR_CHECK(apart == 2 && shared >= 1);

    blocks[4][7] ^= 1u;
    PURR_CHECK(purr_arena_differs(a, &r1) >= 1);
    blocks[4][7] ^= 1u;

    // A read-side operation may write scratch inside the arena. Its page
    // identity still matches, but an uncommitted write must be restored too.
    PURR_CHECK(purr_arena_is(a, &r1));
    blocks[4][7] ^= 1u;
    purr_arena_touch(a, &blocks[4][7], 1);
    PURR_CHECK(!purr_arena_is(a, &r1));
    purr_arena_restore(a, &r1);
    PURR_CHECK(filled(blocks[4], 3000, 14u));
    PURR_CHECK(purr_arena_is(a, &r1) && purr_arena_differs(a, &r1) == -1);

    purr_arena_restore(a, &r2);
    PURR_CHECK(purr_arena_stamp(a) == 1);
    PURR_CHECK(filled(blocks[2], 3000, 12u));
    PURR_CHECK(memcmp(purr_arena_user(a), "one", 4) == 0);
    PURR_CHECK(purr_arena_differs(a, &r2) == -1);
    purr_arena_restore(a, &r1);
    PURR_CHECK(filled(blocks[2], 3000, 99u));
    PURR_CHECK(memcmp(purr_arena_user(a), "two", 4) == 0);
    PURR_CHECK(purr_arena_differs(a, &r1) == -1);

    uint8_t *more = purr_arena_alloc(a, 5 * PURR_ARENA_PAGE);
    fill(more, 5 * PURR_ARENA_PAGE, 7u);
    purr_arena_commit(a, &r3, 3, 103);
    PURR_CHECK(r3.pages->count > r1.pages->count);
    purr_arena_restore(a, &r2);
    PURR_CHECK(purr_arena_pages(a) == r2.pages->count);
    purr_arena_restore(a, &r3);
    PURR_CHECK(filled(more, 5 * PURR_ARENA_PAGE, 7u));
    PURR_CHECK(purr_arena_differs(a, &r3) == -1);
    purr_arena_free(a, more, 5 * PURR_ARENA_PAGE);
    PURR_CHECK(purr_arena_pages(a) == r1.pages->count);

    purr_resident none = {0};
    purr_arena_restore(a, &none);
    PURR_CHECK(purr_arena_pages(a) == 1 && purr_arena_stamp(a) == 0);
    purr_resident_free(&r1);
    purr_resident_free(&r2);
    purr_resident_free(&r3);
    PURR_CHECK(!r1.pages && !r1.kind);
}

// A run of pages given back is nobody's: a state committed then has none of them, however they were touched, one
// from before has them still, and a block that takes them again is kept as any is.
PURR_TEST(resident_keeps_nothing_of_a_run_given_back)
{
    purr_arena *a = arena_of("given back");
    purr_resident r1 = {0}, r2 = {0}, r3 = {0};
    enum { BIG = 3 * PURR_ARENA_PAGE };
    uint8_t *big = purr_arena_alloc(a, BIG), *after = purr_arena_alloc(a, PURR_ARENA_PAGE);
    fill(big, BIG, 1u);
    fill(after, PURR_ARENA_PAGE, 2u);
    purr_arena_commit(a, &r1, 1, 1);
    purr_resident_copy(&r2, &r1);
    const uint32_t at = (uint32_t)((size_t)(big - (const uint8_t *)purr_arena_page_at(a, 0)) >> PURR_ARENA_PAGE_SHIFT);

    purr_arena_free(a, big, BIG);
    purr_arena_touch_all(a);
    purr_arena_commit_changed(a, &r2, 2, 2);
    for (uint32_t p = 0; p < r2.pages->count; p++) {
        PURR_CHECK(!r2.pages->page[p] == (p >= at && p < at + 3u));
        PURR_CHECK(r1.pages->page[p]);
    }
    PURR_CHECK(purr_arena_is(a, &r2) && purr_arena_differs(a, &r2) == -1);

    purr_resident_copy(&r3, &r2);
    uint8_t *again = purr_arena_alloc(a, BIG);
    PURR_CHECK(again == big);
    fill(again, BIG, 3u);
    purr_arena_commit_changed(a, &r3, 3, 3);

    purr_arena_restore(a, &r1);
    PURR_CHECK(filled(big, BIG, 1u) && filled(after, PURR_ARENA_PAGE, 2u));
    purr_arena_restore(a, &r2);
    PURR_CHECK(purr_arena_is(a, &r2) && filled(after, PURR_ARENA_PAGE, 2u));
    purr_arena_restore(a, &r3);
    PURR_CHECK(filled(again, BIG, 3u) && purr_arena_differs(a, &r3) == -1);
    purr_resident none = {0};
    purr_arena_restore(a, &none);
    purr_resident_free(&r1);
    purr_resident_free(&r2);
    purr_resident_free(&r3);
}

PURR_TEST(resident_keeps_a_block_out_of_what_touches_everything)
{
    purr_arena *a = arena_of("kept");
    purr_resident r1 = {0}, r2 = {0};
    enum { BIG = 3 * PURR_ARENA_PAGE + 100 };
    uint8_t *big = purr_arena_alloc(a, BIG), *small = purr_arena_alloc(a, 3000), *other = purr_arena_alloc(a, BIG);
    fill(big, BIG, 1u);
    fill(small, 3000, 2u);
    fill(other, BIG, 3u);
    purr_arena_commit(a, &r1, 1, 1);
    purr_resident_copy(&r2, &r1);

    // All but the big one: a small one shares its page, and can't be kept
    purr_arena_keep(a, big, BIG);
    purr_arena_keep(a, small, 3000);
    purr_arena_touch_all(a);
    PURR_CHECK(purr_arena_touched(a) == purr_arena_pages(a) - 4u);
    purr_arena_commit(a, &r1, 2, 2);
    const uint32_t at = (uint32_t)((size_t)(big - (const uint8_t *)purr_arena_page_at(a, 0)) >> PURR_ARENA_PAGE_SHIFT);
    for (uint32_t p = 0; p < r1.pages->count; p++) PURR_CHECK((r1.pages->page[p] == r2.pages->page[p]) == (p >= at && p < at + 4u));
    PURR_CHECK(purr_arena_differs(a, &r1) == -1);

    // It was for that once, and a page that was written goes with the rest
    purr_arena_touch_all(a);
    PURR_CHECK(purr_arena_touched(a) == purr_arena_pages(a));
    purr_arena_restore(a, &r1);
    big[PURR_ARENA_PAGE] ^= 1u;
    purr_arena_touch(a, big + PURR_ARENA_PAGE, 1);
    purr_arena_keep(a, big, BIG);
    purr_arena_touch_all(a);
    PURR_CHECK(purr_arena_touched(a) == purr_arena_pages(a) - 3u);
    purr_arena_commit(a, &r1, 3, 3);
    PURR_CHECK(purr_arena_differs(a, &r1) == -1);
    purr_resident none = {0};
    purr_arena_restore(a, &none);
    purr_resident_free(&r1);
    purr_resident_free(&r2);
}

PURR_TEST(resident_tables_are_shared_until_a_commit)
{
    purr_arena *a = arena_of("shares");
    purr_resident r = {0}, s = {0}, t = {0};
    uint8_t *b = purr_arena_alloc(a, 100);
    fill(b, 100, 1u);
    purr_arena_commit(a, &r, 1, 1);
    purr_resident_copy(&s, &r);
    purr_resident_copy(&t, &r);
    PURR_CHECK(r.pages->refs == 3);
    fill(b, 100, 2u);
    purr_arena_touch(a, b, 100);
    purr_arena_commit(a, &r, 2, 2);
    PURR_CHECK(s.pages->refs == 2 && r.pages->refs == 1);
    purr_resident_free(&s);
    PURR_CHECK(t.pages->refs == 1);
    purr_resident_copy(&t, &r);
    PURR_CHECK(r.pages->refs == 2);
    purr_arena_restore(a, &t);
    PURR_CHECK(filled(b, 100, 2u));
    purr_resident_free(&t);
    purr_resident_free(&r);
}

static int packed_calls;

static void stand_in_pack(void *context, const purr_resident *r, purr_writer *w)
{
    (void)context;
    packed_calls++;
    purr_write_u64(w, r->stamp * 10u);
    purr_write_bytes(w, "hello", 5);
}

static bool stand_in_unpack(void *context, purr_resident *r, purr_reader *rd, const uint32_t size)
{
    (void)context;
    if (size != 13) return false;
    const uint64_t n = purr_read_u64(rd);
    if (memcmp(purr_read_bytes(rd, 5), "hello", 5) != 0) return false;
    r->stamp = n / 10u;
    r->digest = 7;
    return true;
}

// A library with a pointer in its state: a list of blocks, each with the number of its place
typedef struct link {
    struct link *next;
    uint32_t number;
    uint8_t rest[20000];
} link;

// Its head is in the user bytes, which are aligned to 4 alone
static link **head_of(const purr_arena *a)
{
    return (link **)(((uintptr_t)purr_arena_user_read(a) + sizeof(link *) - 1u) & ~(uintptr_t)(sizeof(link *) - 1u));
}

// Restores `r` as such a library does, and gives the arena it's in
static purr_arena *go_to(const uint64_t kind, const purr_resident *r, uint32_t *restores)
{
    purr_arena *a = purr_resident_arena_for(kind, r);
    if (purr_arena_stamp(a) == r->stamp && purr_arena_is(a, r)) return a;
    ++*restores;
    if (!purr_arena_restore(a, r)) return a;
    purr_arena_range others[PURR_ARENAS_MOST];
    const uint32_t count = purr_arena_others(a, others);
    for (link **p = head_of(a); *p; p = &(*p)->next) {
        for (uint32_t i = 0; i < count; i++) {
            const size_t at = (size_t)((const uint8_t *)*p - (const uint8_t *)others[i].base);
            if (at < others[i].bytes) {
                *p = (link *)(void *)((uint8_t *)(uintptr_t)purr_arena_page_at(a, 0) + at);
                break;
            }
        }
    }
    return a;
}

static bool chain_is(const purr_arena *a, const uint32_t links)
{
    uint32_t n = 0;
    for (const link *l = *head_of(a); l; l = l->next, n++) {
        if (!purr_arena_holds(a, l) || l->number != links - n) return false;
    }
    return n == links;
}

static void add_link(purr_arena *a, purr_resident *r, const uint64_t stamp)
{
    link *l = purr_arena_alloc(a, sizeof *l);
    link **head = head_of(a);
    l->next = *head;
    l->number = *head ? (*head)->number + 1u : 1u;
    *head = l;
    purr_arena_touch(a, head, sizeof *head);
    purr_arena_commit(a, r, stamp, 0);
}

PURR_TEST(resident_states_asked_for_in_turn_each_have_an_arena)
{
    const uint64_t kind = purr_resident_kind_of("states"); // Another test's, as a process can have few
    purr_resident now = {0}, ahead = {0};
    uint32_t restores = 0;
    purr_resident_arenas_drop(kind);
    purr_arena *first = purr_resident_arena(kind);
    for (uint64_t s = 1; s <= 10; s++) add_link(first, &now, s);
    PURR_CHECK(purr_resident_arena_for(kind, &now) == first);

    // Further on, and back at the confirmed one: there's one arena until one of them is asked for again
    purr_resident_copy(&ahead, &now);
    add_link(first, &ahead, 100);
    PURR_CHECK(purr_resident_arenas(kind, NULL) == 1);
    uint64_t next = 200;
    for (int turn = 0; turn < 20; turn++) {
        purr_arena *a = go_to(kind, &now, &restores);
        PURR_CHECK(chain_is(a, 10));
        a = go_to(kind, &ahead, &restores);
        PURR_CHECK(chain_is(a, 11));
    }
    size_t bytes;
    PURR_CHECK(purr_resident_arenas(kind, &bytes) == 2);
    PURR_CHECK(bytes >= 2 * 11 * sizeof(link));
    PURR_CHECK(restores <= 4); // Then each is where it was

    // A state goes on in the other's arena, and back in its own, with its pointers into the one it's in
    for (int turn = 0; turn < 40; turn++) {
        purr_resident_copy(turn & 1 ? &now : &ahead, turn & 1 ? &ahead : &now);
        purr_resident *r = turn % 3 ? &now : &ahead;
        purr_arena *a = go_to(kind, r, &restores);
        const uint32_t links = (*head_of(a))->number;
        PURR_CHECK(chain_is(a, links));
        add_link(a, r, next++);
        PURR_CHECK(chain_is(a, links + 1u));
        PURR_CHECK(purr_arena_differs(a, r) == -1);
    }

    // One nothing asks for any more is let go of, and what it held goes elsewhere when it's asked for after all
    const uint32_t was = purr_resident_arenas(kind, NULL);
    PURR_CHECK(was >= 2);
    uint32_t links = 0;
    for (int i = 0; i < 5000 && purr_resident_arenas(kind, NULL) > 1; i++) links = (*head_of(go_to(kind, &now, &restores)))->number;
    PURR_CHECK(purr_resident_arenas(kind, &bytes) == 1);
    PURR_CHECK(chain_is(go_to(kind, &now, &restores), links));
    purr_arena *a = go_to(kind, &ahead, &restores);
    PURR_CHECK(chain_is(a, (*head_of(a))->number));

    // Another one each time, whose others have nothing left to point to
    purr_resident_arenas_test(0, true);
    const uint32_t before = restores;
    for (int i = 0; i < 30; i++) {
        purr_resident *r = i & 1 ? &now : &ahead;
        a = go_to(kind, r, &restores);
        PURR_CHECK(chain_is(a, (*head_of(a))->number));
        if (i % 5 == 4) add_link(a, r, next++);
    }
    PURR_CHECK(purr_resident_arenas(kind, NULL) == 1);
    PURR_CHECK(restores - before == 30);

    // Never more than there may be, and with nothing kept there's the first again
    purr_resident_arenas_test(1, false);
    for (int i = 0; i < 6; i++) go_to(kind, i & 1 ? &now : &ahead, &restores);
    PURR_CHECK(purr_resident_arenas(kind, NULL) == 1);
    purr_resident_arenas_test(0, false);
    purr_resident_arenas_drop(kind);
    PURR_CHECK(purr_resident_arenas(kind, NULL) == 1);
    PURR_CHECK(purr_arena_stamp(purr_resident_arena(kind)) == 0);
    a = go_to(kind, &now, &restores);
    PURR_CHECK(chain_is(a, (*head_of(a))->number));
    purr_resident_free(&now);
    purr_resident_free(&ahead);
}

PURR_TEST(resident_packs_through_its_kind)
{
    purr_resident_kind k = {.name = "packs", .pack = stand_in_pack, .unpack = stand_in_unpack};
    const uint64_t kind = purr_resident_register(&k);
    purr_resident r = {.kind = kind, .stamp = 4, .digest = 9};
    PURR_CHECK(purr_resident_packed_size(&r) == 8 + 4 + 13);
    uint8_t buf[64];
    purr_writer w = {buf, sizeof buf, 0, false, false};
    purr_resident_pack(&r, &w);
    PURR_CHECK(w.size == 25 && packed_calls == 1);
    purr_resident back = {0};
    purr_reader rd = {buf, w.size, 0, false};
    PURR_CHECK(purr_resident_unpack(&back, &rd));
    PURR_CHECK(back.kind == kind && back.stamp == 4 && back.digest == 7 && rd.at == w.size);
    purr_resident_kind again = {.name = "packs"};
    PURR_CHECK(purr_resident_register(&again) == kind);
    purr_resident none = {0};
    PURR_CHECK(purr_resident_packed_size(&none) == 12);
    w.size = 0;
    purr_resident_pack(&none, &w);
    rd = (purr_reader){buf, w.size, 0, false};
    PURR_CHECK(purr_resident_unpack(&back, &rd) && back.kind == 0);
    rd = (purr_reader){buf, 3, 0, false};
    PURR_CHECK(!purr_resident_unpack(&back, &rd));
}

PURR_TEST(resident_registry_is_adopted_with_its_arenas)
{
    purr_arena *a = arena_of("kept");
    purr_residents table = {0};
    purr_residents_adopt(&table);
    PURR_CHECK(purr_resident_arena(purr_resident_kind_of("kept")) == a);
    bool there = false;
    for (int i = 0; i < PURR_RESIDENT_KINDS; i++) there = there || table.arena[i] == a;
    PURR_CHECK(there);
    memset(&table, 0, sizeof table);
    purr_residents_adopt(&table);
    PURR_CHECK(purr_resident_arena(purr_resident_kind_of("kept")) == a);
    purr_residents_release(&table);
    memset(&table, 0xa5, sizeof table);
    PURR_CHECK(purr_resident_arena(purr_resident_kind_of("kept")) == a);
}

static int relinks;
static purr_arena *relinked_as;

static void count_relink(void *context, purr_arena *a)
{
    (void)context;
    relinks++;
    relinked_as = a;
}

// A library is told to take an arena over when another build left what's in it, and not when the registry only moves to
// another local state: it has what it left there, and may have let go of it since
PURR_TEST(resident_arena_is_taken_over_only_from_another_build)
{
    const purr_resident_kind k = {.name = "states", .relink = count_relink}; // (Another test's kind)
    const uint64_t kind = purr_resident_register(&k);
    purr_arena *own = purr_resident_arena(kind);
    relinks = 0;
    purr_residents first = {0}, second = {0};
    purr_residents_adopt(&first);
    PURR_CHECK(purr_resident_arena(kind) == own);
    purr_residents_adopt(&second);
    PURR_CHECK(purr_resident_arena(kind) == own);
    purr_residents_release(&second);
    purr_residents_adopt(&second); // With its arenas in it, as a match's own is once frames of another tick had theirs
    PURR_CHECK(purr_resident_arena(kind) == own);
    PURR_CHECK(relinks == 0);

    // A registry with another arena in it, as the host hands the next build
    purr_residents theirs = second;
    purr_arena *left = arena_of("kept");
    for (int i = 0; i < PURR_RESIDENT_KINDS; i++) {
        if (theirs.arena[i] == own) theirs.arena[i] = left;
    }
    purr_residents_adopt(&theirs);
    PURR_CHECK(purr_resident_arena(kind) == left && relinks == 1 && relinked_as == left);
    PURR_CHECK(purr_resident_arena(kind) == left && relinks == 1);
    // ...and one that's emptied before anything asked for it has nothing to take over
    purr_residents_adopt(&second);
    purr_resident_arenas_drop(kind);
    PURR_CHECK(purr_resident_arena(kind) == own && relinks == 1);
    purr_residents_release(&theirs);
    purr_residents_release(&second);
    purr_residents_release(&first);
    arena_of("states");
}

#if __has_feature(address_sanitizer)
// What an arena doesn't hold can't be read: the sanitizer says so where the system has zeros there
PURR_TEST(resident_arena_let_go_of_is_out_of_reach)
{
    purr_arena *a = arena_of("states");
    const uint64_t kind = purr_resident_kind_of("states");
    purr_resident_arenas_drop(kind);
    uint8_t *block = purr_arena_alloc(a, 3u * PURR_ARENA_PAGE);
    PURR_CHECK(!__asan_region_is_poisoned(block, 3u * PURR_ARENA_PAGE));
    PURR_CHECK(__asan_address_is_poisoned((const uint8_t *)purr_arena_page_at(a, 0) + ((size_t)64 << 20) - 1u));
    purr_resident_arenas_drop(kind);
    PURR_CHECK(__asan_address_is_poisoned(block) && __asan_address_is_poisoned(block + 3u * PURR_ARENA_PAGE - 1u));
    block = purr_arena_alloc(a, 3u * PURR_ARENA_PAGE);
    PURR_CHECK(!__asan_region_is_poisoned(block, 3u * PURR_ARENA_PAGE));
    purr_resident_arenas_drop(kind);
}
#endif

static bool registered(const purr_residents *t, const purr_arena *a)
{
    for (int i = 0; i < PURR_RESIDENT_KINDS; i++) {
        if (t->arena[i] == a) return true;
    }
    return false;
}

// A match paused before its first tick is shown by frames with a local state of their own (platform/src/embed.c). An
// arena first made there is the match's as well: the next build of the game is handed the match's registry, and one
// made again there would be at another address than the one the match's pages point into.
// (Kinds that tests above name, and none made an arena for)
PURR_TEST(resident_registry_under_another_has_what_is_made_meanwhile)
{
    purr_residents match = {0}, shown = {0};
    purr_residents_adopt(&match);
    purr_residents_adopt(&shown);
    const purr_arena *meanwhile = purr_resident_arena(purr_resident_kind_of("packs"));
    PURR_CHECK(registered(&match, meanwhile) && registered(&shown, meanwhile));
    purr_residents_release(&shown);
    memset(&shown, 0xa5, sizeof shown);
    const purr_arena *after = purr_resident_arena(purr_resident_kind_of("digest-cache"));
    PURR_CHECK(registered(&match, after) && registered(&match, meanwhile));
    // Let go of first, the one under it isn't written again
    memset(&shown, 0, sizeof shown);
    purr_residents_adopt(&shown);
    purr_residents_release(&match);
    PURR_CHECK(registered(&shown, after) && registered(&shown, meanwhile));
    purr_residents_release(&shown);
    PURR_CHECK(purr_resident_arena(purr_resident_kind_of("packs")) == meanwhile);
}

static void pack_arena_value(void *context, const purr_resident *r, purr_writer *w)
{
    purr_arena *a = context;
    purr_arena_restore(a, r);
    uint64_t value;
    memcpy(&value, purr_arena_user(a), sizeof value);
    purr_write_u64(w, value);
}

PURR_TEST(resident_canonical_size_cache_keeps_the_state_it_sized)
{
    const uint64_t kind = purr_resident_kind_of("cache");
    purr_arena *a = purr_resident_arena(kind);
    const purr_resident_kind k = {.name = "cache", .pack = pack_arena_value, .context = a};
    purr_resident_register(&k);
    purr_resident r = {0};
    uint64_t value = 11;
    memcpy(purr_arena_user(a), &value, sizeof value);
    purr_arena_commit(a, &r, 1, value);
    PURR_CHECK(purr_resident_packed_size(&r) == 20);
    purr_resident_pages *sized = r.pages;
    PURR_CHECK(sized->refs == 2);

    value = 22;
    memcpy(purr_arena_user(a), &value, sizeof value);
    purr_arena_commit(a, &r, 1, value);
    PURR_CHECK(r.pages != sized);
    uint8_t bytes[20];
    purr_writer out = {bytes, sizeof bytes, 0, false, false};
    purr_resident_pack(&r, &out);
    purr_reader in = {bytes, out.size, 0, false};
    PURR_CHECK(purr_read_u64(&in) == kind);
    PURR_CHECK(purr_read_u32(&in) == sizeof value);
    PURR_CHECK(purr_read_u64(&in) == value && !in.failed);
    PURR_CHECK(r.pages->refs == 1);
    PURR_CHECK(purr_resident_packed_size(&r) == 20 && r.pages->refs == 2);
    const purr_resident empty = {0};
    out.size = 0;
    purr_resident_pack(&empty, &out);
    PURR_CHECK(out.size == 12 && r.pages->refs == 1);
    purr_resident_free(&r);
}

static void pack_digest(void *context, const purr_resident *r, purr_writer *w)
{
    (void)context;
    purr_write_u64(w, r->digest);
}

PURR_TEST(resident_canonical_size_cache_checks_the_digest_without_pages)
{
    const purr_resident_kind k = {.name = "digest-cache", .pack = pack_digest};
    purr_resident r = {.kind = purr_resident_register(&k), .stamp = 1, .digest = 11};
    PURR_CHECK(purr_resident_packed_size(&r) == 20);
    r.digest = 22;
    uint8_t bytes[20];
    purr_writer out = {bytes, sizeof bytes, 0, false, false};
    purr_resident_pack(&r, &out);
    purr_reader in = {bytes, out.size, 0, false};
    PURR_CHECK(purr_read_u64(&in) == r.kind);
    PURR_CHECK(purr_read_u32(&in) == sizeof r.digest);
    PURR_CHECK(purr_read_u64(&in) == 22 && !in.failed);
}

// ---------------------------------------------------------------------------
// The field in a delta (purr/resident.h). The stand-in's states are kept here by their stamps: a few sections of
// bytes each, written as the stamp, how many sections, each one's size and then their bytes, which is what its
// cuts are read from.

enum { STATES = 16, PARTS = 3, PART_MOST = 40000 };

typedef struct stand_in_state {
    uint32_t size[PARTS];
    uint8_t bytes[PARTS][PART_MOST];
} stand_in_state;

static stand_in_state *states[STATES];
static int sectioned_packs, sectioned_unpacks;
static bool sectioned_cut = true; // Off: the bytes are one section

static uint64_t sectioned_digest(const stand_in_state *s)
{
    uint64_t h = PURR_HASH_START;
    for (int i = 0; i < PARTS; i++) h = purr_hash_more(purr_hash_more(h, &s->size[i], sizeof s->size[i]), s->bytes[i], s->size[i]);
    return purr_hash_end(h);
}

static void sectioned_pack(void *context, const purr_resident *r, purr_writer *w)
{
    (void)context;
    sectioned_packs++;
    const stand_in_state *s = states[r->stamp];
    purr_write_u64(w, r->stamp);
    purr_write_u32(w, PARTS);
    for (int i = 0; i < PARTS; i++) purr_write_u32(w, s->size[i]);
    for (int i = 0; i < PARTS; i++) purr_write_bytes(w, s->bytes[i], s->size[i]);
}

static bool sectioned_unpack(void *context, purr_resident *r, purr_reader *rd, const uint32_t size)
{
    (void)context;
    sectioned_unpacks++;
    const uint64_t stamp = purr_read_u64(rd);
    if (purr_read_u32(rd) != PARTS || rd->failed || stamp >= STATES) return false;
    stand_in_state *s = calloc(1, sizeof *s);
    uint64_t total = 12u + 4u * PARTS;
    for (int i = 0; i < PARTS; i++) {
        s->size[i] = purr_read_u32(rd);
        total += s->size[i];
        if (rd->failed || s->size[i] > PART_MOST) {
            free(s);
            return false;
        }
    }
    for (int i = 0; i < PARTS; i++) {
        const uint8_t *bytes = purr_read_bytes(rd, s->size[i]);
        if (!bytes && s->size[i]) {
            free(s);
            return false;
        }
        if (s->size[i]) memcpy(s->bytes[i], bytes, s->size[i]);
    }
    if (total != size) {
        free(s);
        return false;
    }
    // The state of that stamp, which is the one these bytes are of or isn't any this process has
    if (states[stamp] && sectioned_digest(states[stamp]) != sectioned_digest(s)) {
        free(s);
        return false;
    }
    if (states[stamp]) free(s);
    else states[stamp] = s;
    r->stamp = stamp;
    r->digest = sectioned_digest(states[stamp]);
    return true;
}

static uint32_t sectioned_cuts(void *context, const uint8_t *bytes, const uint32_t size, uint32_t *cuts, const uint32_t most)
{
    (void)context;
    if (!sectioned_cut || size < 12u + 4u * PARTS || most < PARTS) return 0;
    uint32_t at = 12u + 4u * PARTS;
    for (int i = 0; i < PARTS; i++) {
        uint32_t part;
        memcpy(&part, bytes + 12u + 4u * (uint32_t)i, sizeof part);
        cuts[i] = at;
        at += part;
    }
    return PARTS;
}

// (Under a name a test above has: a process has room for PURR_RESIDENT_KINDS of them, and each test registers
// the kind it means as it starts)
static uint64_t sectioned_kind(void)
{
    const purr_resident_kind k = {.name = "packs", .arena_bytes = 1u << 20, .pack = sectioned_pack,
                                  .unpack = sectioned_unpack, .cuts = sectioned_cuts};
    return purr_resident_register(&k);
}

// State `stamp`: three sections of bytes nothing packs smaller
static purr_resident sectioned(const uint64_t stamp, const uint32_t a, const uint32_t b, const uint32_t c, const uint32_t dice)
{
    free(states[stamp]);
    stand_in_state *s = states[stamp] = calloc(1, sizeof *s);
    const uint32_t size[PARTS] = {a, b, c};
    for (int i = 0; i < PARTS; i++) {
        s->size[i] = size[i];
        fill(s->bytes[i], size[i], dice + (uint32_t)i);
    }
    return (purr_resident){.kind = sectioned_kind(), .stamp = stamp, .digest = sectioned_digest(s)};
}

// ...and state `stamp` as state `from` is, for the test to change
static purr_resident sectioned_as(const uint64_t stamp, const uint64_t from)
{
    free(states[stamp]);
    states[stamp] = calloc(1, sizeof *states[stamp]);
    memcpy(states[stamp], states[from], sizeof *states[stamp]);
    return (purr_resident){.kind = sectioned_kind(), .stamp = stamp, .digest = sectioned_digest(states[stamp])};
}

static void sectioned_changed(purr_resident *r)
{
    r->digest = sectioned_digest(states[r->stamp]);
}

enum { DELTA_HEAD = 9 }; // A delta's flags and its world's hash, before the field

// A delta that holds the field alone: from a base both have, from what a receiver said it lacks, or from nothing
static uint8_t *field_delta(const purr_resident *r, const purr_resident *base, const uint8_t *need, const uint32_t need_size,
                            uint32_t *size)
{
    purr_delta_writer d;
    purr_delta_begin(&d, base != NULL, need, need_size, 0);
    purr_resident_pack_delta(r, need ? NULL : base, &d);
    return purr_delta_end(&d, size);
}

static bool field_from(purr_resident *r, const purr_resident *base, const uint8_t *delta, const uint32_t size)
{
    purr_delta_reader d;
    uint64_t hash;
    purr_resident_free(r);
    if (!purr_delta_open(&d, delta, size, base != NULL, &hash)) return false;
    return purr_resident_unpack_delta(r, base, &d) && d.bytes.at == size;
}

// What a receiver with `base` says it lacks of `r`, and how long the list it was asked with is
static uint32_t field_needs(const purr_resident *r, const purr_resident *base, uint8_t *runs, const uint32_t room, uint32_t *listed)
{
    purr_writer list = {.grows = true};
    purr_resident_hash_pages(r, &list);
    purr_needs n;
    purr_needs_begin(&n, list.data, list.size, runs, room);
    purr_resident_need_pages(base, &n);
    const uint32_t size = purr_needs_end(&n);
    PURR_CHECK(n.list.at == list.size && !n.list.failed); // All of the list is read, whatever is said of it
    if (listed) *listed = list.size;
    free(list.data);
    return size;
}

static bool same_state(const purr_resident *a, const purr_resident *b)
{
    return a->kind == b->kind && a->stamp == b->stamp && a->digest == b->digest;
}

PURR_TEST(resident_delta_from_nothing_is_the_state_packed_whole)
{
    const purr_resident r = sectioned(1, 9000, 20000, 20000, 100);
    uint8_t *whole = malloc(purr_resident_packed_size(&r));
    purr_writer w = {whole, purr_resident_packed_size(&r), 0, false, false};
    purr_resident_pack(&r, &w);
    uint32_t size;
    uint8_t *delta = field_delta(&r, NULL, NULL, 0, &size);
    PURR_CHECK(size == DELTA_HEAD + w.size && memcmp(delta + DELTA_HEAD, whole, w.size) == 0);
    purr_resident back = {0};
    PURR_CHECK(field_from(&back, NULL, delta, size) && same_state(&back, &r));
    free(delta);
    // From a base with no state, and from one with a state of another kind: whole too
    const purr_resident none = {0};
    const purr_resident other = {.kind = purr_resident_kind_of("digest-cache"), .stamp = 4, .digest = 9};
    delta = field_delta(&r, &none, NULL, 0, &size);
    PURR_CHECK(size == DELTA_HEAD + w.size && memcmp(delta + DELTA_HEAD, whole, w.size) == 0);
    PURR_CHECK(field_from(&back, &none, delta, size) && same_state(&back, &r));
    free(delta);
    delta = field_delta(&r, &other, NULL, 0, &size);
    PURR_CHECK(size == DELTA_HEAD + w.size && memcmp(delta + DELTA_HEAD, whole, w.size) == 0);
    PURR_CHECK(field_from(&back, &other, delta, size) && same_state(&back, &r));
    free(delta);
    // No state: the twelve bytes it packs as, from anything
    delta = field_delta(&none, &r, NULL, 0, &size);
    PURR_CHECK(size == DELTA_HEAD + 12u);
    PURR_CHECK(field_from(&back, &r, delta, size) && back.kind == 0 && back.pages == NULL);
    free(delta);
    free(whole);
}

static void pack_user_bytes(void *context, const purr_resident *r, purr_writer *w)
{
    purr_arena *a = context;
    sectioned_packs++;
    purr_arena_restore(a, r);
    purr_write_u64(w, r->stamp);
    purr_write_bytes(w, purr_arena_user_read(a), 64);
}

static bool unpack_user_bytes(void *context, purr_resident *r, purr_reader *rd, const uint32_t size)
{
    purr_arena *a = context;
    sectioned_unpacks++;
    const uint64_t stamp = purr_read_u64(rd);
    const uint8_t *bytes = purr_read_bytes(rd, 64);
    if (size != 72 || !bytes) return false;
    memcpy(purr_arena_user(a), bytes, 64);
    purr_arena_commit(a, r, stamp, purr_hash(bytes, 64));
    return true;
}

// A world at rest: its state is its base's, table and all, and the library is asked for nothing
PURR_TEST(resident_delta_from_a_base_with_the_state_has_none_of_it)
{
    const uint64_t kind = purr_resident_kind_of("cache"); // (The arena of a test above: see sectioned_kind)
    purr_arena *a = purr_resident_arena(kind);
    const purr_resident_kind k = {.name = "cache", .pack = pack_user_bytes, .unpack = unpack_user_bytes, .context = a};
    purr_resident_register(&k);
    purr_resident r = {0}, base = {0}, back = {0};
    uint8_t user[64];
    fill(user, sizeof user, 5);
    memcpy(purr_arena_user(a), user, sizeof user);
    purr_arena_commit(a, &r, 3, purr_hash(user, sizeof user));
    purr_resident_copy(&base, &r);
    const int packs = sectioned_packs, unpacks = sectioned_unpacks;
    uint32_t size;
    uint8_t *delta = field_delta(&r, &base, NULL, 0, &size);
    PURR_CHECK(size == DELTA_HEAD + 12u);
    PURR_CHECK(field_from(&back, &base, delta, size));
    PURR_CHECK(back.pages == base.pages && same_state(&back, &r));
    PURR_CHECK(sectioned_packs == packs && sectioned_unpacks == unpacks);
    // With no base to take it from, or one of no state, it's no delta of that base
    const purr_resident none = {0};
    PURR_CHECK(!field_from(&back, &none, delta, size));
    free(delta);

    // The same state in a table of its own (committed again, as a library that steps and changes nothing would):
    // compared by its bytes, which are the base's, and the reader keeps its base's pages without unpacking
    purr_arena_restore(a, &r);
    memcpy(purr_arena_user(a), user, sizeof user);
    purr_arena_commit(a, &r, 3, purr_hash(user, sizeof user));
    PURR_REQUIRE(r.pages != base.pages);
    const int before = sectioned_unpacks;
    delta = field_delta(&r, &base, NULL, 0, &size);
    PURR_CHECK(size < DELTA_HEAD + 40u);
    PURR_CHECK(field_from(&back, &base, delta, size));
    PURR_CHECK(back.pages == base.pages && same_state(&back, &r) && sectioned_unpacks == before);
    free(delta);

    // Another state: its bytes against the base's, and the reader's is a table of its own
    user[10] ^= 0x40;
    purr_arena_restore(a, &r);
    memcpy(purr_arena_user(a), user, sizeof user);
    purr_arena_commit(a, &r, 4, purr_hash(user, sizeof user));
    delta = field_delta(&r, &base, NULL, 0, &size);
    PURR_CHECK(size < DELTA_HEAD + 60u); // Where the whole is 84
    PURR_CHECK(field_from(&back, &base, delta, size));
    PURR_CHECK(back.pages != base.pages && same_state(&back, &r) && sectioned_unpacks == before + 1);
    PURR_CHECK(memcmp(purr_arena_user_read(a), user, sizeof user) == 0);
    free(delta);

    // A receiver whose world went its own way where its stamp and digest don't show: asked what it lacks, it
    // answers by its state's bytes, which aren't the sender's, and is sent the piece that differs
    purr_resident stray = {0};
    uint8_t astray[64];
    memcpy(astray, user, sizeof astray);
    astray[20] ^= 1u;
    purr_arena_restore(a, &r);
    memcpy(purr_arena_user(a), astray, sizeof astray);
    purr_arena_commit(a, &stray, r.stamp, r.digest);
    uint8_t runs[16];
    const uint32_t lacks = field_needs(&r, &stray, runs, sizeof runs, NULL);
    delta = field_delta(&r, &stray, runs, lacks, &size);
    PURR_CHECK(size > DELTA_HEAD + 12u + 64u);
    PURR_CHECK(field_from(&back, &stray, delta, size) && same_state(&back, &r));
    PURR_CHECK(memcmp(purr_arena_user_read(a), user, sizeof user) == 0);
    free(delta);
    // ...and a base both are taken to have, which says the same of itself: by its bytes too
    delta = field_delta(&r, &stray, NULL, 0, &size);
    PURR_CHECK(size > DELTA_HEAD + 12u);
    PURR_CHECK(field_from(&back, &stray, delta, size) && same_state(&back, &r));
    PURR_CHECK(memcmp(purr_arena_user_read(a), user, sizeof user) == 0);
    free(delta);
    purr_resident_free(&stray);
    purr_resident_free(&back);
    purr_resident_free(&base);
    purr_resident_free(&r);
}

// A state near its base's goes as what differs, each section against the base's section: one that grew leaves
// the ones after it what they were
PURR_TEST(resident_delta_from_a_base_both_have_is_what_differs_section_by_section)
{
    const purr_resident base = sectioned(1, 9000, 20000, 20000, 200);
    purr_resident r = sectioned_as(2, 1);
    stand_in_state *s = states[2];
    fill(s->bytes[1] + s->size[1], 10, 77); // Ten bytes more at the middle section's end
    s->size[1] += 10;
    s->bytes[2][12345] ^= 1u; // ...and a byte of the last
    sectioned_changed(&r);
    const uint32_t whole = purr_resident_packed_size(&r);
    uint32_t size;
    uint8_t *delta = field_delta(&r, &base, NULL, 0, &size);
    PURR_CHECK(size < 200u && whole > 49000u);
    purr_resident back = {0};
    PURR_CHECK(field_from(&back, &base, delta, size) && same_state(&back, &r));
    // It's a delta of that base and of no other
    const purr_resident other = sectioned(3, 9000, 20000, 20000, 300);
    PURR_CHECK(!field_from(&back, &other, delta, size));
    PURR_CHECK(!field_from(&back, NULL, delta, size));
    free(delta);

    // Bytes that are one section (a kind with no cuts): everything after the ten is another piece than the
    // base's in its place, and the delta is as long as that
    sectioned_cut = false;
    purr_resident flat = sectioned_as(4, 2);
    purr_resident flat_base = sectioned_as(5, 1);
    delta = field_delta(&flat, &flat_base, NULL, 0, &size);
    PURR_CHECK(size > 16000u);
    PURR_CHECK(field_from(&back, &flat_base, delta, size) && same_state(&back, &flat));
    free(delta);
    sectioned_cut = true;

    // A state the base has nothing of: every piece differs, and it's no longer than the whole by more than what
    // says where each piece ends
    delta = field_delta(&other, &base, NULL, 0, &size);
    PURR_CHECK(size < DELTA_HEAD + whole + whole / 100u);
    PURR_CHECK(field_from(&back, &base, delta, size) && same_state(&back, &other));
    free(delta);
}

// The base's bytes are kept from one delta to the next: a state after a state costs one call of the library's
PURR_TEST(resident_delta_keeps_the_last_states_bytes)
{
    purr_resident one = sectioned(1, 9000, 20000, 20000, 400);
    purr_resident two = sectioned_as(2, 1);
    states[2]->bytes[0][5] ^= 1u;
    sectioned_changed(&two);
    purr_resident three = sectioned_as(3, 2);
    states[3]->bytes[2][7] ^= 1u;
    sectioned_changed(&three);
    const purr_resident none = {0};
    uint8_t twelve[12];
    purr_writer w = {twelve, sizeof twelve, 0, false, false};
    purr_resident_pack(&none, &w); // Lets go of whatever the tests before left kept
    uint32_t size;
    int packs = sectioned_packs;
    free(field_delta(&two, &one, NULL, 0, &size));
    PURR_CHECK(sectioned_packs == packs + 2);
    free(field_delta(&three, &two, NULL, 0, &size));
    PURR_CHECK(sectioned_packs == packs + 3);
    free(field_delta(&three, &two, NULL, 0, &size)); // The same again: neither
    PURR_CHECK(sectioned_packs == packs + 3);
    // A list of a state's hashes, and then the delta of it for a receiver that lacks it: one
    purr_resident_pack(&none, &w);
    packs = sectioned_packs;
    uint8_t runs[64];
    const uint32_t lacks = field_needs(&three, &none, runs, sizeof runs, NULL);
    free(field_delta(&three, NULL, runs, lacks, &size));
    PURR_CHECK(sectioned_packs == packs + 1);
}

PURR_TEST(resident_delta_by_need_has_the_pieces_the_receiver_lacks)
{
    const purr_resident base = sectioned(1, 9000, 20000, 20000, 500);
    purr_resident r = sectioned_as(2, 1);
    stand_in_state *s = states[2];
    fill(s->bytes[1] + s->size[1], 10, 78);
    s->size[1] += 10;
    s->bytes[2][12345] ^= 1u;
    sectioned_changed(&r);
    const uint32_t whole = purr_resident_packed_size(&r);
    uint8_t runs[256];
    uint32_t listed, size;
    purr_resident back = {0};

    // A receiver with a state near it: the two pieces that differ, whole, and the section's size that changed
    uint32_t lacks = field_needs(&r, &base, runs, sizeof runs, &listed);
    // (The list: a hash for the state, one a section and one a piece, a section's last piece being what's left)
    PURR_CHECK(lacks > 0 && listed < 8u * (2u + 2u * (PARTS + 1u) + whole / PURR_RESIDENT_PIECE));
    uint8_t *delta = field_delta(&r, &base, runs, lacks, &size);
    PURR_CHECK(size > PURR_RESIDENT_PIECE && size < 2u * PURR_RESIDENT_PIECE + 200u);
    PURR_CHECK(field_from(&back, &base, delta, size) && same_state(&back, &r));
    free(delta);

    // An answer cut short says the rest is lacking: more goes, and the same state comes of it
    for (uint32_t cut = 0; cut < lacks; cut++) {
        uint32_t more;
        delta = field_delta(&r, &base, runs, cut, &more);
        PURR_CHECK(more >= size || cut == 0);
        PURR_CHECK(field_from(&back, &base, delta, more) && same_state(&back, &r));
        free(delta);
    }

    // A receiver that has the state, in a world of its own: it says so by its bytes, and the delta has none of it
    const purr_resident twin = r;
    const int unpacks = sectioned_unpacks;
    lacks = field_needs(&r, &twin, runs, sizeof runs, NULL);
    delta = field_delta(&r, &twin, runs, lacks, &size);
    PURR_CHECK(size == DELTA_HEAD + 12u);
    PURR_CHECK(field_from(&back, &twin, delta, size) && same_state(&back, &r) && sectioned_unpacks == unpacks);
    free(delta);

    // A receiver with nothing of it: whole, as it goes with no base
    const purr_resident none = {0};
    lacks = field_needs(&r, &none, runs, sizeof runs, NULL);
    delta = field_delta(&r, &none, runs, lacks, &size);
    PURR_CHECK(size == DELTA_HEAD + whole);
    PURR_CHECK(field_from(&back, &none, delta, size) && same_state(&back, &r));
    free(delta);
    // ...and one whose state shares no piece with it, only the size of what comes before the sections: every
    // piece, each with where it ends
    const purr_resident other = sectioned(3, 7000, 21000, 19000, 600);
    lacks = field_needs(&r, &other, runs, sizeof runs, NULL);
    delta = field_delta(&r, &other, runs, lacks, &size);
    PURR_CHECK(size > whole - 100u && size < DELTA_HEAD + whole + whole / 100u);
    PURR_CHECK(field_from(&back, &other, delta, size) && same_state(&back, &r));
    free(delta);

    // No state to list: one byte, and nothing to say of it
    purr_writer list = {.grows = true};
    purr_resident_hash_pages(&none, &list);
    PURR_CHECK(list.size == 1);
    free(list.data);
    lacks = field_needs(&none, &base, runs, sizeof runs, NULL);
    delta = field_delta(&none, &base, runs, lacks, &size);
    PURR_CHECK(size == DELTA_HEAD + 12u && field_from(&back, &base, delta, size) && back.kind == 0);
    free(delta);
}

// A world's list goes on after a field's entries (the next field's, its heap's pages): what a receiver that has
// the state says of the region after it is what the sender reads for that region. The entries the receiver said
// nothing of (purr_needs_skip) take no answer, and the sender asks for none of them.
PURR_TEST(resident_delta_by_need_leaves_the_next_regions_answer_in_its_place)
{
    const purr_resident r = sectioned(1, 9000, 20000, 20000, 900);
    const purr_resident twin = r;
    static const char after[] = "what the list has after the state";
    purr_writer list = {.grows = true};
    purr_resident_hash_pages(&r, &list);
    purr_write_varint(&list, 1);
    purr_write_u64(&list, purr_hash(after, sizeof after));
    for (uint32_t has = 0; has < 2; has++) {
        uint8_t runs[64];
        purr_needs n;
        purr_needs_begin(&n, list.data, list.size, runs, sizeof runs);
        purr_resident_need_pages(&twin, &n);
        purr_needs_one(&n, after, (uint32_t)sizeof after - 1u + has); // Its bytes but the last, and its bytes
        const uint32_t lacks = purr_needs_end(&n);
        PURR_CHECK(n.list.at == list.size && !n.list.failed);
        purr_delta_writer d;
        purr_delta_begin(&d, true, runs, lacks, 0);
        purr_resident_pack_delta(&r, NULL, &d);
        PURR_CHECK(purr_delta_lacks(&d) == !has);
        uint32_t size;
        free(purr_delta_end(&d, &size));
    }
    free(list.data);
}

// Whatever a delta's bytes are, reading it is refused or gives the state that was sent, and takes no more memory
// than what was sent can fill
PURR_TEST(resident_delta_that_is_broken_is_refused)
{
    const purr_resident base = sectioned(1, 9000, 20000, 20000, 700);
    purr_resident r = sectioned_as(2, 1);
    states[2]->bytes[1][777] ^= 1u;
    states[2]->bytes[2][19999] ^= 0x80u;
    sectioned_changed(&r);
    uint8_t runs[256];
    const uint32_t lacks = field_needs(&r, &base, runs, sizeof runs, NULL);
    purr_resident back = {0};
    for (int by_need = 0; by_need < 2; by_need++) {
        uint32_t size;
        uint8_t *delta = by_need ? field_delta(&r, &base, runs, lacks, &size) : field_delta(&r, &base, NULL, 0, &size);
        PURR_REQUIRE(field_from(&back, &base, delta, size) && same_state(&back, &r));
        for (uint32_t cut = 0; cut < size; cut += 1u + cut / 16u) PURR_CHECK(!field_from(&back, &base, delta, cut));
        uint8_t *broken = malloc(size);
        for (uint32_t at = DELTA_HEAD; at < size; at += 1u + at / 64u) {
            memcpy(broken, delta, size);
            broken[at] ^= (uint8_t)(1u << (at % 8u));
            if (field_from(&back, &base, broken, size)) PURR_CHECK(same_state(&back, &r));
        }
        free(broken);
        free(delta);
    }

    // Sections that come to more than the kind's arena four times over, and more pieces than the delta has bytes
    // for: refused before anything is made of them
    const uint32_t sizes[2] = {0x7fffffffu, 3u << 20};
    for (int i = 0; i < 2; i++) {
        purr_delta_writer d;
        purr_delta_begin(&d, true, NULL, 0, 0);
        purr_write_u64(&d.bytes, r.kind);
        purr_write_u32(&d.bytes, UINT32_MAX - 1u);
        purr_write_u64(&d.bytes, 0);
        purr_delta_number(&d, 1);
        purr_delta_region(&d, &sizes[i], sizeof sizes[i], NULL, 0, false, 0);
        purr_delta_close(&d);
        purr_delta_close(&d);
        uint32_t size;
        uint8_t *delta = purr_delta_end(&d, &size);
        PURR_CHECK(!field_from(&back, &base, delta, size));
        free(delta);
    }
    purr_resident_free(&back);
}
