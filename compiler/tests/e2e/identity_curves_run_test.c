// Unity's AnimationCurve and Gradient, run: compiler/csharp/tests/identity-curves lowered, with its rows.tprefab and
// objects.tprefab for what Unity's bake writes of the WaveSettings asset and the prefabs, and identity_curves_run_scene.purr
// for the scene that holds the Director and the Racer. What the simulation works out is checked against a twin of
// Evaluate written here, the same float operations in the same order, so the bits are the same; and where the value
// can be worked out by hand, against that:
//
//   The Racer's first Drive, at a speed of 0.25: its curve is the baked one, (0, 1) to (1, 0) with slopes of -1, not
//   the initializer's, so 0.75; EaseInOut(0, 0, 2, 1) at 0.25 is 0.04296875; Linear(0, 0.25, 1, 0.5) at 0.5 is 0.375,
//   with Constant's 5, 5.375; the keys (0.25, 1) and (0, 0), sorted, at 0.125 are 0.5, and the keys (2, 4) and
//   (1, 0.25) at 1 are 0.25, so 0.75; `made` has 2 keys, read as 2 + 2, its first key's time and second's value 0 + 2,
//   its slopes 4 + 0; a curve of no keys is 0, and a new Gradient white.
//
// The Director's curves go past their ends: the settings' curve over its keys again after the minute, the leg's back
// and forth (at three times the time), the stepped one held at its end, and the weighted one back and forth.

#include <math.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

typedef struct key {
    float time, value, in, out;
    int mode;
    float in_weight, out_weight;
} key;

#define W 0.33333334f
#define INF 3.4028235E+38f

static float repeat(float t, float length)
{
    const float wrapped = t - floorf(t / length) * length;
    if (wrapped < 0) return 0;
    if (wrapped > length) return length;
    return wrapped;
}

static float ping_pong(float t, float length) { return length - fabsf(repeat(t, length * 2) - length); }

static float bezier(float p0, float p1, float p2, float p3, float u)
{
    const float v = 1 - u;
    return v * v * v * p0 + 3.0f * v * v * u * p1 + 3.0f * v * u * u * p2 + u * u * u * p3;
}

static float between(key from, key to, float time)
{
    if (fabsf(from.out) >= INF || fabsf(to.in) >= INF) return from.value;
    if ((from.mode & 2) != 0 || (to.mode & 1) != 0) {
        const float span = to.time - from.time;
        if (span <= 0) return from.value;
        const float x = (time - from.time) / span;
        const float w1 = (from.mode & 2) != 0 ? from.out_weight : W;
        const float w2 = (to.mode & 1) != 0 ? to.in_weight : W;
        float low = 0, high = 1;
        for (int i = 0; i < 24; i++) {
            const float middle = (low + high) * 0.5f;
            if (bezier(0, w1, 1 - w2, 1, middle) < x) low = middle;
            else high = middle;
        }
        return bezier(from.value, from.value + w1 * from.out * span, to.value - w2 * to.in * span, to.value, (low + high) * 0.5f);
    }
    const float dx = fmaxf(to.time - from.time, 0.0001f);
    const float dy = to.value - from.value;
    const float length = 1 / (dx * dx);
    const float d1 = from.out * dx;
    const float d2 = to.in * dx;
    const float cubed = (d1 + d2 - dy - dy) * length / dx;
    const float squared = (dy + dy + dy - d1 - d1 - d2) * length;
    const float t = time - from.time;
    return t * (t * (t * cubed + squared) + from.out) + from.value;
}

static float evaluate(const key *keys, int n, int before, int after, float time)
{
    if (n == 0) return 0;
    if (n == 1) return keys[0].value;
    const float first = keys[0].time, last = keys[n - 1].time;
    float t = time;
    if (t < first || t >= last) {  // A curve that loops is its first key's value at its last key's time, as Unity's
        const int end = t < first ? before : after;
        if ((end != 0 && end != 1) || last <= first) return t < first ? keys[0].value : keys[n - 1].value;
        t = (end == 0 ? ping_pong(t - first, last - first) : repeat(t - first, last - first)) + first;
    }
    int low = 0, high = n - 1;
    while (low < high) {
        const int middle = (low + high + 1) / 2;
        if (keys[middle].time <= t) low = middle;
        else high = middle - 1;
    }
    if (low == n - 1) return keys[low].value;  // At the last key's time, its value, as Unity's
    return between(keys[low], keys[low + 1], t);
}

// The keys objects.tprefab and rows.tprefab hold
static const key spawns_keys[] = {{0, 1, 0, 0, 0, W, W}, {0.5f, 3, 2, 2, 0, W, W}, {1, 2, 0, 0, 0, W, W}};
static const key height_keys[] = {{0, 0, 0, 0, 0, W, W}, {1, 1, 0, 0, 0, W, W}};
static const key stepped_keys[] = {{0, 1, 0, INF, 0, W, W}, {0.5f, 4, INF, 0, 0, W, W}};
static const key weighted_keys[] = {{0, 0, 0, 1, 2, W, 0.5f}, {1, 1, 1, 0, 1, 0.5f, W}};
static const key steer_keys[] = {{0, 1, 0, -1, 0, W, W}, {1, 0, -1, 0, 0, W, W}};
static const key ease_keys[] = {{0, 0, 0, 0, 0, 0, 0}, {2, 1, 0, 0, 0, 0, 0}};
static const key flat_keys[] = {{0, 5, 0, 0, 0, 0, 0}, {1, 5, 0, 0, 0, 0, 0}};

// The settings' gradient: red at 0, green at 32768, blue at 65535; alpha 1 at 0 and 0 at 65535
static float channel(const float *values, const int *times, int n, float time)
{
    if (n == 1 || time <= (float)times[0] / 65535.0f) return values[0];
    if (time >= (float)times[n - 1] / 65535.0f) return values[n - 1];
    int i = 1;
    while (i < n - 1 && (float)times[i] / 65535.0f < time) i++;
    const float from = (float)times[i - 1] / 65535.0f, to = (float)times[i] / 65535.0f;
    const float t = to > from ? (time - from) / (to - from) : 1.0f;
    return values[i - 1] + (values[i] - values[i - 1]) * t;
}

static purr_color tint(float time)
{
    static const int color_times[] = {0, 32768, 65535}, alpha_times[] = {0, 65535};
    static const float reds[] = {1, 0, 0}, greens[] = {0, 1, 0}, blues[] = {0, 0, 1}, alphas[] = {1, 0};
    return (purr_color){channel(reds, color_times, 3, time), channel(greens, color_times, 3, time),
                        channel(blues, color_times, 3, time), channel(alphas, alpha_times, 2, time)};
}

static bool same_color(purr_color a, purr_color b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a; }

static bool director(WaveDirector *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_WaveDirector(&world, e)) continue;
        *out = purr_get_WaveDirector(&world, e);
        return true;
    }
    return false;
}

// Each car's fields, against the twin at its own speed; the cars counted, and those at their first Drive. A car the
// Director made this tick drives from the next (its speed still 0), and is counted alone.
static int cars(int *first_drives)
{
    int count = 0;
    *first_drives = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Car(&world, e)) continue;
        const Car c = purr_get_Car(&world, e);
        const float s = c.speed;
        count++;
        if (s == 0) continue;
        PURR_CHECK(c.steer == evaluate(steer_keys, 2, 2, 2, s));
        PURR_CHECK(c.eased == evaluate(ease_keys, 2, 2, 2, s));
        const float tangent = (2 * s - s) / (1 - 0);
        const key line[] = {{0, s, 0, tangent, 0, 0, 0}, {1, 2 * s, tangent, 0, 0, 0, 0}};
        PURR_CHECK(c.held == evaluate(line, 2, 2, 2, 0.5f) + evaluate(flat_keys, 2, 2, 2, s));
        const key keyed[] = {{0, 0, 0, 0, 0, 0, 0}, {s, 1, 0, 0, 0, 0, 0}};
        const key given[] = {{1, s, 0, 0, 0, 0, 0}, {2, 4, 0, 0, 0, 0, 0}};
        PURR_CHECK(c.sorted == evaluate(keyed, 2, 2, 2, s / 2) + evaluate(given, 2, 2, 2, 1));
        PURR_CHECK(c.keys == 4 && c.first == 2 && c.slope == 4 && c.nothing == 0);
        PURR_CHECK(c.shade.r == 1 && c.shade.g == 1 && c.shade.b == 1 && c.shade.a == 1);
        if (s == 0.25f) {
            (*first_drives)++;
            PURR_CHECK(c.steer == 0.75f);
            PURR_CHECK(c.eased == 0.04296875f);
            PURR_CHECK(c.held == 5.375f);
            PURR_CHECK(c.sorted == 0.75f);
        }
    }
    return count;
}

PURR_TEST(identity_curves_run_evaluates_as_unity_keys_say)
{
    purr_world_init(&world, 1.0f / 30.0f);
    WaveDirector d = {0};
    // The scene's objects are made in the first tick: the ticks until the Director has run once count for nothing
    for (int i = 0; i < 4 && !(director(&d) && d.elapsed == 6); i++) purr_world_tick(&world);
    PURR_REQUIRE(director(&d) && d.elapsed == 6);
    float due = 0;
    int spawned = 0, first_drives = 0, seen_first = 0;
    for (int k = 1; k <= 14; k++) {
        if (k > 1) purr_world_tick(&world);
        PURR_REQUIRE(director(&d) && d.elapsed == 6.0f * (float)k);
        const float x = d.elapsed / 60.0f;
        const float spawns = evaluate(spawns_keys, 3, 2, 1, x);
        due += spawns * 0.1f;
        while (due >= 1) {
            due -= 1;
            spawned++;
        }
        PURR_CHECK(d.spawns == spawns);
        PURR_CHECK(d.due == due);
        PURR_CHECK(d.spawned == spawned);
        PURR_CHECK(same_color(d.color, tint(x)));
        PURR_CHECK(d.high == evaluate(height_keys, 2, 0, 0, x * 3));
        PURR_CHECK(d.stepped == 0 + evaluate(stepped_keys, 2, 2, 2, x) + evaluate(weighted_keys, 2, 0, 0, x));
        // The cars: the Racer and those the Director made before this tick
        const int count = cars(&first_drives);
        PURR_CHECK(count >= 1 && count <= 1 + spawned);
        seen_first += first_drives;
    }
    // Hand-worked: at half a minute the curve is at its key, 3; the stepped curve holds 1 before its second key and 4
    // after it
    PURR_CHECK(evaluate(spawns_keys, 3, 2, 1, 0.5f) == 3);
    PURR_CHECK(evaluate(stepped_keys, 2, 2, 2, 0.4f) == 1 && evaluate(stepped_keys, 2, 2, 2, 0.6f) == 4);
    PURR_CHECK(spawned >= 1 && seen_first >= 2); // The Racer's first Drive, and a made car's
    purr_world_free(&world);
}
