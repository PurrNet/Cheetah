#include "trace.h"
#include "client.h"

#include <stdlib.h>
#include <string.h>

static uint32_t draw(uint32_t *state, uint32_t bound)
{
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x % bound;
}

static int by_time(const void *a, const void *b)
{
    const cr_arrival *x = a, *y = b;
    if (x->at != y->at) return x->at < y->at ? -1 : 1;
    if (x->player != y->player) return x->player < y->player ? -1 : 1;
    if (x->kind != y->kind) return x->kind < y->kind ? -1 : 1;
    if (x->tick != y->tick) return x->tick < y->tick ? -1 : 1;
    return (x->sequence > y->sequence) - (x->sequence < y->sequence);
}

// Generate both kinds of command through the actual view and outbox, including the command ID.
static bool emit(purr_world *world, purr_local *local, uint32_t player, Request request,
                 uint8_t *data, uint32_t capacity, uint32_t *size)
{
    purr_views views = {0};
    purr_devices devices = {0};
    purr_local_set_session(local, PURR_SESSION_CONNECTED, purr_player_from_index((int32_t)player),
                           0, false, false, "");
    local->Request = request;
    purr_views_begin(&views, &devices);
    purr_frame(world, NULL, 1, world, NULL, 1, local, &views);
    const uint8_t *bytes = purr_local_command(local, 0, size);
    if (!bytes || !*size || *size > capacity) return false;
    memcpy(data, bytes, *size);
    purr_local_command_sent(local, 0);
    return true;
}

// Slot 1's first paint blocks its first two boosts. Slot 0 and (in four-player rounds)
// slot 2 paint during the snapshot transfer. Slot 3 restarts upload numbering on
// its new connection. One more paint arrives near the finish.
static const struct { uint32_t player, before_burst, finish; } paints[] = {
    {1, 0, 45}, {0, 2, 312}, {2, 2, 312}, {1, 3, 593}, {3, 1, 130}, {3, 3, 381}
};
// Tail first, part 0 twice. The original part 1 was lost. Its retry completes the upload.
static const struct { uint32_t index, early; } parts[] = {{3, 6}, {0, 5}, {0, 4}, {2, 3}, {1, 0}};
enum { PAINTS = sizeof paints / sizeof paints[0], PARTS = sizeof parts / sizeof parts[0] };

uint32_t cr_large_count(uint32_t players)
{
    uint32_t count = 0;
    for (uint32_t i = 0; i < PAINTS; i++) count += paints[i].player < players;
    return count;
}

static void upload(cr_arrival *trace, uint32_t *count, uint32_t player, uint32_t seq, uint32_t number,
                   uint32_t finish, const uint8_t *bytes, uint32_t size)
{
    for (uint32_t i = 0; i < PARTS; i++) {
        const uint32_t offset = parts[i].index * CR_PART;
        const uint32_t length = size - offset < CR_PART ? size - offset : CR_PART;
        trace[(*count)++] = (cr_arrival){
            .at = (finish - parts[i].early) * CR_STEP + 50u, .player = player, .kind = CR_UPLOAD, .sequence = seq,
            .upload = {number, size, parts[i].index, length, bytes + offset}
        };
    }
}

void cr_sample(uint32_t seed, uint32_t player, uint32_t tick, void *input)
{
    *(Stride *)input = (Stride){.pace = tick == 72 ? 100 : (int32_t)((tick / 4 + player * 3 + seed) % 10),
                                .sprint = tick % (11 + player) < 3};
}

cr_arrival *cr_trace(uint32_t seed, uint32_t players, uint32_t *count, bool large)
{
    if (players != 2 && players != 4) return NULL;
    // Per sender, at most two samples per tick, three membership changes and 13 inline arrivals.
    // Put the command bytes past the sorted range so qsort cannot move them.
    const uint32_t uploads = large ? cr_large_count(players) : 0;
    const uint32_t capacity = players * (2 * CR_TICKS + 3 + 13) + uploads * PARTS;
    cr_arrival *trace = calloc(1, capacity * sizeof *trace + uploads * CR_LARGE_BYTES);
    if (!trace) return NULL;
    uint8_t *tail = (uint8_t *)(trace + capacity);
    purr_world world = {0};
    purr_local local = {0};
    purr_local_init(&local);
    if (!cr_start(&world, seed)) goto fail;
    uint32_t n = 0, random = seed;
    for (uint32_t p = 0; p < players; p++) {
        const uint32_t start = n;
        trace[n++] = (cr_arrival){.kind = CR_JOIN, .player = p};
        const bool depart = players == 4 && p == 0;
        if (depart) trace[n++] = (cr_arrival){.kind = CR_LEAVE, .at = CR_EXIT_TICK * CR_STEP, .player = p};
        if (p == 3) {
            trace[n++] = (cr_arrival){.kind = CR_LEAVE, .at = 260 * CR_STEP, .player = p};
            trace[n++] = (cr_arrival){.kind = CR_JOIN, .at = 319 * CR_STEP, .player = p};
        }
        for (uint32_t t = 0; t < CR_TICKS; t++) {
            if ((p == 0 && t >= 152 && t <= 208) || (depart && t >= CR_EXIT_TICK) ||
                (p == 3 && t >= 260 && t < 319)) continue;
            // A two-tick lead, independent loss and jitter. Keep some repeats so an omitted
            // input delta on the server is distinguished from a missed deadline.
            if (t > 2 && t != 72 && t != 73 && !draw(&random, 16)) continue;
            const uint32_t first = p == 3 && t >= 319 ? 319 : 0;
            const uint32_t sent = t > first + 2 ? t - 2 : first;
            uint32_t at = sent * CR_STEP + 1 + draw(&random, 3300);
            if (t == 72 || t == 73) at = (t + 1) * CR_STEP - (t == 72 ? 1u : 0u);
            if (at >= CR_TICKS * CR_STEP || (depart && at >= CR_EXIT_TICK * CR_STEP) ||
                (p == 3 && t < 260 && at >= 260 * CR_STEP)) continue;
            Stride input;
            cr_sample(seed, p, t, &input);
            cr_arrival a = {.at = at, .kind = CR_INPUT, .tick = t, .player = p};
            a.payload.size = purr_game_api.write_input(&input, a.payload.data, CR_BYTES);
            if (!a.payload.size) goto fail;
            trace[n++] = a;
            if (!draw(&random, 11) && at % CR_STEP < 970) {
                a.at += 29;
                trace[n++] = a;
            }
        }
        // Each burst's second boost beats the first. The middle burst spills into a second tick.
        uint32_t seq = 0, boosts = 0, number = 0;
        const uint32_t bursts[] = {41, 221, p == 2 ? 310u : 370u};
        for (uint32_t b = 0; b <= 3; b++) {
            if (p == 3 && b == 2) number = 0;
            for (uint32_t i = 0; large && i < PAINTS; i++) {
                if (paints[i].player != p || paints[i].before_burst != b) continue;
                const Request request = {.paint = (int32_t)(1u + ((seed + i * 53u) & 255u))};
                uint32_t size;
                if (!emit(&world, &local, p, request, tail, CR_LARGE_BYTES, &size) ||
                    size <= 3 * CR_PART || size > 4 * CR_PART) goto fail;
                upload(trace, &n, p, ++seq, ++number, paints[i].finish, tail, size);
                tail += CR_LARGE_BYTES;
            }
            if (b == 3) break;
            for (uint32_t i = 0; i < (b == 1 ? 6u : 2u); i++) {
                cr_arrival a = {.at = bursts[b] * CR_STEP + (i == 0 ? 1300 : i * 10),
                                .player = p, .kind = CR_COMMAND, .sequence = ++seq};
                const Request request = {.amount = (int32_t)(10 * p + ++boosts)};
                if (!emit(&world, &local, p, request, a.payload.data, CR_BYTES, &a.payload.size)) goto fail;
                trace[n++] = a;
                if (i == 1) {
                    a.at++;
                    trace[n++] = a;
                }
            }
        }
        if (p == 3) {
            for (uint32_t i = start; i < n; i++)
                if (trace[i].at >= 319 * CR_STEP) trace[i].connection = 1;
        }
    }
    purr_local_free(&local);
    purr_world_free(&world);
    qsort(trace, n, sizeof *trace, by_time);
    *count = n;
    return trace;
fail:
    purr_local_free(&local);
    purr_world_free(&world);
    free(trace);
    return NULL;
}
