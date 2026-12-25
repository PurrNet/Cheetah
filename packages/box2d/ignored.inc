// Included by bridge.c. Pairs of shapes that never meet, sensors' too: Unity's Physics2D.IgnoreCollision (box2d.purr,
// IgnorePairs).
//
// The match keeps the pairs of entities (a singleton of the game's, which the Unity glue declares only for a game whose
// code ignores pairs) and those the last step had. Once a tick, before the step and after every shape is on its body,
// IgnorePairs hands C each pair's shapes (b2t_ignore_shapes), which C keeps sorted by their handles, the lower first
// (b2t_ignore_seal); the world's custom filter (sensor_filter) refuses them while Box2D steps, in its broadphase, its
// sensors and its continuous collision, on its threads, while nothing writes them. The set is emptied after the step
// and wherever a world is made or restored, so that the filter asked at any other time (b2Shape_Refilter's, of a shape
// whose filter changed) answers by the sensors' rule alone, as on every machine: no contact of an ignored pair outlives
// a step, so that's the answer the set would give for every contact there is. Box2D asks the filter only where either
// shape has enableCustomFiltering, which the shapes of an ignored pair are given (b2t_ignore_ready) and keep, so their
// other pairs are asked too, and let be. The set is noted into the world's stamp each step it isn't empty, as what the
// step does turns on it.

typedef struct ignored_pair { int64_t a, b; } ignored_pair;
static ignored_pair *ignored_pairs;
static uint32_t ignored_room;

static int ignored_order(const void *x, const void *y)
{
    const ignored_pair *p = x, *q = y;
    if (p->a != q->a) return p->a < q->a ? -1 : 1;
    return p->b < q->b ? -1 : p->b > q->b;
}

static bool ignores(const b2ShapeId x, const b2ShapeId y)
{
    int64_t a = shape_handle(x), b = shape_handle(y);
    if (a > b) { const int64_t swap = a; a = b; b = swap; }
    uint32_t lo = 0, hi = ignored_count;
    while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2;
        const ignored_pair *at = &ignored_pairs[mid];
        if (at->a == a && at->b == b) return true;
        if (at->a < a || (at->a == a && at->b < b)) lo = mid + 1;
        else hi = mid;
    }
    return false;
}

// The pairs the step to come ignores: none yet. Takes the stamp, as what changes C's world does, which keeps the system
// that calls it on one thread
void b2t_ignore_begin(int64_t *stamp)
{
    (void)stamp; // The step's to say
    ignored_count = 0;
}

// Each of `a`'s shapes never meets each of `b`'s in the step to come (a shape of both meets itself, which Box2D never
// asks)
void b2t_ignore_shapes(const int64_t *a, const int32_t count_a, const int64_t *b, const int32_t count_b, int64_t *stamp)
{
    (void)stamp;
    for (int32_t i = 0; i < count_a; i++) {
        for (int32_t j = 0; j < count_b; j++) {
            if (a[i] == b[j]) continue;
            if (ignored_count == ignored_room) {
                const uint32_t room = ignored_room ? ignored_room * 2 : 16;
                if (room > (1u << 30) / sizeof *ignored_pairs) purr_out_of_memory();
                ignored_pairs = purr_realloc(ignored_pairs, (size_t)ignored_room * sizeof *ignored_pairs, (size_t)room * sizeof *ignored_pairs);
                ignored_room = room;
            }
            ignored_pairs[ignored_count++] = a[i] < b[j] ? (ignored_pair){a[i], b[j]} : (ignored_pair){b[j], a[i]};
        }
    }
}

// The pairs handed this tick, sorted, each once, for the filter: after the last is handed and before any shape is
// refiltered. They're noted, as the step turns on them
void b2t_ignore_seal(int64_t *stamp)
{
    (void)stamp;
    if (!ignored_count) return;
    qsort(ignored_pairs, ignored_count, sizeof *ignored_pairs, ignored_order);
    uint32_t kept = 1;
    for (uint32_t i = 1; i < ignored_count; i++) {
        if (ignored_order(&ignored_pairs[i], &ignored_pairs[kept - 1]) != 0) ignored_pairs[kept++] = ignored_pairs[i];
    }
    ignored_count = kept;
    if (active) note('I', ignored_pairs, (size_t)ignored_count * sizeof *ignored_pairs);
}

// Shapes of an ignored pair, or of one no longer ignored: each given the custom filter where it hasn't it, and, where
// `again`, its contacts asked of again (b2Shape_Refilter, its filter as it is): a pair new this tick ends the touches
// of its shapes, each said as ended, and one no longer ignored has its shapes' proxies moved, so the step finds the
// pair where they overlap. A shape C's world hasn't is passed by
void b2t_ignore_ready(const int64_t *shapes, const int32_t count, const bool again, int64_t *stamp)
{
    (void)stamp;
    if (!active || !active->made) return;
    for (int32_t i = 0; i < count; i++) {
        const b2ShapeId id = shape_of(active, shapes[i]);
        if (!b2Shape_IsValid(id) || (!again && b2Shape_IsCustomFilteringEnabled(id))) continue;
        b2Shape_Refilter(id, b2Shape_GetFilter(id), true);
        note('i', &shapes[i], sizeof shapes[i]);
    }
}
