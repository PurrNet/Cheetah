// The pack (purr/pack.h): built, loaded, and read back through the code that
// reads a world's text, lists, maps and grids, with nothing of its own.

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/mesh.h"
#include "purr/net.h"
#include "purr/pack.h"
#include "purr/sha256.h"
#include "purr/skinned.h"
#include "purr/skinned_data.h"
#include "purr_test.h"

// Grid2<Color>, as purrc shapes it: cells of 16 bytes, chunks of 32 by 32.
static const purr_grid_shape color_shape = {16u, 2u, {5u, 5u, 0u}, NULL};

static uint32_t hash_key(const void *key)
{
    const purr_str s = purr_text_view(*(const purr_text *)key);
    return purr_map_hash_bytes(s.ptr, (uint32_t)s.bytes);
}

static uint32_t hash_probe(const void *probe)
{
    const purr_str *s = probe;
    return purr_map_hash_bytes(s->ptr, (uint32_t)s->bytes);
}

static bool equal_key(const void *key, const void *probe)
{
    return purr_str_eq(purr_text_view(*(const purr_text *)key), *(const purr_str *)probe);
}

typedef struct handle_entry {
    int64_t live;
    purr_text key;
    purr_handle value;
} handle_entry;

static const purr_map_kind text_handle_kind = {sizeof(handle_entry), offsetof(handle_entry, key), hash_key, hash_probe, equal_key};

static void hash_of(const char *text, uint8_t out[32])
{
    purr_sha256_of(text, strlen(text), out);
}

// A picture 70 by 40 with a color at (x, y) from its place, clear black in
// its bottom right chunk, so that chunk is left out.
static purr_color pixel_at(const int x, const int y)
{
    if (x >= 64 && y >= 32) return (purr_color){0, 0, 0, 0};
    return (purr_color){(float)x / 70.0f, (float)y / 40.0f, 0.25f, 1.0f};
}

static uint8_t *build(size_t *size)
{
    purr_pack_builder b = {0};
    uint8_t h[32];
    uint32_t chars;
    hash_of("rules", h);
    const uint64_t rules = purr_pack_string(&b, h, "héllo wörld", 13, &chars);
    PURR_CHECK(chars == 11);
    uint32_t again_chars = 0;
    PURR_CHECK(purr_pack_string(&b, h, "héllo wörld", 13, &again_chars) == rules && again_chars == 11);
    const uint64_t rules_bytes = purr_pack_bytes(&b, h, "héllo wörld", 13, &again_chars);
    PURR_CHECK(rules_bytes != rules && again_chars == 11);
    PURR_CHECK(purr_pack_bytes(&b, h, "héllo wörld", 13, &again_chars) == rules_bytes);
    PURR_CHECK(purr_pack_string(&b, h, "héllo wörld", 13, &again_chars) == rules);
    purr_pack_name(&b, "Game.rules", PURR_PACK_TEXT, rules, 13, chars);
    purr_pack_name(&b, "Game.rulesBytes", PURR_PACK_BYTES, rules_bytes, 13, chars);

    static purr_color pixels[70 * 40];
    for (int y = 0; y < 40; y++) {
        for (int x = 0; x < 70; x++) pixels[y * 70 + x] = pixel_at(x, y);
    }
    hash_of("hero.png", h);
    const uint64_t hero = purr_pack_grid(&b, h, 70, 40, pixels, &color_shape);
    PURR_CHECK(purr_pack_grid(&b, h, 70, 40, pixels, &color_shape) == hero);
    purr_pack_name(&b, "Game.hero", PURR_PACK_GRID, hero, 0, 0);

    uint8_t k1[32], k2[32];
    hash_of("a.txt", k1);
    hash_of("b.txt", k2);
    const uint64_t a = purr_pack_string(&b, k1, "alpha", 5, &chars);
    PURR_CHECK(chars == 5 && purr_pack_bytes(&b, k1, "alpha", 5, &chars) == a);
    const uint64_t bb = purr_pack_bytes(&b, k2, "beta", 4, &chars);
    PURR_CHECK(purr_pack_string(&b, k2, "beta", 4, &chars) == bb && chars == 4);
    const uint64_t list = purr_pack_list(&b, (const uint64_t[]){a, bb, rules}, 3);
    purr_pack_name(&b, "Game.texts", PURR_PACK_LIST, list, 3, PURR_PACK_TEXT);

    uint8_t n1[32], n2[32];
    hash_of("run/0.png", n1);
    hash_of("run/1.png", n2);
    const uint64_t key0 = purr_pack_string(&b, n1, "run/0.png", 9, &chars);
    const uint64_t key1 = purr_pack_string(&b, n2, "run/1.png", 9, &chars);
    uint64_t index;
    const uint64_t map = purr_pack_map(&b, (const uint64_t[]){key0, key1}, (const uint64_t[]){hero, hero}, 2, &index);
    purr_pack_name(&b, "Game.run", PURR_PACK_MAP, map, index, 2);

    uint8_t w1[32], w2[32], w3[32];
    hash_of("mots/clé.txt", w1);
    hash_of("mots/été.txt", w2);
    hash_of("ça va", w3);
    const uint64_t word0 = purr_pack_string(&b, w1, "mots/clé.txt", 13, &chars);
    PURR_CHECK(chars == 12);
    const uint64_t word1 = purr_pack_string(&b, w2, "mots/été.txt", 14, &chars);
    PURR_CHECK(chars == 12);
    const uint64_t fine = purr_pack_string(&b, w3, "ça va", 6, &chars);
    PURR_CHECK(chars == 5);
    const uint64_t words = purr_pack_map(&b, (const uint64_t[]){word0, word1}, (const uint64_t[]){rules, fine}, 2, &index);
    purr_pack_name(&b, "Game.words", PURR_PACK_MAP, words, index, 2);
    return purr_pack_end(&b, size);
}

PURR_TEST(pack_values_read_as_a_worlds_do)
{
    size_t size;
    uint8_t *bytes = build(&size);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    purr_pack_header loaded_header;
    memcpy(&loaded_header, bytes, sizeof loaded_header);
    PURR_CHECK(purr_pack_region_size != 0u && purr_pack_region_size == loaded_header.region_size);

    const purr_pack_entry *rules = purr_pack_find("Game.rules", PURR_PACK_TEXT);
    PURR_REQUIRE(rules != NULL);
    const purr_str s = purr_pack_text(rules);
    PURR_CHECK(s.bytes == 13 && s.chars == 11 && memcmp(s.ptr, "héllo wörld", 13) == 0 && s.ptr[13] == '\0');
    PURR_CHECK(purr_pack_find("Game.rules", PURR_PACK_GRID) == NULL);
    PURR_CHECK(purr_pack_find("Game.nothing", PURR_PACK_TEXT) == NULL);

    const purr_str by_handle = purr_text_view((purr_text){purr_pack_handle(rules)});
    PURR_CHECK(by_handle.ptr == s.ptr && by_handle.bytes == 13 && by_handle.chars == 11);

    const purr_list bytes_list = {purr_pack_handle(purr_pack_find("Game.rulesBytes", PURR_PACK_BYTES))};
    PURR_CHECK(purr_pack_holds(bytes_list.at));
    PURR_CHECK(purr_list_count(bytes_list) == 13);
    PURR_CHECK((const char *)purr_list_at(bytes_list, 0, 1) != s.ptr && memcmp(purr_list_at(bytes_list, 0, 1), s.ptr, 13) == 0);
    PURR_CHECK(*(const uint8_t *)purr_list_at(bytes_list, 1, 1) == 0xC3u);
    PURR_CHECK(purr_list_at(bytes_list, 13, 1) == NULL);
    purr_list_cache cache = {0};
    PURR_CHECK(*(const uint8_t *)purr_list_cached_at(&cache, bytes_list, 0, 1) == 'h');

    const purr_grid hero = {purr_pack_handle(purr_pack_find("Game.hero", PURR_PACK_GRID))};
    const purr_grid_dir *dir = purr_grid_dir_of(hero);
    PURR_REQUIRE(dir != NULL);
    PURR_CHECK(dir->size[0] == 70 && dir->size[1] == 40 && dir->records == 5u && dir->flat);
    purr_grid_cache gc = {0};
    bool same = true;
    for (int y = 0; y < 40; y++) {
        for (int x = 0; x < 70; x++) {
            const purr_color *c = purr_grid_cached_peek(&gc, hero, x, y, 0, &color_shape);
            const purr_color want = pixel_at(x, y);
            const purr_color got = c ? *c : (purr_color){0, 0, 0, 0};
            same = same && memcmp(&got, &want, sizeof want) == 0;
            const purr_color *p = purr_grid_peek(hero, x, y, 0, &color_shape);
            same = same && (p ? memcmp(p, &want, sizeof want) == 0 : want.a == 0.0f);
        }
    }
    PURR_CHECK(same);
    PURR_CHECK(purr_grid_peek(hero, 70, 0, 0, &color_shape) == NULL && purr_grid_peek(hero, -1, 0, 0, &color_shape) == NULL);
    PURR_CHECK(purr_grid_cells_about(hero, &color_shape) == 5u * 1024u);
    purr_grid_rows rows;
    purr_grid_rows_begin(&rows, hero, &color_shape);
    int64_t x0, x1;
    int32_t ry, rz, count = 0;
    while (purr_grid_rows_next(&rows, &x0, &x1, &ry, &rz)) count += (int32_t)(x1 - x0);
    PURR_CHECK(count == 70 * 40);

    // What's in it, without reading a cell: its file's hash, and nothing for a grid that isn't the pack's
    uint8_t want_hash[32];
    hash_of("hero.png", want_hash);
    uint64_t want_version;
    memcpy(&want_version, want_hash, sizeof want_version);
    PURR_CHECK(want_version != 0u && purr_pack_grid_version(hero) == want_version);
    PURR_CHECK(purr_pack_grid_version((purr_grid){0}) == 0u);

    const purr_list texts = {purr_pack_handle(purr_pack_find("Game.texts", PURR_PACK_LIST))};
    PURR_CHECK(purr_list_count(texts) == 3);
    const purr_text *first = purr_list_at(texts, 0, sizeof(purr_text));
    PURR_CHECK(first && purr_text_view(*first).bytes == 5 && purr_text_view(*first).chars == 5);
    const purr_text *second = purr_list_at(texts, 1, sizeof(purr_text));
    PURR_CHECK(second && purr_str_eq(purr_text_view(*second), purr_str_from_cstr("beta")) && purr_text_view(*second).chars == 4);
    const purr_text *third = purr_list_at(texts, 2, sizeof(purr_text));
    PURR_REQUIRE(third != NULL);
    PURR_CHECK(purr_text_view(*third).bytes == 13 && purr_text_view(*third).chars == 11);
    PURR_CHECK(purr_str_eq(purr_text_view(*third), s) && purr_text_view(*third).ptr == s.ptr);
    const purr_str world = purr_str_substring_from(purr_text_view(*third), 6);
    PURR_CHECK(world.bytes == 6 && world.chars == 5);

    const purr_map run = purr_pack_map_of(purr_pack_find("Game.run", PURR_PACK_MAP));
    PURR_CHECK(purr_map_count(run) == 2 && purr_map_entries(run) == 2 && run.last_order == 2 && run.reserved == 0);
    int64_t order = 0;
    int32_t next = 0;
    PURR_CHECK(purr_map_next(run, &text_handle_kind, &order, &next) == 0 && order == 1);
    PURR_CHECK(purr_map_next(run, &text_handle_kind, &order, &next) == 1 && order == 2);
    PURR_CHECK(purr_map_next(run, &text_handle_kind, &order, &next) == -1);
    const purr_str probe = purr_str_from_cstr("run/1.png");
    const int32_t found = purr_map_find(run, &text_handle_kind, &probe);
    PURR_CHECK(found == 1);
    const purr_str missing = purr_str_from_cstr("run/2.png");
    PURR_CHECK(purr_map_find(run, &text_handle_kind, &missing) == -1);
    const uint8_t *entry = purr_map_entry(run, 1, &text_handle_kind);
    PURR_REQUIRE(entry != NULL);
    purr_grid value;
    memcpy(&value, entry + offsetof(handle_entry, value), sizeof value);
    PURR_CHECK(value.at == hero.at);

    const purr_map words = purr_pack_map_of(purr_pack_find("Game.words", PURR_PACK_MAP));
    PURR_CHECK(purr_map_count(words) == 2);
    const char *const word_keys[2] = {"mots/clé.txt", "mots/été.txt"};
    const int32_t key_bytes[2] = {13, 14}, value_bytes[2] = {13, 6}, value_chars[2] = {11, 5};
    for (int32_t i = 0; i < 2; i++) {
        const purr_str word = purr_str_from_cstr(word_keys[i]);
        PURR_CHECK(purr_map_find(words, &text_handle_kind, &word) == i);
        const uint8_t *pair = purr_map_entry(words, i, &text_handle_kind);
        PURR_REQUIRE(pair != NULL);
        purr_text key, said;
        memcpy(&key, pair + offsetof(handle_entry, key), sizeof key);
        memcpy(&said, pair + offsetof(handle_entry, value), sizeof said);
        PURR_CHECK(purr_text_view(key).bytes == key_bytes[i] && purr_text_view(key).chars == 12);
        PURR_CHECK(purr_text_view(said).bytes == value_bytes[i] && purr_text_view(said).chars == value_chars[i]);
    }

    const uint64_t mark = purr_scratch_mark();
    const purr_str made = purr_str_add(PURR_STR_EMPTY, s);
    PURR_CHECK(purr_str_eq(made, s));
    purr_scratch_reset(mark);

    purr_pack_unload();
    PURR_CHECK(purr_pack_find("Game.rules", PURR_PACK_TEXT) == NULL && purr_pack_region_size == 0u);
    free(bytes);
}

PURR_TEST(pack_refuses_what_isnt_one)
{
    PURR_CHECK(!purr_pack_load((const uint8_t *)"PURRPACK", 8));
    PURR_CHECK(!purr_pack_load((const uint8_t *)"not a pack at all, not a pack at all", 36));
    size_t size;
    uint8_t *bytes = build(&size);
    PURR_CHECK(!purr_pack_load(bytes, size - 1));
    bytes[9] ^= 1;
    PURR_CHECK(!purr_pack_load(bytes, size));
    free(bytes);
    PURR_CHECK(purr_pack_find("Game.rules", PURR_PACK_TEXT) == NULL);
}

// The pieces last to first: what a tool's threads might do
static void each_backwards(const uint32_t count, void (*work)(void *context, uint32_t i), void *context)
{
    for (uint32_t i = count; i > 0; i--) work(context, i - 1u);
}

// A pack of one block of `bytes` bytes, each `fill`, named "Game.blob", and `names` more names for it
static uint8_t *blob_pack(const uint32_t bytes, const uint8_t fill, const uint32_t names, const purr_pack_each each,
                          const uint64_t reserve, size_t *size)
{
    uint8_t *data = malloc(bytes ? bytes : 1u);
    if (!data) abort();
    memset(data, fill, bytes);
    uint8_t hash[32];
    purr_sha256_of(data, bytes, hash);
    purr_pack_builder b = {.each = each};
    if (reserve) purr_pack_reserve(&b, reserve);
    uint32_t chars;
    const uint64_t at = purr_pack_bytes(&b, hash, data, bytes, &chars);
    purr_pack_name(&b, "Game.blob", PURR_PACK_BYTES, at, bytes, 0);
    for (uint32_t i = 0; i < names; i++) {
        char name[32];
        snprintf(name, sizeof name, "Game.blob%u", (unsigned)i);
        purr_pack_name(&b, name, PURR_PACK_BYTES, at, bytes, 0);
    }
    free(data);
    return purr_pack_end(&b, size);
}

PURR_TEST(pack_digest_is_of_every_byte_however_its_pieces_are_hashed)
{
    // More than two pieces (PURR_PACK_DIGEST_PIECE), and big enough to stay where it was built: unused bytes
    // between its entries and its region
    const uint32_t big = 20u << 20;
    size_t size, again_size, other_size;
    uint8_t *bytes = blob_pack(big, 7, 0, NULL, 0, &size);
    uint8_t *again = blob_pack(big, 7, 0, each_backwards, 64u << 20, &again_size);
    uint8_t *other = blob_pack(big, 7, 0, NULL, 0, &other_size);
    PURR_REQUIRE(bytes && again && other && size == again_size && size == other_size);
    PURR_CHECK(memcmp(bytes, again, size) == 0); // Its threads and the room it reserved change nothing
    purr_pack_header h;
    memcpy(&h, bytes, sizeof h);
    PURR_CHECK(h.version == PURR_PACK_VERSION && h.region_at > sizeof h + sizeof(purr_pack_entry) + 16u && !(h.region_at & 15u)
               && h.region_at + h.region_size == size);
    for (uint64_t i = sizeof h + sizeof(purr_pack_entry); i < h.region_at; i++) PURR_CHECK(bytes[i] == 0);
    // The digest is of the file with its own bytes zero, and any byte's change is another digest
    uint8_t digest[32], zero[32] = {0};
    memcpy(bytes + offsetof(purr_pack_header, digest), zero, sizeof zero);
    purr_pack_digest_of(bytes, size, NULL, digest);
    PURR_CHECK(memcmp(digest, h.digest, sizeof digest) == 0 && memcmp(digest, zero, sizeof zero) != 0);
    purr_pack_digest_of(bytes, size, each_backwards, digest);
    PURR_CHECK(memcmp(digest, h.digest, sizeof digest) == 0);
    const size_t places[] = {8u, sizeof h + 3u, (size_t)h.region_at + 20u, (size_t)h.region_at + PURR_PACK_DIGEST_PIECE + 5u, size - 2u};
    for (size_t i = 0; i < sizeof places / sizeof places[0]; i++) {
        bytes[places[i]] ^= 1u;
        purr_pack_digest_of(bytes, size, NULL, digest);
        PURR_CHECK(memcmp(digest, h.digest, sizeof digest) != 0);
        bytes[places[i]] ^= 1u;
    }
    // It loads, and what's read is what was packed
    PURR_REQUIRE(purr_pack_load(again, again_size));
    uint8_t loaded[32];
    purr_pack_digest(loaded);
    PURR_CHECK(memcmp(loaded, h.digest, sizeof loaded) == 0);
    const purr_pack_entry *e = purr_pack_find("Game.blob", PURR_PACK_BYTES);
    PURR_REQUIRE(e != NULL && e->size == big);
    const uint8_t *read = purr_pack_span(PURR_PACK_BASE + e->offset + sizeof(purr_block), big);
    PURR_REQUIRE(read != NULL);
    PURR_CHECK(read[0] == 7 && read[big / 2u] == 7 && read[big - 1u] == 7);
    purr_pack_unload();
    free(bytes);
    free(again);
    free(other);
}

PURR_TEST(pack_small_regions_follow_their_entries_and_many_entries_fit)
{
    // A small pack has no bytes it doesn't need: its region is right after its entries
    size_t size;
    uint8_t *bytes = blob_pack(100, 3, 2, NULL, 0, &size);
    purr_pack_header h;
    memcpy(&h, bytes, sizeof h);
    PURR_CHECK(h.entries == 3 && h.region_at == ((sizeof h + 3u * sizeof(purr_pack_entry) + 15u) & ~(uint64_t)15u));
    PURR_REQUIRE(purr_pack_load(bytes, size));
    PURR_CHECK(purr_pack_find("Game.blob1", PURR_PACK_BYTES) != NULL);
    free(bytes);
    // More entries than the room kept before the region holds, small and big
    for (int big = 0; big < 2; big++) {
        const uint32_t names = 20000u, blob = big ? 17u << 20 : 64u;
        bytes = blob_pack(blob, 5, names, NULL, 0, &size);
        memcpy(&h, bytes, sizeof h);
        PURR_CHECK(h.entries == names + 1u && h.region_at >= sizeof h + (uint64_t)h.entries * sizeof(purr_pack_entry)
                   && h.region_at + h.region_size == size);
        PURR_REQUIRE(purr_pack_load(bytes, size));
        const purr_pack_entry *e = purr_pack_find("Game.blob19999", PURR_PACK_BYTES);
        PURR_REQUIRE(e != NULL && e->size == blob);
        const uint8_t *read = purr_pack_span(PURR_PACK_BASE + e->offset + sizeof(purr_block), blob);
        PURR_CHECK(read != NULL && read[0] == 5 && read[blob - 1u] == 5);
        free(bytes);
    }
    // And one with nothing in it
    purr_pack_builder none = {0};
    bytes = purr_pack_end(&none, &size);
    PURR_CHECK(size == ((sizeof h + 15u) & ~(size_t)15u) && purr_pack_load(bytes, size));
    purr_pack_unload();
    free(bytes);
}

PURR_TEST(pack_given_is_loaded_where_it_was_read_and_copied_where_it_has_no_room)
{
    // A region that stays where it was built (17 MiB) and one that follows its entries
    for (int big = 0; big < 2; big++) {
        const uint32_t blob = big ? 17u << 20 : 300u;
        size_t size;
        uint8_t *file = blob_pack(blob, 7, 3, NULL, 0, &size);
        // Read with room after it, as a host reads one: the loaded pack is those bytes
        const size_t room = size + (2u << 20);
        uint8_t *read = malloc(room);
        PURR_REQUIRE(read != NULL);
        memcpy(read, file, size);
        memset(read + size, 0xEE, room - size); // What a reader leaves after the file is anything
        purr_pack_give(read, size, room);
        PURR_REQUIRE(purr_pack_load(read, size));
        PURR_CHECK(purr_pack_given(read) && !purr_pack_given(file));
        const purr_pack_entry *e = purr_pack_find("Game.blob2", PURR_PACK_BYTES);
        PURR_REQUIRE(e != NULL && e->size == blob);
        const uint8_t *bytes = purr_pack_span(PURR_PACK_BASE + e->offset + sizeof(purr_block), blob);
        purr_pack_header h;
        memcpy(&h, file, sizeof h);
        PURR_CHECK(bytes != NULL && bytes[0] == 7 && bytes[blob - 1u] == 7);
        PURR_CHECK(bytes >= read + h.region_at && bytes < read + size); // In the bytes given, not a copy
        // The same pack loaded from bytes nobody gave is another copy, and the given ones go with the first
        PURR_REQUIRE(purr_pack_load(file, size));
        PURR_CHECK(!purr_pack_given(read) && !purr_pack_given(file));
        e = purr_pack_find("Game.blob2", PURR_PACK_BYTES);
        PURR_REQUIRE(e != NULL);
        bytes = purr_pack_span(PURR_PACK_BASE + e->offset + sizeof(purr_block), blob);
        PURR_CHECK(bytes != NULL && bytes[blob - 1u] == 7 && !(bytes >= file && bytes < file + size));
        // With no room for the whole slots its region takes, or offered as another size, they stay the caller's
        uint8_t *tight = malloc(size);
        PURR_REQUIRE(tight != NULL);
        memcpy(tight, file, size);
        purr_pack_give(tight, size, size);
        PURR_REQUIRE(purr_pack_load(tight, size));
        PURR_CHECK(!purr_pack_given(tight));
        purr_pack_give(tight, size - 1u, room);
        PURR_REQUIRE(purr_pack_load(tight, size));
        PURR_CHECK(!purr_pack_given(tight));
        // An offer is for the next load alone
        purr_pack_give(tight, size, room);
        PURR_REQUIRE(purr_pack_load(file, size));
        PURR_REQUIRE(purr_pack_load(tight, size));
        PURR_CHECK(!purr_pack_given(tight));
        purr_pack_unload();
        free(tight);
        free(file);
    }
}

PURR_TEST(pack_refuses_the_previous_map_format_and_keeps_the_loaded_pack)
{
    size_t size;
    uint8_t *bytes = build(&size);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    purr_pack_header header;
    memcpy(&header, bytes, sizeof header);
    header.version = PURR_PACK_VERSION - 1u;
    memcpy(bytes, &header, sizeof header);
    PURR_CHECK(!purr_pack_load(bytes, size));
    const purr_map run = purr_pack_map_of(purr_pack_find("Game.run", PURR_PACK_MAP));
    int64_t order = 0;
    int32_t next = 0;
    PURR_CHECK(run.last_order == 2 && purr_map_next(run, &text_handle_kind, &order, &next) == 0 && order == 1);
    purr_pack_unload();
    free(bytes);
}

PURR_TEST(pack_maps_keep_orders_when_copied_and_added_to)
{
    purr_pack_builder builder = {0};
    uint8_t hash[32];
    uint64_t keys[2], index;
    uint32_t chars;
    hash_of("first", hash);
    keys[0] = purr_pack_string(&builder, hash, "first", 5, &chars);
    hash_of("second", hash);
    keys[1] = purr_pack_string(&builder, hash, "second", 6, &chars);
    hash_of("said", hash);
    const uint64_t said = purr_pack_string(&builder, hash, "said", 4, &chars);
    const uint64_t entries = purr_pack_map(&builder, keys, (const uint64_t[]){said, said}, 2, &index);
    purr_pack_name(&builder, "Game.lines", PURR_PACK_MAP, entries, index, 2);
    size_t size;
    uint8_t *bytes = purr_pack_end(&builder, &size);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    const purr_map lines = purr_pack_map_of(purr_pack_find("Game.lines", PURR_PACK_MAP));
    PURR_CHECK(lines.last_order == 2);
    int64_t order = 0;
    int32_t next = 0;
    for (int32_t i = 0; i < 2; i++) {
        PURR_CHECK(purr_map_next(lines, &text_handle_kind, &order, &next) == i && order == i + 1);
        const handle_entry *e = purr_map_entry(lines, i, &text_handle_kind);
        PURR_REQUIRE(e != NULL && purr_str_eq(purr_text_view((purr_text){e->value}), purr_str_from_cstr("said")));
    }
    purr_map copy = purr_map_copy(lines, &text_handle_kind);
    const purr_str third = purr_str_from_cstr("third");
    bool added;
    handle_entry *e = purr_map_insert(&copy, &text_handle_kind, &third, PURR_IN_SCRATCH, &added);
    PURR_REQUIRE(added && e != NULL);
    e->key = purr_text_temp(third);
    e->value = ((const handle_entry *)purr_map_entry(lines, 0, &text_handle_kind))->value;
    PURR_CHECK(copy.last_order == 3 && purr_map_next(copy, &text_handle_kind, &order, &next) == 2 && order == 3);
    PURR_CHECK(purr_map_next(copy, &text_handle_kind, &order, &next) == -1);
    PURR_CHECK(lines.last_order == 2 && purr_map_count(lines) == 2); // The pack's own is as it was
    purr_pack_unload();
    purr_scratch_free();
    free(bytes);
}

// ---------------------------------------------------------------------------
// Meshes

// A vertex of a game's, as generated code lays one out.
typedef struct corner {
    float position[3];
    float normal[3];
    float glow; // No file fills it: the game's default, given as the pack is loaded
} corner;

typedef struct prop_entry {
    int64_t live;
    purr_text key;
    purr_mesh_lists value;
} prop_entry;

static const purr_map_kind text_mesh_kind = {sizeof(prop_entry), offsetof(prop_entry, key), hash_key, hash_probe, equal_key};

#define CORNER_LAYOUT 77u // What a build makes of its vertex struct: any number

static const uint32_t tree_faces[6] = {0, 2, 1, 0, 3, 2};
static const uint32_t rock_faces[3] = {0, 1, 2};
static uint64_t tree_blocks[2], rock_blocks[2], plain_blocks[2];

// A pack with a mesh alone, a list and a map of two, and a mesh of the
// built-in vertex. `lead` puts a block before them all, so the same meshes are
// elsewhere in the region, and `height` is what's in the tree's file.
static uint8_t *build_meshes(size_t *size, const bool lead, const float height)
{
    purr_pack_builder b = {0};
    uint8_t h[32];
    uint32_t chars;
    if (lead) {
        hash_of("lead", h);
        purr_pack_name(&b, "Game.lead", PURR_PACK_TEXT, purr_pack_bytes(&b, h, "moved along", 11, &chars), 11, chars);
    }
    const corner tree[4] = {{{0, 0, 0}, {0, 0, 1}, 0}, {{1, 0, 0}, {0, 0, 1}, 0}, {{1, height, 0}, {0, 0, 1}, 0}, {{0, height, 0}, {0, 0, 1}, 0}};
    const corner rock[3] = {{{5, 0, 0}, {0, 1, 0}, 0}, {{6, 0, 0}, {0, 1, 0}, 0}, {{5, 0, 1}, {0, 1, 0}, 0}};
    char named[32];
    snprintf(named, sizeof named, "tree.glb %g", (double)height);
    hash_of(named, h);
    purr_pack_mesh(&b, h, tree, sizeof(corner), 4, tree_faces, 6, tree_blocks);
    uint64_t again[2];
    purr_pack_mesh(&b, h, tree, sizeof(corner), 4, tree_faces, 6, again);
    PURR_CHECK(again[0] == tree_blocks[0] && again[1] == tree_blocks[1]);
    hash_of("rock.glb", h);
    purr_pack_mesh(&b, h, rock, sizeof(corner), 3, rock_faces, 3, rock_blocks);
    const purr_vertex3 plain[3] = {{.position = {0, 0, 0}}, {.position = {0, 1, 0}}, {.position = {1, 0, 0}}};
    hash_of("plain.obj", h);
    purr_pack_mesh(&b, h, plain, sizeof(purr_vertex3), 3, rock_faces, 3, plain_blocks);
    purr_pack_name(&b, "Game.tree", PURR_PACK_MESH, tree_blocks[0], tree_blocks[1], CORNER_LAYOUT);
    purr_pack_name(&b, "Game.plain", PURR_PACK_MESH, plain_blocks[0], plain_blocks[1], 3u);
    const uint64_t both[4] = {rock_blocks[0], rock_blocks[1], tree_blocks[0], tree_blocks[1]};
    purr_pack_name(&b, "Game.props", PURR_PACK_MESH_LIST, purr_pack_mesh_list(&b, both, 2), 2, CORNER_LAYOUT);
    uint64_t keys[2], index;
    hash_of("art/rock.glb", h);
    keys[0] = purr_pack_string(&b, h, "art/rock.glb", 12, &chars);
    hash_of("art/tree.glb", h);
    keys[1] = purr_pack_string(&b, h, "art/tree.glb", 12, &chars);
    const uint64_t entries = purr_pack_mesh_map(&b, keys, both, 2, &index);
    purr_pack_name(&b, "Game.named", PURR_PACK_MESHES, entries, index, CORNER_LAYOUT);
    hash_of("table", h);
    purr_pack_name(&b, "Game.table", PURR_PACK_BYTES, purr_pack_bytes(&b, h, "\1\2\3\4", 4, &chars), 4, chars);
    return purr_pack_end(&b, size);
}

PURR_TEST(pack_meshes_are_two_lists_told_by_whats_in_them)
{
    size_t size;
    uint8_t *bytes = build_meshes(&size, false, 1.0f);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    PURR_CHECK(purr_pack_find_mesh("Game.tree", PURR_PACK_MESH, CORNER_LAYOUT + 1u) == NULL);
    const purr_pack_entry *e = purr_pack_find_mesh("Game.tree", PURR_PACK_MESH, CORNER_LAYOUT);
    PURR_REQUIRE(e != NULL);
    PURR_CHECK(!purr_pack_mesh_of(e, 12u).vertices.at && !purr_pack_mesh_of(NULL, sizeof(corner)).vertices.at);
    const purr_mesh_lists tree = purr_pack_mesh_of(e, sizeof(corner));
    PURR_REQUIRE(purr_list_count(tree.vertices) == 4 && purr_list_count(tree.indices) == 6);
    const corner *third = purr_list_at(tree.vertices, 2, sizeof(corner));
    PURR_CHECK(third->position[0] == 1.0f && third->position[1] == 1.0f && third->normal[2] == 1.0f);
    for (int32_t i = 0; i < 6; i++) PURR_CHECK(*(const uint32_t *)purr_list_at(tree.indices, i, sizeof(uint32_t)) == tree_faces[i]);
    PURR_CHECK(purr_list_at(tree.vertices, 4, sizeof(corner)) == NULL);

    const purr_list props = {purr_pack_handle(purr_pack_find_mesh("Game.props", PURR_PACK_MESH_LIST, CORNER_LAYOUT))};
    PURR_REQUIRE(purr_list_count(props) == 2);
    const purr_mesh_lists *rock = purr_list_at(props, 0, sizeof(purr_mesh_lists));
    const purr_mesh_lists *second = purr_list_at(props, 1, sizeof(purr_mesh_lists));
    PURR_CHECK(purr_list_count(rock->vertices) == 3 && purr_list_count(rock->indices) == 3);
    PURR_CHECK(second->vertices.at == tree.vertices.at && second->indices.at == tree.indices.at);
    const purr_map named = purr_pack_mesh_map_of(purr_pack_find_mesh("Game.named", PURR_PACK_MESHES, CORNER_LAYOUT));
    PURR_REQUIRE(purr_map_count(named) == 2 && purr_map_entries(named) == 2 && named.last_order == 2);
    int64_t order = 0;
    int32_t next = 0;
    PURR_CHECK(purr_map_next(named, &text_mesh_kind, &order, &next) == 0 && order == 1);
    PURR_CHECK(purr_map_next(named, &text_mesh_kind, &order, &next) == 1 && order == 2);
    PURR_CHECK(purr_map_next(named, &text_mesh_kind, &order, &next) == -1);
    const purr_str key = {"art/tree.glb", 12, 12}, missing = {"art/none.glb", 12, 12};
    const int32_t found = purr_map_find(named, &text_mesh_kind, &key);
    PURR_REQUIRE(found == 1 && purr_map_find(named, &text_mesh_kind, &missing) == -1);
    const prop_entry *entry = purr_map_entry(named, found, &text_mesh_kind);
    PURR_CHECK(entry->value.vertices.at == tree.vertices.at);
    PURR_CHECK(!purr_pack_mesh_map_of(NULL).entries.at);

    uint64_t vertices = 0, indices = 0, other = 0;
    PURR_CHECK(purr_pack_list_version(tree.vertices, sizeof(corner), &vertices) && purr_pack_list_version(tree.indices, 4u, &indices));
    PURR_CHECK(vertices && indices && vertices != indices);
    PURR_CHECK(!purr_pack_list_version(tree.vertices, 12u, &other));
    PURR_CHECK(!purr_pack_list_version((purr_list){purr_pack_handle(purr_pack_find("Game.table", PURR_PACK_BYTES))}, 1u, &other));
    PURR_CHECK(!purr_pack_list_version(props, sizeof(purr_mesh_lists), &other) && !purr_pack_list_version((purr_list){0}, 4u, &other));

    uint32_t count = 0;
    corner *open = purr_pack_mesh_open(e, 0, sizeof(corner), &count);
    PURR_REQUIRE(open && count == 4);
    for (uint32_t i = 0; i < count; i++) open[i].glow = 0.5f;
    PURR_CHECK(((const corner *)purr_list_at(tree.vertices, 3, sizeof(corner)))->glow == 0.5f);
    PURR_CHECK(purr_pack_mesh_open(e, 1, sizeof(corner), &count) == NULL && count == 0);
    PURR_CHECK(purr_pack_mesh_open(e, 0, 12u, &count) != NULL && count == 0);
    const purr_pack_entry *listed = purr_pack_find("Game.props", PURR_PACK_MESH_LIST), *mapped = purr_pack_find("Game.named", PURR_PACK_MESHES);
    PURR_CHECK(purr_pack_mesh_open(listed, 0, sizeof(corner), &count) && count == 3);
    PURR_CHECK(purr_pack_mesh_open(listed, 1, sizeof(corner), &count) == (void *)open && count == 4);
    PURR_CHECK(purr_pack_mesh_open(listed, 2, sizeof(corner), &count) == NULL);
    PURR_CHECK(purr_pack_mesh_open(mapped, 1, sizeof(corner), &count) == (void *)open && purr_pack_mesh_open(mapped, 2, sizeof(corner), &count) == NULL);
    PURR_CHECK(purr_pack_mesh_open(NULL, 0, sizeof(corner), &count) == NULL);
    const purr_pack_entry elsewhere = *e;
    PURR_CHECK(purr_pack_mesh_open(&elsewhere, 0, sizeof(corner), &count) == NULL);

    // The built-in vertex's mesh is told the same way, and the same wherever the pack has it
    const purr_mesh_lists plain = purr_pack_mesh_of(purr_pack_find("Game.plain", PURR_PACK_MESH), sizeof(purr_vertex3));
    PURR_REQUIRE(purr_list_count(plain.vertices) == 3 && purr_list_count(plain.indices) == 3);
    uint64_t plain_vertices = 0, plain_indices = 0, moved_vertices = 0, moved_indices = 0;
    PURR_CHECK(purr_pack_list_version(plain.vertices, sizeof(purr_vertex3), &plain_vertices) && plain_vertices);
    PURR_CHECK(purr_pack_list_version(plain.indices, 4u, &plain_indices) && plain_indices);

    free(bytes);
    bytes = build_meshes(&size, true, 1.0f);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    const purr_mesh_lists moved = purr_pack_mesh_of(purr_pack_find("Game.plain", PURR_PACK_MESH), sizeof(purr_vertex3));
    PURR_CHECK(moved.vertices.at != plain.vertices.at);
    PURR_CHECK(purr_pack_list_version(moved.vertices, sizeof(purr_vertex3), &moved_vertices) && moved_vertices == plain_vertices);
    PURR_CHECK(purr_pack_list_version(moved.indices, 4u, &moved_indices) && moved_indices == plain_indices);
    uint64_t before = 0, after = 0;
    const purr_mesh_lists same = purr_pack_mesh_of(purr_pack_find("Game.tree", PURR_PACK_MESH), sizeof(corner));
    PURR_CHECK(purr_pack_list_version(same.vertices, sizeof(corner), &before) && before == vertices);
    free(bytes);
    bytes = build_meshes(&size, true, 2.0f);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    const purr_mesh_lists edited = purr_pack_mesh_of(purr_pack_find("Game.tree", PURR_PACK_MESH), sizeof(corner));
    PURR_CHECK(purr_pack_list_version(edited.vertices, sizeof(corner), &after) && after != vertices);
    purr_pack_unload();
    free(bytes);
}

PURR_TEST(pack_meshes_cut_short_are_empty)
{
    size_t size;
    uint8_t *bytes = build_meshes(&size, false, 1.0f);
    purr_pack_header header;
    memcpy(&header, bytes, sizeof header);
    uint8_t *region = bytes + header.region_at;
    purr_block had;
    memcpy(&had, region + tree_blocks[0], sizeof had);

    purr_block wrong = had;
    wrong.a = 1000000u;
    memcpy(region + tree_blocks[0], &wrong, sizeof wrong);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    PURR_CHECK(!purr_pack_mesh_of(purr_pack_find("Game.tree", PURR_PACK_MESH), sizeof(corner)).vertices.at);
    const purr_list props = {purr_pack_handle(purr_pack_find("Game.props", PURR_PACK_MESH_LIST))};
    PURR_REQUIRE(purr_list_count(props) == 2);
    const purr_mesh_lists *rock = purr_list_at(props, 0, sizeof(purr_mesh_lists)), *tree = purr_list_at(props, 1, sizeof(purr_mesh_lists));
    PURR_CHECK(purr_list_count(rock->vertices) == 3 && !tree->vertices.at && !tree->indices.at);
    const purr_map named = purr_pack_mesh_map_of(purr_pack_find("Game.named", PURR_PACK_MESHES));
    const prop_entry *entry = purr_map_entry(named, 1, &text_mesh_kind);
    PURR_CHECK(purr_map_count(named) == 2 && !entry->value.vertices.at);
    uint32_t count = 7;
    PURR_CHECK(purr_pack_mesh_open(purr_pack_find("Game.tree", PURR_PACK_MESH), 0, sizeof(corner), &count) != NULL && count == 0);

    wrong = had;
    wrong.link = purr_block_link(purr_block_class(&had), header.region_size);
    memcpy(region + tree_blocks[0], &wrong, sizeof wrong);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    PURR_CHECK(!purr_pack_mesh_of(purr_pack_find("Game.tree", PURR_PACK_MESH), sizeof(corner)).vertices.at);

    memcpy(region + tree_blocks[0], &had, sizeof had);
    purr_block faces;
    memcpy(&faces, region + tree_blocks[1], sizeof faces);
    const uint64_t two = 2u; // The indices' element size, after their version
    memcpy(region + tree_blocks[1] + purr_block_next(&faces) + sizeof(uint64_t), &two, sizeof two);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    PURR_CHECK(!purr_pack_mesh_of(purr_pack_find("Game.tree", PURR_PACK_MESH), sizeof(corner)).vertices.at);

    const uint64_t four = 4u;
    memcpy(region + tree_blocks[1] + purr_block_next(&faces) + sizeof(uint64_t), &four, sizeof four);
    purr_pack_entry *entries = (purr_pack_entry *)(void *)(bytes + sizeof header);
    for (uint32_t i = 0; i < header.entries; i++) {
        if (entries[i].kind == PURR_PACK_MESH && entries[i].extra == CORNER_LAYOUT) entries[i].size = header.region_size - 8u;
    }
    PURR_REQUIRE(purr_pack_load(bytes, size));
    PURR_CHECK(!purr_pack_mesh_of(purr_pack_find("Game.tree", PURR_PACK_MESH), sizeof(corner)).vertices.at);
    const purr_list whole = {purr_pack_handle(purr_pack_find("Game.props", PURR_PACK_MESH_LIST))};
    const purr_mesh_lists *still = purr_list_at(whole, 1, sizeof(purr_mesh_lists));
    PURR_CHECK(purr_list_count(whole) == 2 && purr_list_count(still->vertices) == 4 && purr_list_count(still->indices) == 6);
    purr_pack_unload();
    free(bytes);
}

// Skinned meshes retain typed geometry while carrying portable model bytes.
typedef struct skinned_prop_entry {
    int64_t live;
    purr_text key;
    purr_skinned_lists value;
} skinned_prop_entry;

static const purr_map_kind text_skinned_kind = {sizeof(skinned_prop_entry), offsetof(skinned_prop_entry, key), hash_key,
                                               hash_probe, equal_key};

static void skin_word(uint8_t *data, const uint32_t at, const uint32_t value)
{
    data[at] = (uint8_t)value;
    data[at + 1u] = (uint8_t)(value >> 8);
    data[at + 2u] = (uint8_t)(value >> 16);
    data[at + 3u] = (uint8_t)(value >> 24);
}

static void skin_float(uint8_t *data, const uint32_t at, const float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    skin_word(data, at, bits);
}

// One identity root and palette, three influenced vertices, and one triangle.
// Written in the public portable format so the loader's validation is tested
// independently from the importer.
#define PACK_SKIN_BYTES 524u
static void pack_skin_blob(uint8_t data[PACK_SKIN_BYTES], const float height)
{
    memset(data, 0, PACK_SKIN_BYTES);
    skin_word(data, 0, PURR_SKINNED_DATA_MAGIC);
    skin_word(data, 4, PURR_SKINNED_DATA_VERSION);
    skin_word(data, 8, PACK_SKIN_BYTES);
    skin_word(data, 12, PURR_SKINNED_HAS_NORMALS);
    const uint32_t tables[14] = {1u, 120u, 1u, 176u, 3u, 244u, 3u, 484u, 0u, 496u, 0u, 496u, 3u, 496u};
    for (uint32_t i = 0; i < 14u; i++) skin_word(data, 16u + i * 4u, tables[i]);
    skin_word(data, 72, 520u);
    skin_word(data, 76, 1u); // Empty names still have a NUL in the string table.
    skin_word(data, 80, PACK_SKIN_BYTES);
    skin_word(data, 120, UINT32_MAX);
    skin_word(data, 124, UINT32_MAX);
    skin_word(data, 128, 520u);
    skin_float(data, 160, 1.0f);
    for (uint32_t i = 0; i < 3; i++) skin_float(data, 164u + i * 4u, 1.0f);
    for (uint32_t i = 0; i < 4; i++) skin_float(data, 180u + i * 20u, 1.0f);
    for (uint32_t i = 0; i < 3; i++) {
        const uint32_t vertex = 244u + i * PURR_SKINNED_VERTEX_SIZE;
        skin_float(data, vertex, i == 1u ? 1.0f : 0.0f);
        skin_float(data, vertex + 4u, i == 2u ? height : 0.0f);
        skin_float(data, vertex + 20u, 1.0f);
        skin_word(data, vertex + 72u, i);
        skin_word(data, vertex + 76u, 1u);
        skin_float(data, 500u + i * PURR_SKINNED_INFLUENCE_SIZE, 1.0f);
    }
    skin_word(data, 484, 0u);
    skin_word(data, 488, 2u);
    skin_word(data, 492, 1u);
    PURR_CHECK(purr_skinned_data_validate(data, PACK_SKIN_BYTES));
}

static uint64_t skinned_blocks[2][3], skinned_single, skinned_list, skinned_map, skinned_index;

// A forged field of a pack: `bytes` (4 or 8) of `value` at `at`.
typedef struct pack_change {
    uint64_t at, value;
    uint32_t bytes;
} pack_change;

static void apply_change(uint8_t *to, const pack_change c)
{
    if (c.bytes == 8u) {
        memcpy(to + c.at, &c.value, sizeof c.value);
    } else {
        const uint32_t word = (uint32_t)c.value;
        memcpy(to + c.at, &word, sizeof word);
    }
}

// Keep all slots in range and the live count unchanged, but move the first
// key behind an empty slot so a lookup starting at its hash cannot find it.
static void misplace_skinned_index(uint8_t *bytes, const purr_pack_header *header)
{
    uint32_t *slots = (uint32_t *)(void *)(bytes + header->region_at + skinned_index + sizeof(purr_block));
    uint32_t first = UINT32_MAX, empty = UINT32_MAX;
    for (uint32_t i = 0; i < 8u; i++) {
        if (slots[i] == 1u) first = i;
        if (!slots[i]) empty = i;
    }
    PURR_REQUIRE(first != UINT32_MAX && empty != UINT32_MAX);
    slots[first] = 0u;
    slots[empty] = 1u;
}

static uint8_t *build_skinned_pack(size_t *size)
{
    purr_pack_builder b = {0};
    for (uint32_t i = 0; i < 2; i++) {
        uint8_t data[PACK_SKIN_BYTES], h[32];
        const float height = (float)i + 1.0f;
        pack_skin_blob(data, height);
        purr_sha256_of(data, sizeof data, h);
        uint32_t chars;
        skinned_blocks[i][0] = purr_pack_bytes(&b, h, data, sizeof data, &chars);
        const corner vertices[3] = {{{0, 0, 0}, {0, 0, 1}, 0}, {{1, 0, 0}, {0, 0, 1}, 0}, {{0, height, 0}, {0, 0, 1}, 0}};
        purr_sha256_of(vertices, sizeof vertices, h);
        const uint32_t indices[3] = {0, 2, 1};
        purr_pack_mesh(&b, h, vertices, sizeof(corner), 3, indices, 3, &skinned_blocks[i][1]);
    }
    skinned_single = purr_pack_skinned_list(&b, skinned_blocks[0], 1);
    purr_pack_name(&b, "Game.actor", PURR_PACK_SKINNED, skinned_single, 1, CORNER_LAYOUT);
    skinned_list = purr_pack_skinned_list(&b, &skinned_blocks[0][0], 2);
    purr_pack_name(&b, "Game.actors", PURR_PACK_SKINNEDS, skinned_list, 2, CORNER_LAYOUT);
    uint64_t keys[2];
    uint32_t chars;
    uint8_t h[32];
    hash_of("first", h);
    keys[0] = purr_pack_string(&b, h, "first", 5, &chars);
    hash_of("second", h);
    keys[1] = purr_pack_string(&b, h, "second", 6, &chars);
    skinned_map = purr_pack_skinned_map(&b, keys, &skinned_blocks[0][0], 2, &skinned_index);
    purr_pack_name(&b, "Game.namedActors", PURR_PACK_SKINNED_MAP, skinned_map, skinned_index, CORNER_LAYOUT);
    return purr_pack_end(&b, size);
}

PURR_TEST(pack_skinned_lists_maps_and_vertex_defaults)
{
    size_t size;
    uint8_t *bytes = build_skinned_pack(&size);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    const purr_pack_entry *e = purr_pack_find_mesh("Game.actor", PURR_PACK_SKINNED, CORNER_LAYOUT);
    PURR_REQUIRE(e != NULL);
    PURR_CHECK(purr_pack_find_mesh("Game.actor", PURR_PACK_SKINNED, CORNER_LAYOUT + 1u) == NULL);
    const purr_skinned_lists model = purr_pack_skinned_of(e, sizeof(corner));
    PURR_CHECK(purr_list_count(model.data) == PACK_SKIN_BYTES && purr_list_count(model.vertices) == 3
               && purr_list_count(model.indices) == 3);
    PURR_CHECK(!purr_pack_skinned_of(e, 12u).data.at && !purr_pack_skinned_of(NULL, sizeof(corner)).data.at);
    const purr_pack_entry *listed = purr_pack_find("Game.actors", PURR_PACK_SKINNEDS);
    const purr_list models = {purr_pack_handle(listed)};
    PURR_REQUIRE(purr_list_count(models) == 2);
    const purr_skinned_lists *first = purr_list_at(models, 0, sizeof *first), *second = purr_list_at(models, 1, sizeof *second);
    PURR_CHECK(first->data.at == model.data.at && first->vertices.at == model.vertices.at && second->data.at != first->data.at);
    const purr_pack_entry *mapped = purr_pack_find("Game.namedActors", PURR_PACK_SKINNED_MAP);
    const purr_map named = purr_pack_skinned_map_of(mapped);
    PURR_CHECK(purr_map_count(named) == 2 && purr_map_entries(named) == 2 && named.last_order == 2 && named.reserved == 0);
    int64_t order = 0;
    int32_t next = 0;
    PURR_CHECK(purr_map_next(named, &text_skinned_kind, &order, &next) == 0 && order == 1);
    PURR_CHECK(purr_map_next(named, &text_skinned_kind, &order, &next) == 1 && order == 2);
    PURR_CHECK(purr_map_next(named, &text_skinned_kind, &order, &next) == -1);
    const purr_str key = {"second", 6, 6};
    PURR_REQUIRE(purr_map_find(named, &text_skinned_kind, &key) == 1);
    const skinned_prop_entry *entry = purr_map_entry(named, 1, &text_skinned_kind);
    PURR_CHECK(entry->value.data.at == second->data.at && entry->value.indices.at == second->indices.at);
    purr_map copy = purr_map_copy(named, &text_skinned_kind);
    const purr_str third = purr_str_from_cstr("third");
    bool added;
    skinned_prop_entry *new_entry = purr_map_insert(&copy, &text_skinned_kind, &third, PURR_IN_SCRATCH, &added);
    PURR_REQUIRE(added && new_entry != NULL);
    new_entry->key = purr_text_temp(third);
    new_entry->value = model;
    PURR_CHECK(copy.last_order == 3 && purr_map_next(copy, &text_skinned_kind, &order, &next) == 2 && order == 3);
    PURR_CHECK(purr_map_next(copy, &text_skinned_kind, &order, &next) == -1);
    uint32_t count;
    corner *vertices = purr_pack_skinned_open(e, 0, sizeof(corner), &count);
    PURR_REQUIRE(vertices && count == 3);
    for (uint32_t i = 0; i < count; i++) vertices[i].glow = 0.25f;
    PURR_CHECK(((const corner *)purr_list_at(first->vertices, 2, sizeof(corner)))->glow == 0.25f);
    PURR_CHECK(purr_pack_skinned_open(listed, 0, sizeof(corner), &count) == vertices && count == 3);
    PURR_CHECK(purr_pack_skinned_open(mapped, 1, sizeof(corner), &count) && count == 3);
    PURR_CHECK(purr_pack_skinned_open(e, 1, sizeof(corner), &count) == NULL && count == 0);
    PURR_CHECK(purr_pack_skinned_open(e, 0, 12u, &count) != NULL && count == 0);
    PURR_CHECK(purr_pack_skinned_open(listed, 2, sizeof(corner), &count) == NULL);
    PURR_CHECK(purr_pack_skinned_open(mapped, 2, sizeof(corner), &count) == NULL);
    const purr_pack_entry copied = *e;
    PURR_CHECK(purr_pack_skinned_open(&copied, 0, sizeof(corner), &count) == NULL);
    PURR_CHECK(!purr_pack_skinned_map_of(NULL).entries.at);
    purr_pack_unload();
    purr_scratch_free();
    free(bytes);
}

PURR_TEST(pack_skinned_verified_versions_follow_loaded_bytes_and_owned_copies)
{
    size_t size;
    uint8_t *bytes = build_skinned_pack(&size);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    const purr_skinned_lists model = purr_pack_skinned_of(purr_pack_find("Game.actor", PURR_PACK_SKINNED), sizeof(corner));
    uint64_t original, version;
    PURR_REQUIRE(purr_pack_skinned_version(model.data, &original));
    PURR_CHECK(original == purr_hash(purr_list_at(model.data, 0, 1u), PACK_SKIN_BYTES));
    PURR_CHECK(!purr_pack_skinned_version(model.vertices, &version));
    PURR_CHECK(!purr_pack_skinned_version(model.indices, &version));
    PURR_CHECK(!purr_pack_skinned_version((purr_list){model.data.at + 16u}, &version));
    PURR_CHECK(!purr_pack_skinned_version((purr_list){0}, &version));
    PURR_CHECK(!purr_pack_skinned_version(model.data, NULL));

    purr_list copy = purr_list_copy(model.data, 1u);
    purr_list_prepare(&copy, 1u, PURR_IN_SCRATCH);
    PURR_CHECK(!purr_pack_skinned_version(copy, &version));
    // The owned copy is the same model: valid, with the same palette of the same pose
    purr_list pose = {0};
    PURR_REQUIRE(purr_skinned_rest(model.data, &pose, PURR_IN_SCRATCH));
    PURR_CHECK(purr_skinned_valid(model.data) && purr_skinned_valid(copy));
    const purr_list packed_palette = purr_skinned_palette(model.data, pose), copied_palette = purr_skinned_palette(copy, pose);
    PURR_REQUIRE(purr_list_count(packed_palette) == 1 && purr_list_count(copied_palette) == 1);
    PURR_CHECK(memcmp(purr_list_at(packed_palette, 0, sizeof(purr_float4x4)),
                      purr_list_at(copied_palette, 0, sizeof(purr_float4x4)), sizeof(purr_float4x4)) == 0);
    // An edit of the copy is the copy's alone: the packed model keeps its bytes, its version and its influences
    uint8_t *owned = purr_list_at_mut(copy, 0, 1u);
    skin_float(owned, 500u, 2.0f);
    PURR_CHECK(purr_pack_skinned_version(model.data, &version) && version == original);
    PURR_CHECK(purr_hash(purr_list_at(model.data, 0, 1u), PACK_SKIN_BYTES) == original);
    skin_word(owned, 496u, UINT32_MAX); // An influence of a palette the model hasn't got
    PURR_CHECK(!purr_skinned_valid(copy) && purr_skinned_valid(model.data));
    PURR_CHECK(purr_list_count(purr_skinned_palette(model.data, (purr_list){0})) == 0); // No pose, no palette

    purr_pack_header header;
    memcpy(&header, bytes, sizeof header);
    // The replacement reuses the same byte-list handle with different valid
    // content. Its registry must report the new content rather than the old.
    skin_float(bytes + header.region_at + skinned_blocks[0][0] + sizeof(purr_block), 500u, 3.0f);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    PURR_REQUIRE(purr_pack_skinned_version(model.data, &version));
    PURR_CHECK(version != original);
    PURR_CHECK(version == purr_hash(purr_list_at(model.data, 0, 1u), PACK_SKIN_BYTES));
    PURR_CHECK(purr_skinned_valid(model.data) && purr_list_count(purr_skinned_palette(model.data, pose)) == 1);
    // A structurally valid pack containing a malformed model clears all of
    // that model's records and must also clear the old registration.
    skin_word(bytes + header.region_at + skinned_blocks[0][0] + sizeof(purr_block), 120u, 0u);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    PURR_CHECK(!purr_pack_skinned_version(model.data, &version));
    PURR_CHECK(!purr_skinned_valid(model.data));
    purr_pack_unload();
    PURR_CHECK(!purr_pack_skinned_version(model.data, &version));
    PURR_CHECK(!purr_skinned_valid(model.data) && purr_list_count(purr_skinned_palette(model.data, pose)) == 0);
    purr_scratch_free();
    free(bytes);
}

PURR_TEST(pack_skinned_verified_versions_grow_and_exclude_ordinary_bytes)
{
    enum { MODELS = 24 };
    purr_pack_builder b = {0};
    uint64_t offsets[MODELS][3], raw = 0;
    uint64_t versions[MODELS];
    for (uint32_t i = 0; i <= MODELS; i++) {
        uint8_t data[PACK_SKIN_BYTES], h[32];
        pack_skin_blob(data, (float)i + 1.0f);
        purr_sha256_of(data, sizeof data, h);
        uint32_t chars;
        const uint64_t at = purr_pack_bytes(&b, h, data, sizeof data, &chars);
        if (i == MODELS) { raw = at; continue; }
        offsets[i][0] = at;
        versions[i] = purr_hash(data, sizeof data);
        const corner vertices[3] = {{{0, 0, 0}, {0, 0, 1}, 0}, {{1, 0, 0}, {0, 0, 1}, 0}, {{0, (float)i + 1.0f, 0}, {0, 0, 1}, 0}};
        purr_sha256_of(vertices, sizeof vertices, h);
        const uint32_t indices[3] = {0, 2, 1};
        purr_pack_mesh(&b, h, vertices, sizeof(corner), 3u, indices, 3u, &offsets[i][1]);
    }
    const uint64_t list = purr_pack_skinned_list(&b, &offsets[0][0], MODELS);
    purr_pack_name(&b, "Game.actors", PURR_PACK_SKINNEDS, list, MODELS, CORNER_LAYOUT);
    purr_pack_name(&b, "Game.raw", PURR_PACK_BYTES, raw, PACK_SKIN_BYTES, 0u);
    size_t size;
    uint8_t *bytes = purr_pack_end(&b, &size);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    const purr_list models = {purr_pack_handle(purr_pack_find("Game.actors", PURR_PACK_SKINNEDS))};
    for (uint32_t i = 0; i < MODELS; i++) {
        const purr_skinned_lists *model = purr_list_at(models, (int32_t)i, sizeof *model);
        uint64_t version;
        PURR_REQUIRE(model && purr_pack_skinned_version(model->data, &version));
        PURR_CHECK(version == versions[i]);
    }
    const purr_list ordinary = {purr_pack_handle(purr_pack_find("Game.raw", PURR_PACK_BYTES))};
    uint64_t version;
    PURR_CHECK(purr_skinned_valid(ordinary));
    PURR_CHECK(!purr_pack_skinned_version(ordinary, &version));
    purr_pack_unload();
    purr_scratch_free();
    free(bytes);
}

PURR_TEST(pack_skinned_proof_identities_follow_loaded_blocks)
{
    size_t size;
    uint8_t *bytes = build_skinned_pack(&size);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    const purr_skinned_lists model = purr_pack_skinned_of(purr_pack_find("Game.actor", PURR_PACK_SKINNED), sizeof(corner));
    const purr_list listed = {purr_pack_handle(purr_pack_find("Game.actors", PURR_PACK_SKINNEDS))};
    const purr_skinned_lists *first = purr_list_at(listed, 0, sizeof *first);
    const purr_skinned_lists *second = purr_list_at(listed, 1, sizeof *second);
    PURR_REQUIRE(first && second);
    uint64_t identity, version, same, other;
    PURR_REQUIRE(purr_pack_skinned_proof(model.data, &identity, &version));
    PURR_CHECK(identity != 0u);
    bool nonnegative = false;
    PURR_REQUIRE(purr_pack_skinned_sample_proof(model.data, &nonnegative));
    PURR_CHECK(nonnegative && purr_pack_skinned_sample_proof(model.data, NULL));
    PURR_REQUIRE(purr_pack_skinned_proof(first->data, &same, NULL));
    PURR_CHECK(same == identity);
    PURR_REQUIRE(purr_pack_skinned_proof(second->data, &other, NULL));
    PURR_CHECK(other != 0u && other != identity);
    PURR_REQUIRE(purr_pack_skinned_proof(model.data, NULL, &same));
    PURR_CHECK(same == version && purr_pack_skinned_proof(model.data, NULL, NULL));
    purr_list copy = purr_list_copy(model.data, 1u);
    purr_list_prepare(&copy, 1u, PURR_IN_SCRATCH);
    same = identity;
    other = version;
    PURR_CHECK(!purr_pack_skinned_proof(copy, &same, &other));
    PURR_CHECK(same == identity && other == version);
    PURR_CHECK(!purr_pack_skinned_sample_proof(copy, &nonnegative) && nonnegative);
    PURR_CHECK(!purr_pack_skinned_proof((purr_list){0}, &same, &other));

    // A rejected load retains the current proof; equal successful loads must
    // replace it even when the numeric handle and canonical hash stay equal.
    PURR_CHECK(!purr_pack_load(bytes, sizeof(purr_pack_header) - 1u));
    PURR_REQUIRE(purr_pack_skinned_proof(model.data, &same, NULL));
    PURR_CHECK(same == identity);
    nonnegative = false;
    PURR_REQUIRE(purr_pack_skinned_sample_proof(model.data, &nonnegative));
    PURR_CHECK(nonnegative);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    PURR_REQUIRE(purr_pack_skinned_proof(model.data, &same, &other));
    PURR_CHECK(same != 0u && same != identity && other == version);
    const uint64_t replacement = same;
    purr_pack_unload();
    PURR_CHECK(!purr_pack_skinned_proof(model.data, &same, &other));
    PURR_CHECK(same == replacement && other == version);
    PURR_CHECK(!purr_pack_skinned_sample_proof(model.data, &nonnegative) && nonnegative);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    PURR_REQUIRE(purr_pack_skinned_proof(model.data, &same, &other));
    PURR_CHECK(same != 0u && same != replacement && same != identity && other == version);
    purr_pack_unload();
    purr_scratch_free();
    free(bytes);
}

PURR_TEST(pack_skinned_verified_versions_invalidate_geometry_aliases)
{
    purr_pack_builder b = {0};
    uint8_t data[PACK_SKIN_BYTES], h[32], carrier[sizeof(purr_block) + PACK_SKIN_BYTES];
    pack_skin_blob(data, 1.0f);
    const purr_block inner = {.a = PACK_SKIN_BYTES, .b = PACK_SKIN_BYTES};
    memcpy(carrier, &inner, sizeof inner);
    memcpy(carrier + sizeof inner, data, sizeof data);
    purr_sha256_of(carrier, sizeof carrier, h);
    const uint32_t repeated[3] = {0u, 0u, 0u};
    uint64_t writable[2];
    purr_pack_mesh(&b, h, carrier, sizeof carrier, 1u, repeated, 3u, writable);
    purr_pack_name(&b, "Game.writable", PURR_PACK_MESH, writable[0], writable[1], 1u);
    uint64_t offsets[2][3];
    for (uint32_t i = 0; i < 2u; i++) {
        pack_skin_blob(data, (float)i + 1.0f);
        purr_sha256_of(data, sizeof data, h);
        uint32_t chars;
        offsets[i][0] = i ? purr_pack_bytes(&b, h, data, sizeof data, &chars) : writable[0] + sizeof(purr_block);
        const corner vertices[3] = {{{0, 0, 0}, {0, 0, 1}, 0}, {{1, 0, 0}, {0, 0, 1}, 0},
                                   {{0, (float)i + 1.0f, 0}, {0, 0, 1}, 0}};
        purr_sha256_of(vertices, sizeof vertices, h);
        const uint32_t indices[3] = {0u, 2u, 1u};
        purr_pack_mesh(&b, h, vertices, sizeof(corner), 3u, indices, 3u, &offsets[i][1]);
    }
    const uint64_t list = purr_pack_skinned_list(&b, &offsets[0][0], 2u);
    purr_pack_name(&b, "Game.actors", PURR_PACK_SKINNEDS, list, 2u, CORNER_LAYOUT);
    size_t size;
    uint8_t *bytes = purr_pack_end(&b, &size);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    const purr_list models = {purr_pack_handle(purr_pack_find("Game.actors", PURR_PACK_SKINNEDS))};
    const purr_skinned_lists *aliased = purr_list_at(models, 0, sizeof *aliased);
    const purr_skinned_lists *separate = purr_list_at(models, 1, sizeof *separate);
    uint64_t version, aliased_identity, separate_identity;
    PURR_REQUIRE(aliased && separate && purr_pack_skinned_version(aliased->data, &version));
    PURR_REQUIRE(purr_pack_skinned_version(separate->data, &version));
    PURR_REQUIRE(purr_pack_skinned_proof(aliased->data, &aliased_identity, NULL));
    PURR_REQUIRE(purr_pack_skinned_proof(separate->data, &separate_identity, NULL));
    purr_list pose = {0};
    uint32_t count;
    PURR_REQUIRE(purr_skinned_rest(aliased->data, &pose, PURR_IN_SCRATCH));
    PURR_REQUIRE(purr_skinned_valid(aliased->data) && purr_list_count(purr_skinned_palette(aliased->data, pose)) == 1);
    uint8_t *to = purr_pack_mesh_open(purr_pack_find("Game.writable", PURR_PACK_MESH), 0u, sizeof carrier, &count);
    PURR_REQUIRE(to && count == 1u);
    skin_word(to + sizeof(purr_block), 496u, UINT32_MAX);
    purr_pack_mesh_updated(to, sizeof carrier);
    PURR_CHECK(!purr_pack_skinned_version(aliased->data, &version));
    PURR_CHECK(purr_pack_skinned_version(separate->data, &version));
    uint64_t current_identity = aliased_identity;
    PURR_CHECK(!purr_pack_skinned_proof(aliased->data, &current_identity, NULL));
    PURR_CHECK(current_identity == aliased_identity);
    PURR_REQUIRE(purr_pack_skinned_proof(separate->data, &current_identity, NULL));
    PURR_CHECK(current_identity == separate_identity);
    PURR_CHECK(!purr_skinned_valid(aliased->data) && purr_skinned_valid(separate->data));
    // The aliased list header can change too. Check its actual packed span
    // before using its claimed size or any canonical table offsets.
    skin_word(to, offsetof(purr_block, a), INT32_MAX);
    skin_word(to, offsetof(purr_block, b), INT32_MAX);
    skin_word(to + sizeof(purr_block), 8u, INT32_MAX);
    skin_word(to + sizeof(purr_block), 20u, INT32_MAX - 119u);
    purr_pack_mesh_updated(to, sizeof carrier);
    PURR_CHECK(!purr_skinned_valid(aliased->data));
    PURR_CHECK(purr_list_count(purr_skinned_palette(aliased->data, pose)) == 0);
    purr_pack_header header;
    memcpy(&header, bytes, sizeof header);
    const purr_list end = {purr_handle_of(PURR_IN_SCRATCH, PURR_PACK_BASE + header.region_size - 4u)};
    PURR_CHECK(!purr_skinned_valid(end));
    purr_pack_unload();
    purr_scratch_free();
    free(bytes);
}

PURR_TEST(pack_skinned_verified_versions_follow_load_sanitization)
{
    enum { BLOB_BYTES = 576 };
    for (uint32_t variant = 0; variant < 2u; variant++) {
        purr_pack_builder b = {0};
        uint8_t data[BLOB_BYTES] = {0}, h[32];
        pack_skin_blob(data, 1.0f);
        skin_word(data, 8u, sizeof data);
        const uint32_t nested = variant ? 304u : 528u;
        const purr_block inner = {.a = 1u, .b = 1u};
        memcpy(data + nested, &inner, sizeof inner);
        // Its record's three handles, all bits set
        if (!variant) {
            for (uint32_t i = 0; i < (uint32_t)sizeof(purr_skinned_lists) / 4u; i++) skin_word(data, nested + (uint32_t)sizeof inner + i * 4u, UINT32_MAX);
        }
        PURR_REQUIRE(purr_skinned_data_validate(data, sizeof data));
        const uint64_t before = purr_hash(data, sizeof data);
        purr_sha256_of(data, sizeof data, h);
        uint32_t chars;
        uint64_t offsets[3];
        offsets[0] = purr_pack_bytes(&b, h, data, sizeof data, &chars);
        const corner vertices[3] = {{{0, 0, 0}, {0, 0, 1}, 0}, {{1, 0, 0}, {0, 0, 1}, 0}, {{0, 1, 0}, {0, 0, 1}, 0}};
        purr_sha256_of(vertices, sizeof vertices, h);
        const uint32_t indices[3] = {0u, 2u, 1u};
        purr_pack_mesh(&b, h, vertices, sizeof(corner), 3u, indices, 3u, &offsets[1]);
        const uint64_t model = purr_pack_skinned_list(&b, offsets, 1u);
        purr_pack_name(&b, "Game.actor", PURR_PACK_SKINNED, model, 1u, CORNER_LAYOUT);
        // The later invalid record aliases either unused bytes or a vertex's
        // influence count. Clearing it changes valid bytes or spoils the model
        // after the first record's complete validation.
        purr_pack_name(&b, "Game.bad", PURR_PACK_SKINNED, offsets[0] + sizeof(purr_block) + nested, 1u, CORNER_LAYOUT);
        size_t size;
        uint8_t *bytes = purr_pack_end(&b, &size);
        PURR_REQUIRE(purr_pack_load(bytes, size));
        const purr_skinned_lists loaded = purr_pack_skinned_of(purr_pack_find("Game.actor", PURR_PACK_SKINNED), sizeof(corner));
        uint64_t version;
        if (variant) {
            PURR_CHECK(!purr_pack_skinned_version(loaded.data, &version));
            PURR_CHECK(!purr_skinned_valid(loaded.data));
        } else {
            PURR_REQUIRE(purr_pack_skinned_version(loaded.data, &version));
            PURR_CHECK(version != before);
            PURR_CHECK(version == purr_hash(purr_list_at(loaded.data, 0, 1u), sizeof data));
            PURR_CHECK(purr_skinned_valid(loaded.data));
        }
        PURR_CHECK(!purr_pack_skinned_of(purr_pack_find("Game.bad", PURR_PACK_SKINNED), sizeof(corner)).data.at);
        purr_pack_unload();
        purr_scratch_free();
        free(bytes);
    }
}

PURR_TEST(pack_skinned_spoiled_models_and_counts_clear_all_handles)
{
    size_t size;
    uint8_t *bytes = build_skinned_pack(&size);
    purr_pack_header header;
    memcpy(&header, bytes, sizeof header);
    uint8_t *region = bytes + header.region_at;
    const uint32_t parent = 0u;
    memcpy(region + skinned_blocks[0][0] + sizeof(purr_block) + 120u, &parent, sizeof parent);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    PURR_CHECK(!purr_pack_skinned_of(purr_pack_find("Game.actor", PURR_PACK_SKINNED), sizeof(corner)).data.at);
    const purr_list models = {purr_pack_handle(purr_pack_find("Game.actors", PURR_PACK_SKINNEDS))};
    const purr_skinned_lists *first = purr_list_at(models, 0, sizeof *first), *second = purr_list_at(models, 1, sizeof *second);
    PURR_REQUIRE(first && second);
    PURR_CHECK(!first->data.at && !first->vertices.at && !first->indices.at && purr_list_count(second->vertices) == 3);
    const purr_map named = purr_pack_skinned_map_of(purr_pack_find("Game.namedActors", PURR_PACK_SKINNED_MAP));
    const skinned_prop_entry *entry = purr_map_entry(named, 0, &text_skinned_kind);
    PURR_CHECK(entry && !entry->value.data.at && !entry->value.vertices.at && !entry->value.indices.at);
    purr_pack_unload();
    free(bytes);

    bytes = build_skinned_pack(&size);
    memcpy(&header, bytes, sizeof header);
    region = bytes + header.region_at;
    purr_block vertices;
    memcpy(&vertices, region + skinned_blocks[0][1], sizeof vertices);
    vertices.a = vertices.b = 2u; // Whole geometry, wrong count for the influences.
    memcpy(region + skinned_blocks[0][1], &vertices, sizeof vertices);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    PURR_CHECK(!purr_pack_skinned_of(purr_pack_find("Game.actor", PURR_PACK_SKINNED), sizeof(corner)).vertices.at);
    purr_pack_unload();
    free(bytes);
}

PURR_TEST(pack_skinned_spans_handles_indices_and_maps_are_checked)
{
    size_t size;
    uint8_t *bytes = build_skinned_pack(&size), *copy = malloc(size);
    PURR_REQUIRE(copy != NULL);
    purr_pack_header header;
    memcpy(&header, bytes, sizeof header);
    uint32_t first_slot;
    memcpy(&first_slot, bytes + header.region_at + skinned_index + sizeof(purr_block), sizeof first_slot);
    purr_block vertex_block;
    memcpy(&vertex_block, bytes + header.region_at + skinned_blocks[0][1], sizeof vertex_block);
    const pack_change changes[] = {
        {skinned_blocks[0][0] + offsetof(purr_block, a), UINT32_MAX, 4u}, // Byte count past the region.
        {skinned_blocks[0][1] + offsetof(purr_block, link), purr_block_link(purr_block_class(&vertex_block), header.region_size),
         8u}, // Vertex metadata outside the region.
        {skinned_blocks[0][2] + sizeof(purr_block), 2u, 4u}, // Valid vertex ID, different canonical index.
        {skinned_single + sizeof(purr_block), purr_handle_of(PURR_IN_SCRATCH, PURR_PACK_BASE + header.region_size - 8u), 8u},
        {skinned_single + sizeof(purr_block), purr_handle_of(PURR_IN_MATCH, skinned_blocks[0][0]), 8u}, // A non-pack handle.
        {skinned_single + offsetof(purr_block, a), UINT32_MAX, 4u}, // Record block count exceeds its bytes.
        {skinned_index + sizeof(purr_block), 3u, 4u}, // Index points past the map's rows.
        {skinned_map + sizeof(purr_block) + offsetof(skinned_prop_entry, key), UINT64_MAX, 8u}, // Key points nowhere.
        {skinned_map + sizeof(purr_block), 0u, 4u}, // An insertion order must be positive and match source order.
        {skinned_map + sizeof(purr_block) + sizeof(uint32_t), UINT32_MAX, 4u}, // Invalid high bits of the signed order.
        {skinned_index + sizeof(purr_block), first_slot == 1u ? 2u : 1u, 4u}, // An in-range slot cannot duplicate or omit a row.
    };
    for (uint32_t i = 0; i < sizeof changes / sizeof changes[0]; i++) {
        memcpy(copy, bytes, size);
        apply_change(copy + header.region_at, changes[i]);
        PURR_REQUIRE(purr_pack_load(copy, size));
        if (i < 6u) PURR_CHECK(!purr_pack_skinned_of(purr_pack_find("Game.actor", PURR_PACK_SKINNED), sizeof(corner)).data.at);
        else PURR_CHECK(!purr_pack_skinned_map_of(purr_pack_find("Game.namedActors", PURR_PACK_SKINNED_MAP)).entries.at);
        purr_pack_unload();
    }
    memcpy(copy, bytes, size);
    misplace_skinned_index(copy, &header);
    PURR_REQUIRE(purr_pack_load(copy, size));
    PURR_CHECK(!purr_pack_skinned_map_of(purr_pack_find("Game.namedActors", PURR_PACK_SKINNED_MAP)).entries.at);
    purr_pack_unload();
    free(copy);
    free(bytes);
}

PURR_TEST(pack_skinned_content_preflight_keeps_the_loaded_pack)
{
    size_t size;
    uint8_t *bytes = build_skinned_pack(&size);
    purr_pack_header header;
    memcpy(&header, bytes, sizeof header);
    uint8_t hashes[64], map_hashes[64];
    for (uint32_t i = 0; i < 2; i++) {
        const uint8_t *data = bytes + header.region_at + skinned_blocks[i][0] + sizeof(purr_block);
        purr_sha256_of(data, PACK_SKIN_BYTES, hashes + i * 32u);
        purr_sha256 content;
        purr_sha256_init(&content);
        purr_sha256_add(&content, i ? "second" : "first", i ? 6u : 5u);
        purr_sha256_add(&content, data, PACK_SKIN_BYTES);
        purr_sha256_end(&content, map_hashes + i * 32u);
    }
    PURR_CHECK(purr_pack_skinned_content(bytes, size, "Game.actor", PURR_PACK_SKINNED, CORNER_LAYOUT, hashes, 1));
    PURR_CHECK(purr_pack_skinned_content(bytes, size, "Game.actors", PURR_PACK_SKINNEDS, CORNER_LAYOUT, hashes, 2));
    PURR_CHECK(purr_pack_skinned_content(bytes, size, "Game.namedActors", PURR_PACK_SKINNED_MAP, CORNER_LAYOUT, map_hashes, 2));
    PURR_CHECK(!purr_pack_skinned_content(bytes, size, "Game.actor", PURR_PACK_SKINNED, CORNER_LAYOUT + 1u, hashes, 1));
    PURR_CHECK(!purr_pack_skinned_content(bytes, size, "Game.actor", PURR_PACK_SKINNEDS, CORNER_LAYOUT, hashes, 1));
    PURR_CHECK(!purr_pack_skinned_content(bytes, size, "Game.actors", PURR_PACK_SKINNEDS, CORNER_LAYOUT, hashes, 1));
    PURR_CHECK(!purr_pack_skinned_content(bytes, size, "Game.unknown", PURR_PACK_SKINNED, CORNER_LAYOUT, hashes, 1));
    PURR_CHECK(!purr_pack_skinned_content(bytes, size, "Game.actor", PURR_PACK_SKINNED, CORNER_LAYOUT, hashes + 32u, 1));
    PURR_REQUIRE(purr_pack_load(bytes, size));
    const purr_skinned_lists original = purr_pack_skinned_of(purr_pack_find("Game.actor", PURR_PACK_SKINNED), sizeof(corner));
    PURR_REQUIRE(original.data.at != 0u);
    uint8_t *copy = malloc(size);
    PURR_REQUIRE(copy != NULL);
    memcpy(copy, bytes, size);
    skin_float(copy + header.region_at + skinned_blocks[0][0] + sizeof(purr_block), 244u, 2.0f);
    PURR_CHECK(!purr_pack_skinned_content(copy, size, "Game.actor", PURR_PACK_SKINNED, CORNER_LAYOUT, hashes, 1));
    const purr_skinned_lists kept = purr_pack_skinned_of(purr_pack_find("Game.actor", PURR_PACK_SKINNED), sizeof(corner));
    PURR_CHECK(kept.data.at == original.data.at && kept.vertices.at == original.vertices.at && purr_list_count(kept.vertices) == 3);
    memcpy(copy, bytes, size);
    purr_handle key;
    memcpy(&key, copy + header.region_at + skinned_map + sizeof(purr_block) + offsetof(skinned_prop_entry, key), sizeof key);
    const uint64_t key_at = purr_handle_offset(key) - PURR_PACK_BASE;
    memcpy(copy + header.region_at + key_at + sizeof(purr_block), "third", 5u);
    PURR_CHECK(!purr_pack_skinned_content(copy, size, "Game.namedActors", PURR_PACK_SKINNED_MAP, CORNER_LAYOUT, map_hashes, 2));
    memcpy(copy, bytes, size);
    misplace_skinned_index(copy, &header);
    PURR_CHECK(!purr_pack_skinned_content(copy, size, "Game.namedActors", PURR_PACK_SKINNED_MAP, CORNER_LAYOUT, map_hashes, 2));
    for (size_t n = 0; n < size; n++) {
        uint8_t *cut = malloc(n ? n : 1u);
        PURR_REQUIRE(cut != NULL);
        if (n) memcpy(cut, bytes, n);
        PURR_CHECK(!purr_pack_skinned_content(cut, n, "Game.actors", PURR_PACK_SKINNEDS, CORNER_LAYOUT, hashes, 2));
        free(cut);
    }
    // An entry, record or byte handle cannot redirect the hash read outside
    // the supplied region, even when the rest of the pack is whole.
    uint32_t first_slot;
    memcpy(&first_slot, bytes + header.region_at + skinned_index + sizeof(purr_block), sizeof first_slot);
    const pack_change changes[] = {
        {header.region_at + skinned_list + offsetof(purr_block, a), UINT32_MAX, 4u},
        {header.region_at + skinned_list + sizeof(purr_block), UINT64_MAX, 8u}, // The first record's handle
        {header.region_at + skinned_blocks[0][0] + offsetof(purr_block, a), UINT32_MAX, 4u},
        {header.region_at + skinned_index + sizeof(purr_block), 3u, 4u},
        {header.region_at + skinned_map + sizeof(purr_block), 0u, 4u},
        {header.region_at + skinned_map + sizeof(purr_block) + sizeof(uint32_t), UINT32_MAX, 4u},
        {header.region_at + skinned_index + sizeof(purr_block), first_slot == 1u ? 2u : 1u, 4u},
    };
    for (uint32_t i = 0; i < sizeof changes / sizeof changes[0]; i++) {
        memcpy(copy, bytes, size);
        apply_change(copy, changes[i]);
        const bool map = i >= 3u;
        PURR_CHECK(!purr_pack_skinned_content(copy, size, map ? "Game.namedActors" : "Game.actors",
                                             map ? PURR_PACK_SKINNED_MAP : PURR_PACK_SKINNEDS, CORNER_LAYOUT, map ? map_hashes : hashes, 2));
    }
    purr_pack_unload();
    free(copy);
    free(bytes);
}

static uint64_t leveled_blocks[2], unleveled_blocks[2];

static uint8_t *build_levels(size_t *size, const bool lead)
{
    purr_pack_builder b = {0};
    uint8_t h[32];
    uint32_t chars;
    if (lead) {
        hash_of("lead", h);
        purr_pack_name(&b, "Game.lead", PURR_PACK_TEXT, purr_pack_bytes(&b, h, "moved along", 11, &chars), 11, chars);
    }
    const corner tree[4] = {{{0, 0, 0}, {0, 0, 1}, 0}, {{1, 0, 0}, {0, 0, 1}, 0}, {{1, 1, 0}, {0, 0, 1}, 0}, {{0, 1, 0}, {0, 0, 1}, 0}};
    static const uint32_t whole[12] = {0, 2, 1, 0, 3, 2, 0, 3, 1, 1, 3, 2};
    static const uint32_t simpler[9] = {0, 2, 1, 0, 3, 2, 0, 2, 1};
    const purr_mesh_levels levels = {.multiplier = 2.0f, .center = {0.5f, 0.5f, 0.0f}, .radius = 0.75f, .count = 2, .error = {0.01f, 0.25f},
                                     .first = {0, 6}, .indices = {6, 3}, .index = simpler, .index_count = 9};
    hash_of("tree.glb with levels", h);
    purr_pack_mesh_levels(&b, h, tree, sizeof(corner), 4, whole, 12, &levels, leveled_blocks);
    hash_of("tree.glb", h);
    purr_pack_mesh_levels(&b, h, tree, sizeof(corner), 4, whole, 12, NULL, unleveled_blocks);
    purr_pack_name(&b, "Game.tree", PURR_PACK_MESH, leveled_blocks[0], leveled_blocks[1], CORNER_LAYOUT);
    purr_pack_name(&b, "Game.plain", PURR_PACK_MESH, unleveled_blocks[0], unleveled_blocks[1], CORNER_LAYOUT);
    const purr_vertex3 flat[4] = {{.position = {0, 0, 0}}, {.position = {1, 0, 0}}, {.position = {1, 1, 0}}, {.position = {0, 1, 0}}};
    uint64_t flat_blocks[2];
    hash_of("flat.glb with levels", h);
    purr_pack_mesh_levels(&b, h, flat, sizeof(purr_vertex3), 4, whole, 12, &levels, flat_blocks);
    purr_pack_name(&b, "Game.flat", PURR_PACK_MESH, flat_blocks[0], flat_blocks[1], 3u);
    return purr_pack_end(&b, size);
}

PURR_TEST(pack_prehashed_lookup_preserves_names_kinds_layouts_and_reload)
{
    uint8_t name[32], missing[32];
    hash_of("Game.tree", name);
    hash_of("Game.no_such_asset", missing);
    for (int load = 0; load < 2; load++) {
        size_t size;
        uint8_t *bytes = build_meshes(&size, load != 0, (float)load);
        PURR_REQUIRE(bytes && purr_pack_load(bytes, size));
        const purr_pack_entry *e = purr_pack_find("Game.tree", PURR_PACK_MESH);
        PURR_REQUIRE(e);
        PURR_CHECK(purr_pack_find_id(name, PURR_PACK_MESH) == e);
        PURR_CHECK(purr_pack_find_mesh_id(name, PURR_PACK_MESH, CORNER_LAYOUT) == e);
        PURR_CHECK(purr_pack_find_id(name, PURR_PACK_TEXT) == NULL);
        PURR_CHECK(purr_pack_find_id(missing, PURR_PACK_MESH) == NULL);
        PURR_CHECK(purr_pack_find_id(NULL, PURR_PACK_MESH) == NULL);
        PURR_CHECK(purr_pack_find_mesh_id(name, PURR_PACK_MESH, CORNER_LAYOUT + 1u) == NULL);
        PURR_CHECK(purr_pack_find_mesh_id(NULL, PURR_PACK_MESH, CORNER_LAYOUT) == NULL);
        free(bytes);
    }
    purr_pack_unload();
    PURR_CHECK(purr_pack_find_id(name, PURR_PACK_MESH) == NULL);
}

PURR_TEST(pack_meshes_have_levels_of_detail_beside_their_lists)
{
    for (int lead = 0; lead < 2; lead++) {
        size_t size;
        uint8_t *bytes = build_levels(&size, lead != 0);
        PURR_REQUIRE(purr_pack_load(bytes, size));
        const purr_mesh_lists tree = purr_pack_mesh_of(purr_pack_find("Game.tree", PURR_PACK_MESH), sizeof(corner));
        const purr_mesh_lists plain = purr_pack_mesh_of(purr_pack_find("Game.plain", PURR_PACK_MESH), sizeof(corner));
        PURR_REQUIRE(purr_list_count(tree.vertices) == 4 && purr_list_count(tree.indices) == 12 && purr_list_count(plain.indices) == 12);
        PURR_CHECK(*(const uint32_t *)purr_list_at(tree.indices, 11, sizeof(uint32_t)) == 2u);
        PURR_CHECK(tree.indices.at != plain.indices.at);
        purr_mesh_levels found = {0};
        PURR_REQUIRE(purr_pack_list_levels(tree.indices, &found));
        PURR_CHECK(found.count == 2 && found.index_count == 9 && found.radius == 0.75f && found.center[1] == 0.5f);
        PURR_CHECK(found.error[0] == 0.01f && found.error[1] == 0.25f);
        PURR_CHECK(found.multiplier == 2.0f);
        PURR_CHECK(found.first[0] == 0 && found.indices[0] == 6 && found.first[1] == 6 && found.indices[1] == 3);
        PURR_REQUIRE(found.index != NULL);
        PURR_CHECK(found.index[0] == 0 && found.index[1] == 2 && found.index[8] == 1);
        purr_mesh_levels none = {.count = 9};
        PURR_CHECK(!purr_pack_list_levels(plain.indices, &none) && none.count == 9);
        PURR_CHECK(!purr_pack_list_levels(tree.vertices, &none) && !purr_pack_list_levels((purr_list){0}, &none));
        // The built-in vertex's mesh has its levels the same way: its second is the last three of the nine
        const purr_mesh_lists flat = purr_pack_mesh_of(purr_pack_find("Game.flat", PURR_PACK_MESH), sizeof(purr_vertex3));
        purr_mesh_levels flat_levels = {0};
        PURR_REQUIRE(purr_list_count(flat.vertices) == 4 && purr_pack_list_levels(flat.indices, &flat_levels));
        PURR_CHECK(flat_levels.count == 2 && flat_levels.index_count == 9 && flat_levels.first[1] == 6 && flat_levels.indices[1] == 3);
        PURR_REQUIRE(flat_levels.index != NULL);
        PURR_CHECK(flat_levels.index[6] == 0 && flat_levels.index[7] == 2 && flat_levels.index[8] == 1);
        purr_pack_unload();
        PURR_CHECK(!purr_pack_list_levels(tree.indices, &none));
        free(bytes);
    }
}

PURR_TEST(pack_levels_of_detail_spoiled_are_none)
{
    size_t size;
    uint8_t *bytes = build_levels(&size, true);
    purr_pack_header header;
    memcpy(&header, bytes, sizeof header);
    uint8_t *region = bytes + header.region_at;
    // Where the levels are: the 8 bytes after the indices' version and element size, less 1
    purr_block faces;
    memcpy(&faces, region + leveled_blocks[1], sizeof faces);
    uint8_t *names = region + leveled_blocks[1] + purr_block_next(&faces) + 2u * sizeof(uint64_t);
    uint64_t named;
    memcpy(&named, names, sizeof named);
    PURR_REQUIRE(named != 0 && (named - 1u) % 4u == 0);
    uint32_t *words = (uint32_t *)(void *)(region + (size_t)(named - 1u) + sizeof(purr_block));
    uint32_t kept[28];
    memcpy(kept, words, sizeof kept);
    const struct {
        uint32_t word, value;
    } spoils[] = {
        {4, 0}, {4, 8}, {4, UINT32_MAX},        // How many levels
        {5, 1000000u}, {5, UINT32_MAX},         // How many indices
        {7, 10}, {8, 12}, {8, 5}, {11, 7},      // A level past the indices, or not whole triangles
        {6, 0x7FC00000u}, {9, 0}, {9, 0xFF800000u}, // An error that's no number, or under the level before's
        {3, 0x7FC00000u}, {3, 0xBF800000u}, {1, 0x7F800000u}, // A ball that's none
        {27, 0x7FC00000u}, {27, 0xBF800000u}, {27, 0x7F800000u}, // Invalid asset multipliers
    };
    purr_mesh_levels found;
    for (size_t i = 0; i < sizeof spoils / sizeof spoils[0]; i++) {
        words[spoils[i].word] = spoils[i].value;
        PURR_REQUIRE(purr_pack_load(bytes, size));
        const purr_mesh_lists tree = purr_pack_mesh_of(purr_pack_find("Game.tree", PURR_PACK_MESH), sizeof(corner));
        PURR_CHECK(purr_list_count(tree.indices) == 12);
        PURR_CHECK(!purr_pack_list_levels(tree.indices, &found));
        memcpy(words, kept, sizeof kept);
    }
    const uint64_t places[] = {header.region_size + 1u, header.region_size - 3u, named + 2u, UINT32_MAX, UINT64_MAX};
    for (size_t i = 0; i < sizeof places / sizeof places[0]; i++) {
        memcpy(names, &places[i], sizeof named);
        PURR_REQUIRE(purr_pack_load(bytes, size));
        const purr_mesh_lists tree = purr_pack_mesh_of(purr_pack_find("Game.tree", PURR_PACK_MESH), sizeof(corner));
        PURR_CHECK(!purr_pack_list_levels(tree.indices, &found));
    }
    memcpy(names, &named, sizeof named);
    PURR_REQUIRE(purr_pack_load(bytes, size));
    const purr_mesh_lists tree = purr_pack_mesh_of(purr_pack_find("Game.tree", PURR_PACK_MESH), sizeof(corner));
    PURR_CHECK(purr_pack_list_levels(tree.indices, &found) && found.count == 2);
    words[27] = 0; // The formerly reserved/default word still means multiplier 1.
    PURR_REQUIRE(purr_pack_load(bytes, size));
    PURR_CHECK(purr_pack_list_levels(tree.indices, &found) && found.multiplier == 1.0f);
    purr_pack_unload();
    free(bytes);
}

// ---------------------------------------------------------------------------
// A pack compressed

// The loaded region's bytes: a copy to free().
static uint8_t *loaded_region(uint64_t *size)
{
    *size = purr_pack_region_size;
    const uint8_t *region = purr_pack_span(PURR_PACK_BASE, *size);
    uint8_t *copy = malloc(*size ? (size_t)*size : 1u);
    if (!copy || (*size && !region)) abort();
    if (*size) memcpy(copy, region, (size_t)*size);
    return copy;
}

// `bytes` compressed is smaller where `smaller`, the same bytes however its pieces are made, the pack it holds
// byte for byte, and loads as the same pack: its digest and its region. Frees `bytes`.
static void compressed_is_the_pack(uint8_t *bytes, const size_t size, const bool smaller)
{
    size_t packed_size, again_size, back_size = 0;
    uint8_t *packed = purr_pack_compress(bytes, size, NULL, &packed_size);
    uint8_t *again = purr_pack_compress(bytes, size, each_backwards, &again_size);
    PURR_REQUIRE(packed && again && packed_size == again_size && memcmp(packed, again, packed_size) == 0);
    purr_pack_compressed_header c;
    memcpy(&c, packed, sizeof c);
    PURR_CHECK(memcmp(c.magic, PURR_PACK_COMPRESSED_MAGIC, 8) == 0 && c.size == size
               && c.pieces == (size + PURR_PACK_PIECE - 1u) / PURR_PACK_PIECE);
    PURR_CHECK(packed_size <= size + sizeof c + c.pieces * sizeof(uint32_t)); // A piece is never more than itself
    if (smaller) PURR_CHECK(packed_size < size);
    uint8_t *back = purr_pack_expand(packed, packed_size, &back_size);
    PURR_REQUIRE(back && back_size == size && memcmp(back, bytes, size) == 0);
    PURR_CHECK(purr_pack_expand(bytes, size, &back_size) == NULL); // A pack that isn't compressed holds none
    PURR_REQUIRE(purr_pack_load(bytes, size));
    uint8_t digest[32], packed_digest[32];
    purr_pack_digest(digest);
    uint64_t region_size, packed_region_size;
    uint8_t *region = loaded_region(&region_size);
    purr_pack_unload();
    PURR_REQUIRE(purr_pack_load(packed, packed_size));
    purr_pack_digest(packed_digest);
    uint8_t *packed_region = loaded_region(&packed_region_size);
    PURR_CHECK(memcmp(digest, packed_digest, sizeof digest) == 0);
    PURR_CHECK(region_size == packed_region_size && memcmp(region, packed_region, (size_t)region_size) == 0);
    purr_pack_unload();
    free(region), free(packed_region), free(back), free(again), free(packed), free(bytes);
}

// A pack of two blocks: `plain` bytes that repeat, and `noise` bytes no compressor makes fewer
static uint8_t *mixed_pack(const uint32_t plain, const uint32_t noise, size_t *size)
{
    uint8_t *data = malloc((plain > noise ? plain : noise) + 1u);
    if (!data) abort();
    purr_pack_builder b = {0};
    uint8_t hash[32];
    uint32_t chars;
    for (uint32_t i = 0; i < plain; i++) data[i] = (uint8_t)("the same words over and over, "[i % 30u] + (i >> 16));
    purr_sha256_of(data, plain, hash);
    purr_pack_name(&b, "Game.plain", PURR_PACK_BYTES, purr_pack_bytes(&b, hash, data, plain, &chars), plain, 0);
    uint64_t state = 0x9E3779B97F4A7C15ull;
    for (uint32_t i = 0; i < noise; i++) {
        state ^= state << 13, state ^= state >> 7, state ^= state << 17;
        data[i] = (uint8_t)(state >> 32);
    }
    purr_sha256_of(data, noise, hash);
    purr_pack_name(&b, "Game.noise", PURR_PACK_BYTES, purr_pack_bytes(&b, hash, data, noise, &chars), noise, 0);
    free(data);
    return purr_pack_end(&b, size);
}

PURR_TEST(pack_compressed_loads_as_the_pack_it_holds)
{
    size_t size;
    uint8_t *bytes = build(&size);
    compressed_is_the_pack(bytes, size, true);
    bytes = build_meshes(&size, false, 2.0f);
    compressed_is_the_pack(bytes, size, true);
    // Many pieces of one byte: what the format makes fewest bytes of
    bytes = blob_pack(20u << 20, 7, 0, NULL, 0, &size);
    compressed_is_the_pack(bytes, size, true);
    // Nothing in it, and bytes that don't get fewer: kept as they are
    purr_pack_builder none = {0};
    bytes = purr_pack_end(&none, &size);
    compressed_is_the_pack(bytes, size, false);
    bytes = mixed_pack(0, 3000, &size);
    compressed_is_the_pack(bytes, size, false);
    // Pieces of both kinds in one file, whose region stays where it was built (zeros before it)
    bytes = mixed_pack(9u << 20, 9u << 20, &size);
    size_t packed_size;
    uint8_t *packed = purr_pack_compress(bytes, size, NULL, &packed_size);
    purr_pack_compressed_header c;
    memcpy(&c, packed, sizeof c);
    uint32_t kept = 0, fewer = 0;
    for (uint32_t i = 0; i < c.pieces; i++) {
        uint32_t stored;
        memcpy(&stored, packed + sizeof c + i * sizeof stored, sizeof stored);
        const uint64_t left = size - (uint64_t)i * PURR_PACK_PIECE, whole = left < PURR_PACK_PIECE ? left : PURR_PACK_PIECE;
        kept += stored == whole;
        fewer += stored < whole / 2u;
    }
    PURR_CHECK(c.pieces == 5 && kept >= 2 && fewer >= 2);
    PURR_REQUIRE(purr_pack_load(packed, packed_size));
    const purr_pack_entry *e = purr_pack_find("Game.noise", PURR_PACK_BYTES);
    PURR_REQUIRE(e != NULL && e->size == 9u << 20);
    purr_pack_header h;
    memcpy(&h, bytes, sizeof h);
    const uint8_t *read = purr_pack_span(PURR_PACK_BASE + e->offset + sizeof(purr_block), 9u << 20);
    PURR_CHECK(read != NULL && memcmp(read, bytes + h.region_at + e->offset + sizeof(purr_block), 9u << 20) == 0);
    free(packed);
    compressed_is_the_pack(bytes, size, true);
}

PURR_TEST(pack_compressed_entries_past_its_first_piece_are_read)
{
    // More entries than a piece holds, so the region starts in a later one: the file's last, and one before it
    for (int big = 0; big < 2; big++) {
        const uint32_t names = 80000u, blob = big ? 9u << 20 : 64u;
        size_t size, packed_size;
        uint8_t *bytes = blob_pack(blob, 5, names, NULL, 0, &size);
        purr_pack_header h;
        memcpy(&h, bytes, sizeof h);
        PURR_REQUIRE(h.region_at > PURR_PACK_PIECE);
        uint8_t *packed = purr_pack_compress(bytes, size, NULL, &packed_size);
        PURR_REQUIRE(purr_pack_load(packed, packed_size));
        const purr_pack_entry *e = purr_pack_find("Game.blob79999", PURR_PACK_BYTES);
        PURR_REQUIRE(e != NULL && e->size == blob);
        const uint8_t *read = purr_pack_span(PURR_PACK_BASE + e->offset + sizeof(purr_block), blob);
        PURR_CHECK(read != NULL && read[0] == 5 && read[blob - 1u] == 5);
        free(packed);
        compressed_is_the_pack(bytes, size, true);
    }
}

PURR_TEST(pack_compressed_bytes_that_are_not_one_are_refused_and_the_loaded_pack_stays)
{
    size_t size, kept_size, packed_size;
    uint8_t *kept = blob_pack(100, 3, 0, NULL, 0, &kept_size);
    uint8_t *bytes = build_meshes(&size, true, 1.0f);
    uint8_t *packed = purr_pack_compress(bytes, size, NULL, &packed_size);
    uint8_t *copy = malloc(packed_size);
    PURR_REQUIRE(kept && bytes && packed && copy && purr_pack_load(kept, kept_size));
    // Cut short anywhere, or with bytes after it
    for (size_t n = 0; n < packed_size; n++) PURR_CHECK(!purr_pack_load(packed, n));
    uint8_t *longer = malloc(packed_size + 1u);
    PURR_REQUIRE(longer != NULL);
    memcpy(longer, packed, packed_size);
    longer[packed_size] = 0;
    PURR_CHECK(!purr_pack_load(longer, packed_size + 1u));
    free(longer);
    // Another version, another count of pieces, a size its pieces aren't, a piece of no bytes or of more than it has
    purr_pack_compressed_header c;
    memcpy(&c, packed, sizeof c);
    const uint32_t zero = 0, much = PURR_PACK_PIECE + 1u;
    for (int variant = 0; variant < 7; variant++) {
        memcpy(copy, packed, packed_size);
        purr_pack_compressed_header forged = c;
        if (variant == 0) forged.version++;
        if (variant == 1) forged.pieces++;
        if (variant == 2) forged.size++;
        if (variant == 3) forged.size = UINT64_MAX;
        if (variant == 4) forged.size = (uint64_t)255u * 4096u * PURR_PACK_PIECE; // More than its bytes could hold
        memcpy(copy, &forged, sizeof forged);
        if (variant == 5) memcpy(copy + sizeof c, &zero, sizeof zero);
        if (variant == 6) memcpy(copy + sizeof c, &much, sizeof much);
        size_t none;
        PURR_CHECK(!purr_pack_load(copy, packed_size) && purr_pack_expand(copy, packed_size, &none) == NULL);
    }
    PURR_CHECK(purr_pack_find("Game.blob", PURR_PACK_BYTES) != NULL && purr_pack_find("Game.tree", PURR_PACK_MESH) == NULL);
    // Any byte of it another: read without a byte outside it or the piece it's read into, as a pack or as none
    uint32_t refused = 0;
    for (size_t at = 0; at < packed_size; at++) {
        for (int bit = 0; bit < 8; bit += 3) {
            memcpy(copy, packed, packed_size);
            copy[at] ^= (uint8_t)(1u << bit);
            size_t back_size;
            uint8_t *back = purr_pack_expand(copy, packed_size, &back_size);
            refused += back == NULL;
            PURR_CHECK(!back || back_size == size);
            free(back);
            if (at % 5u || bit) continue;
            if (purr_pack_load(copy, packed_size)) PURR_REQUIRE(purr_pack_load(kept, kept_size)); // A pack all the same
            else PURR_CHECK(purr_pack_find("Game.blob", PURR_PACK_BYTES) != NULL);
        }
    }
    PURR_CHECK(refused > 0);
    PURR_REQUIRE(purr_pack_load(packed, packed_size));
    PURR_CHECK(purr_pack_find("Game.tree", PURR_PACK_MESH) != NULL);
    purr_pack_unload();
    free(copy), free(packed), free(bytes), free(kept);
}
