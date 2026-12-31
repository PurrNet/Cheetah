// What a real game's tick costs beside the same rules written in C, and what a client that predicts it spends on a frame.
// The game is the public prediction benchmark's arena, lowered from its C# (perf_arena.purr); the C below is the same
// phases over plain arrays, which every actor is compared with after every tick.
// With ARENA_SEARCH the game is perf_arena_search.purr, the same arena written as searches: purr_perf_arena_search.
//   purr_perf_arena            both
//   purr_perf_arena tick       the tick alone
//   purr_perf_arena frame      a client's frame alone: 9 ticks run again, as at 170 ms with every guess wrong
//   purr_perf_arena systems    each system's share of the tick
//   purr_perf_arena tick 20    20 times over, for a profiler to have something to look at
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/embed_game.h"
#include "purr/profile.h"
#include "purr/time.h"

extern const purr_embed_game purr_game_embed;

typedef PredictionBench_ArenaActor actor;
#ifdef ARENA_SEARCH
typedef struct { int32_t x, z, aim, life, owner; } shot;
#else
typedef PredictionBench_ArenaShot shot;
#endif

enum { actors_n = 1024, players_n = 8, slots = 3, shots_n = actors_n * slots, side = 81, warmup = 300, samples = 1200, passes = 8 };
enum { tile = 1024, radius = 180, top_speed = 48, acceleration = 6, damage = 25, shot_speed = 160, shot_life = 40, shot_wait = 15,
       respawn_wait = 90, sight = 3, fire = 16 };

// ---- The arena in C: PredictionBench.ArenaRules and FrameworkArena.Step --------------------------------------------------

#define phase static __attribute__((noinline)) // A phase is a function in a profile
static actor c_actors[actors_n];
static shot c_shots[shots_n];
static int32_t c_first[side * side], c_next[actors_n], c_push_x[actors_n], c_push_z[actors_n], c_hits[actors_n], c_kills[actors_n], c_victims[shots_n];

static inline int32_t least(const int32_t a, const int32_t b) { return a < b ? a : b; }
static inline int32_t most(const int32_t a, const int32_t b) { return a > b ? a : b; }
static inline int32_t away(const int32_t dx, const int32_t dz) { return most(abs(dx), abs(dz)); }
static inline int32_t axis_x(const int32_t buttons) { return (buttons >> 1 & 1) - (buttons & 1); }
static inline int32_t axis_z(const int32_t buttons) { return (buttons >> 3 & 1) - (buttons >> 2 & 1); }

static inline int32_t hash(const int32_t a, const int32_t b)
{
    uint32_t h = ((uint32_t)a * 73856093u) ^ ((uint32_t)b * 19349663u);
    h ^= (uint32_t)((int32_t)h >> 13) & 0x7ffffu;
    h *= 1274126177u;
    h ^= (uint32_t)((int32_t)h >> 16) & 0xffffu;
    return (int32_t)(h & 0x7fffffffu);
}

static inline bool wall(const int32_t x, const int32_t z)
{
    return x <= 0 || z <= 0 || x >= side - 1 || z >= side - 1 || hash(x, z) % 11 == 0;
}

static void spawn_point(const int32_t index, const int32_t life, int32_t *x, int32_t *z)
{
    for (int32_t attempt = 0;; attempt++) {
        const int32_t h = hash(index * 31 + attempt, life * 17 + 5), tx = 1 + h % (side - 2), tz = 1 + h / 4096 % (side - 2);
        if (wall(tx, tz)) continue;
        *x = tx * tile + tile / 2;
        *z = tz * tile + tile / 2;
        return;
    }
}

static inline int32_t towards(const int32_t speed, const int32_t wanted)
{
    return speed < wanted ? least(speed + acceleration, wanted) : most(speed - acceleration, wanted);
}

static inline int32_t slide_x(const int32_t x, const int32_t z, const int32_t by)
{
    if (by == 0) return x;
    const int32_t to = x + by, at = (by > 0 ? to + radius : to - radius) / tile;
    if (!wall(at, (z - radius) / tile) && !wall(at, (z + radius) / tile)) return to;
    return by > 0 ? at * tile - radius - 1 : (at + 1) * tile + radius;
}

static inline int32_t slide_z(const int32_t x, const int32_t z, const int32_t by)
{
    if (by == 0) return z;
    const int32_t to = z + by, at = (by > 0 ? to + radius : to - radius) / tile;
    if (!wall((x - radius) / tile, at) && !wall((x + radius) / tile, at)) return to;
    return by > 0 ? at * tile - radius - 1 : (at + 1) * tile + radius;
}

phase void place(void)
{
    memset(c_first, 0xff, sizeof c_first);
    for (int32_t i = 0; i < actors_n; i++) {
        if (c_actors[i].health <= 0) continue;
        const int32_t at = c_actors[i].z / tile * side + c_actors[i].x / tile;
        c_next[i] = c_first[at];
        c_first[at] = i;
    }
}

phase void think(const int32_t tick)
{
    for (int32_t i = players_n; i < actors_n; i++) {
        if (c_actors[i].health <= 0 || (i + tick) % 8 != 0) continue;
        const int32_t x = c_actors[i].x, z = c_actors[i].z;
        const int32_t to_x = least(side - 1, x / tile + sight), to_z = least(side - 1, z / tile + sight);
        int32_t best = INT32_MAX, target = -1, dx = 0, dz = 0;
        for (int32_t tz = most(0, z / tile - sight); tz <= to_z; tz++) {
            for (int32_t tx = most(0, x / tile - sight); tx <= to_x; tx++) {
                for (int32_t other = c_first[tz * side + tx]; other >= 0; other = c_next[other]) {
                    if (other == i) continue;
                    const int32_t ox = c_actors[other].x - x, oz = c_actors[other].z - z, far = away(ox, oz);
                    if (far > best || (far == best && other >= target)) continue;
                    best = far;
                    target = other;
                    dx = ox;
                    dz = oz;
                }
            }
        }
        int32_t buttons = 0;
        if (target < 0) buttons = hash(i, tick / 64) & 15;
        else {
            if (dx > radius) buttons |= 2; else if (dx < -radius) buttons |= 1;
            if (dz > radius) buttons |= 8; else if (dz < -radius) buttons |= 4;
            const int32_t across = abs(dx), along = abs(dz);
            if (across < radius || along < radius || abs(across - along) < radius) buttons |= fire;
        }
        c_actors[i].buttons = buttons;
    }
}

phase void separate(void)
{
    for (int32_t i = 0; i < actors_n; i++) {
        if (c_actors[i].health <= 0) continue;
        int32_t by_x = 0, by_z = 0;
        const int32_t x = c_actors[i].x, z = c_actors[i].z, tx = x / tile, tz = z / tile;
        for (int32_t az = tz - 1; az <= tz + 1; az++) {
            for (int32_t ax = tx - 1; ax <= tx + 1; ax++) {
                for (int32_t other = c_first[az * side + ax]; other >= 0; other = c_next[other]) {
                    if (other == i) continue;
                    const int32_t dx = x - c_actors[other].x, dz = z - c_actors[other].z, across = abs(dx), along = abs(dz);
                    if (most(across, along) >= 2 * radius) continue;
                    const int32_t by = (2 * radius - most(across, along) + 3) / 4;
                    if (across >= along) by_x += dx > 0 || (dx == 0 && i < other) ? by : -by;
                    else by_z += dz > 0 ? by : -by;
                }
            }
        }
        c_push_x[i] = by_x;
        c_push_z[i] = by_z;
    }
    for (int32_t i = 0; i < actors_n; i++) {
        actor *a = &c_actors[i];
        if (a->health <= 0) continue;
        a->x = slide_x(a->x, a->z, most(-64, least(64, c_push_x[i])));
        a->z = slide_z(a->x, a->z, most(-64, least(64, c_push_z[i])));
    }
}

phase void fly(void)
{
    memset(c_hits, 0, sizeof c_hits);
    memset(c_kills, 0, sizeof c_kills);
    for (int32_t s = 0; s < shots_n; s++) {
        c_victims[s] = -1;
        shot *t = &c_shots[s];
        if (t->life <= 0) continue;
        t->x += axis_x(t->aim) * shot_speed;
        t->z += axis_z(t->aim) * shot_speed;
        if (--t->life <= 0 || wall(t->x / tile, t->z / tile)) {
            *t = (shot){0};
            continue;
        }
        int32_t victim = INT32_MAX;
        const int32_t to_x = (t->x + radius) / tile, to_z = (t->z + radius) / tile;
        for (int32_t z = (t->z - radius) / tile; z <= to_z; z++) {
            for (int32_t x = (t->x - radius) / tile; x <= to_x; x++) {
                for (int32_t other = c_first[z * side + x]; other >= 0; other = c_next[other]) {
                    if (other < victim && other != t->owner && abs(t->x - c_actors[other].x) < radius && abs(t->z - c_actors[other].z) < radius) victim = other;
                }
            }
        }
        if (victim == INT32_MAX) continue;
        c_victims[s] = victim;
        c_hits[victim]++;
    }
    for (int32_t s = 0; s < shots_n; s++) {
        const int32_t victim = c_victims[s];
        if (victim < 0) continue;
        if (c_actors[victim].health > 0 && c_actors[victim].health - c_hits[victim] * damage <= 0) c_kills[c_shots[s].owner]++;
        c_shots[s] = (shot){0};
    }
}

phase void finish(void)
{
    for (int32_t i = 0; i < actors_n; i++) {
        actor *a = &c_actors[i];
        a->kills += c_kills[i];
        if (a->wait > 0) a->wait--;
        if (a->health <= 0) {
            if (a->wait > 0) continue;
            a->health = 100;
            a->vx = a->vz = 0;
            spawn_point(i, a->deaths, &a->x, &a->z);
            continue;
        }
        a->health = most(0, a->health - c_hits[i] * damage);
        if (a->health == 0) {
            a->deaths++;
            a->wait = respawn_wait;
            continue;
        }
        if (!(a->buttons & fire) || a->wait > 0) continue;
        a->wait = shot_wait;
        a->shots++;
        c_shots[i * slots + (a->shots - 1) % slots] = (shot){a->x, a->z, a->aim, shot_life, i};
    }
}

phase void move(void)
{
    for (int32_t i = 0; i < actors_n; i++) {
        actor *a = &c_actors[i];
        if (a->health <= 0) continue;
        if (axis_x(a->buttons) != 0 || axis_z(a->buttons) != 0) a->aim = a->buttons & 15;
        a->vx = towards(a->vx, axis_x(a->buttons) * top_speed);
        a->vz = towards(a->vz, axis_z(a->buttons) * top_speed);
        const int32_t x = slide_x(a->x, a->z, a->vx);
        if (x != a->x + a->vx) a->vx = 0;
        a->x = x;
        const int32_t z = slide_z(a->x, a->z, a->vz);
        if (z != a->z + a->vz) a->vz = 0;
        a->z = z;
    }
}

static void c_tick(const int32_t tick)
{
    for (int32_t i = 0; i < players_n; i++) {
        const int32_t h = hash(i + 1000, tick / 24);
        c_actors[i].buttons = (h & 15) | (h >> 4 & 1) * fire;
    }
    place();
    think(tick);
    move();
    place();
    separate();
    place();
    fly();
    finish();
}

// ---- The match ------------------------------------------------------------------------------------------------------------

// A pass plays the same match, so a tick is the same work in each: its least time is what it costs, and what is above that
// is the machine's other work
static void least_time(uint64_t *times, const int i, const uint64_t took)
{
    if (!times[i] || took < times[i]) times[i] = took;
}

static double mean(const uint64_t *times, const int n)
{
    uint64_t sum = 0;
    for (int i = 0; i < n; i++) sum += times[i];
    return (double)sum * 1e-3 / n;
}

#ifdef ARENA_SEARCH
// Every actor as the match has it, or the C's: the same after the same ticks. A shot is an entity here: they are counted
static bool same(const purr_world *w)
{
#define COLUMN(t, arch, name) (t ? (uint32_t)purr_column_arch2_##arch##_PredictionBench_##name : (uint32_t)purr_column_arch1_Owner_##arch##_PredictionBench_##name)
#define PARTS PredictionBench_FrameworkArenaBody_PredictionBench_FrameworkArenaLife_PredictionBench_FrameworkArenaPilot_PredictionBench_FrameworkArenaPush_Transform
#define COLUMN_OF(t, arch, name) COLUMN(t, arch, name)
    uint32_t n = 0, flying = 0;
    const purr_table *const tables[2] = {
        &w->arch1_Owner_PredictionBench_FrameworkArenaBody_PredictionBench_FrameworkArenaLife_PredictionBench_FrameworkArenaPilot_PredictionBench_FrameworkArenaPush_Transform,
        &w->arch2_PredictionBench_FrameworkArenaBody_PredictionBench_FrameworkArenaLife_PredictionBench_FrameworkArenaPilot_PredictionBench_FrameworkArenaPush_Transform};
    for (int t = 0; t < 2; t++) {
        const purr_columns *const columns = t
            ? &purr_columns_arch2_PredictionBench_FrameworkArenaBody_PredictionBench_FrameworkArenaLife_PredictionBench_FrameworkArenaPilot_PredictionBench_FrameworkArenaPush_Transform
            : &purr_columns_arch1_Owner_PredictionBench_FrameworkArenaBody_PredictionBench_FrameworkArenaLife_PredictionBench_FrameworkArenaPilot_PredictionBench_FrameworkArenaPush_Transform;
        for (uint32_t i = 0; i < tables[t]->count; i++, n++) {
            const PredictionBench_FrameworkArenaBody body = purr_row_PredictionBench_FrameworkArenaBody(tables[t], columns, COLUMN_OF(t, PARTS, FrameworkArenaBody), i);
            const PredictionBench_FrameworkArenaLife life = purr_row_PredictionBench_FrameworkArenaLife(tables[t], columns, COLUMN_OF(t, PARTS, FrameworkArenaLife), i);
            const PredictionBench_FrameworkArenaPilot pilot = purr_row_PredictionBench_FrameworkArenaPilot(tables[t], columns, COLUMN_OF(t, PARTS, FrameworkArenaPilot), i);
            if (body.index < 0 || body.index >= actors_n) return false;
            const actor one = {.x = body.x, .z = body.z, .vx = body.vx, .vz = body.vz, .buttons = pilot.buttons, .aim = pilot.aim, .health = life.health,
                               .wait = life.wait, .kills = life.kills, .deaths = life.deaths, .lastSequence = pilot.lastSequence, .shots = life.shots};
            if (memcmp(&one, &c_actors[body.index], sizeof one)) return false;
        }
    }
    for (int i = 0; i < shots_n; i++) flying += c_shots[i].life > 0;
    const purr_table *const flown = &w->arch3_PredictionBench_FrameworkArenaShot;
    return n == actors_n && flown->count - flown->holes == flying;
}
#else
// Every actor as the match has it, or the C's: the same after the same ticks
static bool same(const purr_world *w)
{
    static PredictionBench_FrameworkArenaActor there[actors_n];
    uint32_t n = 0;
    const purr_table *const tables[2] = {&w->arch1_Owner_PredictionBench_FrameworkArenaActor_Transform, &w->arch2_PredictionBench_FrameworkArenaActor_Transform};
    for (int t = 0; t < 2; t++) {
        const purr_columns *const columns = t ? &purr_columns_arch2_PredictionBench_FrameworkArenaActor_Transform
                                              : &purr_columns_arch1_Owner_PredictionBench_FrameworkArenaActor_Transform;
        const uint32_t column = t ? purr_column_arch2_PredictionBench_FrameworkArenaActor_Transform_PredictionBench_FrameworkArenaActor
                                  : purr_column_arch1_Owner_PredictionBench_FrameworkArenaActor_Transform_PredictionBench_FrameworkArenaActor;
        for (uint32_t i = 0; i < tables[t]->count; i++, n++) {
            const PredictionBench_FrameworkArenaActor one = purr_row_PredictionBench_FrameworkArenaActor(tables[t], columns, column, i);
            if (one.index < 0 || one.index >= actors_n) return false;
            there[one.index] = one;
        }
    }
    if (n != actors_n) return false;
    for (int i = 0; i < actors_n; i++) {
        if (memcmp(&there[i].actor, &c_actors[i], sizeof c_actors[i])) return false;
        if (memcmp(&there[i].shot0, &c_shots[i * slots], sizeof(shot)) || memcmp(&there[i].shot1, &c_shots[i * slots + 1], sizeof(shot)) ||
            memcmp(&there[i].shot2, &c_shots[i * slots + 2], sizeof(shot))) return false;
    }
    return true;
}
#endif

static void begin(purr_world *w)
{
    purr_world_init(w, 1.0f / 60.0f);
    w->PredictionBench_FrameworkArenaStatics.Until = 1 << 30; // The players' buttons from a script
}

static uint64_t ours[samples], hand[samples], kept[samples], hashed[samples];

static int tick_pass(uint64_t *digested)
{
    static purr_world world, snapshot;
    begin(&world);
    purr_world_tick(&world);
    memset(c_shots, 0, sizeof c_shots);
    for (int i = 0; i < actors_n; i++) {
        c_actors[i] = (actor){.health = 100, .aim = 2, .wait = i % shot_wait};
        spawn_point(i, 0, &c_actors[i].x, &c_actors[i].z);
    }
    uint64_t digest = 0;
    int32_t tick = world.PredictionBench_FrameworkArenaStatics.Tick;
    for (int32_t i = 0; i < tick; i++) c_tick(i);
    for (int i = -warmup; i < samples; i++, tick++) {
        if (!same(&world)) {
            fprintf(stderr, "the match and the C differ after tick %d\n", tick);
            return 1;
        }
        const uint64_t t0 = purr_time_now_ns();
        purr_world_copy(&snapshot, &world);
        const uint64_t t1 = purr_time_now_ns();
        purr_world_tick(&world);
        const uint64_t t2 = purr_time_now_ns();
        digest = purr_world_hash(&world);
        const uint64_t t3 = purr_time_now_ns();
        c_tick(tick);
        const uint64_t t4 = purr_time_now_ns();
        if (i < 0) continue;
        least_time(kept, i, t1 - t0);
        least_time(ours, i, t2 - t1);
        least_time(hashed, i, t3 - t2);
        least_time(hand, i, t4 - t3);
    }
    *digested = digest;
    purr_world_free(&snapshot);
    purr_world_free(&world);
    return 0;
}

static int tick_cost(void)
{
    uint64_t digest = 0;
    memset(ours, 0, sizeof ours), memset(hand, 0, sizeof hand), memset(kept, 0, sizeof kept), memset(hashed, 0, sizeof hashed);
    for (int i = 0; i < passes; i++) if (tick_pass(&digest)) return 1;
    const double generated = mean(ours, samples), by_hand = mean(hand, samples);
    printf("a tick of %d actors: %.1f us, by hand in C %.1f us (%.2f times); kept %.1f us, hashed %.1f us; hash %016" PRIx64 "\n", actors_n,
           generated, by_hand, generated / by_hand, mean(kept, samples), mean(hashed, samples), digest);
    return 0;
}

// A client's frame with every guess wrong: the tick confirmed, the ticks after it run again from a copy each, what was
// guessed smoothed into it, and the packet
enum { again = 9, frames = 300 };
static uint64_t whole[frames], copies[frames], ticks[frames], smooth[frames], packets[frames];

static uint64_t frame_pass(void)
{
    static purr_world verified, history[again + 1], before, before_previous;
    static purr_local local;
    static purr_packet packet;
    memset(&packet, 0, sizeof packet), memset(&local, 0, sizeof local); // Each pass's packets are the same bytes
    begin(&verified);
    for (int i = 0; i < warmup; i++) purr_world_tick(&verified);
    purr_local_init(&local);
    uint64_t digest = UINT64_C(14695981039346656037);
    for (int f = -60; f < frames; f++) {
        uint64_t copied = 0, ticked = 0;
        const uint64_t start = purr_time_now_ns();
        purr_world_tick(&verified);
        ticked += purr_time_now_ns() - start;
        uint64_t t = purr_time_now_ns();
        purr_world_copy(&history[0], &verified);
        copied += purr_time_now_ns() - t;
        for (int k = 1; k <= again; k++) {
            t = purr_time_now_ns();
            purr_world_copy(&history[k], &history[k - 1]);
            const uint64_t u = purr_time_now_ns();
            purr_world_tick(&history[k]);
            copied += u - t;
            ticked += purr_time_now_ns() - u;
        }
        t = purr_time_now_ns();
        if (f > -60) {
            const purr_view_correction c = {.before = &before, .before_previous = &before_previous, .after = &history[again - 1],
                .after_previous = &history[again - 2], .alpha = 0.5f};
            purr_local_correct(&local, &c);
            purr_local_age_views(&local, 1.0f / 60.0f, 0.075f);
        }
        const uint64_t u = purr_time_now_ns();
        purr_game_embed.view(&history[again], &history[again - 1], 0.5f, &local, 0, &packet);
        const uint64_t end = purr_time_now_ns();
        digest = purr_hash_more(digest, packet.bytes, packet.size);
        purr_world_copy(&before, &history[again]);
        purr_world_copy(&before_previous, &history[again - 1]);
        if (f < 0) continue;
        least_time(whole, f, end - start);
        least_time(copies, f, copied);
        least_time(ticks, f, ticked);
        least_time(smooth, f, u - t);
        least_time(packets, f, end - u);
    }
    purr_packet_free(&packet);
    purr_local_free(&local);
    purr_world_free(&verified);
    purr_world_free(&before);
    purr_world_free(&before_previous);
    for (int k = 0; k <= again; k++) purr_world_free(&history[k]);
    return digest;
}

static int frame_cost(void)
{
    uint64_t digest = 0;
    memset(whole, 0, sizeof whole), memset(copies, 0, sizeof copies), memset(ticks, 0, sizeof ticks), memset(smooth, 0, sizeof smooth);
    memset(packets, 0, sizeof packets);
    for (int i = 0; i < passes; i++) {
        const uint64_t was = digest;
        digest = frame_pass();
        if (i && digest != was) {
            fprintf(stderr, "a pass's packets differ from the pass's before it\n");
            return 1;
        }
    }
    const double ticked = mean(ticks, frames);
    printf("a client's frame, %d ticks run again: %.1f us: %d ticks %.1f (%.1f each), copies %.1f, smoothing %.1f, packet %.1f; digest %016" PRIx64
           "\n", again, mean(whole, frames), again + 1, ticked, ticked / (again + 1), mean(copies, frames), mean(smooth, frames),
           mean(packets, frames), digest);
    return 0;
}

// What each system takes of a tick, on one thread, the world of the tick before kept as a match keeps it
static int systems_cost(void)
{
    enum { most = 32 };
    static purr_world world, snapshot;
    static purr_profile profile;
    static uint64_t took[most][samples], after[samples];
    uint32_t count = 0;
    for (int pass = 0; pass < passes; pass++) {
        begin(&world);
        for (int i = 0; i < warmup; i++) purr_world_tick(&world);
        const purr_jobs alone = {.threads = 1, .profile = &profile};
        for (int i = 0; i < samples; i++) {
            purr_world_copy(&snapshot, &world);
            purr_profile_clear(&profile);
            purr_world_tick_on(&world, &alone);
            count = profile.systems.count < most ? profile.systems.count : most;
            for (uint32_t k = 0; k < count; k++) least_time(took[k], i, 1 + (uint64_t)(profile.systems.items[k].total * 1e6));
            least_time(after, i, 1 + (uint64_t)(profile.changes_ms * 1e6));
        }
        purr_world_free(&snapshot);
        purr_world_free(&world);
    }
    for (uint32_t k = 0; k < count; k++) printf("%8.2f us  %s\n", mean(took[k], samples), profile.systems.items[k].name);
    printf("%8.2f us  what follows them\n", mean(after, samples));
    purr_profile_free(&profile);
    return 0;
}

int main(const int count, char **arguments)
{
    const char *const only = count > 1 ? arguments[1] : "";
    if (!strcmp(only, "systems")) return systems_cost();
    for (int times = count > 2 ? atoi(arguments[2]) : 1; times > 0; times--) {
        if (strcmp(only, "frame") && tick_cost()) return 1;
        if (strcmp(only, "tick") && frame_cost()) return 1;
    }
    return 0;
}
