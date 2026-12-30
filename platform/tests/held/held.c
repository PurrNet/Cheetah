// What lists, maps, sets, arrays and grids hold, carried over to a build whose enums and structs changed (purr/migrate.h,
// purr/carry.h). One game built twice, as two programs: held_before keeps a match, its local state and its layout in a
// file, and what the game says of them (held.purr), then goes on with the match and says it again. held_after, whose
// enums have members moved, gone and new and whose structs have fields moved, new, gone and of another number, takes
// them from the file and has to say the same, both times: every element found by its name, every key by a lookup.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/intake.h"
#include "purr/jobs.h"
#include "purr/migrate.h"
#include "purr_test.h"

extern const purr_layout purr_game_layout;

enum { KEPT_AT = 24, GOES_ON = 9 }; // Ticks

static purr_world world;
static purr_local local;
static purr_views views;
static purr_devices devices;

// What's said, a line each
static char *said;
static size_t said_size, said_room;

static void put_said(const char *text, const size_t n)
{
    if (said_size + n + 1u > said_room) {
        said_room = (said_size + n + 1u) * 2u;
        said = realloc(said, said_room);
        if (!said) abort();
    }
    memcpy(said + said_size, text, n);
    said_size += n;
    said[said_size] = 0;
}

void Say(const char *line)
{
    put_said(line, strlen(line));
    put_said("\n", 1);
}

static void tell(void)
{
    said_size = 0;
    purr_views_begin(&views, &devices);
    purr_frame(&world, &world, 1.0f, &world, &world, 1.0f, &local, &views);
}

// Every block its heaps have out is one its values name: nothing an element held is left behind
static bool nothing_left(void)
{
    purr_intake_counts w, l;
    return purr_world_intake(&world, &w) && purr_local_intake(&local, &l) && w.out - w.waiting == w.named
        && l.out - l.waiting == l.named;
}

#ifdef HELD_BEFORE

static void write_part(FILE *f, const void *bytes, const uint32_t size)
{
    fwrite(&size, sizeof size, 1, f);
    fwrite(bytes, 1, size, f);
}

PURR_TEST(held_keeps_a_match_for_the_next_build)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    for (int i = 0; i < KEPT_AT; i++) {
        purr_world_tick(&world);
        tell();
    }
    PURR_CHECK(nothing_left());
    FILE *f = fopen(HELD_KEPT, "wb");
    PURR_REQUIRE(f != NULL);
    uint32_t size = 0;
    void *layout = purr_layout_pack(&purr_game_layout, &size);
    PURR_REQUIRE(layout != NULL);
    write_part(f, layout, size);
    free(layout);
    size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL && purr_world_pack(&world, bytes, size) == size);
    write_part(f, bytes, size);
    free(bytes);
    size = purr_local_pack(&local, NULL, 0);
    bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL && purr_local_pack(&local, bytes, size) == size);
    write_part(f, bytes, size);
    free(bytes);
    tell();
    PURR_CHECK(said_size > 100000);
    write_part(f, said, (uint32_t)said_size);
    for (int i = 0; i < GOES_ON; i++) purr_world_tick(&world);
    tell();
    write_part(f, said, (uint32_t)said_size);
    PURR_CHECK(fclose(f) == 0);
    purr_world_free(&world);
    purr_local_free(&local);
}

#else

static void *read_part(FILE *f, uint32_t *size)
{
    *size = 0;
    if (fread(size, sizeof *size, 1, f) != 1) return NULL;
    void *bytes = malloc(*size + 1u);
    if (!bytes || fread(bytes, 1, *size, f) != *size) {
        free(bytes);
        return NULL;
    }
    ((char *)bytes)[*size] = 0;
    return bytes;
}

// The first line that isn't the same, where there's one
static bool same_lines(const char *was, const char *now)
{
    int line = 1;
    const char *from = was, *to = now;
    for (; *was && *was == *now; was++, now++) {
        if (*was != '\n') continue;
        line++;
        from = was + 1;
        to = now + 1;
    }
    if (*was == *now) return true;
    printf("line %d: the build before said \"%.*s\", and this one \"%.*s\"\n", line, (int)strcspn(from, "\n"), from,
           (int)strcspn(to, "\n"), to);
    return false;
}

static void *carried(const purr_layout *from, const purr_layout_world *fw, const purr_layout_world *tw, const void *bytes,
                     const uint32_t size, uint32_t *to_size)
{
    void *to = NULL;
    purr_migration m;
    if (!purr_migrate_world(from, fw, bytes, size, &purr_game_layout, tw, &to, to_size, &m)) printf("refused: %s\n", m.failed);
    return to;
}

#ifdef HELD_HIDES
// A player of a match that hides things is told which object each is (objects_hides.purr), and the build before had
// nothing that said so: what they load is what the server has of it, and says the same of each
static void check_told(void)
{
    for (int p = 0; p < 3; p++) {
        const purr_player_id player = purr_player_from_index(p);
        static purr_world theirs;
        uint32_t size = 0, again = 0;
        uint8_t *bytes = purr_game_api.client_state(&world, player, &size);
        PURR_REQUIRE(bytes != NULL && purr_game_api.load_client_state(&theirs, bytes, size));
        uint8_t *back = purr_game_api.client_state(&theirs, player, &again);
        PURR_CHECK(size > 1000 && size == again && memcmp(bytes, back, size) == 0);
        PURR_CHECK(purr_game_api.client_hash(&world, player) == purr_game_api.client_hash(&theirs, player));
        free(bytes);
        free(back);
        purr_world_free(&theirs);
    }
}
#endif

PURR_TEST(held_goes_on_in_a_build_whose_elements_changed)
{
    FILE *f = fopen(HELD_KEPT, "rb");
    PURR_REQUIRE(f != NULL);
    uint32_t sizes[5];
    void *parts[5];
    for (int i = 0; i < 5; i++) parts[i] = read_part(f, &sizes[i]);
    fclose(f);
    for (int i = 0; i < 5; i++) PURR_REQUIRE(parts[i] != NULL);
    const purr_layout *from = purr_layout_unpack(parts[0], sizes[0]);
    const purr_layout *now = &purr_game_layout;
    PURR_REQUIRE(from != NULL);

    // The same bytes each time: every machine of a match carries its own
    uint32_t size = 0, again_size = 0;
    void *bytes = carried(from, &from->match, &now->match, parts[1], sizes[1], &size);
    void *again = carried(from, &from->match, &now->match, parts[1], sizes[1], &again_size);
    PURR_REQUIRE(bytes != NULL && again != NULL);
    PURR_CHECK(size == again_size && memcmp(bytes, again, size) == 0);
    PURR_REQUIRE(purr_world_unpack(&world, bytes, size));
    free(bytes);
    free(again);
    void *mine = NULL;
    purr_migration m;
    if (!purr_migrate_local(from, parts[2], sizes[2], parts[1], sizes[1], now, &mine, &size, &m)) printf("refused: %s\n", m.failed);
    PURR_REQUIRE(mine != NULL && purr_local_unpack(&local, mine, size));
    free(mine);
    PURR_CHECK(nothing_left());

#ifdef HELD_HIDES
    check_told();
#endif
    tell();
    PURR_CHECK(same_lines(parts[3], said));
    // Adding, removing and looking up in what was made again goes as in what was never carried
    for (int i = 0; i < GOES_ON; i++) purr_world_tick(&world);
    tell();
    PURR_CHECK(same_lines(parts[4], said));
    PURR_CHECK(nothing_left());
#ifdef HELD_HIDES
    check_told();
#endif

    // Bytes that aren't a match are refused, and nothing past them is read: every 997th byte of the heaps' part, one at
    // a time, another
    uint8_t *spoiled = malloc(sizes[1]);
    PURR_REQUIRE(spoiled != NULL);
    uint32_t refused = 0;
    for (uint32_t at = sizes[1] / 3u; at < sizes[1]; at += sizes[1] / 211u) {
        memcpy(spoiled, parts[1], sizes[1]);
        spoiled[at] ^= 0x5Au;
        void *to = NULL;
        purr_migration m;
        if (purr_migrate_world(from, &from->match, spoiled, sizes[1], now, &now->match, &to, &size, &m)) free(to);
        else refused++;
    }
    PURR_CHECK(refused > 0);
    free(spoiled);
    for (int i = 0; i < 5; i++) free(parts[i]);
    purr_world_free(&world);
    purr_local_free(&local);
}

#endif
