#include <stdio.h>
#include <string.h>

#include "purr/embed_game.h"
#include "purr/random.h"
#include "purr/table.h"
#include "purr_test.h"

PURR_TEST(embed_packet_places_use_complete_logical_keys_across_private_slots)
{
    purr_entities a = {0}, b = {0};
    const purr_entity ka = {0x12345678abcdef01ull, 0xfedcba9876543210ull};
    const purr_entity kb = {ka.birth ^ (1ull << 63), ka.lineage};
    PURR_REQUIRE(purr_entity_install(&a, ka));
    PURR_REQUIRE(purr_entity_install(&b, kb));
    PURR_CHECK(purr_entity_slot_index(&a, ka) == 0 && purr_entity_slot_index(&b, kb) == 0);
    purr_packet p = {0};
    purr_packet_begin(&p);
    purr_packet_entity_place(&p, ka, 2);
    purr_packet_entity_place(&p, kb, 9);
    PURR_CHECK(purr_packet_find_entity(&p, ka) == 2);
    PURR_CHECK(purr_packet_find_entity(&p, kb) == 9);
    purr_packet_entity_place(&p, ka, 7); // A later selected context replaces the same full key only.
    PURR_CHECK(purr_packet_find_entity(&p, ka) == 7 && p.entity_place_count == 2);
    purr_packet_entity_place(&p, (purr_entity){0}, 1);
    PURR_CHECK(purr_packet_find_entity(&p, (purr_entity){0}) == PURR_PACKET_NONE);
    for (uint32_t i = 0; i < 3000; i++) purr_packet_entity_place(&p, (purr_entity){5, (uint64_t)i + 1u}, i);
    for (uint32_t i = 0; i < 3000; i++) PURR_REQUIRE(purr_packet_find_entity(&p, (purr_entity){5, (uint64_t)i + 1u}) == i);
    const uint32_t capacity = p.entity_place_capacity;
    purr_packet_begin(&p);
    PURR_CHECK(p.entity_place_count == 0 && p.entity_place_capacity == capacity);
    PURR_CHECK(purr_packet_find_entity(&p, ka) == PURR_PACKET_NONE);
    purr_packet_free(&p);
    PURR_CHECK(p.entity_places == NULL && p.entity_place_capacity == 0);
    purr_entities_free(&a);
    purr_entities_free(&b);
}

// A writer that says its entities' places all at once has no map made until a place is asked for
PURR_TEST(embed_packet_places_of_rows_are_mapped_when_asked)
{
    purr_packet p = {0};
    for (int round = 0; round < 3; round++) {
        purr_packet_begin(&p);
        const uint32_t count = 500u + (uint32_t)round * 700u;
        uint8_t *rows = purr_packet_entity_rows(&p, count + 9u); // Nine more than are written, as a table's holes
        PURR_REQUIRE(rows == p.bytes + PURR_PACKET_HEADER);
        for (uint32_t i = 0; i < count; i++) {
            const purr_entity e = {(uint64_t)round + 3u, ((uint64_t)i + 1u) << 20};
            const uint32_t row[8] = {(uint32_t)e.birth, (uint32_t)(e.birth >> 32), (uint32_t)e.lineage, (uint32_t)(e.lineage >> 32),
                                     0u, PURR_PACKET_NONE, PURR_PACKET_NONE, 0u};
            memcpy(rows + (size_t)i * PURR_PACKET_ENTITY, row, sizeof row);
        }
        p.size -= 9u * PURR_PACKET_ENTITY;
        PURR_CHECK(p.size == PURR_PACKET_HEADER + count * PURR_PACKET_ENTITY);
        purr_packet_entities_placed(&p, count);
        PURR_CHECK(p.entity_place_count == 0); // Nothing asked, nothing made
        if (round == 1) continue;              // ...and a packet nobody asks leaves the map as it was
        PURR_CHECK(purr_packet_find_entity(&p, (purr_entity){0}) == PURR_PACKET_NONE && p.entity_place_count == 0);
        for (uint32_t i = 0; i < count; i++) {
            PURR_REQUIRE(purr_packet_find_entity(&p, (purr_entity){(uint64_t)round + 3u, ((uint64_t)i + 1u) << 20}) == i);
        }
        PURR_CHECK(p.entity_place_count == count);
        PURR_CHECK(purr_packet_find_entity(&p, (purr_entity){99, 1}) == PURR_PACKET_NONE);
        // One placed by itself after them is found with them
        purr_packet_entity_place(&p, (purr_entity){99, 1}, count);
        PURR_CHECK(purr_packet_find_entity(&p, (purr_entity){99, 1}) == count);
        // The last round's entities are another packet's
        if (round) PURR_CHECK(purr_packet_find_entity(&p, (purr_entity){3, 1u << 20}) == PURR_PACKET_NONE);
    }
    purr_packet_free(&p);
}

// The packet's places by a world's entity slots: none until the writer says, and none past the slots it made room for
PURR_TEST(embed_packet_places_by_slot)
{
    purr_packet p = {0};
    purr_packet_begin(&p);
    PURR_CHECK(purr_packet_slot_place(&p, 0) == PURR_PACKET_NONE);
    purr_packet_slots(&p, 100);
    PURR_REQUIRE(p.slot_count == 100 && p.slot_capacity >= 100);
    for (uint32_t i = 0; i < 100; i++) PURR_REQUIRE(purr_packet_slot_place(&p, i) == PURR_PACKET_NONE && p.slot_of_place[i] == UINT32_MAX);
    p.place_of_slot[42] = 7;
    p.slot_of_place[7] = 42;
    PURR_CHECK(purr_packet_slot_place(&p, 42) == 7);
    PURR_CHECK(purr_packet_slot_place(&p, 100) == PURR_PACKET_NONE && purr_packet_slot_place(&p, UINT32_MAX) == PURR_PACKET_NONE);
    purr_packet_begin(&p); // The next packet has none until it makes room again, and then none placed
    PURR_CHECK(purr_packet_slot_place(&p, 42) == PURR_PACKET_NONE);
    purr_packet_slots(&p, 5000);
    PURR_REQUIRE(p.slot_count == 5000);
    PURR_CHECK(purr_packet_slot_place(&p, 42) == PURR_PACKET_NONE && purr_packet_slot_place(&p, 4999) == PURR_PACKET_NONE);
    purr_packet_slots(&p, 0);
    PURR_CHECK(purr_packet_slot_place(&p, 0) == PURR_PACKET_NONE);
    purr_packet_free(&p);
    PURR_CHECK(p.place_of_slot == NULL && p.slot_of_place == NULL && p.slot_capacity == 0);
}

// An entity's slot by the place it is written at: the last packet's slot of that place is looked at first, and is
// never the answer for another entity, one that went, or a slot that changed hands
PURR_TEST(embed_packet_slot_by_the_last_packets_place)
{
    enum { MADE = 300 };
    purr_entities t = {0};
    purr_entity made[MADE];
    for (uint32_t i = 0; i < MADE; i++) made[i] = purr_entity_create(&t);
    purr_packet p = {0};
    purr_packet_begin(&p);
    purr_packet_slots(&p, purr_entity_slots_used(&t));
    PURR_CHECK(p.slot_hint_count == 0); // The first packet has no last one
    for (uint32_t n = 0; n < MADE; n++) {
        const uint32_t slot = purr_packet_slot_hinted(&p, &t, made[n], n);
        PURR_REQUIRE(slot == purr_entity_slot_index(&t, made[n]) && slot != UINT32_MAX);
        p.slot_of_place[n] = slot;
    }
    // The next packet's: what the last had, where its entities are the last one's
    purr_packet_begin(&p);
    purr_packet_slots(&p, purr_entity_slots_used(&t));
    PURR_REQUIRE(p.slot_hint_count == MADE && p.slot_count == MADE);
    for (uint32_t n = 0; n < MADE; n++) {
        PURR_REQUIRE(p.slot_hint[n] == purr_entity_slot_index(&t, made[n]) && p.slot_of_place[n] == UINT32_MAX);
        PURR_REQUIRE(purr_packet_slot_hinted(&p, &t, made[n], n) == p.slot_hint[n]);
    }
    // Another entity at a place, and a place past the last packet's: looked up
    PURR_CHECK(purr_packet_slot_hinted(&p, &t, made[7], 200) == purr_entity_slot_index(&t, made[7]));
    PURR_CHECK(purr_packet_slot_hinted(&p, &t, made[7], MADE + 50u) == purr_entity_slot_index(&t, made[7]));
    PURR_CHECK(purr_packet_slot_hinted(&p, &t, made[7], UINT32_MAX) == purr_entity_slot_index(&t, made[7]));
    // One that went has none, and the entity that takes its slot has it, at the place the other had or elsewhere
    PURR_REQUIRE(purr_entity_destroy(&t, made[40]));
    PURR_CHECK(purr_packet_slot_hinted(&p, &t, made[40], 40) == UINT32_MAX);
    const purr_entity came = purr_entity_create(&t);
    const uint32_t taken = purr_entity_slot_index(&t, came);
    PURR_CHECK(taken == p.slot_hint[40]); // (The slot the other had)
    PURR_CHECK(purr_packet_slot_hinted(&p, &t, came, 40) == taken && purr_packet_slot_hinted(&p, &t, came, 41) == taken);
    PURR_CHECK(purr_packet_slot_hinted(&p, &t, made[40], 40) == UINT32_MAX);
    // A packet that made no room (one outside a match) leaves the next with nothing to go by; a world that needs
    // more room than the packet has drops what the last had
    purr_packet_begin(&p);
    purr_packet_slots(&p, 0);
    purr_packet_begin(&p);
    purr_packet_slots(&p, purr_entity_slots_used(&t));
    PURR_CHECK(p.slot_hint_count == 0);
    PURR_CHECK(purr_packet_slot_hinted(&p, &t, made[3], 3) == purr_entity_slot_index(&t, made[3]));
    purr_packet_begin(&p);
    purr_packet_slots(&p, p.slot_capacity + 1u);
    PURR_CHECK(p.slot_hint_count == 0);
    purr_packet_free(&p);
    PURR_CHECK(p.slot_hint == NULL && p.slot_hint_count == 0);
    purr_entities_free(&t);
}

// Which pages of a world's slots the tick before has as they are (what a writer reads the tick before's value from
// the same row by): every page of a copy, until something of a page is written in either, and none with no tick before
PURR_TEST(embed_packet_slot_pages_the_tick_before_has)
{
    enum { PER = 1 << PURR_ENTITY_PAGE_SHIFT, MADE = 3 * PER + PER / 2 };
    purr_entities now = {0}, before = {0};
    static purr_entity made[MADE];
    for (uint32_t i = 0; i < MADE; i++) {
        made[i] = purr_entity_create(&now);
        purr_entity_set_location(&now, made[i], (purr_location){2, i});
        PURR_REQUIRE(purr_entity_slot_index(&now, made[i]) == i);
    }
    purr_packet p = {0};
    purr_packet_begin(&p);
    PURR_CHECK(p.slot_page_count == 0);
    purr_packet_slots_same(&p, &now, NULL); // No tick before: nothing is the same
    PURR_CHECK(p.slot_page_count == 0);
    purr_packet_slots_same(&p, &now, &before); // One that has nothing
    PURR_REQUIRE(p.slot_page_count == 4);
    for (uint32_t i = 0; i < 4; i++) PURR_CHECK(!p.slot_page_same[i]);
    purr_entities_copy(&before, &now);
    purr_packet_slots_same(&p, &now, &before);
    PURR_REQUIRE(p.slot_page_count == 4);
    for (uint32_t i = 0; i < 4; i++) PURR_CHECK(p.slot_page_same[i] && purr_entities_page_shared(&now, &before, i));
    PURR_CHECK(!purr_entities_page_shared(&now, &before, 4)); // A page neither has
    // An entity that snapped, one that moved to another row and one that went: each makes its own page the world's
    // alone, and leaves the others as they were
    purr_entity_snap(&now, made[PER + 5]);
    purr_packet_slots_same(&p, &now, &before);
    PURR_CHECK(p.slot_page_same[0] && !p.slot_page_same[1] && p.slot_page_same[2] && p.slot_page_same[3]);
    purr_entity_set_location(&now, made[2 * PER + 9], (purr_location){2, 7});
    purr_packet_slots_same(&p, &now, &before);
    PURR_CHECK(p.slot_page_same[0] && !p.slot_page_same[1] && !p.slot_page_same[2] && p.slot_page_same[3]);
    PURR_REQUIRE(purr_entity_destroy(&now, made[3]));
    purr_packet_slots_same(&p, &now, &before);
    PURR_CHECK(!p.slot_page_same[0] && !p.slot_page_same[1] && !p.slot_page_same[2] && p.slot_page_same[3]);
    // The tick before is written apart from the world too (a kept tick that a rollback changes)
    PURR_REQUIRE(purr_entity_destroy(&before, made[3 * PER + 1]));
    purr_packet_slots_same(&p, &now, &before);
    for (uint32_t i = 0; i < 4; i++) PURR_CHECK(!p.slot_page_same[i]);
    // A world copied again has them all again, and one more page once it grows into it; the first that comes takes the
    // slot of the one that went
    purr_entities_copy(&before, &now);
    for (uint32_t i = 0; i < PER; i++) purr_entity_create(&now);
    purr_packet_slots_same(&p, &now, &before);
    PURR_REQUIRE(p.slot_page_count == 5);
    PURR_CHECK(!p.slot_page_same[0] && p.slot_page_same[1] && p.slot_page_same[2] && !p.slot_page_same[3] && !p.slot_page_same[4]);
    purr_packet_begin(&p);
    PURR_CHECK(p.slot_page_count == 0);
    purr_packet_free(&p);
    PURR_CHECK(p.slot_page_same == NULL && p.slot_page_capacity == 0);
    purr_entities_free(&now);
    purr_entities_free(&before);
}

PURR_TEST(embed_packet_section_padding_is_clean_after_reuse)
{
    purr_packet p = {0};
    purr_packet_begin(&p);
    memset(purr_packet_grow(&p, 128, false), 0xff, 128);
    purr_packet_begin(&p);
    purr_packet_grow(&p, 1, false)[0] = 123;
    uint32_t *rows;
    uint8_t *values = purr_packet_section(&p, PURR_PACKET_COMPONENT, 7, 3, 5, &rows);
    for (unsigned i = 0; i < 3; i++) rows[i] = i;
    memset(values, 42, 15);
    const uint8_t *header = (const uint8_t *)rows - PURR_PACKET_SECTION;
    for (const uint8_t *at = p.bytes + PURR_PACKET_HEADER + 1; at < header; at++) PURR_CHECK(*at == 0);
    for (unsigned i = 20; i < PURR_PACKET_SECTION; i++) PURR_CHECK(header[i] == 0);
    for (unsigned i = 0; i < 4; i++) PURR_CHECK(values[-1 - (int)i] == 0);
    PURR_CHECK(p.size == (uint32_t)(values - p.bytes) + 15);
    purr_packet_free(&p);
}

// What a machine heard (purr_packet_heard), as a game's taps keep it and its packets carry it

// Event `n`, whose value is its number and a text of it
typedef struct heard_value { uint32_t n; uint32_t text; } heard_value;
static void hear(purr_packet_heard *h, const uint32_t n)
{
    if (!purr_packet_hears(h, n % 3u)) return;
    char text[32];
    const heard_value v = {n, purr_packet_text(&h->kept, text, (uint32_t)snprintf(text, sizeof text, "event %u", (unsigned)n))};
    purr_packet_hear(h, n % 3u, n % 2u, (purr_entity){1, n + 1u}, n, &v, sizeof v);
}
// A packet of what's kept, as the generated writer makes one
static void heard_packet(purr_packet_heard *h, purr_packet *p, const bool again)
{
    p->again = again;
    purr_packet_begin(p);
    purr_packet_heard_begin(h, p, true);
    purr_packet_heard_strings(h, p);
    purr_packet_text(p, "its own", 7);
    purr_packet_entity_place(p, (purr_entity){1, 5}, 40);
    purr_packet_heard_write(h, p, NULL);
    purr_packet_end(p, 1, true, 0, 0, 1.0f, 0);
}
// How many events `p` has, whether each of them is `are`'s, or without that the one after the last, from `first`, with its
// text, and the first `again` of them heard again; UINT32_MAX for one that isn't
static uint32_t heard_with(const purr_packet *p, const uint32_t first, const uint32_t *are, const uint32_t again)
{
    const uint8_t *events = NULL, *strings = NULL;
    for (uint32_t at = PURR_PACKET_HEADER, i = 0; i < p->sections; i++) {
        uint32_t head[6];
        memcpy(head, p->bytes + (at = (at + 7u) & ~7u), sizeof head);
        if (head[0] == PURR_PACKET_EVENTS) events = p->bytes + at;
        if (head[0] == PURR_PACKET_STRINGS) strings = p->bytes + at;
        at += PURR_PACKET_SECTION + head[4];
    }
    if (!events) return 0;
    uint32_t count, entries, at = PURR_PACKET_SECTION;
    memcpy(&count, events + 8, sizeof count);
    memcpy(&entries, strings + 8, sizeof entries);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t head[10], entry[2];
        heard_value v;
        memcpy(head, events + at, sizeof head);
        memcpy(&v, events + at + PURR_PACKET_EVENT, sizeof v);
        const uint32_t n = are ? are[i] : first + i, flags = (n % 2u ? 2u : 1u) | (i < again ? PURR_PACKET_EVENT_AGAIN : 0u);
        if (head[0] != PURR_PACKET_EVENT + sizeof v || head[1] != n % 3u || head[2] != flags || head[3] != n || v.n != n
            || head[6] != n + 1u || head[8] != (n == 4u ? 40u : PURR_PACKET_NONE) || head[9] || !v.text || v.text > entries) return UINT32_MAX;
        memcpy(entry, strings + PURR_PACKET_SECTION + (v.text - 1u) * 8u, sizeof entry);
        char text[32];
        const uint32_t length = (uint32_t)snprintf(text, sizeof text, "event %u", (unsigned)n);
        if (entry[0] % 8u || entry[1] != length || memcmp(strings + PURR_PACKET_SECTION + entries * 8u + entry[0], text, length) != 0) return UINT32_MAX;
        at += head[0];
    }
    return count;
}

static uint32_t heard_in(const purr_packet *p, const uint32_t first)
{
    return heard_with(p, first, NULL, 0);
}

PURR_TEST(embed_heard_events_wait_for_a_packet_that_is_taken)
{
    purr_packet_heard h = {0};
    purr_packet p = {0};
    for (uint32_t n = 0; n < 10; n++) {
        hear(&h, n);
        heard_packet(&h, &p, false);
        PURR_CHECK(heard_in(&p, 0) == n + 1u);
    }
    heard_packet(&h, &p, true); // Written again before it's taken, and after
    PURR_CHECK(heard_in(&p, 0) == 10u);
    PURR_CHECK(purr_packet_heard_taken(&h) == 0u);
    heard_packet(&h, &p, true);
    PURR_CHECK(heard_in(&p, 0) == 10u);
    hear(&h, 10);
    hear(&h, 11);
    heard_packet(&h, &p, false);
    PURR_CHECK(heard_in(&p, 10) == 2u);
    PURR_CHECK(purr_packet_heard_taken(&h) == 0u);
    heard_packet(&h, &p, false);
    PURR_CHECK(heard_in(&p, 0) == 0u);
    // What was heard after the packet that's taken was written is in the next one
    for (uint32_t n = 0; n < 6; n++) {
        hear(&h, n);
        if (n == 3u) heard_packet(&h, &p, false);
    }
    PURR_CHECK(purr_packet_heard_taken(&h) == 0u);
    hear(&h, 6);
    heard_packet(&h, &p, false);
    PURR_CHECK(heard_in(&p, 4) == 3u);
    PURR_CHECK(purr_packet_heard_taken(&h) == 0u);
    // A packet of its own leaves them, and one outside a match has let go of them
    hear(&h, 12);
    p.unheard = true;
    heard_packet(&h, &p, false);
    PURR_CHECK(heard_in(&p, 0) == 0u);
    p.unheard = false;
    heard_packet(&h, &p, false);
    PURR_CHECK(heard_in(&p, 12) == 1u);
    purr_packet_heard_begin(&h, &p, false);
    PURR_CHECK(h.count == 0u);
    // What isn't read isn't kept
    const uint64_t wanted = 2u;
    p.wanted = &wanted;
    p.wanted_types = 3u;
    purr_packet_heard_begin(&h, &p, true);
    for (uint32_t n = 0; n < 6; n++) hear(&h, n);
    PURR_CHECK(h.count == 2u);
    purr_packet_free(&h.kept);
    purr_packet_free(&p);
}

// Those the program can't tell anyone of yet are the next packet's, too, before what was heard since
PURR_TEST(embed_heard_events_asked_for_again_stay)
{
    purr_packet_heard h = {0};
    purr_packet p = {0};
    purr_packet_heard_again(&h, &(uint32_t){0}, 1); // With none there
    for (uint32_t n = 0; n < 10; n++) hear(&h, n);
    heard_packet(&h, &p, false);
    purr_packet_heard_again(&h, &(uint32_t){0}, 1); // ...and with none taken
    PURR_CHECK(!h.again && purr_packet_heard_taken(&h) == 0u);
    purr_packet_heard_again(&h, (const uint32_t[]){2, 5, 6, 10}, 4); // The last one there isn't
    hear(&h, 10);
    hear(&h, 11);
    for (int written = 0; written < 3; written++) { // The same packet again, before it's taken and after
        heard_packet(&h, &p, written > 0);
        PURR_CHECK(heard_with(&p, 0, (const uint32_t[]){2, 5, 6, 10, 11}, 3) == 5u);
        if (written) PURR_CHECK(purr_packet_heard_taken(&h) == 0u);
    }
    // One of those once more, and one of what was heard with them. A packet nobody takes keeps them all
    purr_packet_heard_again(&h, (const uint32_t[]){0, 3}, 2);
    for (uint32_t n = 12; n < 14; n++) {
        hear(&h, n);
        heard_packet(&h, &p, false);
        PURR_CHECK(heard_with(&p, 0, (const uint32_t[]){2, 10, 12, 13}, 2) == n - 9u);
    }
    PURR_CHECK(purr_packet_heard_taken(&h) == 0u);
    heard_packet(&h, &p, false);
    PURR_CHECK(heard_in(&p, 0) == 0u); // None asked for

    // However long one waits, what went beside it is let go of; and more may wait than the limit of what nobody reads
    for (uint32_t n = 20; n < 28; n++) hear(&h, n);
    heard_packet(&h, &p, false);
    PURR_CHECK(purr_packet_heard_taken(&h) == 0u);
    purr_packet_heard_again(&h, &(uint32_t){7}, 1);
    for (uint32_t n = 28; n < 4000; n += 4) {
        for (uint32_t i = 0; i < 4; i++) hear(&h, n + i);
        heard_packet(&h, &p, false);
        PURR_REQUIRE(heard_with(&p, 0, (const uint32_t[]){27, n, n + 1, n + 2, n + 3}, 1) == 5u && purr_packet_heard_taken(&h) == 0u);
        purr_packet_heard_again(&h, &(uint32_t){0}, 1);
    }
    PURR_CHECK(h.kept.text_size <= 13u * 16u && h.kept.entry_count <= 13u);
    enum { MANY = PURR_HEARD_KEPT + 300 };
    static uint32_t all[MANY + 1], places[MANY];
    for (uint32_t i = 0; i < MANY; i++) hear(&h, all[i] = 5000 + i);
    heard_packet(&h, &p, false);
    PURR_CHECK(heard_with(&p, 0, NULL, 0) == UINT32_MAX && purr_packet_heard_taken(&h) == 0u); // 27 isn't event 0
    for (uint32_t i = 0; i < MANY; i++) places[i] = i + 1u;
    for (int frame = 0; frame < 3; frame++) {
        purr_packet_heard_again(&h, places, MANY);
        heard_packet(&h, &p, false);
        PURR_CHECK(heard_with(&p, 0, all, MANY) == MANY && purr_packet_heard_taken(&h) == 0u);
        for (uint32_t i = 0; i < MANY; i++) places[i] = i;
    }
    // ...and none outlasts its match
    purr_packet_heard_again(&h, places, MANY);
    purr_packet_heard_begin(&h, &p, false);
    PURR_CHECK(!h.count && !h.again);

    // Any of them, in any order, against a list of what should be there
    static uint32_t kept[4096];
    purr_random r = purr_random_seeded(6);
    uint32_t count = 0, again = 0, taken = 0, n = 0;
    for (int round = 0; round < 4000; round++) {
        for (int32_t i = purr_random_next_int_between(&r, 0, 6); i > 0 && count < PURR_HEARD_KEPT; i--) hear(&h, kept[count++] = n++);
        // What was taken and not asked for again goes, with this packet
        heard_packet(&h, &p, false);
        PURR_REQUIRE(heard_with(&p, 0, kept, again) == count && !h.dropped);
        if (purr_random_next_int_between(&r, 0, 3) == 0 && count < PURR_HEARD_KEPT / 2u) continue;
        PURR_REQUIRE(purr_packet_heard_taken(&h) == 0u);
        taken = count;
        count = 0;
        uint32_t asked = 0;
        for (uint32_t i = 0; i < taken; i++) {
            if (purr_random_next_int_between(&r, 0, 3)) continue;
            places[asked++] = i;
            kept[count++] = kept[i];
        }
        again = count;
        purr_packet_heard_again(&h, places, asked);
    }
    PURR_CHECK(n > 8000u);
    purr_packet_free(&h.kept);
    purr_packet_free(&p);
}

PURR_TEST(embed_heard_events_have_a_limit_past_which_the_oldest_go)
{
    purr_packet_heard h = {0};
    purr_packet p = {0};
    // More than the limit in one frame is all heard
    uint32_t n = 0;
    while (n < PURR_HEARD_KEPT + 500u) hear(&h, n++);
    heard_packet(&h, &p, false);
    PURR_CHECK(heard_in(&p, 0) == PURR_HEARD_KEPT + 500u);
    // ...and as frames go by that nobody reads, the oldest go, with their text, whose room the next ones have
    uint32_t entries = 0;
    for (uint32_t frame = 0; frame < 3000; frame++) {
        for (uint32_t i = frame % 7u; i; i--) hear(&h, n++);
        heard_packet(&h, &p, false);
        PURR_REQUIRE(h.count == PURR_HEARD_KEPT && heard_in(&p, n - h.count) == h.count);
        if (frame == 1000) entries = h.kept.entry_count;
    }
    PURR_CHECK(h.kept.entry_count == entries && h.kept.text_size <= (PURR_HEARD_KEPT + 8u) * 16u);
    PURR_CHECK(purr_packet_heard_taken(&h) == n - PURR_HEARD_KEPT);
    PURR_CHECK(purr_packet_heard_taken(&h) == 0u);
    // Few of them can be much too, and what the last frame heard stays
    static uint8_t large[PURR_HEARD_KEPT_BYTES / 2u + 64u];
    for (uint32_t i = 0; i < 3; i++) {
        for (uint32_t two = 0; two < 2; two++) {
            PURR_REQUIRE(purr_packet_hears(&h, 0));
            const heard_value v = {i, purr_packet_text(&h.kept, large, sizeof large)};
            purr_packet_hear(&h, 0, false, (purr_entity){0}, i, &v, sizeof v);
        }
        heard_packet(&h, &p, false);
        PURR_CHECK(h.count == 2u);
    }
    PURR_CHECK(purr_packet_heard_taken(&h) == 4u);
    purr_packet_free(&h.kept);
    purr_packet_free(&p);
}

PURR_TEST(embed_packet_rows_due_skips_apart_for_unchanged_entity_chunk_without_marks)
{
    static const uint32_t sizes[] = {sizeof(purr_entity), sizeof(float)};
    static const purr_columns cols = {2, 6, sizes};
    purr_entities now_ent = {0}, before_ent = {0};
    purr_table now_t = {0}, before_t = {0};
    purr_entity actors[32];
    for (uint32_t i = 0; i < 32u; i++) {
        actors[i] = purr_entity_create(&now_ent);
        const uint32_t row = purr_table_add(&now_t, &cols);
        *(purr_entity *)purr_table_cell(&now_t, &cols, row, 0) = actors[i];
        *(float *)purr_table_cell(&now_t, &cols, row, 1) = (float)i;
        purr_entity_set_location(&now_ent, actors[i], (purr_location){0, row});
    }
    // Unrelated entity sharing slot page 0 churns after copying `before`, dirtying slot_page_same[0]
    // while `now_t` keeps the exact same entity column page `now[0] == before[0]`.
    const purr_entity churn = purr_entity_create(&now_ent);
    purr_entities_copy(&before_ent, &now_ent);
    purr_table_copy(&before_t, &now_t, &cols);
    PURR_REQUIRE(purr_entity_destroy(&now_ent, churn));
    *(float *)purr_table_cell(&now_t, &cols, 5, 1) = 99.0f;
    (void)purr_table_hash(PURR_HASH_START, &before_t, &cols);
    (void)purr_table_hash(PURR_HASH_START, &now_t, &cols);

    purr_packet p = {0};
    purr_packet_begin_kept(&p, 1u);
    purr_packet_slots_same(&p, &now_ent, &before_ent);
    PURR_REQUIRE(!p.slots_same && p.slot_page_count > 0u && !p.slot_page_same[0]);
    purr_packet_slots(&p, purr_entity_slots_used(&now_ent));
    for (uint32_t i = 0; i < 32u; i++) {
        const uint32_t slot = purr_entity_slot_index(&now_ent, actors[i]);
        p.slot_of_place[i] = slot;
        p.place_of_slot[slot] = i;
    }
    uint32_t *rows = NULL;
    uint8_t *values = purr_packet_section(&p, PURR_PACKET_COMPONENT, 1u, 32u, sizeof(float), &rows);
    purr_packet_rows r = {.now = &now_t, .before = &before_t, .columns = &cols, .chunk = 0u, .column = 1u, .lanes = 1u,
                          .place = 0u, .rows = rows, .values = values, .alpha = 0.5f, .blends = true, .corrects = false,
                          .named = true};
    purr_packet_rows_due(&p, &r);
    PURR_CHECK(r.apart == 0u);

    // Refusal 1: snapping an actor sets correction_marks, so apart MUST catch the snapped row even with before[0] == now[0].
    purr_entity_snap(&now_ent, actors[7]);
    purr_packet_begin_kept(&p, 1u);
    purr_packet_slots_same(&p, &now_ent, &before_ent);
    purr_packet_slots(&p, purr_entity_slots_used(&now_ent));
    for (uint32_t i = 0; i < 32u; i++) {
        const uint32_t slot = purr_entity_slot_index(&now_ent, actors[i]);
        p.slot_of_place[i] = slot;
        p.place_of_slot[slot] = i;
    }
    values = purr_packet_section(&p, PURR_PACKET_COMPONENT, 1u, 32u, sizeof(float), &rows);
    r.rows = rows;
    r.values = values;
    purr_packet_rows_due(&p, &r);
    PURR_CHECK((r.apart & (UINT64_C(1) << 7)) != 0u);

    // Refusal 2: replacing a row in the table COW-copies now[0] != before[0], so apart catches it even with marks == 0.
    purr_entities_free(&before_ent);
    purr_entities_free(&now_ent);
    purr_table_free(&before_t, &cols);
    purr_table_free(&now_t, &cols);
    for (uint32_t i = 0; i < 32u; i++) {
        actors[i] = purr_entity_create(&now_ent);
        const uint32_t row = purr_table_add(&now_t, &cols);
        *(purr_entity *)purr_table_cell(&now_t, &cols, row, 0) = actors[i];
        *(float *)purr_table_cell(&now_t, &cols, row, 1) = (float)i;
        purr_entity_set_location(&now_ent, actors[i], (purr_location){0, row});
    }
    purr_entities_copy(&before_ent, &now_ent);
    purr_table_copy(&before_t, &now_t, &cols);
    purr_table_remove(&now_t, &cols, 4u, &now_ent, 0u);
    PURR_REQUIRE(purr_entity_destroy(&now_ent, actors[4]));
    const purr_entity fresh = purr_entity_create(&now_ent);
    const uint32_t rnew = purr_table_add(&now_t, &cols);
    PURR_REQUIRE(rnew == 4u);
    *(purr_entity *)purr_table_cell(&now_t, &cols, rnew, 0) = fresh;
    *(float *)purr_table_cell(&now_t, &cols, rnew, 1) = 4.0f;
    purr_entity_set_location(&now_ent, fresh, (purr_location){0, rnew});
    actors[4] = fresh;
    (void)purr_table_hash(PURR_HASH_START, &before_t, &cols);
    (void)purr_table_hash(PURR_HASH_START, &now_t, &cols);
    purr_packet_begin_kept(&p, 1u);
    purr_packet_slots_same(&p, &now_ent, &before_ent);
    purr_packet_slots(&p, purr_entity_slots_used(&now_ent));
    for (uint32_t i = 0; i < 32u; i++) {
        const uint32_t slot = purr_entity_slot_index(&now_ent, actors[i]);
        p.slot_of_place[i] = slot;
        p.place_of_slot[slot] = i;
    }
    values = purr_packet_section(&p, PURR_PACKET_COMPONENT, 1u, 32u, sizeof(float), &rows);
    r.rows = rows;
    r.values = values;
    purr_packet_rows_due(&p, &r);
    PURR_CHECK((r.apart & (UINT64_C(1) << 4)) != 0u);

    purr_packet_free(&p);
    purr_table_free(&before_t, &cols);
    purr_table_free(&now_t, &cols);
    purr_entities_free(&before_ent);
    purr_entities_free(&now_ent);
}

// Blended chunks on unhashed worlds (e.g. predicted client ticks before purr_world_hash) still compute r->apart
// so unchanged entity chunks use the paired Transform loop, while keeping section_same=false and r->due=UINT64_MAX.
PURR_TEST(embed_packet_rows_due_pairs_unhashed_blended_chunks)
{
    static const uint32_t sizes[2] = {sizeof(purr_entity), sizeof(float)};
    const purr_columns cols = {.count = 2, .shift = 6, .sizes = sizes};
    purr_entities now_ent = {0}, before_ent = {0};
    purr_table now_t = {0}, before_t = {0};
    purr_entity actors[32];
    for (uint32_t i = 0; i < 32u; i++) {
        actors[i] = purr_entity_create(&now_ent);
        const uint32_t row = purr_table_add(&now_t, &cols);
        *(purr_entity *)purr_table_cell(&now_t, &cols, row, 0) = actors[i];
        *(float *)purr_table_cell(&now_t, &cols, row, 1) = (float)i;
        purr_entity_set_location(&now_ent, actors[i], (purr_location){0, row});
    }
    const purr_entity churn = purr_entity_create(&now_ent);
    purr_entities_copy(&before_ent, &now_ent);
    purr_table_copy(&before_t, &now_t, &cols);
    PURR_REQUIRE(purr_entity_destroy(&now_ent, churn));
    *(float *)purr_table_cell(&now_t, &cols, 5, 1) = 99.0f;
    // Deliberately leave both tables unhashed (page->hashed == UINT32_MAX).

    purr_packet p = {0};
    purr_packet_begin_kept(&p, 1u);
    purr_packet_slots_same(&p, &now_ent, &before_ent);
    PURR_REQUIRE(!p.slots_same && p.slot_page_count > 0u && !p.slot_page_same[0]);
    purr_packet_slots(&p, purr_entity_slots_used(&now_ent));
    for (uint32_t i = 0; i < 32u; i++) {
        const uint32_t slot = purr_entity_slot_index(&now_ent, actors[i]);
        p.slot_of_place[i] = slot;
        p.place_of_slot[slot] = i;
    }
    uint32_t *rows = NULL;
    uint8_t *values = purr_packet_section(&p, PURR_PACKET_COMPONENT, 1u, 32u, sizeof(float), &rows);
    purr_packet_rows r = {.now = &now_t, .before = &before_t, .columns = &cols, .chunk = 0u, .column = 1u, .lanes = 1u,
                          .place = 0u, .rows = rows, .values = values, .alpha = 0.5f, .blends = true, .corrects = true,
                          .named = true};
    purr_packet_rows_due(&p, &r);
    PURR_CHECK(!p.section_same && r.due == UINT64_MAX && r.apart == 0u);
    uint32_t k = 0u, place = 0u;
    PURR_CHECK(purr_packet_rows_run(&r, &k, &place) && r.paired && r.from == 0u && r.to == 32u);

    // A row drawn from the confirmed worlds isn't blended with this world's: its bit is in apart, unhashed worlds or not
    const uint32_t far_sizes[3] = {sizeof(purr_entity), sizeof(float), 1u};
    const purr_columns far_cols = {.count = 3, .shift = 6, .sizes = far_sizes};
    purr_table far_now = {0}, far_before = {0};
    for (uint32_t i = 0; i < 32u; i++) {
        const uint32_t row = purr_table_add(&far_now, &far_cols);
        *(purr_entity *)purr_table_cell(&far_now, &far_cols, row, 0) = actors[i];
        *(float *)purr_table_cell(&far_now, &far_cols, row, 1) = (float)i;
        *(uint8_t *)purr_table_cell(&far_now, &far_cols, row, 2) = i == 9u;
    }
    purr_table_copy(&far_before, &far_now, &far_cols);
    purr_packet_rows far = r;
    far.now = &far_now;
    far.before = &far_before;
    far.columns = &far_cols;
    far.far_now = &far_now;
    far.far_before = &far_before;
    far.far_column = 2u;
    purr_packet_rows_due(&p, &far);
    PURR_CHECK(!p.section_same && far.due == UINT64_MAX && far.apart == (UINT64_C(1) << 9));
    purr_table_free(&far_before, &far_cols);
    purr_table_free(&far_now, &far_cols);

    // Refusal 1: active correction in eased_places marks that row's bit in apart even on unhashed worlds.
    uint64_t eased_bits[1] = {UINT64_C(1) << 5};
    p.eased = true;
    p.eased_places = eased_bits;
    p.eased_capacity = 1u;
    purr_packet_rows_due(&p, &r);
    PURR_CHECK(!p.section_same && r.due == UINT64_MAX && r.apart == (UINT64_C(1) << 5));
    // Refusal 2: eased_most forces apart = UINT64_MAX.
    p.eased = false;
    p.eased_most = true;
    purr_packet_rows_due(&p, &r);
    PURR_CHECK(!p.section_same && r.due == UINT64_MAX && r.apart == UINT64_MAX);
    p.eased_places = NULL;
    p.eased_capacity = 0u;
    p.eased_most = false;

    // Refusal 3: snapping an actor sets correction_marks, so apart catches row 7 on unhashed worlds.
    purr_entity_snap(&now_ent, actors[7]);
    purr_packet_begin_kept(&p, 1u);
    purr_packet_slots_same(&p, &now_ent, &before_ent);
    purr_packet_slots(&p, purr_entity_slots_used(&now_ent));
    for (uint32_t i = 0; i < 32u; i++) {
        const uint32_t slot = purr_entity_slot_index(&now_ent, actors[i]);
        p.slot_of_place[i] = slot;
        p.place_of_slot[slot] = i;
    }
    values = purr_packet_section(&p, PURR_PACKET_COMPONENT, 1u, 32u, sizeof(float), &rows);
    r.rows = rows;
    r.values = values;
    purr_packet_rows_due(&p, &r);
    PURR_CHECK(!p.section_same && r.due == UINT64_MAX && (r.apart & (UINT64_C(1) << 7)) != 0u);

    purr_packet_free(&p);
    purr_table_free(&before_t, &cols);
    purr_table_free(&now_t, &cols);
    purr_entities_free(&before_ent);
    purr_entities_free(&now_ent);
}

PURR_TEST(embed_packet_gather_rows4_matches_scalar_across_tiles_and_tails)
{
    enum { MAX_LANES = 29, MAX_ROWS = 71 };
    uint32_t storage[MAX_LANES][MAX_ROWS];
    const uint8_t *lanes[MAX_LANES];
    for (uint32_t k = 0; k < MAX_LANES; k++) {
        lanes[k] = (const uint8_t *)storage[k];
        for (uint32_t r = 0; r < MAX_ROWS; r++) storage[k][r] = (k + 1u) * 0x10001u + r * 37u;
    }
    static const uint32_t lane_cases[] = {4u, 5u, 7u, 8u, 11u, 28u, 29u};
    static const uint32_t from_cases[] = {0u, 1u, 3u, 16u};
    static const uint32_t count_cases[] = {0u, 1u, 3u, 4u, 5u, 15u, 16u, 17u, 35u, 55u};
    uint32_t rows[MAX_ROWS];
    uint32_t values[MAX_ROWS * MAX_LANES];
    for (uint32_t li = 0; li < sizeof lane_cases / sizeof lane_cases[0]; li++) {
        const uint32_t lc = lane_cases[li];
        for (uint32_t fi = 0; fi < sizeof from_cases / sizeof from_cases[0]; fi++) {
            const uint32_t from = from_cases[fi];
            for (uint32_t ci = 0; ci < sizeof count_cases / sizeof count_cases[0]; ci++) {
                const uint32_t cnt = count_cases[ci];
                if (from + cnt > MAX_ROWS) continue;
                memset(rows, 0xCC, sizeof rows);
                memset(values, 0xDD, sizeof values);
                const uint32_t place = 100u + li * 10u + fi;
                purr_packet_gather_rows4(lanes, from, cnt, lc, place, rows, (uint8_t *)values);
                for (uint32_t i = 0; i < cnt; i++) {
                    PURR_REQUIRE(rows[i] == place + i);
                    for (uint32_t k = 0; k < lc; k++) {
                        PURR_REQUIRE(values[i * lc + k] == storage[k][from + i]);
                    }
                }
                if (cnt < MAX_ROWS) PURR_REQUIRE(rows[cnt] == 0xCCCCCCCCu);
            }
        }
    }
}

PURR_TEST(embed_packet_far_tags_hashed_lazily_keep_unchanged_chunks)
{
    const uint32_t sizes[3] = {sizeof(purr_entity), sizeof(float), 1u};
    const purr_columns cols = {.count = 3, .shift = 6, .sizes = sizes};
    purr_entities ent = {0};
    purr_table conf = {0}, pred = {0};
    for (uint32_t i = 0; i < 32u; i++) {
        const purr_entity e = purr_entity_create(&ent);
        const uint32_t row = purr_table_add(&conf, &cols);
        *(purr_entity *)purr_table_cell(&conf, &cols, row, 0) = e;
        *(float *)purr_table_cell(&conf, &cols, row, 1) = (float)i;
        *(uint8_t *)purr_table_cell(&conf, &cols, row, 2) = 0u;
        purr_entity_set_location(&ent, e, (purr_location){0, row});
    }
    // Confirmed world is hashed, as session confirmation does; predicted copy writes purr_far without hashing.
    (void)purr_entities_hash(1u, &ent);
    (void)purr_table_hash(1u, &conf, &cols);
    purr_table_copy(&pred, &conf, &cols);
    for (uint32_t i = 0; i < 32u; i++) *(uint8_t *)purr_table_cell(&pred, &cols, i, 2) = 1u;
    PURR_REQUIRE(pred.pages[2]->hashed == UINT32_MAX);

    purr_packet p = {0};
    uint32_t *rows = NULL;
    // Frame 1: hashes purr_far lazily and writes the chunk (far_alpha = 0.5f, blended).
    p.far_alpha = 0.5f;
    purr_packet_begin_kept(&p, 1u);
    purr_packet_slots_same(&p, &ent, &ent);
    purr_packet_far(&p, &ent, &ent, &ent);
    PURR_REQUIRE(p.far_same && p.far_all_same && p.far_entities != 0u);
    uint8_t *values = purr_packet_section(&p, PURR_PACKET_COMPONENT, 1u, 32u, sizeof(float), &rows);
    purr_packet_rows r = {.now = &pred, .before = &pred, .columns = &cols, .chunk = 0u, .column = 1u, .lanes = 1u,
                          .place = 0u, .rows = rows, .values = values, .alpha = 0.5f, .blends = true, .corrects = false,
                          .named = true, .far_now = &conf, .far_before = &conf, .far_column = 2u};
    purr_packet_rows_due(&p, &r);
    PURR_CHECK(r.due == UINT64_MAX && r.far_all);
    purr_packet_section_said(&p);

    // Frame 2: same far tags and same confirmed chunk, still blended -> skipped (due == 0, section_same stays true).
    const uint64_t h1 = purr_packet_columns_from_hashed(1u, &pred, &cols, 2u, 1u);
    PURR_CHECK(h1 != 0u);
    purr_packet_begin_kept(&p, 1u);
    purr_packet_slots_same(&p, &ent, &ent);
    purr_packet_far(&p, &ent, &ent, &ent);
    values = purr_packet_section(&p, PURR_PACKET_COMPONENT, 1u, 32u, sizeof(float), &rows);
    r.rows = rows;
    r.values = values;
    purr_packet_rows_due(&p, &r);
    PURR_CHECK(p.section_same && r.due == 0u && r.far_all);
    purr_packet_section_said(&p);

    // Frame 2b: switching far_alpha to 1.0f (unblended) and back to 0.5f (blended) must rewrite even when
    // far_now == far_before, because blending normalizes quaternions.
    p.far_alpha = 1.0f;
    purr_packet_begin_kept(&p, 1u);
    purr_packet_slots_same(&p, &ent, &ent);
    purr_packet_far(&p, &ent, &ent, &ent);
    values = purr_packet_section(&p, PURR_PACKET_COMPONENT, 1u, 32u, sizeof(float), &rows);
    r.rows = rows;
    r.values = values;
    purr_packet_rows_due(&p, &r);
    PURR_CHECK(!p.section_same && r.due == UINT64_MAX && r.far_all);
    purr_packet_section_said(&p);

    p.far_alpha = 0.5f;
    purr_packet_begin_kept(&p, 1u);
    purr_packet_slots_same(&p, &ent, &ent);
    purr_packet_far(&p, &ent, &ent, &ent);
    values = purr_packet_section(&p, PURR_PACKET_COMPONENT, 1u, 32u, sizeof(float), &rows);
    r.rows = rows;
    r.values = values;
    purr_packet_rows_due(&p, &r);
    PURR_CHECK(!p.section_same && r.due == UINT64_MAX && r.far_all);
    purr_packet_section_said(&p);

    // Frame 3: flipping one tag byte dirties the purr_far page -> detected immediately (due != 0, hash changes).
    *(uint8_t *)purr_table_cell(&pred, &cols, 5u, 2) = 0u;
    PURR_REQUIRE(pred.pages[2]->hashed == UINT32_MAX);
    const uint64_t h2 = purr_packet_columns_from_hashed(1u, &pred, &cols, 2u, 1u);
    PURR_CHECK(h2 != 0u && h2 != h1);
    purr_packet_begin_kept(&p, 1u);
    purr_packet_slots_same(&p, &ent, &ent);
    purr_packet_far(&p, &ent, &ent, &ent);
    values = purr_packet_section(&p, PURR_PACKET_COMPONENT, 1u, 32u, sizeof(float), &rows);
    r.rows = rows;
    r.values = values;
    purr_packet_rows_due(&p, &r);
    PURR_CHECK(!p.section_same && r.due != 0u && !r.far_all);

    purr_packet_free(&p);
    purr_table_free(&pred, &cols);
    purr_table_free(&conf, &cols);
    purr_entities_free(&ent);
}
