#include <math.h>
#include <stdio.h>
#include <string.h>

#include "blend_times.h"
#include "purr_test.h"

// Blends whose animations go on each by itself (animator/blend_times.purr), against Godot's blend spaces by its own rules
// (AnimationNodeBlendSpace1D and 2D of 4.5 and 4.7): over random steps of their parameters, and as their state is entered
// again.

enum { SHOWS, NEARS, ALLS, JUMPS, CARRIED, ALL_CARRIED, SECONDED, CONSTANT, WITHIN, FLAT, KINDS };
enum { WALK = 1, RUN, SLIDE, FALL };

static const double DT = 1.0 / 32;
static const double lengths[] = {0, 1, 0.5625, 1.75, 0.8125};

// One of Godot's blend spaces: a point's place, its animation and its position in that
typedef struct space {
    int points;
    double x[4], y[4];
    int clip[4];
    double at[4];
    int closest;
    struct space *inner; // The last point is this one
} space;

static double wrapped(const int clip, const double at)
{
    return clip == FALL ? fmin(at, lengths[clip]) : at - floor(at / lengths[clip]) * lengths[clip];
}

static void weigh(const int kind, const space *s, const double x, const double y, double *w, bool *near)
{
    memset(w, 0, 4 * sizeof *w);
    memset(near, 0, 4 * sizeof *near);
    if (kind == FLAT) { // Two triangles, 0 1 2 and 1 3 2, of a square
        const bool first = x + y <= 1;
        w[first ? 0 : 3] = first ? 1 - x - y : x + y - 1;
        w[1] = first ? x : 1 - y;
        w[2] = first ? y : 1 - x;
        near[first ? 0 : 3] = near[1] = near[2] = true;
        return;
    }
    int lower = -1, higher = -1, closest = 0;
    for (int i = 0; i < s->points; i++) {
        if (s->x[i] <= x) lower = i;
        else if (higher < 0) higher = i;
        if (fabs(s->x[i] - x) < fabs(s->x[closest] - x)) closest = i;
    }
    if (kind >= JUMPS && kind <= SECONDED) {
        w[closest] = 1;
        return;
    }
    if (lower < 0 || higher < 0) w[lower < 0 ? higher : lower] = 1;
    else w[lower] = 1 - (w[higher] = (x - s->x[lower]) / (s->x[higher] - s->x[lower]));
    if (lower >= 0) near[lower] = true;
    if (higher >= 0) near[higher] = true;
}

static double length_of(const space *s, int point)
{
    return s->inner && point == s->points - 1 ? lengths[s->inner->clip[s->inner->closest]] : lengths[s->clip[point]];
}

// A frame of one: `seeks` is its state's first, at its start
static void frame(const int kind, space *s, const double x, const double y, const bool seeks)
{
    double w[4];
    bool near[4];
    weigh(kind, s, x, y, w, near);
    int closest = 0;
    for (int i = 0; i < s->points; i++) closest = w[i] > w[closest] || (w[i] == w[closest] && kind != NEARS) ? i : closest;
    const int was = s->closest;
    const bool all = kind == ALLS || kind == ALL_CARRIED || kind == CONSTANT;
    bool carried = was >= 0 && closest != was && (kind == CARRIED || kind == ALL_CARRIED || (kind == SECONDED && !seeks));
    double to = 0;
    if (carried) {
        to = s->at[was] + (seeks ? 0 : DT); // (a state's first frame in the match is a tick before Godot's)
        if (kind != SECONDED) to = wrapped(s->clip[was], to);
    }
    double target = 1.25;
    for (int i = 0; i < s->points; i++) {
        const double step = kind == CONSTANT ? DT * lengths[s->clip[i]] / target : DT;
        if (carried && i == closest) s->at[i] = wrapped(s->clip[i], to);
        else if (!(all || w[i] >= 1e-5 || ((kind == NEARS || kind == FLAT) && near[i]))) continue;
        else if (s->inner && i == s->points - 1) frame(SHOWS, s->inner, y, 0, seeks);
        else s->at[i] = seeks ? 0 : wrapped(s->clip[i], s->at[i] + step);
    }
    s->closest = closest;
}

static space spaces[KINDS];

static void make(void)
{
    static space inner;
    for (int k = 0; k < KINDS; k++) {
        space *s = &spaces[k];
        *s = (space){.points = 3, .x = {0, 1, 2}, .clip = {WALK, RUN, k == ALLS || k == CONSTANT ? SLIDE : FALL}, .closest = -1};
    }
    inner = (space){.points = 2, .x = {0, 1}, .clip = {RUN, SLIDE}, .closest = -1};
    spaces[WITHIN] = (space){.points = 2, .x = {0, 1}, .clip = {WALK, 0}, .closest = -1, .inner = &inner};
    spaces[FLAT] = (space){.points = 4, .x = {0, 1, 0, 1}, .y = {0, 0, 1, 1}, .clip = {WALK, RUN, SLIDE, FALL}, .closest = -1};
}

static purr_list clips_of(const purr_local *l, const int kind)
{
    switch (kind) {
    case 0: return l->Screen.clips0;
    case 1: return l->Screen.clips1;
    case 2: return l->Screen.clips2;
    case 3: return l->Screen.clips3;
    case 4: return l->Screen.clips4;
    case 5: return l->Screen.clips5;
    case 6: return l->Screen.clips6;
    case 7: return l->Screen.clips7;
    case 8: return l->Screen.clips8;
    default: return l->Screen.clips9;
    }
}

static bool alike(const int clip, const double a, const double b)
{
    const double off = fabs(wrapped(clip, a) - wrapped(clip, b));
    return off < 0.0005 || (clip != FALL && off > lengths[clip] - 0.0005);
}

// Whether what shows of a kind is what Godot's has: each point's weight and time
static bool right(const int kind, const purr_list shown, const double x, const double y)
{
    double sum[5] = {0}, at[5] = {0};
    double w[4];
    bool near[4];
    const space *s = &spaces[kind];
    weigh(kind, s, x, y, w, near);
    for (int i = 0; i < s->points; i++) {
        if (!(s->inner && i == s->points - 1)) {
            sum[s->clip[i]] += w[i];
            at[s->clip[i]] = s->at[i];
            continue;
        }
        double within[4];
        weigh(SHOWS, s->inner, y, 0, within, near);
        for (int k = 0; k < s->inner->points; k++) {
            sum[s->inner->clip[k]] += w[i] * within[k];
            at[s->inner->clip[k]] = s->inner->at[k];
        }
    }
    for (int i = 0; i < purr_list_count(shown); i++) {
        const Animator_ShownClip *c = purr_list_at(shown, i, sizeof *c);
        if (fabs((double)c->weight - sum[c->hash]) > 0.0001 || ((double)c->weight > 0.001 && !alike(c->hash, (double)c->time, at[c->hash]))) {
            printf("    kind %d, x %g, y %g: clip %d shows %g at %g, and in Godot %g at %g\n", kind, x, y, c->hash, (double)c->weight, (double)c->time,
                   sum[c->hash], at[c->hash]);
            return false;
        }
        sum[c->hash] = 0;
    }
    for (int k = 1; k < 5; k++) {
        if (sum[k] > 0.0001) {
            printf("    kind %d, x %g, y %g: clip %d isn't shown, and in Godot it is, %g\n", kind, x, y, k, sum[k]);
            return false;
        }
    }
    return true;
}

static const purr_local *look(const purr_world *w)
{
    static purr_local local;
    static purr_views views;
    purr_local_init(&local);
    memset(&views, 0, sizeof views);
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    return &local;
}

static uint32_t seed;

static uint32_t roll(const uint32_t sides)
{
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) % sides;
}

// Its state's time and length are those of the point it shows most
static bool says(const purr_world *w, const int kind)
{
    const space *s = &spaces[kind];
    const double time = (double)*(const float *)purr_list_at(w->Said.times, kind, sizeof(float));
    const double length = (double)*(const float *)purr_list_at(w->Said.lengths, kind, sizeof(float));
    const int clip = s->inner && s->closest == s->points - 1 ? s->inner->clip[s->inner->closest] : s->clip[s->closest];
    const double at = s->inner && s->closest == s->points - 1 ? s->inner->at[s->inner->closest] : s->at[s->closest];
    if (fabs(length - length_of(s, s->closest)) < 0.0001 && alike(clip, time * length, at)) return true;
    printf("    kind %d says %g of %g s, and in Godot it's at %g of %g\n", kind, time, length, at, length_of(s, s->closest));
    return false;
}

PURR_TEST(each_goes_on_as_in_godot)
{
    static purr_world w;
    int moved = 0;
    for (seed = 1; seed < 40; seed++) {
        const uint32_t run = seed;
        purr_world_init(&w, (float)DT);
        make();
        bool seeks = true, playing = true;
        double x = 0, y = 0, to = 0, up = 0;
        int away = 0;
        for (int tick = 0; tick < 600; tick++) {
            if (!roll(20)) to = roll(3) ? roll(33) / 16.0 : roll(3); // ...between two, or right at one
            if (!roll(20)) up = roll(17) / 16.0;
            if (!roll(40)) x = to;
            if (!roll(40)) y = up;
            if (fabs(to - x) > 0.01) x += to > x ? 0.03125 : -0.03125;
            if (fabs(up - y) > 0.01) y += up > y ? 0.03125 : -0.03125;
            w.Asked.x = (float)x;
            const double high = 0.97 * y + 0.013; // Never as near to two: which it takes then is down to rounding
            w.Asked.y = (float)high;
            w.Asked.state = -1;
            if (playing && tick && !roll(60)) {
                w.Asked.state = 1;
                playing = false;
                away = 3 + (int)roll(20);
            } else if (!playing && !away--) {
                w.Asked.state = 0;
                playing = seeks = true;
            }
            purr_world_tick(&w);
            if (!playing) continue;
            const purr_local *l = look(&w);
            for (int k = 0; k < KINDS; k++) {
                const double at[2] = {k == FLAT ? fmin(x, 1) : x, high};
                if (seeks) frame(k, &spaces[k], at[0], at[1], true);
                frame(k, &spaces[k], at[0], at[1], false);
                if (!right(k, clips_of(l, k), at[0], at[1]) || !says(&w, k)) {
                    printf("    run %u, tick %d\n", run, tick);
                    PURR_CHECK(false);
                    return;
                }
                moved++;
            }
            seeks = false;
        }
        seed = run;
        purr_world_free(&w);
    }
    PURR_CHECK(moved > 100000);
}
