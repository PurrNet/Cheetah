// Runs the package's systems found nothing to do for, so that they aren't
// gone through again while nothing has written them (purr/rows.h, Rows
// nothing wrote): a world's scenery, and everything in a world at rest, is
// looked at once and then left alone. packages/box3d/kept.inc is the same
// table for Box3D, a package being a folder of its own.
//
// A system that goes through every row every tick asks, before it does, for
// the number its run's rows are kept by (run_key over what purr_rows_same
// says of the fields it reads), and returns if that number is here. When it
// went through the run and found nothing to do, it puts the number here.
//
// - A system whose work follows from the rows alone keeps by their content:
//   the same bytes need the same nothing, in any world, tick or snapshot.
// - A system whose work also rests on what C's world remembers outside the
//   rows (what kind each body is, the copy of each body's settings and of
//   each shape's bytes that it compares the rows with) keeps by their content
//   and by a number of what's remembered, which is another whenever that
//   could say something else of a row than it said (bridge.c, world.kinds_at
//   and the two after it): a world made, or made again from an image, takes
//   new numbers, so a match set back never meets what an earlier world said.
//   A run is left alone exactly where each of its rows would have passed the
//   comparison it's remembered for.
//
// The numbers are this process's own memory, outside every match: nothing of
// a match depends on what's here but how much work a tick does. So a system
// may only leave a run alone that it would have gone through without writing
// anything, in the match or in C's world: the tests run matches with this on
// and off (b2t_keep) and compare every tick.
//
// It's a small table, each number looked for in a few places beside where its
// bits put it, the one used longest ago going when there's no room: a run
// that changes every tick leaves numbers nothing asks for again, and those go
// first. Losing a number costs its run one more look.

enum { KEPT_RUNS = 8192, KEPT_NEAR = 8 };

typedef struct kept_run {
    uint64_t key;  // 0 for none
    uint64_t used; // The tick it was last asked for or put in, by kept_clock, and one more: never 0
} kept_run;

// Leave's runs go to several threads at once, so each field is read and written whole (a number that's lost
// between two of them costs a look, and one that's found is one some run put)
static kept_run kept_runs[KEPT_RUNS];
// Ticks, counted where each starts (CheckTopology, changed.inc). It was counted at every look, a locked add
// and a store for each run each system leaves alone, which is all a world at rest does: a tick is as fine
// as going first needs, the numbers nothing asks for again being older than a tick when their place is wanted
static uint64_t kept_clock;
static bool keeping = true; // For tests: off, every run is gone through (b2t_keep)
static int32_t kept_left;   // Runs left alone, for tests (b2t_kept)
// ...and the runs of bodies CheckBodies left alone, which has the Physics to itself and so runs on one thread
// at a time: counted without the lock the others' count takes, once a run of bodies every tick
static int32_t kept_left_alone;
static int32_t copy_passes; // Ticks that went through the bodies for other shards' (b2t_copy_passes)
static int32_t kept_gone;   // ...and runs gone through by a system that asked (b2t_looked)
static int32_t ticks_followed; // Ticks with a change that looked at the changed entities alone (changed.inc)
static int32_t runs_passed;    // Runs of bodies not made yet whose entities weren't looked up (changed.inc)
static int32_t owed_looks;     // Capsules, polygons, segments and chains found owed a look, runs kept (others.inc)
static int32_t owed_asked;     // ...and how many were asked about, in the runs that weren't left alone

// Whether a number is here, for a system that still has something to do for a run it is here for (Leave)
static bool kept_seen(const uint64_t key)
{
    if (!key) return false;
    for (uint64_t k = 0; k < KEPT_NEAR; k++) {
        kept_run *r = &kept_runs[(key + k) % KEPT_RUNS];
        if (__atomic_load_n(&r->key, __ATOMIC_RELAXED) != key) continue;
        const uint64_t now = __atomic_load_n(&kept_clock, __ATOMIC_RELAXED) + 1u;
        if (__atomic_load_n(&r->used, __ATOMIC_RELAXED) != now) __atomic_store_n(&r->used, now, __ATOMIC_RELAXED);
        return true;
    }
    return false;
}

// ...and for one that leaves the run alone
static bool kept_has(const uint64_t key)
{
    if (!kept_seen(key)) {
        __atomic_add_fetch(&kept_gone, 1, __ATOMIC_RELAXED);
        return false;
    }
    __atomic_add_fetch(&kept_left, 1, __ATOMIC_RELAXED);
    return true;
}

static void kept_add(const uint64_t key)
{
    if (!key) return;
    kept_run *to = NULL;
    uint64_t oldest = UINT64_MAX;
    for (uint64_t k = 0; k < KEPT_NEAR; k++) {
        kept_run *r = &kept_runs[(key + k) % KEPT_RUNS];
        const uint64_t at = __atomic_load_n(&r->key, __ATOMIC_RELAXED);
        if (at == key) {
            to = r;
            break;
        }
        const uint64_t used = at ? __atomic_load_n(&r->used, __ATOMIC_RELAXED) : 0;
        if (used < oldest) {
            oldest = used;
            to = r;
        }
    }
    __atomic_store_n(&to->used, __atomic_load_n(&kept_clock, __ATOMIC_RELAXED) + 1u, __ATOMIC_RELAXED);
    __atomic_store_n(&to->key, key, __ATOMIC_RELAXED);
}

// ---------------------------------------------------------------------------
// By place: what was found of the nth page of the entity table's slots (CheckTopology, changed.inc). A world of
// a million entities has a thousand of them, which would put every run's number out of the table above, so
// these have a table of their own, the page's place saying where its number is. Two numbers a place: the last
// two writings found of it, so that a match set back a tick and played on, and two matches of one program, don't
// put each other's out every tick. Asked and put by one thread at a time (the system takes the Physics to
// write).

enum { KEPT_PLACES = 4096 };

static uint64_t kept_places[KEPT_PLACES][2];
static int32_t places_left; // Pages left alone, for tests (b2t_places_left)

static bool place_seen(const uint32_t place, const uint64_t key)
{
    const uint64_t *at = kept_places[place % KEPT_PLACES];
    if (!key || (at[0] != key && at[1] != key)) return false;
    places_left++;
    return true;
}

static void place_add(const uint32_t place, const uint64_t key)
{
    uint64_t *at = kept_places[place % KEPT_PLACES];
    if (!key || at[0] == key) return;
    at[1] = at[0];
    at[0] = key;
}

// The number a page is kept by: which writing it and the copy's pages are (`of`, from purr_rows_page_same and
// purr_rows_list_run_same), with which page it is and how much of it was looked at. Never 0.
static uint64_t place_key(const uint64_t of, const uint32_t place, const uint64_t from, const uint64_t count)
{
    const uint64_t piece[3] = {place, from, count};
    const uint64_t key = purr_hash_end(purr_hash_more(of, piece, sizeof piece));
    return key ? key : 1;
}

// ---------------------------------------------------------------------------
// By span: the lowest and the highest index of a run's bodies, kept with the number of what its rows hold (the
// same ids, the same span, in any world). Leave asks whether the step said anything of a body in between
// (said_between, bridge.c) before it reads a row. Leave's runs go to several threads at once, so each field is
// read and written whole, and a span is taken only with the check that was made of its own number and its own
// span: one put together from two runs' writes isn't found.

enum { KEPT_SPANS = 4096, SPANS_NEAR = 4 };

typedef struct kept_span {
    uint64_t key;   // 0 for none
    uint64_t span;  // The lowest index, and the highest above it
    uint64_t check; // Of the two
} kept_span;

static kept_span kept_spans[KEPT_SPANS];
static int32_t spans_left; // Runs Leave left alone without reading a row, for tests (b2t_leaves_left)

static uint64_t span_check(const uint64_t key, const uint64_t span)
{
    const uint64_t both[2] = {key, span};
    return purr_hash_end(purr_hash_more(PURR_HASH_START, both, sizeof both));
}

static bool span_of(const uint64_t key, uint32_t *low, uint32_t *high)
{
    for (uint64_t k = 0; key && k < SPANS_NEAR; k++) {
        const kept_span *s = &kept_spans[(key + k) % KEPT_SPANS];
        if (__atomic_load_n(&s->key, __ATOMIC_RELAXED) != key) continue;
        const uint64_t span = __atomic_load_n(&s->span, __ATOMIC_RELAXED);
        if (__atomic_load_n(&s->check, __ATOMIC_RELAXED) != span_check(key, span)) return false;
        *low = (uint32_t)span;
        *high = (uint32_t)(span >> 32);
        return true;
    }
    return false;
}

// In the place it has, or an empty one near where its bits put it, or over one of those: a run that's written
// every tick isn't at rest, and so has no span put (b2t_leave)
static void span_put(const uint64_t key, const uint32_t low, const uint32_t high)
{
    if (!key) return;
    kept_span *s = &kept_spans[(key + (key >> 20) % SPANS_NEAR) % KEPT_SPANS];
    for (uint64_t k = 0; k < SPANS_NEAR; k++) {
        kept_span *near = &kept_spans[(key + k) % KEPT_SPANS];
        const uint64_t at = __atomic_load_n(&near->key, __ATOMIC_RELAXED);
        if (at != key && at != 0) continue;
        s = near;
        if (at == key) break;
    }
    const uint64_t span = (uint64_t)low | (uint64_t)high << 32;
    __atomic_store_n(&s->key, key, __ATOMIC_RELAXED);
    __atomic_store_n(&s->span, span, __ATOMIC_RELAXED);
    __atomic_store_n(&s->check, span_check(key, span), __ATOMIC_RELAXED);
}

// How many of the rows a system was asked about, or handed, are its own (purr/rows.h, By chunk)
static uint32_t rows_live(const purr_rows *rows)
{
    if (!rows->admitted) return purr_rows_count(rows);
    uint32_t live = 0;
    for (uint32_t w = 0; w < (purr_rows_count(rows) + 63u) / 64u; w++) live += (uint32_t)__builtin_popcountll(rows->admitted[w]);
    return live;
}

// The number a run is kept by, for the system `tag`, from what purr_rows_same said of its fields (`of`): with
// where the run starts in its chunk, how many rows it has, as those numbers are of the whole chunk, and which of
// them are the system's. Never 0.
static uint64_t run_key(const purr_rows *rows, const char tag, const uint64_t of)
{
    const uint64_t run[3] = {(uint64_t)(uint32_t)tag << 32 | rows->first, purr_rows_count(rows), rows->admitted_as};
    const uint64_t key = purr_hash_end(purr_hash_more(of, run, sizeof run));
    return key ? key : 1;
}

// The number for a system whose work follows from fields `offset` to `offset + bytes` of its component
// `component` alone: by what they hold. 0 when nothing can be said, or nothing is kept.
static uint64_t content_key(const purr_rows *rows, const char tag, const uint32_t component, const size_t offset, const size_t bytes)
{
    uint64_t content = PURR_HASH_START;
    uint64_t version = PURR_HASH_START;
    if (!keeping || !purr_rows_count(rows) || !purr_rows_same(rows, component, offset, bytes, &content, &version)) return 0;
    return run_key(rows, tag, content);
}
