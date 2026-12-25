#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// Every tick's projection hash, over 150 ticks, hashed together. Built with
// PURR_CLIENT_MEMO_OFF (purrc_e2e_visibility_hash_memo_off) nothing is kept
// from one hash to the next, and the hashes must be these too.
// (0xa15bc20786198050 before a container too big for one chunk of
// its list hashed as a tree of its chunks, which the catalog's 40,000 bytes
// are: another function of the same value, memo on and off alike.)
#define HASHES UINT64_C(0xc8f1048a1b38d2a4)

static uint64_t hash_of(const purr_world *w)
{
    return purr_game_api.client_hash(w, purr_player_from_index(0));
}

PURR_TEST(visibility_hash_memo_follows_every_change)
{
    purr_world server = {0};
    purr_world_init(&server, 0.1f);
    purr_world_tick(&server);
    PURR_CHECK(server.Catalog.filled);
    uint64_t hashes = PURR_HASH_START, last = hash_of(&server);
    for (int t = 1; t <= 150; t++) {
        purr_world before = {0};
        purr_world_copy(&before, &server); // As a session keeps the tick before
        purr_world_tick(&server);
        (void)purr_world_hash(&server); // As the server hashes its world first
        const uint64_t hash = hash_of(&server);
        PURR_CHECK(hash != last);
        PURR_CHECK(hash_of(&server) == hash);
        PURR_CHECK(hash_of(&before) == last); // The tick before, sharing what didn't change
        // Loaded into a world of its own, its heap laid out anew: the same hash
        uint32_t size;
        uint8_t *bytes = purr_game_api.client_state(&server, purr_player_from_index(0), &size);
        purr_world client = {0};
        PURR_CHECK(purr_game_api.load_client_state(&client, bytes, size));
        // ...with what it kept of the last world loaded where it is, and on odd ticks
        // again with nothing kept: what's kept is for the eight worlds last hashed
        PURR_CHECK(hash_of(&client) == hash);
        if (t % 2) {
            static purr_world others[8];
            for (int k = 0; k < 8; k++) (void)hash_of(&others[k]);
            PURR_CHECK(hash_of(&client) == hash);
        }
        purr_world_free(&client);
        free(bytes);
        purr_world_free(&before);
        hashes = purr_hash_more(hashes, &hash, sizeof hash);
        last = hash;
    }
    hashes = purr_hash_end(hashes);
    if (hashes != HASHES) printf("hashes 0x%016" PRIx64 "\n", hashes);
    PURR_CHECK(hashes == HASHES);
    purr_world_free(&server);
}

// Values changed where they are, deep in a singleton, between two hashes, with
// and without a snapshot sharing their pages: each change shows, and undoing it
// gives the hash back
PURR_TEST(visibility_hash_memo_sees_changes_in_place)
{
    purr_world server = {0};
    purr_world_init(&server, 0.1f);
    purr_world_tick(&server);
    purr_world_tick(&server);
    const uint64_t at_first = hash_of(&server);
    for (int shared = 0; shared < 2; shared++) {
        purr_world snapshot = {0};
        if (shared) purr_world_copy(&snapshot, &server);
        purr_text_use(&server.heap, NULL);
        // A byte of a list in chunks
        uint8_t *b = purr_list_at_mut(server.Catalog.bytes, 23456, 1);
        PURR_CHECK(b != NULL);
        *b ^= 1u;
        const uint64_t byte_changed = hash_of(&server);
        PURR_CHECK(byte_changed != at_first);
        purr_text_use(&server.heap, NULL);
        b = purr_list_at_mut(server.Catalog.bytes, 23456, 1);
        *b ^= 1u;
        PURR_CHECK(hash_of(&server) == at_first);
        // A number in a list in a list's element
        purr_text_use(&server.heap, NULL);
        const Site *site = purr_list_at(server.Catalog.sites, 77, sizeof(Site));
        int32_t *value = purr_list_at_mut(site->values, 3, sizeof(int32_t));
        PURR_CHECK(value != NULL);
        *value += 1;
        const uint64_t value_changed = hash_of(&server);
        PURR_CHECK(value_changed != at_first && value_changed != byte_changed);
        purr_text_use(&server.heap, NULL);
        site = purr_list_at(server.Catalog.sites, 77, sizeof(Site));
        value = purr_list_at_mut(site->values, 3, sizeof(int32_t));
        *value -= 1;
        PURR_CHECK(hash_of(&server) == at_first);
        // A point of a frame of the ring
        purr_text_use(&server.heap, NULL);
        const Snap *frame = purr_list_at(server.Rewind.frames, 17, sizeof(Snap));
        Point *point = purr_list_at_mut(frame->points, 250, sizeof(Point));
        PURR_CHECK(point != NULL);
        point->at.z = 0.5f;
        PURR_CHECK(hash_of(&server) != at_first);
        purr_text_use(&server.heap, NULL);
        frame = purr_list_at(server.Rewind.frames, 17, sizeof(Snap));
        point = purr_list_at_mut(frame->points, 250, sizeof(Point));
        point->at.z = 0.0f;
        PURR_CHECK(hash_of(&server) == at_first);
        if (shared) {
            PURR_CHECK(hash_of(&snapshot) == at_first);
            purr_world_free(&snapshot);
        }
    }
    purr_world_free(&server);
}
