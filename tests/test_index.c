#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "purr/index.h"
#include "purr_test.h"

// Indexes for indexed loops (purr/index.h), against a plain scan of every
// entry: a search gives every entry inside the box and every entry with a key
// that's no number, ascending, once each, and nothing much outside the box.

typedef struct rng {
    uint64_t s;
} rng;

static uint64_t next(rng *r)
{
    uint64_t z = (r->s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

// In 0 .. 1
static double unit(rng *r)
{
    return (double)(next(r) >> 11) * (1.0 / 9007199254740992.0);
}

static double between(rng *r, const double a, const double b)
{
    return a + (b - a) * unit(r);
}

typedef struct entries {
    uint32_t dims, count;
    double *keys; // dims each
} entries;

// An entry's ordinal: not its place, so the index can't mistake one for the other
static uint64_t ordinal_of(const uint32_t i)
{
    return (uint64_t)i * 3u + 7u;
}

static bool all_finite(const entries *e, const uint32_t i)
{
    for (uint32_t d = 0; d < e->dims; d++) {
        if (!isfinite(e->keys[(size_t)i * e->dims + d])) return false;
    }
    return true;
}

static bool within(const double x, const double lo, const double hi)
{
    return x >= lo && x <= hi;
}

// The box widened more than the index widens it
static void loosen(const double lo, const double hi, double *wlo, double *whi)
{
    const double w = ((isfinite(lo) ? fabs(lo) : 0) + (isfinite(hi) ? fabs(hi) : 0)) * (1.0 / 16384.0) + 1e-28;
    *wlo = isfinite(lo) ? lo - w : lo;
    *whi = isfinite(hi) ? hi + w : hi;
}

static purr_index *build(const entries *e)
{
    purr_index *ix = purr_index_make();
    purr_index_begin(ix, e->dims);
    for (uint32_t i = 0; i < e->count; i++) purr_index_add(ix, e->keys + (size_t)i * e->dims, ordinal_of(i));
    purr_index_end(ix);
    return ix;
}

// Checks one search against the scan; the number of hits it gave
static uint32_t check_find(const purr_index *ix, const entries *e, const double *lo, const double *hi,
                           purr_index_hits *h)
{
    purr_index_find(ix, lo, hi, h);
    bool any_nan = false;
    for (uint32_t d = 0; d < e->dims; d++) any_nan |= isnan(lo[d]) || isnan(hi[d]);
    // Ascending, once each, and each an entry's
    bool ascending = true, known = true;
    for (uint32_t i = 0; i < h->count; i++) {
        if (i > 0 && h->items[i] <= h->items[i - 1]) ascending = false;
        if (h->items[i] < 7 || (h->items[i] - 7) % 3 != 0 || (h->items[i] - 7) / 3 >= e->count) known = false;
    }
    PURR_CHECK(ascending);
    PURR_CHECK(known);
    if (!ascending || !known) return h->count;
    bool *found = calloc(e->count ? e->count : 1, sizeof(bool));
    for (uint32_t i = 0; i < h->count; i++) found[(h->items[i] - 7) / 3] = true;
    uint32_t missing = 0, extra = 0;
    for (uint32_t i = 0; i < e->count; i++) {
        const double *k = e->keys + (size_t)i * e->dims;
        bool must = any_nan || !all_finite(e, i), may = must;
        if (!must) {
            must = may = true;
            for (uint32_t d = 0; d < e->dims; d++) {
                double wlo, whi;
                loosen(lo[d], hi[d], &wlo, &whi);
                must &= within(k[d], lo[d], hi[d]);
                may &= within(k[d], wlo, whi);
            }
        }
        if (must && !found[i]) missing++;
        if (found[i] && !may) extra++;
    }
    PURR_CHECK(missing == 0);
    PURR_CHECK(extra == 0);
    free(found);
    return h->count;
}

// Boxes of every kind over the entries: around an entry, small and large,
// open on a side, everything, inside out, and with a NaN bound.
static void random_box(rng *r, const entries *e, const double span, double *lo, double *hi)
{
    const uint32_t kind = (uint32_t)(next(r) % 16);
    const uint32_t at = e->count ? (uint32_t)(next(r) % e->count) : 0;
    for (uint32_t d = 0; d < e->dims; d++) {
        const double centre = e->count ? e->keys[(size_t)at * e->dims + d] : 0;
        const double c = isfinite(centre) ? centre : between(r, -span, span);
        double radius = span * 0.01 * unit(r);
        if (kind < 8) {
            lo[d] = c - radius;
            hi[d] = c + radius;
        } else if (kind < 10) {
            radius = span * unit(r);
            lo[d] = c - radius;
            hi[d] = c + radius;
        } else if (kind == 10) {
            lo[d] = -INFINITY;
            hi[d] = c;
        } else if (kind == 11) {
            lo[d] = c;
            hi[d] = INFINITY;
        } else if (kind == 12) {
            lo[d] = c + radius + 1;
            hi[d] = c - radius - 1;
        } else if (kind == 13) {
            lo[d] = c;
            hi[d] = c;
        } else if (kind == 14) {
            lo[d] = -INFINITY;
            hi[d] = INFINITY;
        } else {
            lo[d] = d == 0 ? NAN : c - radius;
            hi[d] = c + radius;
        }
    }
}

static entries make_entries(const uint32_t dims, const uint32_t count)
{
    entries e = {dims, count, calloc((size_t)count * dims + 1, sizeof(double))};
    return e;
}

static void check_random(const uint32_t dims, const uint32_t count, const uint64_t seed, const double odd_share,
                         const uint32_t searches)
{
    rng r = {seed};
    entries e = make_entries(dims, count);
    const double span = 1000;
    for (uint32_t i = 0; i < count; i++) {
        for (uint32_t d = 0; d < dims; d++) {
            double k = between(&r, -span, span);
            if (unit(&r) < odd_share) {
                const uint32_t which = (uint32_t)(next(&r) % 3);
                k = which == 0 ? NAN : which == 1 ? INFINITY : -INFINITY;
            }
            e.keys[(size_t)i * dims + d] = k;
        }
    }
    purr_index *ix = build(&e);
    PURR_CHECK(purr_index_count(ix) == count);
    purr_index_hits h;
    purr_index_hits_init(&h);
    double lo[3], hi[3];
    for (uint32_t s = 0; s < searches; s++) {
        random_box(&r, &e, span, lo, hi);
        check_find(ix, &e, lo, hi, &h);
    }
    purr_index_hits_free(&h);
    purr_index_free(ix);
    free(e.keys);
}

PURR_TEST(index_matches_a_scan_with_one_key)
{
    check_random(1, 1, 1, 0, 200);
    check_random(1, 30, 2, 0, 400);
    check_random(1, 3000, 3, 0, 400);
    check_random(1, 3000, 4, 0.05, 400);
}

PURR_TEST(index_matches_a_scan_with_two_keys)
{
    check_random(2, 1, 11, 0, 200);
    check_random(2, 30, 12, 0, 400);
    check_random(2, 5000, 13, 0, 400);
    check_random(2, 5000, 14, 0.05, 400);
}

PURR_TEST(index_matches_a_scan_with_three_keys)
{
    check_random(3, 1, 21, 0, 200);
    check_random(3, 30, 22, 0, 400);
    check_random(3, 5000, 23, 0, 400);
    check_random(3, 5000, 24, 0.05, 400);
}

PURR_TEST(index_of_nothing_finds_nothing)
{
    for (uint32_t dims = 1; dims <= 3; dims++) {
        purr_index *ix = purr_index_make();
        purr_index_hits h;
        purr_index_hits_init(&h);
        const double lo[3] = {NAN, -INFINITY, 0}, hi[3] = {NAN, INFINITY, 0};
        purr_index_find(ix, lo, hi, &h); // Never begun
        PURR_CHECK(h.count == 0);
        purr_index_begin(ix, dims);
        purr_index_end(ix);
        purr_index_find(ix, lo, hi, &h);
        PURR_CHECK(h.count == 0);
        PURR_CHECK(purr_index_count(ix) == 0);
        purr_index_hits_free(&h);
        purr_index_free(ix);
    }
    purr_index_free(NULL);
}

// Keys that are whole numbers, searched for one: exactly the entries with it,
// in the order added (tiles of a grid, a team number).
PURR_TEST(index_finds_whole_numbers_exactly)
{
    rng r = {31};
    for (uint32_t dims = 1; dims <= 3; dims++) {
        entries e = make_entries(dims, 4000);
        for (uint32_t i = 0; i < e.count * dims; i++) e.keys[i] = (double)(int32_t)(next(&r) % 41) - 20;
        purr_index *ix = build(&e);
        purr_index_hits h;
        purr_index_hits_init(&h);
        for (uint32_t s = 0; s < 300; s++) {
            double at[3];
            for (uint32_t d = 0; d < dims; d++) at[d] = (double)(int32_t)(next(&r) % 45) - 22;
            check_find(ix, &e, at, at, &h);
            uint32_t exact = 0;
            for (uint32_t i = 0; i < e.count; i++) {
                bool same = true;
                for (uint32_t d = 0; d < dims; d++) same &= e.keys[(size_t)i * dims + d] == at[d];
                exact += same;
            }
            PURR_CHECK(h.count == exact);
        }
        purr_index_hits_free(&h);
        purr_index_free(ix);
        free(e.keys);
    }
}

// Every entry at one place, and at a few: the grid's cells can't split them
PURR_TEST(index_holds_entries_at_one_place)
{
    rng r = {41};
    for (uint32_t dims = 1; dims <= 3; dims++) {
        entries e = make_entries(dims, 2000);
        for (uint32_t i = 0; i < e.count; i++) {
            for (uint32_t d = 0; d < dims; d++) e.keys[(size_t)i * dims + d] = i < 1500 ? 5.0 : (double)(i % 3);
        }
        purr_index *ix = build(&e);
        purr_index_hits h;
        purr_index_hits_init(&h);
        const double five[3] = {5, 5, 5}, two[3] = {2, 2, 2}, zero[3] = {0, 0, 0}, six[3] = {6, 6, 6};
        PURR_CHECK(check_find(ix, &e, five, five, &h) == 1500);
        PURR_CHECK(check_find(ix, &e, two, two, &h) == 166);
        PURR_CHECK(check_find(ix, &e, zero, two, &h) == 500);
        PURR_CHECK(check_find(ix, &e, zero, six, &h) == 2000);
        double lo[3], hi[3];
        for (uint32_t s = 0; s < 100; s++) {
            random_box(&r, &e, 10, lo, hi);
            check_find(ix, &e, lo, hi, &h);
        }
        purr_index_hits_free(&h);
        purr_index_free(ix);
        free(e.keys);
    }
}

// Tight clusters far apart, keys of every size from denormals to near the
// largest double, and -0 beside 0.
PURR_TEST(index_handles_clusters_and_extreme_keys)
{
    rng r = {51};
    static const double centres[] = {0, 1e-300, -1e-310, 3e5, -7e12, 1e300, -1.7e308, 1.7e308, 4.9e-324};
    const uint32_t centre_count = sizeof centres / sizeof centres[0];
    for (uint32_t dims = 1; dims <= 3; dims++) {
        entries e = make_entries(dims, 6000);
        for (uint32_t i = 0; i < e.count; i++) {
            const uint32_t c = (uint32_t)(next(&r) % centre_count);
            for (uint32_t d = 0; d < dims; d++) {
                const double centre = centres[(c + d) % centre_count];
                double k = centre + centre * 1e-9 * between(&r, -1, 1);
                if (next(&r) % 7 == 0) k = centre;
                if (next(&r) % 11 == 0) k = -0.0;
                if (next(&r) % 13 == 0) k = between(&r, -1, 1);
                if (next(&r) % 97 == 0) k = next(&r) % 2 ? NAN : INFINITY;
                e.keys[(size_t)i * dims + d] = k;
            }
        }
        purr_index *ix = build(&e);
        purr_index_hits h;
        purr_index_hits_init(&h);
        double lo[3], hi[3];
        for (uint32_t s = 0; s < 600; s++) {
            random_box(&r, &e, 1e6, lo, hi);
            if (s % 5 == 0) {
                for (uint32_t d = 0; d < dims; d++) {
                    const double c = centres[next(&r) % centre_count];
                    const double radius = fabs(c) * 1e-9 * unit(&r);
                    lo[d] = c - radius;
                    hi[d] = c + radius;
                }
            }
            if (s % 7 == 0) {
                for (uint32_t d = 0; d < dims; d++) {
                    lo[d] = -1.79e308;
                    hi[d] = 1.79e308;
                }
            }
            check_find(ix, &e, lo, hi, &h);
        }
        purr_index_hits_free(&h);
        purr_index_free(ix);
        free(e.keys);
    }
}

// One axis near the largest double wide and another narrower than the
// smallest: their ratio comes to 0, which would size the cells at 0, and the
// grid still has no more cells than twice its entries.
PURR_TEST(index_grid_stays_small_for_any_widths)
{
    rng r = {71};
    for (uint32_t dims = 2; dims <= 3; dims++) {
        entries e = make_entries(dims, 3000);
        for (uint32_t i = 0; i < e.count; i++) {
            double *k = e.keys + (size_t)i * dims;
            k[0] = between(&r, -1.7e308, 1.7e308);
            k[1] = between(&r, 0, 1e-300);
            if (dims == 3) k[2] = (double)(i % 4);
        }
        purr_index *ix = build(&e);
        purr_index_hits h;
        purr_index_hits_init(&h);
        double lo[3], hi[3];
        for (uint32_t s = 0; s < 300; s++) {
            random_box(&r, &e, 1e300, lo, hi);
            check_find(ix, &e, lo, hi, &h);
        }
        purr_index_hits_free(&h);
        purr_index_free(ix);
        free(e.keys);
    }
}

// Every key no number: all candidates, always
PURR_TEST(index_gives_entries_without_numbers_to_every_search)
{
    for (uint32_t dims = 1; dims <= 3; dims++) {
        entries e = make_entries(dims, 100);
        for (uint32_t i = 0; i < e.count * dims; i++) e.keys[i] = i % 2 ? NAN : -INFINITY;
        purr_index *ix = build(&e);
        purr_index_hits h;
        purr_index_hits_init(&h);
        const double lo[3] = {0, 0, 0}, hi[3] = {-1, -1, -1};
        PURR_CHECK(check_find(ix, &e, lo, hi, &h) == 100);
        PURR_CHECK(check_find(ix, &e, hi, lo, &h) == 100);
        purr_index_hits_free(&h);
        purr_index_free(ix);
        free(e.keys);
    }
}

// A search before purr_index_end gives every entry; an index begun again
// forgets its entries, with any number of keys.
PURR_TEST(index_begun_again_starts_over)
{
    purr_index *ix = purr_index_make();
    purr_index_hits h;
    purr_index_hits_init(&h);
    purr_index_begin(ix, 3);
    for (uint32_t i = 0; i < 500; i++) {
        const double k[3] = {i, i, i};
        purr_index_add(ix, k, ordinal_of(i));
    }
    const double lo[3] = {10, 10, 10}, hi[3] = {12, 12, 12};
    purr_index_find(ix, lo, hi, &h);
    PURR_CHECK(h.count == 500);
    purr_index_end(ix);
    purr_index_find(ix, lo, hi, &h);
    PURR_CHECK(h.count == 3 && h.items[0] == ordinal_of(10) && h.items[2] == ordinal_of(12));
    uint32_t count = 0;
    const uint64_t *all = purr_index_ordinals(ix, &count);
    PURR_CHECK(count == 500 && all[0] == ordinal_of(0) && all[499] == ordinal_of(499));

    purr_index_begin(ix, 1);
    for (uint32_t i = 0; i < 20; i++) {
        const double k = 100.0 - i;
        purr_index_add(ix, &k, ordinal_of(i));
    }
    purr_index_end(ix);
    const double one_lo = 90, one_hi = 95;
    purr_index_find(ix, &one_lo, &one_hi, &h);
    PURR_CHECK(h.count == 6 && h.items[0] == ordinal_of(5) && h.items[5] == ordinal_of(10));
    PURR_CHECK(purr_index_count(ix) == 20);

    purr_index_begin(ix, 7); // Taken as 3
    purr_index_end(ix);
    purr_index_find(ix, lo, hi, &h);
    PURR_CHECK(h.count == 0);
    purr_index_hits_free(&h);
    purr_index_free(ix);
}

// Many entries: searches of a few, of most, and of every one of them, which
// order their hits in different ways.
PURR_TEST(index_handles_many_entries)
{
    rng r = {61};
    for (uint32_t dims = 1; dims <= 3; dims++) {
        entries e = make_entries(dims, 200000);
        for (uint32_t i = 0; i < e.count * dims; i++) e.keys[i] = between(&r, 0, 1000);
        purr_index *ix = build(&e);
        purr_index_hits h;
        purr_index_hits_init(&h);
        static const double radii[] = {1, 5, 30, 100, 300, 600};
        for (uint32_t s = 0; s < 24; s++) {
            double lo[3], hi[3];
            const double radius = radii[s % 6];
            for (uint32_t d = 0; d < dims; d++) {
                const double c = between(&r, 0, 1000);
                lo[d] = c - radius;
                hi[d] = c + radius;
            }
            check_find(ix, &e, lo, hi, &h);
        }
        purr_index_hits_free(&h);
        purr_index_free(ix);
        free(e.keys);
    }
}

// ---------------------------------------------------------------------------
// Exact keys: whole numbers found by being equal, with doubles beside them

typedef struct exact_entries {
    uint32_t exact, dims, count;
    int64_t *whole; // exact each
    double *keys;   // dims each
} exact_entries;

static exact_entries make_exact(const uint32_t exact, const uint32_t dims, const uint32_t count)
{
    exact_entries e = {exact, dims, count, calloc((size_t)count * exact + 1, sizeof(int64_t)),
                       calloc((size_t)count * dims + 1, sizeof(double))};
    return e;
}

static void free_exact(exact_entries *e)
{
    free(e->whole);
    free(e->keys);
}

static purr_index *build_exact(const exact_entries *e)
{
    purr_index *ix = purr_index_make();
    purr_index_begin_exact(ix, e->exact, e->dims);
    for (uint32_t i = 0; i < e->count; i++) {
        purr_index_add_exact(ix, e->whole + (size_t)i * e->exact, e->keys + (size_t)i * e->dims, ordinal_of(i));
    }
    purr_index_end(ix);
    return ix;
}

// Checks one search against a scan: every entry whose whole numbers are those and whose doubles are inside the
// box (or no number), nothing whose whole numbers differ or whose doubles are outside a box widened 4 times more,
// ascending, once each. The number of hits.
static uint32_t check_exact(const purr_index *ix, const exact_entries *e, const int64_t *whole, const double *lo,
                            const double *hi, purr_index_hits *h)
{
    purr_index_find_exact(ix, whole, lo, hi, h);
    bool ascending = true, known = true;
    for (uint32_t i = 0; i < h->count; i++) {
        if (i > 0 && h->items[i] <= h->items[i - 1]) ascending = false;
        if (h->items[i] < 7 || (h->items[i] - 7) % 3 != 0 || (h->items[i] - 7) / 3 >= e->count) known = false;
    }
    PURR_CHECK(ascending);
    PURR_CHECK(known);
    if (!ascending || !known) return h->count;
    bool *found = calloc(e->count ? e->count : 1, sizeof(bool));
    for (uint32_t i = 0; i < h->count; i++) found[(h->items[i] - 7) / 3] = true;
    uint32_t missing = 0, extra = 0;
    for (uint32_t i = 0; i < e->count; i++) {
        bool same = true;
        for (uint32_t k = 0; k < e->exact; k++) same &= e->whole[(size_t)i * e->exact + k] == whole[k];
        bool must = same, may = same;
        for (uint32_t d = 0; d < e->dims; d++) {
            const double k = e->keys[(size_t)i * e->dims + d];
            if (!isfinite(k) || isnan(lo[d]) || isnan(hi[d])) continue;
            double wlo, whi;
            loosen(lo[d], hi[d], &wlo, &whi);
            must &= within(k, lo[d], hi[d]);
            may &= within(k, wlo, whi);
        }
        if (must && !found[i]) missing++;
        if (found[i] && !may) extra++;
    }
    PURR_CHECK(missing == 0);
    PURR_CHECK(extra == 0);
    free(found);
    return h->count;
}

// Whole numbers of every kind: few values (many entries alike), places in a box, both ends of a long, and longs
// a double can't tell apart
static int64_t random_whole(rng *r, const uint32_t kind)
{
    switch (kind % 5) {
    case 0: return (int64_t)(next(r) % 3);
    case 1: return (int64_t)(next(r) % 41) - 20;
    case 2: return next(r) % 2 ? INT64_MAX - (int64_t)(next(r) % 3) : INT64_MIN + (int64_t)(next(r) % 3);
    case 3: return ((int64_t)1 << 62) + (int64_t)(next(r) % 5);
    default: return (int64_t)next(r);
    }
}

static void check_exact_random(const uint32_t exact, const uint32_t dims, const uint32_t count, const uint64_t seed)
{
    rng r = {seed};
    exact_entries e = make_exact(exact, dims, count);
    for (uint32_t i = 0; i < count; i++) {
        for (uint32_t k = 0; k < exact; k++) e.whole[(size_t)i * exact + k] = random_whole(&r, k + (uint32_t)seed);
        for (uint32_t d = 0; d < dims; d++) {
            double v = between(&r, -100, 100);
            if (next(&r) % 20 == 0) v = next(&r) % 2 ? NAN : -INFINITY;
            e.keys[(size_t)i * dims + d] = v;
        }
    }
    purr_index *ix = build_exact(&e);
    PURR_CHECK(purr_index_count(ix) == count);
    purr_index_hits h;
    purr_index_hits_init(&h);
    uint32_t hits = 0;
    for (uint32_t s = 0; s < 400; s++) {
        int64_t whole[PURR_INDEX_EXACT];
        const uint32_t at = count ? (uint32_t)(next(&r) % count) : 0;
        for (uint32_t k = 0; k < exact; k++) {
            whole[k] = count && s % 4 != 3 ? e.whole[(size_t)at * exact + k] : random_whole(&r, k + (uint32_t)seed);
        }
        double lo[3], hi[3];
        for (uint32_t d = 0; d < dims; d++) {
            const uint32_t kind = (uint32_t)(next(&r) % 6);
            const double c = between(&r, -100, 100);
            lo[d] = kind == 0 ? -INFINITY : kind == 1 ? NAN : kind == 2 ? c + 5 : c - 30;
            hi[d] = kind == 0 ? INFINITY : kind == 3 ? c : kind == 2 ? c - 5 : c + 30;
        }
        hits += check_exact(ix, &e, whole, lo, hi, &h);
    }
    PURR_CHECK(count == 0 || hits > 0);
    purr_index_hits_free(&h);
    purr_index_free(ix);
    free_exact(&e);
}

PURR_TEST(index_finds_exact_keys_as_a_scan_does)
{
    for (uint32_t exact = 1; exact <= PURR_INDEX_EXACT; exact++) {
        for (uint32_t dims = 0; dims <= 3; dims++) {
            check_exact_random(exact, dims, 1, 100u + exact * 4u + dims);
            check_exact_random(exact, dims, 40, 200u + exact * 4u + dims);
            check_exact_random(exact, dims, 3000, 300u + exact * 4u + dims);
        }
    }
}

// A world of chunks: places in a box, two dimensions, so each x is shared by hundreds. A search for a place
// gives exactly the one chunk there, and one for a long packed from it the same; doubles can't tell those longs
// apart.
PURR_TEST(index_finds_one_chunk_among_many_with_its_x)
{
    const int32_t wide = 32, tall = 5;
    const uint32_t count = (uint32_t)(wide * wide * tall * 2);
    exact_entries places = make_exact(4, 0, count), packed = make_exact(1, 0, count);
    for (uint32_t i = 0; i < count; i++) {
        const int32_t p = (int32_t)(i / 2), x = p % wide - wide / 2, z = p / wide % wide - wide / 2, y = p / (wide * wide) - 2;
        int64_t *w = places.whole + (size_t)i * 4;
        w[0] = x;
        w[1] = y;
        w[2] = z;
        w[3] = i % 2;
        packed.whole[i] = (int64_t)((uint64_t)1 << 62 | (uint64_t)(x & 0xFFFFF) << 40 | (uint64_t)(y & 0xFFF) << 28 |
                                    (uint64_t)(z & 0xFFFFF) << 8 | (uint64_t)(i % 2));
    }
    purr_index *ix = build_exact(&places), *keyed = build_exact(&packed);
    purr_index_hits h;
    purr_index_hits_init(&h);
    rng r = {81};
    for (uint32_t s = 0; s < 500; s++) {
        const uint32_t i = (uint32_t)(next(&r) % count);
        PURR_CHECK(check_exact(ix, &places, places.whole + (size_t)i * 4, NULL, NULL, &h) == 1);
        PURR_CHECK(h.count == 1 && h.items[0] == ordinal_of(i));
        PURR_CHECK(check_exact(keyed, &packed, packed.whole + i, NULL, NULL, &h) == 1);
        PURR_CHECK(h.count == 1 && h.items[0] == ordinal_of(i));
        const int64_t nowhere[4] = {places.whole[(size_t)i * 4], 99, 0, 0};
        PURR_CHECK(check_exact(ix, &places, nowhere, NULL, NULL, &h) == 0);
    }
    purr_index_hits_free(&h);
    purr_index_free(ix);
    purr_index_free(keyed);
    free_exact(&places);
    free_exact(&packed);
}

// Every entry alike (a bool, a team): one slot holds them all, in order. An index begun again with other counts,
// never built, of nothing, and searched the other way: every entry, never a wrong one.
PURR_TEST(index_of_exact_keys_begins_again_and_mixes_safely)
{
    purr_index *ix = purr_index_make();
    purr_index_hits h;
    purr_index_hits_init(&h);
    const int64_t zero[PURR_INDEX_EXACT] = {0}, one[PURR_INDEX_EXACT] = {1};
    const double lo[3] = {-INFINITY, -INFINITY, -INFINITY}, hi[3] = {INFINITY, INFINITY, INFINITY};
    purr_index_find_exact(ix, zero, lo, hi, &h); // Never begun
    PURR_CHECK(h.count == 0);
    purr_index_begin_exact(ix, 1, 0);
    purr_index_end(ix);
    purr_index_find_exact(ix, zero, lo, hi, &h);
    PURR_CHECK(h.count == 0);

    purr_index_begin_exact(ix, 1, 1);
    for (uint32_t i = 0; i < 1000; i++) {
        const int64_t w = i % 10 == 0;
        const double k = (double)i;
        purr_index_add_exact(ix, &w, &k, ordinal_of(i));
    }
    purr_index_find_exact(ix, one, lo, hi, &h); // Not built: every entry
    PURR_CHECK(h.count == 1000);
    purr_index_end(ix);
    purr_index_find_exact(ix, one, lo, hi, &h);
    PURR_CHECK(h.count == 100 && h.items[0] == ordinal_of(0) && h.items[99] == ordinal_of(990));
    purr_index_find_exact(ix, zero, lo, hi, &h);
    PURR_CHECK(h.count == 900 && h.items[0] == ordinal_of(1) && h.items[899] == ordinal_of(999));
    const double from = 95, to = 205;
    purr_index_find_exact(ix, one, &from, &to, &h);
    PURR_CHECK(h.count == 11 && h.items[0] == ordinal_of(100) && h.items[10] == ordinal_of(200));
    purr_index_find_exact(ix, one, &to, &from, &h); // Inside out
    PURR_CHECK(h.count == 0);
    purr_index_find(ix, lo, hi, &h); // Searched as doubles: every entry
    PURR_CHECK(h.count == 1000);
    purr_index_add(ix, &from, ordinal_of(1000)); // Added as doubles: whole numbers of 0
    purr_index_end(ix);
    purr_index_find_exact(ix, zero, lo, hi, &h);
    PURR_CHECK(h.count == 901 && h.items[900] == ordinal_of(1000));

    purr_index_begin_exact(ix, 99, 7); // Taken as PURR_INDEX_EXACT and 3
    for (uint32_t i = 0; i < 300; i++) {
        int64_t w[PURR_INDEX_EXACT];
        for (uint32_t k = 0; k < PURR_INDEX_EXACT; k++) w[k] = (int64_t)(i % 3) * (int64_t)(k + 1);
        const double keys[3] = {i, -(double)i, 0};
        purr_index_add_exact(ix, w, keys, ordinal_of(i));
    }
    purr_index_end(ix);
    int64_t two[PURR_INDEX_EXACT];
    for (uint32_t k = 0; k < PURR_INDEX_EXACT; k++) two[k] = 2 * (int64_t)(k + 1);
    purr_index_find_exact(ix, two, lo, hi, &h);
    PURR_CHECK(h.count == 100 && h.items[0] == ordinal_of(2) && h.items[99] == ordinal_of(299));

    purr_index_begin(ix, 2); // An index of doubles again: searched exactly, every entry
    for (uint32_t i = 0; i < 50; i++) {
        const double k[2] = {i, i};
        purr_index_add_exact(ix, zero, k, ordinal_of(i));
    }
    purr_index_end(ix);
    purr_index_find_exact(ix, zero, lo, hi, &h);
    PURR_CHECK(h.count == 50);
    const double box_lo[2] = {10, 10}, box_hi[2] = {12, 12};
    purr_index_find(ix, box_lo, box_hi, &h);
    PURR_CHECK(h.count == 3 && h.items[0] == ordinal_of(10));
    purr_index_hits_free(&h);
    purr_index_free(ix);
}

// ---------------------------------------------------------------------------
// Followed indexes: entries put, moved and dropped, against an index built whole from what's left

// What a followed index should hold: groups of `span` ordinals, the g-th from first_of(g), each ordinal with an
// entry or none
typedef struct followed_model {
    uint32_t exact, dims, groups, span;
    bool *has;
    int64_t *whole; // exact each
    double *keys;   // dims each
} followed_model;

// Groups of two tables, as a query's ordinals are, in no order of their own
static uint64_t first_of(const followed_model *m, const uint32_t g)
{
    return (uint64_t)(g % 2u ? 5u : 2u) << 32 | (uint64_t)(g / 2u) * m->span;
}

static followed_model make_model(const uint32_t exact, const uint32_t dims, const uint32_t groups, const uint32_t span)
{
    const size_t n = (size_t)groups * span;
    const followed_model m = {exact, dims, groups, span, calloc(n, sizeof(bool)), calloc(n * exact, sizeof(int64_t)),
                              calloc(n * dims + 1, sizeof(double))};
    return m;
}

static void free_model(followed_model *m)
{
    free(m->has);
    free(m->whole);
    free(m->keys);
}

// The model's entries as an index built whole, in ordinal order
static purr_index *build_model(const followed_model *m)
{
    purr_index *ix = purr_index_make();
    purr_index_begin_exact(ix, m->exact, m->dims);
    for (uint32_t parity = 0; parity < 2; parity++) {
        for (uint32_t g = parity; g < m->groups; g += 2) {
            for (uint32_t i = 0; i < m->span; i++) {
                const size_t at = (size_t)g * m->span + i;
                if (m->has[at]) purr_index_add_exact(ix, m->whole + at * m->exact, m->keys + at * m->dims, first_of(m, g) + i);
            }
        }
    }
    purr_index_end(ix);
    return ix;
}

static bool same_hits(const purr_index_hits *a, const purr_index_hits *b)
{
    return a->count == b->count && memcmp(a->items, b->items, (size_t)a->count * sizeof(uint64_t)) == 0;
}

// Searches for numbers entries have and for others, with every kind of bound: the followed index's hits are the
// whole-built one's, to the ordinal
static void check_followed(const purr_index *ix, const followed_model *m, rng *r, const uint32_t searches)
{
    purr_index *whole = build_model(m);
    PURR_CHECK(purr_index_count(ix) == purr_index_count(whole));
    purr_index_hits a, b;
    purr_index_hits_init(&a);
    purr_index_hits_init(&b);
    const size_t n = (size_t)m->groups * m->span;
    uint32_t differ = 0;
    for (uint32_t s = 0; s < searches; s++) {
        int64_t key[PURR_INDEX_EXACT] = {0};
        const size_t at = next(r) % n;
        memcpy(key, m->whole + at * m->exact, m->exact * sizeof(int64_t));
        if (next(r) % 8 == 0) { // Numbers no entry may have
            const uint64_t k = next(r) % m->exact;
            key[k] = (int64_t)((uint64_t)key[k] + 1u);
        }
        double lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
        for (uint32_t d = 0; d < m->dims; d++) {
            const double c = between(r, -100, 100), w = between(r, 0, 150);
            lo[d] = c - w;
            hi[d] = c + w;
            const uint64_t kind = next(r) % 12;
            if (kind == 0) lo[d] = NAN;
            if (kind == 1) hi[d] = INFINITY;
            if (kind == 2) lo[d] = hi[d] + 1;
        }
        purr_index_find_exact(ix, key, lo, hi, &a);
        purr_index_find_exact(whole, key, lo, hi, &b);
        differ += !same_hits(&a, &b);
    }
    PURR_CHECK(differ == 0);
    // A search of doubles gives every entry, ascending
    const double none = 0;
    purr_index_find(ix, &none, &none, &a);
    purr_index_find(whole, &none, &none, &b);
    PURR_CHECK(same_hits(&a, &b));
    purr_index_hits_free(&a);
    purr_index_hits_free(&b);
    purr_index_free(whole);
}

static void model_set(followed_model *m, rng *r, const size_t at, const uint32_t kind)
{
    for (uint32_t k = 0; k < m->exact; k++) m->whole[at * m->exact + k] = random_whole(r, kind + k);
    for (uint32_t d = 0; d < m->dims; d++) {
        double v = between(r, -100, 100);
        if (next(r) % 20 == 0) v = next(r) % 2 ? NAN : -INFINITY;
        m->keys[at * m->dims + d] = v;
    }
    m->has[at] = true;
}

// The index told of the model's group as it is: `all` puts every entry it has and drops every one it hasn't,
// as a chunk taken whole; otherwise only the places in `changed`
static void tell_group(purr_index *ix, const followed_model *m, const uint32_t g, const bool *changed)
{
    purr_index_group(ix, first_of(m, g), m->span);
    for (uint32_t i = 0; i < m->span; i++) {
        const size_t at = (size_t)g * m->span + i;
        if (changed && !changed[at]) continue;
        if (m->has[at]) purr_index_put(ix, m->whole + at * m->exact, m->keys + at * m->dims, first_of(m, g) + i);
        else purr_index_drop(ix, first_of(m, g) + i);
    }
}

static void check_followed_random(const uint32_t exact, const uint32_t dims, const uint32_t groups, const uint32_t span,
                                  const uint32_t kind, const uint64_t seed)
{
    rng r = {seed};
    followed_model m = make_model(exact, dims, groups, span);
    const size_t n = (size_t)groups * span;
    bool *changed = calloc(n, sizeof(bool));
    purr_index *ix = purr_index_make();
    PURR_CHECK(!purr_index_followed(ix, exact, dims));
    purr_index_begin_followed(ix, exact, dims, seed % 2 ? (uint32_t)n : 0);
    // Half the groups to start with, some places holes, told whole in ascending order as a first build is
    const uint32_t started = groups / 2 ? groups / 2 : 1;
    for (uint32_t parity = 0; parity < 2; parity++) {
        for (uint32_t g = parity; g < started; g += 2) {
            for (uint32_t i = 0; i < span; i++) {
                if (next(&r) % 7) model_set(&m, &r, (size_t)g * span + i, kind);
            }
            tell_group(ix, &m, g, NULL);
        }
    }
    purr_index_end(ix);
    PURR_CHECK(purr_index_followed(ix, exact, dims) && !purr_index_followed(ix, exact + 1, dims));
    check_followed(ix, &m, &r, 120);
    uint32_t known = started;
    for (uint32_t round = 0; round < 30; round++) {
        memset(changed, 0, n * sizeof(bool));
        const uint64_t before = purr_index_changes(ix);
        const uint32_t what = (uint32_t)(next(&r) % 6);
        if (what == 0 && known < groups) known++; // A group more, filled below as any other
        const uint32_t edits = what == 1 ? (uint32_t)(n / 2) : (uint32_t)(next(&r) % 24);
        for (uint32_t e = 0; e < edits; e++) {
            const size_t at = next(&r) % ((size_t)known * span);
            const uint64_t pick = next(&r) % 4;
            if (pick == 0) {
                m.has[at] = false; // Gone
            } else if (pick == 1 && m.has[at]) {
                // Its numbers again: no change
            } else {
                model_set(&m, &r, at, kind); // Made, or moved to other numbers
            }
            changed[at] = true;
        }
        if (what == 2) { // A group emptied whole, then some of it back
            const uint32_t g = (uint32_t)(next(&r) % known);
            purr_index_group(ix, first_of(&m, g), span);
            purr_index_clear(ix);
            for (uint32_t i = 0; i < span; i++) {
                const size_t at = (size_t)g * span + i;
                m.has[at] = false;
                if (next(&r) % 3 == 0) model_set(&m, &r, at, kind);
                changed[at] = true;
            }
        }
        // Told in any order of groups, and within a group from its end backwards on some rounds
        for (uint32_t k = 0; k < known; k++) {
            const uint32_t g = round % 2 ? known - 1 - k : (k + round * 5u) % known;
            if (round % 3 == 0) {
                purr_index_group(ix, first_of(&m, g), span);
                for (uint32_t i = span; i-- > 0;) {
                    const size_t at = (size_t)g * span + i;
                    if (!changed[at]) continue;
                    if (m.has[at]) purr_index_put(ix, m.whole + at * exact, m.keys + at * dims, first_of(&m, g) + i);
                    else purr_index_drop(ix, first_of(&m, g) + i);
                }
            } else {
                tell_group(ix, &m, g, round % 5 == 0 ? NULL : changed);
            }
        }
        // Until it's ended, a search gives every entry: nothing is missed
        if (purr_index_changes(ix) != before) {
            purr_index_hits h;
            purr_index_hits_init(&h);
            const int64_t key[PURR_INDEX_EXACT] = {0};
            const double bound[3] = {0, 0, 0};
            purr_index_find_exact(ix, key, bound, bound, &h);
            PURR_CHECK(h.count == purr_index_count(ix));
            purr_index_hits_free(&h);
        }
        purr_index_end(ix);
        PURR_CHECK(purr_index_followed(ix, exact, dims));
        // No more was changed than was told: an entry put again as it was costs nothing
        uint32_t told = 0;
        for (size_t at = 0; at < n; at++) told += changed[at];
        PURR_CHECK(purr_index_changes(ix) - before <= (uint64_t)told + (what == 2 ? span : 0));
        check_followed(ix, &m, &r, 60);
    }
    // Every entry put again as it is: nothing changes, and it's still built
    const uint64_t before = purr_index_changes(ix);
    for (uint32_t g = 0; g < known; g++) tell_group(ix, &m, g, NULL);
    PURR_CHECK(purr_index_changes(ix) == before);
    PURR_CHECK(purr_index_followed(ix, exact, dims));
    purr_index_free(ix);
    free(changed);
    free_model(&m);
}

PURR_TEST(index_followed_gives_what_one_built_whole_gives)
{
    uint64_t seed = 1;
    for (uint32_t exact = 1; exact <= PURR_INDEX_EXACT; exact += exact < 3 ? 1 : 2) {
        for (uint32_t dims = 0; dims <= 3; dims++) {
            check_followed_random(exact, dims, 6, 16, 0, seed++);   // Few values: most entries share a slot
            check_followed_random(exact, dims, 9, 64, 1, seed++);   // Places in a box
            check_followed_random(exact, dims, 3, 1024, 4, seed++); // Any long, in chunks as a table's
        }
    }
    check_followed_random(1, 0, 1, 1, 0, seed++);
    check_followed_random(2, 1, 40, 8, 3, seed++);
}

// 6,000 entries of two values, a third of them moved to the other each round: every slot's ring stays in order
PURR_TEST(index_followed_keeps_its_order_when_most_entries_share_a_slot)
{
    rng r = {77};
    followed_model m = make_model(1, 0, 6, 1000);
    purr_index *ix = purr_index_make();
    purr_index_begin_followed(ix, 1, 0, 0);
    for (uint32_t g = 0; g < 6; g++) {
        for (uint32_t i = 0; i < 1000; i++) {
            m.has[g * 1000 + i] = true;
            m.whole[g * 1000 + i] = (int64_t)(next(&r) % 2);
        }
    }
    for (uint32_t g = 6; g-- > 0;) tell_group(ix, &m, g, NULL); // Backwards: nothing goes at a ring's end
    purr_index_end(ix);
    check_followed(ix, &m, &r, 8);
    for (uint32_t round = 0; round < 6; round++) {
        const uint32_t moved = round % 2 ? 2000 : 30; // Many (every entry linked again) and few (sorted in)
        for (uint32_t e = 0; e < moved; e++) {
            const size_t at = next(&r) % 6000;
            m.whole[at] ^= 1;
            purr_index_group(ix, first_of(&m, (uint32_t)(at / 1000)), 1000);
            purr_index_put(ix, m.whole + at, m.keys, first_of(&m, (uint32_t)(at / 1000)) + at % 1000);
        }
        purr_index_end(ix);
        check_followed(ix, &m, &r, 8);
    }
    purr_index_free(ix);
    free_model(&m);
}

// A copy of a followed index has its entries, and each is then changed apart from the other
PURR_TEST(index_followed_copy_is_its_own)
{
    rng r = {4242};
    followed_model m = make_model(3, 1, 5, 64), kept = make_model(3, 1, 5, 64);
    const size_t n = (size_t)m.groups * m.span;
    purr_index *ix = purr_index_make();
    purr_index_begin_followed(ix, 3, 1, 0);
    for (uint32_t g = 0; g < 3; g++) {
        for (uint32_t i = 0; i < m.span; i++) {
            if (next(&r) % 5) model_set(&m, &r, (size_t)g * m.span + i, 1);
        }
        tell_group(ix, &m, g, NULL);
    }
    purr_index_end(ix);
    memcpy(kept.has, m.has, n * sizeof(bool));
    memcpy(kept.whole, m.whole, n * m.exact * sizeof(int64_t));
    memcpy(kept.keys, m.keys, n * m.dims * sizeof(double));
    purr_index *copy = purr_index_copy(ix);
    PURR_CHECK(purr_index_followed(copy, 3, 1) && !purr_index_shared(copy) && !purr_index_shared(ix));
    check_followed(copy, &kept, &r, 100);
    // The first changes: rows move and go, and groups come, one of them below the others
    for (uint32_t e = 0; e < 60; e++) {
        const size_t at = next(&r) % n;
        if (next(&r) % 3) model_set(&m, &r, at, 1);
        else m.has[at] = false;
    }
    for (uint32_t g = m.groups; g-- > 0;) tell_group(ix, &m, g, NULL);
    purr_index_end(ix);
    check_followed(ix, &m, &r, 100);
    check_followed(copy, &kept, &r, 100);
    // ...then the copy, its own way, with a group the first never had its entries in
    for (uint32_t e = 0; e < 40; e++) {
        const size_t at = next(&r) % n;
        if (next(&r) % 2) model_set(&kept, &r, at, 1);
        else kept.has[at] = false;
    }
    for (uint32_t g = 0; g < kept.groups; g++) tell_group(copy, &kept, g, NULL);
    purr_index_end(copy);
    check_followed(copy, &kept, &r, 100);
    check_followed(ix, &m, &r, 100);
    purr_index_free(ix);
    check_followed(copy, &kept, &r, 20);
    // Of an index that isn't followed, and of a followed one with nothing: empty
    purr_index *plain = purr_index_make();
    purr_index_begin(plain, 1);
    const double key = 1;
    purr_index_add(plain, &key, 3);
    purr_index_end(plain);
    purr_index *none = purr_index_copy(plain);
    PURR_CHECK(purr_index_count(none) == 0 && !purr_index_followed(none, 1, 0));
    purr_index_free(none);
    purr_index_begin_followed(plain, 2, 0, 0);
    purr_index_end(plain);
    none = purr_index_copy(plain);
    PURR_CHECK(purr_index_count(none) == 0 && purr_index_followed(none, 2, 0));
    const int64_t two[2] = {1, 2};
    purr_index_group(none, 64, 8);
    purr_index_put(none, two, &key, 66);
    purr_index_end(none);
    PURR_CHECK(purr_index_count(none) == 1 && purr_index_count(plain) == 0);
    purr_index_free(none);
    purr_index_free(plain);
    purr_index_free(copy);
    free_model(&m);
    free_model(&kept);
}

PURR_TEST(index_followed_refuses_what_it_cant_take_and_begins_again)
{
    purr_index *ix = purr_index_make();
    purr_index_hits h;
    purr_index_hits_init(&h);
    const int64_t one[2] = {1, 2}, other[2] = {3, 4};
    const double no_keys[3] = {0, 0, 0};
    // Not followed: groups, puts and drops do nothing
    purr_index_begin_exact(ix, 2, 0);
    purr_index_group(ix, 0, 8);
    purr_index_put(ix, one, no_keys, 3);
    purr_index_drop(ix, 3);
    purr_index_clear(ix);
    purr_index_end(ix);
    PURR_CHECK(purr_index_count(ix) == 0 && !purr_index_followed(ix, 2, 0));
    // Followed: nothing before a group, outside it, or in a group of no ordinals
    purr_index_begin_followed(ix, 2, 0, 1000);
    purr_index_put(ix, one, no_keys, 3);
    purr_index_group(ix, 100, 0);
    purr_index_put(ix, one, no_keys, 100);
    purr_index_group(ix, 100, 8);
    purr_index_put(ix, one, no_keys, 99);
    purr_index_put(ix, one, no_keys, 108);
    purr_index_put(ix, one, no_keys, UINT64_MAX);
    purr_index_drop(ix, 99);
    PURR_CHECK(purr_index_count(ix) == 0);
    purr_index_put(ix, one, no_keys, 107);
    purr_index_add_exact(ix, one, no_keys, 100); // As a put
    purr_index_put(ix, other, no_keys, 103);
    purr_index_end(ix);
    PURR_CHECK(purr_index_count(ix) == 3);
    purr_index_find_exact(ix, one, no_keys, no_keys, &h);
    PURR_CHECK(h.count == 2 && h.items[0] == 100 && h.items[1] == 107);
    uint32_t listed = 9;
    PURR_CHECK(purr_index_ordinals(ix, &listed) == NULL && listed == 0);
    // The group named again is the one it was; an ordinal's entry moves, and goes
    purr_index_group(ix, 200, 4);
    purr_index_group(ix, 100, 8);
    purr_index_put(ix, other, no_keys, 107);
    purr_index_drop(ix, 100);
    purr_index_drop(ix, 100);
    purr_index_end(ix);
    purr_index_find_exact(ix, one, no_keys, no_keys, &h);
    PURR_CHECK(h.count == 0);
    purr_index_find_exact(ix, other, no_keys, no_keys, &h);
    PURR_CHECK(h.count == 2 && h.items[0] == 103 && h.items[1] == 107);
    // More entries in a slot than a search's own room
    purr_index_group(ix, 1000, 500);
    for (uint64_t o = 1000; o < 1500; o++) purr_index_put(ix, other, no_keys, o);
    purr_index_end(ix);
    purr_index_find_exact(ix, other, no_keys, no_keys, &h);
    PURR_CHECK(h.count == 502 && h.items[0] == 103 && h.items[2] == 1000 && h.items[501] == 1499);
    // Begun again as each other kind, and as a followed one: empty each time
    purr_index_begin_followed(ix, 1, 2, 0);
    purr_index_end(ix);
    PURR_CHECK(purr_index_count(ix) == 0 && purr_index_followed(ix, 1, 2));
    purr_index_find_exact(ix, other, no_keys, no_keys, &h);
    PURR_CHECK(h.count == 0);
    purr_index_begin(ix, 2);
    const double at[2] = {1, 1};
    purr_index_add(ix, at, 5);
    purr_index_end(ix);
    PURR_CHECK(purr_index_count(ix) == 1 && !purr_index_followed(ix, 1, 2));
    purr_index_find(ix, at, at, &h);
    PURR_CHECK(h.count == 1 && h.items[0] == 5);
    purr_index_hits_free(&h);
    purr_index_free(ix);
}

PURR_TEST(index_held_by_several_lasts_until_the_last_lets_go)
{
    purr_index *ix = purr_index_make();
    PURR_CHECK(!purr_index_shared(ix));
    purr_index_begin(ix, 1);
    const double key = 4;
    purr_index_add(ix, &key, 9);
    purr_index_end(ix);
    purr_index_share(ix);
    purr_index_share(ix);
    PURR_CHECK(purr_index_shared(ix));
    purr_index_free(ix);
    PURR_CHECK(purr_index_shared(ix));
    purr_index_free(ix);
    PURR_CHECK(!purr_index_shared(ix));
    purr_index_hits h;
    purr_index_hits_init(&h);
    purr_index_find(ix, &key, &key, &h); // Still there for its last holder (the sanitizer's to say otherwise)
    PURR_CHECK(h.count == 1 && h.items[0] == 9);
    purr_index_hits_free(&h);
    purr_index_free(ix);
}

PURR_TEST(index_lock_opens_again)
{
    uint32_t lock = 0;
    purr_index_lock(&lock);
    purr_index_unlock(&lock);
    purr_index_lock(&lock);
    purr_index_unlock(&lock);
    PURR_CHECK(lock == 0);
}

PURR_TEST(index_followed_group_grows_in_place_and_by_relocation)
{
    purr_index *ix = purr_index_make();
    purr_index_hits h;
    purr_index_hits_init(&h);
    const double no_keys[1] = {0};

    // 1-key followed index (no place_whole allocated), including negative and extreme 64-bit keys.
    purr_index_begin_followed(ix, 1, 0, 8);
    const int64_t k_neg = INT64_MIN + 3, k_big = INT64_MAX - 7, k_zero = 0;
    purr_index_group(ix, 1000, 16);
    purr_index_put(ix, &k_neg, no_keys, 1005);
    purr_index_put(ix, &k_big, no_keys, 1001);
    purr_index_group(ix, 2000, 16);
    purr_index_put(ix, &k_neg, no_keys, 2003);
    purr_index_put(ix, &k_zero, no_keys, 2010);
    purr_index_end(ix);

    // Grow last group (2000) in place from 16 -> 64.
    purr_index_group(ix, 2000, 64);
    purr_index_put(ix, &k_neg, no_keys, 2050);
    // Leave an out-of-order waiting entry before growing a non-last group (1000) from 16 -> 128.
    purr_index_put(ix, &k_neg, no_keys, 2000);
    purr_index_group(ix, 1000, 128);
    purr_index_put(ix, &k_neg, no_keys, 1100);
    purr_index_put(ix, &k_big, no_keys, 1050);
    purr_index_end(ix);

    PURR_CHECK(purr_index_count(ix) == 8);
    purr_index_find_one(ix, k_neg, &h);
    PURR_CHECK(h.count == 5 && h.items[0] == 1005 && h.items[1] == 1100 && h.items[2] == 2000 && h.items[3] == 2003 && h.items[4] == 2050);
    purr_index_find_one(ix, k_big, &h);
    PURR_CHECK(h.count == 2 && h.items[0] == 1001 && h.items[1] == 1050);
    PURR_CHECK(purr_index_has(ix, 1000, 5) && purr_index_has(ix, 1000, 100) && !purr_index_has(ix, 1000, 0));
    PURR_CHECK(!purr_index_has(ix, 1000, 500) && !purr_index_has(ix, 9999, 0));

    // Copy into a spare index and verify isolation + 1-key with dims > 0 (find_whole path).
    purr_index *copy = purr_index_copy_into(NULL, ix);
    purr_index_group(copy, 1000, 1); // Smaller span keeps existing group intact.
    purr_index_drop(copy, 1005);
    purr_index_end(copy);
    purr_index_find_one(copy, k_neg, &h);
    PURR_CHECK(h.count == 4 && h.items[0] == 1100 && h.items[3] == 2050);
    purr_index_find_one(ix, k_neg, &h);
    PURR_CHECK(h.count == 5 && h.items[0] == 1005);

    // Reuse 1-key index as 1-key+double, then as 2-key (relocation with place_whole + place_keys).
    purr_index_begin_followed(copy, 1, 1, 8);
    const double d1 = 10.0, d2 = 20.0, lo = 5.0, hi = 15.0;
    purr_index_group(copy, 0, 8);
    purr_index_put(copy, &k_neg, &d1, 2);
    purr_index_group(copy, 100, 8);
    purr_index_put(copy, &k_neg, &d2, 103);
    purr_index_group(copy, 0, 32);
    purr_index_put(copy, &k_neg, &d1, 20);
    purr_index_end(copy);
    purr_index_find_exact(copy, &k_neg, &lo, &hi, &h);
    PURR_CHECK(h.count == 2 && h.items[0] == 2 && h.items[1] == 20);

    purr_index_begin_followed(copy, 2, 0, 8);
    const int64_t pair[2] = {7, -9};
    purr_index_group(copy, 0, 8);
    purr_index_put(copy, pair, no_keys, 1);
    purr_index_group(copy, 100, 8);
    purr_index_put(copy, pair, no_keys, 102);
    purr_index_group(copy, 0, 32);
    purr_index_put(copy, pair, no_keys, 25);
    purr_index_end(copy);
    purr_index_find_two(copy, 7, -9, &h);
    PURR_CHECK(h.count == 3 && h.items[0] == 1 && h.items[1] == 25 && h.items[2] == 102);

    purr_index_hits_free(&h);
    purr_index_free(copy);
    purr_index_free(ix);
}

PURR_TEST(index_copy_into_sparse_preserves_entries_across_growth_and_shrink)
{
    purr_index *src = purr_index_make();
    purr_index *dst = purr_index_make();
    purr_index_hits h;
    purr_index_hits_init(&h);
    const double no_keys[1] = {0};

    // Build sparse 1-key source (place_count 1024, live 3) and disjoint sparse destination (place_count 1024, live 4).
    purr_index_begin_followed(src, 1, 0, 8);
    purr_index_group(src, 0, 1024);
    const int64_t k1 = 11, k2 = 22, k3 = 33, k4 = 44;
    purr_index_put(src, &k1, no_keys, 10);
    purr_index_put(src, &k2, no_keys, 500);
    purr_index_put(src, &k1, no_keys, 999);
    purr_index_end(src);

    purr_index_begin_followed(dst, 1, 0, 8);
    purr_index_group(dst, 0, 1024);
    purr_index_put(dst, &k3, no_keys, 7);
    purr_index_put(dst, &k4, no_keys, 250);
    purr_index_put(dst, &k3, no_keys, 800);
    purr_index_put(dst, &k2, no_keys, 1020);
    purr_index_end(dst);

    // Sparse copy non-empty -> non-empty: old dst entries must vanish, src entries must match exactly.
    dst = purr_index_copy_into(dst, src);
    PURR_CHECK(purr_index_count(dst) == 3);
    PURR_CHECK(purr_index_has(dst, 0, 10) && purr_index_has(dst, 0, 500) && purr_index_has(dst, 0, 999));
    PURR_CHECK(!purr_index_has(dst, 0, 7) && !purr_index_has(dst, 0, 250) && !purr_index_has(dst, 0, 800) && !purr_index_has(dst, 0, 1020));
    purr_index_find_one(dst, k1, &h);
    PURR_CHECK(h.count == 2 && h.items[0] == 10 && h.items[1] == 999);
    purr_index_find_one(dst, k3, &h);
    PURR_CHECK(h.count == 0);

    // Shrink place_count (1024 -> 256) with an old live entry above 256 in dst.
    purr_index *small_src = purr_index_make();
    purr_index_begin_followed(small_src, 1, 0, 8);
    purr_index_group(small_src, 0, 256);
    purr_index_put(small_src, &k4, no_keys, 42);
    purr_index_end(small_src);
    dst = purr_index_copy_into(dst, small_src);
    PURR_CHECK(purr_index_count(dst) == 1 && purr_index_has(dst, 0, 42) && !purr_index_has(dst, 0, 10));

    // Grow place_count back past previous high-water (256 -> 2048) via sparse copy.
    purr_index_group(src, 0, 2048);
    purr_index_put(src, &k1, no_keys, 1800);
    purr_index_end(src);
    dst = purr_index_copy_into(dst, src);
    PURR_CHECK(purr_index_count(dst) == 4 && !purr_index_has(dst, 0, 42) && purr_index_has(dst, 0, 1800));
    purr_index_find_one(dst, k1, &h);
    PURR_CHECK(h.count == 3 && h.items[0] == 10 && h.items[1] == 999 && h.items[2] == 1800);

    // Copy empty sparse source into non-empty dst.
    purr_index_group(small_src, 0, 256);
    purr_index_clear(small_src);
    purr_index_end(small_src);
    dst = purr_index_copy_into(dst, small_src);
    PURR_CHECK(purr_index_count(dst) == 0 && !purr_index_has(dst, 0, 10));

    // 2-key + double sparse copy_into (place_whole + place_keys preserved).
    purr_index_begin_followed(src, 2, 1, 8);
    purr_index_group(src, 0, 1024);
    const int64_t p1[2] = {5, -3}, p2[2] = {5, 9};
    const double d1 = 2.5, d2 = 8.0, lo = 1.0, hi = 4.0;
    purr_index_put(src, p1, &d1, 33);
    purr_index_put(src, p2, &d2, 777);
    purr_index_end(src);
    purr_index_begin_followed(dst, 2, 1, 8);
    purr_index_group(dst, 0, 1024);
    purr_index_put(dst, p2, &d1, 900);
    purr_index_end(dst);
    dst = purr_index_copy_into(dst, src);
    PURR_CHECK(purr_index_count(dst) == 2 && purr_index_has(dst, 0, 33) && purr_index_has(dst, 0, 777) && !purr_index_has(dst, 0, 900));
    purr_index_find_exact(dst, p1, &lo, &hi, &h);
    PURR_CHECK(h.count == 1 && h.items[0] == 33);

    purr_index_hits_free(&h);
    purr_index_free(small_src);
    purr_index_free(dst);
    purr_index_free(src);
}

PURR_TEST(index_followed_unsorted_bucket_sorts_lazily_on_search)
{
    purr_index *ix = purr_index_make();
    purr_index_hits h;
    purr_index_hits_init(&h);
    const double no_keys[1] = {0};

    // Put 200 entries into one 1-key bucket in scrambled middle order (triggers PURR_IX_HEAD_UNSORTED).
    purr_index_begin_followed(ix, 1, 0, 256);
    purr_index_group(ix, 0, 256);
    const int64_t hot = -1, other = 7;
    for (uint32_t i = 0; i < 200; i += 2) purr_index_put(ix, &hot, no_keys, i);
    for (int i = 199; i > 0; i -= 2) purr_index_put(ix, &hot, no_keys, (uint64_t)i); // Deep middle inserts
    purr_index_put(ix, &other, no_keys, 240);
    purr_index_put(ix, &other, no_keys, 210);
    purr_index_end(ix);

    // Querying the unsorted bucket must return all 200 ordinals strictly ascending.
    purr_index_find_one(ix, hot, &h);
    PURR_CHECK(h.count == 200);
    for (uint32_t i = 0; i < 200; i++) PURR_CHECK(h.items[i] == i);

    // Copy preserves unsorted bucket contents and order on search.
    purr_index *copy = purr_index_copy_into(NULL, ix);
    purr_index_find_one(copy, hot, &h);
    PURR_CHECK(h.count == 200 && h.items[0] == 0 && h.items[199] == 199);

    // Dropping down to 1 entry in the unsorted bucket clears PURR_IX_HEAD_UNSORTED cleanly.
    purr_index_group(copy, 0, 256);
    for (uint32_t i = 1; i < 200; i++) purr_index_drop(copy, i);
    purr_index_end(copy);
    purr_index_find_one(copy, hot, &h);
    PURR_CHECK(h.count == 1 && h.items[0] == 0);
    // Re-inserting small bucket stays sorted.
    purr_index_put(copy, &hot, no_keys, 50);
    purr_index_put(copy, &hot, no_keys, 25);
    purr_index_put(copy, &hot, no_keys, 10);
    purr_index_end(copy);
    purr_index_find_one(copy, hot, &h);
    PURR_CHECK(h.count == 4 && h.items[0] == 0 && h.items[1] == 10 && h.items[2] == 25 && h.items[3] == 50);

    // 2-key unsorted bucket (> 32 hits exercises heapsort in find_whole / purr_index_find_two).
    purr_index_begin_followed(copy, 2, 0, 128);
    purr_index_group(copy, 0, 128);
    const int64_t p[2] = {-1, 9};
    for (uint32_t i = 0; i < 80; i += 2) purr_index_put(copy, p, no_keys, i);
    for (int i = 79; i > 0; i -= 2) purr_index_put(copy, p, no_keys, (uint64_t)i);
    purr_index_end(copy);
    purr_index_find_two(copy, -1, 9, &h);
    PURR_CHECK(h.count == 80);
    for (uint32_t i = 0; i < 80; i++) PURR_CHECK(h.items[i] == i);

    purr_index_hits_free(&h);
    purr_index_free(copy);
    purr_index_free(ix);
}

PURR_TEST(index_followed_dense_direct_addressed_and_fallback)
{
    purr_index *ix = purr_index_make();
    purr_index_hits h;
    purr_index_hits_init(&h);
    const double no_keys[1] = {0};

    // 1) Dense activation at live >= 64 over a compact integer range, including -1 and unsorted large bucket.
    purr_index_begin_followed(ix, 1, 0, 256);
    purr_index_group(ix, 1000, 128);
    for (uint32_t i = 0; i < 100; i++) {
        const int64_t k = i < 20 ? -1 : (int64_t)(i % 37);
        purr_index_put(ix, &k, no_keys, 1000u + i);
    }
    purr_index_end(ix);
    PURR_CHECK(purr_index_count(ix) == 100);
    PURR_CHECK(!purr_index_one_empty(ix, -1) && !purr_index_one_empty(ix, 36) && purr_index_one_empty(ix, 37) && purr_index_one_empty(ix, -2));
    purr_index_find_one(ix, -1, &h);
    PURR_CHECK(h.count == 20 && h.items[0] == 1000 && h.items[19] == 1019);

    // 2) Dense expansion upward (same base) and downward (new_base < old_base shifts existing key_off).
    const int64_t k_up = 400, k_down = -120;
    purr_index_put(ix, &k_up, no_keys, 1100);
    purr_index_put(ix, &k_down, no_keys, 1101);
    // Deep middle inserts into dense bucket -1 to trigger PURR_IX_DENSE_UNSORTED.
    purr_index_group(ix, 2000, 128);
    const int64_t k_neg1 = -1;
    for (uint32_t i = 0; i < 60; i += 2) purr_index_put(ix, &k_neg1, no_keys, 2000u + i);
    for (int i = 59; i > 0; i -= 2) purr_index_put(ix, &k_neg1, no_keys, 2000u + (uint32_t)i);
    // Grow non-last group (1000: 128 -> 256, relocation in dense mode) and last group (2000: 128 -> 192, in-place).
    purr_index_group(ix, 1000, 256);
    purr_index_put(ix, &k_down, no_keys, 1200);
    purr_index_group(ix, 2000, 192);
    purr_index_put(ix, &k_up, no_keys, 2150);
    purr_index_end(ix);

    PURR_CHECK(purr_index_has(ix, 1000, 200) && purr_index_has(ix, 2000, 150) && !purr_index_has(ix, 1000, 250));
    purr_index_find_one(ix, -1, &h);
    PURR_CHECK(h.count == 80 && h.items[0] == 1000 && h.items[19] == 1019 && h.items[20] == 2000 && h.items[79] == 2059);
    for (uint32_t i = 1; i < h.count; i++) PURR_CHECK(h.items[i] > h.items[i - 1]);
    purr_index_find_one(ix, k_down, &h);
    PURR_CHECK(h.count == 2 && h.items[0] == 1101 && h.items[1] == 1200);
    purr_index_find_one(ix, k_up, &h);
    PURR_CHECK(h.count == 2 && h.items[0] == 1100 && h.items[1] == 2150);

    // 3) Copy dense -> dense, drop unsorted bucket down to 1 and re-insert cleanly.
    purr_index *copy = purr_index_copy_into(NULL, ix);
    purr_index_find_one(copy, -1, &h);
    PURR_CHECK(h.count == 80 && h.items[0] == 1000 && h.items[79] == 2059);
    purr_index_group(copy, 1000, 256);
    for (uint32_t i = 1; i < 20; i++) purr_index_drop(copy, 1000u + i);
    purr_index_group(copy, 2000, 192);
    for (uint32_t i = 0; i < 60; i++) purr_index_drop(copy, 2000u + i);
    purr_index_end(copy);
    purr_index_find_one(copy, -1, &h);
    PURR_CHECK(h.count == 1 && h.items[0] == 1000);
    purr_index_put(copy, &k_neg1, no_keys, 2050);
    purr_index_put(copy, &k_neg1, no_keys, 2010);
    purr_index_end(copy);
    purr_index_find_one(copy, -1, &h);
    PURR_CHECK(h.count == 3 && h.items[0] == 1000 && h.items[1] == 2010 && h.items[2] == 2050);

    // 4) Fallback switch_to_hash on wide key exceeding dense span limit; copy hash -> dense & dense -> hash.
    const int64_t k_wide = 1000000;
    purr_index_group(copy, 2000, 192);
    purr_index_put(copy, &k_wide, no_keys, 2180);
    purr_index_end(copy);
    purr_index_find_one(copy, k_wide, &h);
    PURR_CHECK(h.count == 1 && h.items[0] == 2180);
    purr_index_find_one(copy, k_down, &h);
    PURR_CHECK(h.count == 2 && h.items[0] == 1101 && h.items[1] == 1200);
    purr_index *spare = purr_index_copy_into(NULL, ix); // dense
    spare = purr_index_copy_into(spare, copy);           // hash -> dense spare
    purr_index_find_one(spare, k_wide, &h);
    PURR_CHECK(h.count == 1 && h.items[0] == 2180);
    spare = purr_index_copy_into(spare, ix);             // dense -> hash spare
    purr_index_find_one(spare, -1, &h);
    PURR_CHECK(h.count == 80 && h.items[0] == 1000 && h.items[79] == 2059);

    // 5) Fallback switch_to_hash when place_count exceeds 32766 (uint16_t dense place limit).
    purr_index_group(ix, 50000, 33000);
    const int64_t k_bigplace = 12;
    purr_index_put(ix, &k_bigplace, no_keys, 50000u + 32900u);
    purr_index_end(ix);
    purr_index_find_one(ix, k_bigplace, &h);
    PURR_CHECK(h.count >= 1 && h.items[h.count - 1] == 82900u);
    purr_index_find_one(ix, k_down, &h);
    PURR_CHECK(h.count == 2 && h.items[0] == 1101 && h.items[1] == 1200);

    // 6) Near INT64_MIN and INT64_MAX ranges do not overflow dense_choose_range.
    purr_index_begin_followed(spare, 1, 0, 128);
    purr_index_group(spare, 0, 128);
    for (uint32_t i = 0; i < 80; i++) {
        const int64_t k = INT64_MIN + (int64_t)i;
        purr_index_put(spare, &k, no_keys, i);
    }
    purr_index_end(spare);
    purr_index_find_one(spare, INT64_MIN, &h);
    PURR_CHECK(h.count == 1 && h.items[0] == 0);
    purr_index_find_one(spare, INT64_MIN + 79, &h);
    PURR_CHECK(h.count == 1 && h.items[0] == 79);

    purr_index_begin_followed(spare, 1, 0, 128);
    purr_index_group(spare, 0, 128);
    for (uint32_t i = 0; i < 80; i++) {
        const int64_t k = INT64_MAX - (int64_t)i;
        purr_index_put(spare, &k, no_keys, i);
    }
    purr_index_end(spare);
    purr_index_find_one(spare, INT64_MAX, &h);
    PURR_CHECK(h.count == 1 && h.items[0] == 0);
    purr_index_find_one(spare, INT64_MAX - 79, &h);
    PURR_CHECK(h.count == 1 && h.items[0] == 79);

    // Threshold boundary: <= 24 live entries stay in hash mode (bloom-filter range), 25+ compact
    // entries activate dense mode, while 25+ wide-span entries (> 2048) stay in hash mode.
    purr_index_begin_followed(spare, 1, 0, 64);
    purr_index_group(spare, 0, 64);
    for (uint32_t i = 0; i < 24; i++) {
        const int64_t k = (int64_t)(i * 8u);
        purr_index_put(spare, &k, no_keys, i);
    }
    purr_index_end(spare);
    PURR_CHECK(((const purr_index_fast *)spare)->dense_heads == NULL);
    const int64_t k24 = 24 * 8;
    purr_index_put(spare, &k24, no_keys, 24u);
    purr_index_end(spare);
    PURR_CHECK(((const purr_index_fast *)spare)->dense_heads != NULL);
    purr_index_find_one(spare, k24, &h);
    PURR_CHECK(h.count == 1 && h.items[0] == 24u);

    purr_index_begin_followed(spare, 1, 0, 64);
    purr_index_group(spare, 0, 64);
    for (uint32_t i = 0; i < 32; i++) {
        const int64_t k = (int64_t)(i * 100u); // Span 3100 > 2048 limit for live == 32
        purr_index_put(spare, &k, no_keys, i);
    }
    purr_index_end(spare);
    PURR_CHECK(((const purr_index_fast *)spare)->dense_heads == NULL);
    purr_index_find_one(spare, 31 * 100, &h);
    PURR_CHECK(h.count == 1 && h.items[0] == 31u);

    purr_index_hits_free(&h);
    purr_index_free(spare);
    purr_index_free(copy);
    purr_index_free(ix);
}

PURR_TEST(index_followed_shrinks_overprovisioned_hash_table_and_regrows)
{
    purr_index *ix = purr_index_make();
    purr_index *dst = purr_index_make();
    purr_index_hits h;
    purr_index_hits_init(&h);
    const double no_keys[1] = {0};

    // Start sized for 543 rows (total = 8192 or 512+), insert only 8 live entries (filtered query shape).
    purr_index_begin_followed(ix, 1, 0, 543);
    purr_index_group(ix, 0, 543);
    for (uint32_t i = 0; i < 8; i++) {
        const int64_t k = (int64_t)(i * 17 + 3);
        purr_index_put(ix, &k, no_keys, i * 60u + 5u);
    }
    purr_index_end(ix);
    const purr_index_fast *f = (const purr_index_fast *)ix;
    PURR_CHECK(!f->dense_heads && f->mask == 127u && f->live == 8u);
    for (uint32_t i = 0; i < 8; i++) {
        purr_index_find_one(ix, (int64_t)(i * 17 + 3), &h);
        PURR_CHECK(h.count == 1 && h.items[0] == i * 60u + 5u);
    }

    // Sparse copy_into from shrunk source into another shrunk index preserves exact entries.
    purr_index_begin_followed(dst, 1, 0, 543);
    purr_index_group(dst, 0, 543);
    const int64_t old_k = 999;
    purr_index_put(dst, &old_k, no_keys, 12u);
    purr_index_end(dst);
    PURR_CHECK(((const purr_index_fast *)dst)->mask == 63u);
    dst = purr_index_copy_into(dst, ix);
    PURR_CHECK(((const purr_index_fast *)dst)->mask == 127u && purr_index_count(dst) == 8u);
    PURR_CHECK(!purr_index_has(dst, 0, 12u) && purr_index_has(dst, 0, 5u));
    purr_index_find_one(dst, old_k, &h);
    PURR_CHECK(h.count == 0);
    purr_index_find_one(dst, 7 * 17 + 3, &h);
    PURR_CHECK(h.count == 1 && h.items[0] == 7u * 60u + 5u);

    // Regrow past 128/8 = 16 entries, then drop down to 2 entries -> shrinks to 64 slots.
    purr_index_group(dst, 0, 543);
    for (uint32_t i = 0; i < 40; i++) {
        const int64_t k = (int64_t)(i * 100000); // Wide span keeps hash mode
        purr_index_put(dst, &k, no_keys, i + 450u);
    }
    purr_index_end(dst);
    PURR_CHECK(((const purr_index_fast *)dst)->mask >= 255u && purr_index_count(dst) == 48u);
    for (uint32_t i = 0; i < 40; i++) purr_index_drop(dst, i + 450u);
    for (uint32_t i = 2; i < 8; i++) purr_index_drop(dst, i * 60u + 5u);
    purr_index_end(dst);
    PURR_CHECK(((const purr_index_fast *)dst)->mask == 63u && purr_index_count(dst) == 2u);
    purr_index_find_one(dst, 3, &h);
    PURR_CHECK(h.count == 1 && h.items[0] == 5u);
    purr_index_find_one(dst, 20, &h);
    PURR_CHECK(h.count == 1 && h.items[0] == 65u);

    purr_index_hits_free(&h);
    purr_index_free(dst);
    purr_index_free(ix);
}

PURR_TEST(index_followed_inline_dense_edit_updates_expand_and_fallback)
{
    purr_index *ix = purr_index_make();
    purr_index_hits h;
    purr_index_hits_init(&h);
    const double no_keys[1] = {0};

    // Build a dense 1-key followed index (live >= 64, compact key range).
    purr_index_begin_followed(ix, 1, 0, 128);
    purr_index_group(ix, 100, 128);
    for (uint32_t i = 0; i < 80; i++) {
        const int64_t k = (int64_t)(i % 16u);
        purr_index_put(ix, &k, no_keys, 100u + i);
    }
    purr_index_end(ix);

    // Inline edit: move existing keys, add new keys, drop existing keys, ignore unchanged and absent drops.
    purr_index_dense_edit de = purr_index_group_edit(ix, 100, 128);
    PURR_CHECK(de.places != NULL && de.heads != NULL && de.group_span == 128u);
    int32_t dlive = 0;
    uint64_t dchg = 0u;
    const uint64_t before_chg = purr_index_changes(ix);
    // Unchanged key produces 0 changes.
    PURR_CHECK(purr_index_dense_put_in(&de, 5u, 105u, 5, &dlive, &dchg) && dlive == 0 && dchg == 0u);
    // Absent drop produces 0 changes.
    purr_index_dense_drop_in(&de, 100u, &dlive, &dchg);
    PURR_CHECK(dlive == 0 && dchg == 0u);
    // Move row 5 from key 5 -> 7, add row 90 at key 7, drop row 6 (key 6).
    PURR_CHECK(purr_index_dense_put_in(&de, 5u, 105u, 7, &dlive, &dchg));
    PURR_CHECK(purr_index_dense_put_in(&de, 90u, 190u, 7, &dlive, &dchg));
    purr_index_dense_drop_in(&de, 6u, &dlive, &dchg);
    PURR_CHECK(dlive == 0 && dchg == 3u);
    // Out-of-range key returns false without mutating live_delta or changes; flush, fallback put, refresh edit.
    const int64_t k_expand = 500;
    PURR_CHECK(!purr_index_dense_put_in(&de, 91u, 191u, k_expand, &dlive, &dchg));
    PURR_CHECK(dlive == 0 && dchg == 3u);
    purr_index_dense_note(ix, dlive, dchg);
    dlive = 0;
    dchg = 0u;
    purr_index_put(ix, &k_expand, no_keys, 191u);
    de = purr_index_group_edit(ix, 100, 128);
    PURR_CHECK(de.places != NULL); // Expanded dense window still active
    PURR_CHECK(purr_index_dense_put_in(&de, 92u, 192u, 500, &dlive, &dchg));
    purr_index_dense_note(ix, dlive, dchg);
    dlive = 0;
    dchg = 0u;
    purr_index_end(ix);
    PURR_CHECK(purr_index_count(ix) == 82u && purr_index_changes(ix) == before_chg + 5u);
    purr_index_find_one(ix, 7, &h);
    PURR_CHECK(h.count == 7u && h.items[0] == 105u && h.items[6] == 190u);
    purr_index_find_one(ix, 500, &h);
    PURR_CHECK(h.count == 2u && h.items[0] == 191u && h.items[1] == 192u);
    PURR_CHECK(!purr_index_has(ix, 100, 6u));

    // Reuse same-group metadata on purr_index_copy_into.
    purr_index *copy = purr_index_copy_into(NULL, ix);
    copy = purr_index_copy_into(copy, ix);
    purr_index_find_one(copy, 500, &h);
    PURR_CHECK(h.count == 2u && h.items[0] == 191u && h.items[1] == 192u);

    // Wide key forces hash fallback; refreshed group_edit returns places == NULL.
    de = purr_index_group_edit(copy, 100, 128);
    PURR_CHECK(de.places != NULL);
    const int64_t k_wide = 5000000;
    PURR_CHECK(!purr_index_dense_put_in(&de, 93u, 193u, k_wide, &dlive, &dchg));
    purr_index_put(copy, &k_wide, no_keys, 193u);
    de = purr_index_group_edit(copy, 100, 128);
    PURR_CHECK(de.places == NULL);
    purr_index_end(copy);
    purr_index_find_one(copy, k_wide, &h);
    PURR_CHECK(h.count == 1u && h.items[0] == 193u);

    purr_index_hits_free(&h);
    purr_index_free(copy);
    purr_index_free(ix);
}
