#include <stdio.h>
#include <stdlib.h>

#include "purr/table.h"
#include "purr_test.h"
#include "purr/time.h"

// One archetype, in the same lane layout as a generated position, velocity and health.
// A burst of spawns establishes the arena. Afterward only a subset moves or respawns.
enum { actors = 4096, replacements = 4, mobile = actors / 8 };
static const uint32_t sizes[] = {sizeof(purr_entity), 4, 4, 4, 4, 4, 4, 4};
static const purr_columns columns = {8, 10, sizes};
typedef struct arena {
    purr_entities entities;
    purr_table rows;
} arena;

static void discard(arena *a, const purr_columns *layout)
{
    purr_table_free(&a->rows, layout);
    purr_entities_free(&a->entities);
}

static uint64_t checksum(const arena *a, const purr_columns *layout)
{
    const uint64_t h = purr_entities_hash(PURR_HASH_START, &a->entities);
    return purr_hash_end(purr_table_hash(h, &a->rows, layout));
}

static uint32_t draw(uint32_t *seed)
{
    *seed ^= *seed << 13;
    *seed ^= *seed >> 17;
    *seed ^= *seed << 5;
    return *seed;
}

static void spawn(arena *a, uint32_t clock, uint32_t *seed)
{
    const uint64_t high = draw(seed);
    const purr_entity key = purr_entity_create_key(&a->entities, (purr_entity){clock, (high << 32) | draw(seed)});
    const uint32_t row = purr_table_add(&a->rows, &columns);
    *(purr_entity *)purr_table_cell(&a->rows, &columns, row, 0) = key;
    purr_entity_set_location(&a->entities, key, (purr_location){0, row});
    for (uint32_t lane = 1; lane <= 6; ++lane) {
        const float scale = lane <= 3 ? 0.125f : 0.0009765625f;
        *(float *)purr_table_cell(&a->rows, &columns, row, lane) = ((int32_t)(draw(seed) % 4096) - 2048) * scale;
    }
    *(uint32_t *)purr_table_cell(&a->rows, &columns, row, 7) = 100;
}

static void advance(arena *a, uint32_t clock, uint32_t *seed, bool clustered, uint32_t movers)
{
    // The same number of movers either occupy a single area or span all chunks.
    uint32_t live = 0;
    for (uint32_t row = 0; row < a->rows.count; ++row) {
        if (purr_row_gone(purr_table_get(&a->rows, &columns, row, 0))) continue;
        const uint32_t actor = live++;
        if (clustered ? actor >= movers : actor % (actors / movers) != 0) continue;
        for (uint32_t lane = 1; lane <= 3; ++lane) {
            const float velocity = *(const float *)purr_table_get(&a->rows, &columns, row, lane + 3);
            *(float *)purr_table_cell(&a->rows, &columns, row, lane) += velocity;
        }
    }
    PURR_REQUIRE(live == actors);
    for (uint32_t i = 0; i < replacements; ++i) {
        uint32_t row = draw(seed) % (clustered ? movers : a->rows.count);
        while (purr_row_gone(purr_table_get(&a->rows, &columns, row, 0))) row = (row + 1) % a->rows.count;
        const purr_entity old = *(const purr_entity *)purr_table_get(&a->rows, &columns, row, 0);
        PURR_CHECK(purr_entity_destroy(&a->entities, old));
        purr_table_remove(&a->rows, &columns, row, &a->entities, 0);
        spawn(a, clock, seed);
    }
    purr_table_settle(&a->rows, &columns, &a->entities, 0);
    purr_entities_settle(&a->entities);
}

static uint32_t transfer(const arena *a, const arena *base,
                         const uint8_t *needs, uint32_t length, const purr_columns *layout)
{
    // Only the receiver can see the baseline during hash/need negotiation.
    const arena *shared = needs ? NULL : base;
    const uint64_t hash = checksum(a, layout);
    purr_delta_writer out;
    purr_delta_begin(&out, shared != NULL, needs, length, hash);
    purr_entities_pack_delta(&a->entities, shared ? &shared->entities : NULL, &out);
    purr_table_pack_delta(&a->rows, shared ? &shared->rows : NULL, layout, &out);
    uint32_t size;
    uint8_t *packet = purr_delta_end(&out, &size);
    arena got = {0};
    purr_delta_reader in;
    uint64_t expected;
    PURR_CHECK(size && packet && purr_delta_open(&in, packet, size, base != NULL, &expected) &&
               purr_entities_unpack_delta(&got.entities, base ? &base->entities : NULL, &in) &&
               purr_table_unpack_delta(&got.rows, base ? &base->rows : NULL, layout, &in) &&
               !in.bytes.failed && in.bytes.at == size && expected == hash && checksum(&got, layout) == hash);
    discard(&got, layout);
    free(packet);
    return size;
}

typedef struct negotiation {
    uint32_t list, reply, body;
    bool truncated;
} negotiation;

static negotiation negotiate(const arena *a, const arena *base, const purr_columns *layout)
{
    purr_writer hashes = {.grows = true};
    purr_entities_hash_pages(&a->entities, &hashes);
    purr_table_hash_pages(&a->rows, layout, &hashes);
    uint8_t reply[512]; // Session's LACKS_BYTES cap.
    purr_needs needs;
    purr_needs_begin(&needs, hashes.data, hashes.size, reply, sizeof reply);
    purr_entities_need_pages(&base->entities, &needs);
    purr_table_need_pages(&base->rows, layout, &needs);
    const uint32_t length = purr_needs_end(&needs);
    PURR_CHECK(!hashes.overflow && !needs.list.failed && needs.list.at == hashes.size);
    free(hashes.data);
    const uint32_t body = transfer(a, base, reply, length, layout);
    return (negotiation){hashes.size, length, body, needs.full};
}

static void sample(const arena *a, const arena *base, uint32_t ticks, bool clustered)
{
    const uint32_t raw = purr_entities_packed_size(&a->entities) + purr_table_packed_size(&a->rows, &columns);
    const uint32_t full = transfer(a, NULL, NULL, 0, &columns);
    const uint32_t shared = transfer(a, base, NULL, 0, &columns);
    const negotiation n = negotiate(a, base, &columns);
    PURR_CHECK(!n.truncated);
    const uint32_t negotiated = n.list + n.reply + n.body;
    printf("snapshot layout=%s actors=%u mobile=%u replacements_per_tick=%u ticks=%u raw=%u full=%u shared=%u "
           "hash_list=%u need=%u body=%u negotiated=%u hash=%016llx\n",
           clustered ? "clustered" : "spread", actors, mobile, replacements, ticks, raw, full, shared,
           n.list, n.reply, n.body, negotiated,
           (unsigned long long)checksum(a, &columns));
    PURR_CHECK(raw > 64000 && full && full < raw);
    if (!ticks) PURR_CHECK(shared < 128 && negotiated < 1024);
    if (ticks == 1) PURR_CHECK(shared < full / 4 && negotiated < full);
}

PURR_TEST(bandwidth_snapshot_churn)
{
    arena a = {0}, base = {0};
    uint32_t seed = 0x9E3779B9u;
    for (uint32_t i = 0; i < actors; ++i) spawn(&a, 1, &seed);
    advance(&a, 2, &seed, false, mobile); // The receiver joined after the initial burst.
    purr_entities_copy(&base.entities, &a.entities);
    purr_table_copy(&base.rows, &a.rows, &columns);
    const uint64_t original = checksum(&base, &columns);
    sample(&a, &base, 0, false);
    const uint32_t start = seed;
    for (unsigned layout = 0; layout < 2; ++layout) {
        if (layout) {
            seed = start;
            purr_entities_copy(&a.entities, &base.entities);
            purr_table_copy(&a.rows, &base.rows, &columns);
        }
        for (uint32_t tick = 1; tick <= 300; ++tick) {
            advance(&a, tick + 2, &seed, layout != 0, mobile);
            if (tick == 1 || tick == 30 || tick == 300) sample(&a, &base, tick, layout != 0);
        }
        PURR_CHECK(checksum(&base, &columns) == original && purr_table_live(&a.rows) == actors);
        discard(&a, &columns);
    }
    discard(&base, &columns);
}

// Rebuild both endpoints from the same settled rows, including holes. Only the
// layout changes. The registry and the original row order stay fixed.
static void retile(arena *to, const arena *from, const purr_columns *layout)
{
    purr_entities_copy(&to->entities, &from->entities);
    for (uint32_t row = 0; row < from->rows.count; ++row) {
        const uint32_t at = purr_table_add(&to->rows, layout);
        for (uint32_t k = 0; k < layout->count; ++k)
            memcpy(purr_table_cell(&to->rows, layout, at, k), purr_table_get(&from->rows, &columns, row, k), sizes[k]);
    }
}

PURR_TEST(bandwidth_snapshot_regions)
{
    arena base = {0};
    uint32_t seed = 0x9E3779B9u;
    for (uint32_t i = 0; i < actors; ++i) spawn(&base, 1, &seed);
    advance(&base, 2, &seed, false, mobile);
    const uint32_t densities[] = {16, mobile, actors};
    for (unsigned j = 0; j < sizeof densities / sizeof *densities; ++j) {
        arena current = {0};
        purr_entities_copy(&current.entities, &base.entities);
        purr_table_copy(&current.rows, &base.rows, &columns);
        uint32_t state = seed;
        advance(&current, 3, &state, false, densities[j]);
        for (uint32_t shift = 10; shift >= 4; --shift) {
            const purr_columns layout = {8, shift, sizes};
            arena a = {0}, b = {0};
            retile(&a, &current, &layout);
            retile(&b, &base, &layout);
            const uint32_t full = transfer(&a, NULL, NULL, 0, &layout);
            const uint32_t shared = transfer(&a, &b, NULL, 0, &layout);
            const uint64_t start = purr_time_now_ns();
            const negotiation n = negotiate(&a, &b, &layout);
            const uint64_t elapsed = purr_time_now_ns() - start;
            const uint32_t total = n.list + n.reply + n.body;
            uint32_t storage = b.rows.room * (8u * sizeof(purr_page *) + sizeof(uint32_t));
            for (uint32_t i = 0; i < b.rows.chunks * 8u; ++i)
                storage += sizeof(purr_page) + b.rows.pages[i]->size;
            printf("regions movers=%u rows=%u full=%u shared=%u list=%u reply=%u truncated=%u body=%u total=%u "
                   "table_bytes=%u roundtrip_ns=%llu\n", densities[j], 1u << shift, full, shared, n.list, n.reply,
                   (unsigned)n.truncated, n.body, total, storage, (unsigned long long)elapsed);
            PURR_CHECK(n.reply <= 512 && shared < full);
            if (densities[j] == mobile && shift == 10) PURR_CHECK(total == 99076);
            if (densities[j] == mobile && shift == 4) PURR_CHECK(n.truncated);
            discard(&a, &layout);
            discard(&b, &layout);
        }
        discard(&current, &columns);
    }
    discard(&base, &columns);
}

// Test-only negotiation. A sender can inspect its own preceding tick, even
// when the receiver's actual baseline is unknown. Keep the table layout and
// world hash intact. One bit per column page selects smaller wire regions.
enum { part_rows = 32, page_rows = 1024, max_chunks = 8 };
typedef struct partition {
    uint32_t count;
    uint8_t split[max_chunks];
} partition;

typedef struct part {
    uint32_t row, lane, rows, bytes;
} part;

static bool next_part(const partition *plan, part *p)
{
    p->row += p->rows;
    if (p->rows && (p->row == plan->count || p->row % page_rows == 0)) {
        const uint32_t start = (p->row - 1) / page_rows * page_rows;
        if (++p->lane == columns.count) p->lane = 0;
        else p->row = start;
    }
    if (p->row >= plan->count) return false;
    const bool split = (plan->split[p->row / page_rows] & (1u << p->lane)) != 0;
    p->rows = split ? part_rows : page_rows;
    if (p->rows > plan->count - p->row) p->rows = plan->count - p->row;
    p->bytes = p->rows * sizes[p->lane];
    return true;
}

static const void *part_data(const purr_table *t, const part *p)
{
    return p->row + p->rows <= t->count ? purr_table_get(t, &columns, p->row, p->lane) : NULL;
}

static void adaptive(const arena *a, const arena *base, const purr_table *previous,
                     uint32_t movers, bool clustered, uint32_t age)
{
    PURR_REQUIRE(a->rows.chunks <= max_chunks && page_rows == (1u << columns.shift));
    partition plan = {.count = a->rows.count};
    for (part p = {0}; next_part(&plan, &p);) {
        const void *before = part_data(previous, &p);
        if (!before || p.rows != page_rows) continue;
        const uint8_t *old = before, *now = part_data(&a->rows, &p);
        const uint32_t step = part_rows * sizes[p.lane];
        uint32_t dirty = 0;
        for (uint32_t at = 0; at < p.bytes; at += step)
            dirty += memcmp(old + at, now + at, step) != 0;
        if (dirty && dirty <= page_rows / part_rows / 2)
            plan.split[p.row / page_rows] |= (uint8_t)(1u << p.lane);
    }

    purr_writer list = {.grows = true};
    purr_entities_hash_pages(&a->entities, &list);
    purr_write_varint(&list, plan.count);
    purr_write_bytes(&list, plan.split, a->rows.chunks);
    for (part p = {0}; next_part(&plan, &p);)
        purr_write_u64(&list, purr_hash(part_data(&a->rows, &p), p.bytes));

    uint8_t reply[512];
    purr_needs needs;
    purr_needs_begin(&needs, list.data, list.size, reply, sizeof reply);
    purr_entities_need_pages(&base->entities, &needs);
    partition received = {.count = purr_read_varint(&needs.list)};
    PURR_REQUIRE(received.count <= max_chunks * page_rows);
    const uint32_t chunks = (received.count + page_rows - 1) / page_rows;
    for (uint32_t i = 0; i < chunks; ++i) received.split[i] = purr_read_u8(&needs.list);
    for (part p = {0}; next_part(&received, &p);) {
        const void *had = part_data(&base->rows, &p);
        purr_needs_put(&needs, had != NULL, had ? purr_hash(had, p.bytes) : 0);
    }
    const uint32_t length = purr_needs_end(&needs);
    PURR_CHECK(!list.overflow && !needs.list.failed && needs.list.at == list.size);
    free(list.data);

    const uint64_t hash = checksum(a, &columns);
    purr_delta_writer out;
    purr_delta_begin(&out, false, reply, length, hash);
    purr_entities_pack_delta(&a->entities, NULL, &out);
    purr_delta_number(&out, plan.count);
    for (part p = {0}; next_part(&plan, &p);)
        purr_delta_region(&out, part_data(&a->rows, &p), p.bytes, NULL, 0, false, sizes[p.lane]);
    purr_delta_close(&out);
    uint32_t size;
    uint8_t *packet = purr_delta_end(&out, &size);
    arena got = {0};
    purr_delta_reader in;
    uint64_t expected;
    PURR_REQUIRE(packet && purr_delta_open(&in, packet, size, true, &expected) &&
                 purr_entities_unpack_delta(&got.entities, &base->entities, &in) &&
                 purr_delta_get_number(&in) == received.count);
    for (uint32_t row = 0; row < received.count; ++row) purr_table_add(&got.rows, &columns);
    for (part p = {0}; next_part(&received, &p);) {
        const void *had = part_data(&base->rows, &p);
        void *to = purr_table_cell(&got.rows, &columns, p.row, p.lane);
        PURR_REQUIRE(purr_delta_get(&in, to, p.bytes, had, had ? p.bytes : 0));
    }
    PURR_CHECK(purr_delta_closed(&in) && in.bytes.at == size && expected == hash && checksum(&got, &columns) == hash);
    discard(&got, &columns);
    free(packet);

    const negotiation n = negotiate(a, base, &columns);
    const uint32_t normal = n.list + n.reply + n.body;
    const uint32_t total = list.size + length + size;
    const uint32_t shared = transfer(a, base, NULL, 0, &columns);
    printf("adaptive layout=%s movers=%u age=%u normal=%u list=%u reply=%u truncated=%u body=%u total=%u "
           "shared=%u hash=%016llx\n", clustered ? "clustered" : "spread", movers, age, normal,
           list.size, length, (unsigned)needs.full, size, total, shared, (unsigned long long)hash);
    if (age == 1 && movers == mobile && !clustered) PURR_CHECK(normal == 99076 && shared == 7119);
    if (age == 1 && movers == 16 && !clustered) PURR_CHECK(total < normal / 2);
}

PURR_TEST(bandwidth_snapshot_adaptive)
{
    arena base = {0};
    uint32_t seed = 0x9E3779B9u;
    for (uint32_t i = 0; i < actors; ++i) spawn(&base, 1, &seed);
    advance(&base, 2, &seed, false, mobile);
    const uint64_t original = checksum(&base, &columns);
    adaptive(&base, &base, &base.rows, 0, false, 0);
    const uint32_t densities[] = {16, mobile, actors};
    for (unsigned j = 0; j < sizeof densities / sizeof *densities; ++j) {
        for (unsigned clustered = 0; clustered < 2; ++clustered) {
            arena current = {0};
            purr_entities_copy(&current.entities, &base.entities);
            purr_table_copy(&current.rows, &base.rows, &columns);
            uint32_t state = seed;
            for (uint32_t age = 1; age <= 300; ++age) {
                const bool measure = age == 1 || age == 30 || age == 300;
                purr_table previous = {0};
                if (measure) purr_table_copy(&previous, &current.rows, &columns);
                advance(&current, age + 2, &state, clustered != 0, densities[j]);
                if (measure) {
                    adaptive(&current, &base, &previous, densities[j], clustered != 0, age);
                    purr_table_free(&previous, &columns);
                }
            }
            discard(&current, &columns);
            PURR_CHECK(checksum(&base, &columns) == original);
        }
    }
    discard(&base, &columns);
}
