// Included by bridge.c after changed.inc. A body's capsule, polygon, segment and chain, left alone where nothing
// wrote them, as its box and its circle are (colliders.inc, attach_shape_rows).
//
// Until 2026-12-05 each of these was looked at every tick by a system written in Purr that ran for every entity
// with the shape (AttachCapsules and the three after it, whose names the looks that ask have now, so that what a
// game orders before or after one of them is where it was): it found the entity's owner and its record
// (Physics.fixtures), had C compare the shape's fields with the record (b2t_sync_capsule and the rest), and
// returned where C made nothing of it. What those systems write when C does make, drop or make again is the
// match's maps, and where the maps' blocks lie in the match's heap is in the match's hash: it comes of the order
// the entities are gone through in and of the heap taking back what was let go of after each.
// So the making stays where it was, in Purr, entity by entity in the entities' order, and
// what's here is the question in front of it: which entities are owed a look at all.
//
// - **The look that asks** (note_shape_rows) goes through a chunk of bodies with the shape as C's rows, each chunk
//   whole and in no order (purr/rows.h, By chunk: it does all it does when it's asked, and marks no row), and for
//   each row says what the system would have done: it finds the record, and asks the function the system
//   itself makes the shape with what the fields come to (capsule_plan and the rest, colliders.inc). Nothing,
//   where the fields come to the shape the record has and C's world still has it, and where they come to no
//   shape and the record has none: exactly where the system returned having written nothing, in the match or
//   in C's world. Any other row's entity is owed a look (`owed`), and the Purr goes through the owed ones
//   alone, each as it went through it before, among the parts' entities in the entities' order
//   (b2t_next_owed): the kind's parts' system makes the looks owed before each part, and the ones after the
//   last part are made by the next system that makes any, before anything of its own (box2d.purr,
//   AttachOwedBefore). No system runs for them alone: a game with none of these shapes has nothing more in its
//   tick than the eight looks that ask, each over no rows.
// - **A run with no row owed is kept** (kept.inc) by the version of its rows: their entities, their bodies'
//   ids, the shape's fields, the filter's, and for a polygon and a chain the pages their points are in
//   (purr_rows_lists_same: a point set where it is leaves the row as it was). What was found of a row rests on
//   the row and on its record, and on C's world still having the record's shape. The record is changed by a
//   look that found the row owed, and a run with a row owed touches its bodies' ids, so it's another version
//   from then on and a match set back to before has the rows at a version nothing was kept by after; and by
//   Begin, which drops the record of an entity that lost the shape or the Body (its row left the run) or whose
//   Body names another body than the record (never a row found to have nothing to do: fixture_kept asks the
//   body). C's world has the record's shape wherever the match has the record, as a box's (colliders.inc).
//   A row that has nothing to do only for what C's world has now (its body isn't C's yet, or a chain's is
//   dynamic) says nothing of later, and its run isn't kept.
// - **A chain's run is kept by the kinds of C's bodies too** (world.kinds_at). A chain is made on a body that
//   never moves of itself and dropped from one that does, and what kind a body is, C's world is told by Enter
//   from a Body's type: the row's own, which is none of the fields above, or another entity's whose Body names
//   the same body. The number is another whenever a body C's world knew the kind of is another kind, and in a
//   world made from an image, so a chain's run kept at one number is asked about again at the next.
// - **In a sharded world no run is kept**: a shape goes with its entity to another shard without a row of this
//   one saying so. Every row is asked about every tick, which is the comparison the system made.
// - **With nothing kept** (b2t_keep, for tests) every row is owed its look, which is the package as it was:
//   the tests play their scripts both ways and compare every tick.
//
// The parts' shapes (an entity with a Part and no Body) are looked at every tick as before: whose body a part
// is on is its owner's row, which the part's rows don't say.

typedef struct polygon { purr_list points; float radius, density, friction, bounce; bool sensor, off; uint8_t padding[6]; } polygon;
_Static_assert(sizeof(polygon) == 32, "Polygon ABI changed");

// The entities owed a look this tick, a list for each kind of shape: the running tick's, as what changed.inc
// keeps is (one tick of one world at a time)
typedef struct owed_shapes {
    purr_entity *entities;
    int32_t count, room;
    int32_t next; // The first not handed out yet (b2t_next_owed)
    bool sorted;
} owed_shapes;
static owed_shapes owed[6];

static void owed_none(void)
{
    for (int kind = 0; kind < 6; kind++) {
        owed[kind].count = owed[kind].next = 0;
        owed[kind].sorted = false;
    }
}

static void owe(const int kind, const purr_entity entity)
{
    owed_shapes *to = &owed[kind];
    to->entities = grown(to->entities, to->count, &to->room, sizeof *to->entities);
    to->entities[to->count++] = entity;
    to->sorted = false;
}

static int owed_order(const void *a, const void *b)
{
    return purr_entity_compare(*(const purr_entity *)a, *(const purr_entity *)b);
}

// The next entity owed a look, in the order the looks were made in when a system for each kind ran for every
// entity with the shape: every one of the kinds before `kind`, a kind at a time, and then of `kind` itself the
// ones that come before `before` among the entities, or every one for the null entity. The null entity when
// there's none; b2t_owed_kind says which kind the one given is owed a look of. A system that runs for each
// entity goes through them in this order (purr/entity.h, purr_entity_compare), and the runs were gone through
// table by table. A kind's list is whole by the time it's asked for: its runs are gone through before the first
// system that asks for that kind (box2d.purr, the stage's order).
static int32_t owed_kind;
static uint64_t owed_mark; // Where this thread's scratch memory was when the last one was given
purr_entity b2t_next_owed(const int32_t kind, const purr_entity before)
{
    for (int32_t k = 2; k <= kind && k < 6; k++) {
        owed_shapes *of = &owed[k];
        if (of->next >= of->count) {
            of->count = of->next = 0;
            continue;
        }
        if (!of->sorted) {
            qsort(of->entities, (size_t)of->count, sizeof *of->entities, owed_order);
            of->sorted = true;
        }
        const purr_entity entity = of->entities[of->next];
        if (k == kind && !purr_entity_is_null(before) && purr_entity_compare(entity, before) >= 0) break;
        of->next += 1;
        owed_kind = k;
        owed_mark = purr_scratch_mark();
        return entity;
    }
    return (purr_entity){0};
}

int32_t b2t_owed_kind(void)
{
    return owed_kind;
}

// What the entity the system just looked at let go of in the match's heap is taken back before the next one, as
// it is after each entity of a system that runs for each (purr_heap_flush, in generated code): for the entities
// the Purr goes through in a loop of its own. And the scratch memory the look took is given back, as generated
// code gives it back after each entity: a level being made has thousands of looks in one system, and each has
// lists made of its record that nothing reads once the record is put back in the match. What was made since
// b2t_next_owed gave the entity is that look's alone: the loop that calls the two (box2d.purr,
// AttachOwedBefore) keeps an entity and a number between them, and nothing of the system's own comes after.
void b2t_flush_shapes(void)
{
    purr_heap_flush(purr_heap_of(PURR_IN_MATCH));
    purr_scratch_reset(owed_mark);
}

// For tests: how many rows were found owed a look, with runs kept, since C's worlds were last forgotten. In a
// world at rest that's none, and in a tick that changed one shape it's that one.
int32_t b2t_owed(void)
{
    return owed_looks;
}

// ...and how many rows were asked about to find those: the rows of the runs that weren't left alone
int32_t b2t_asked(void)
{
    return owed_asked;
}

// The number a run of bodies with a shape of `kind` is kept by: 0 where nothing can be said or nothing is kept
static uint64_t other_run_key(const purr_rows *rows, const int kind, const bool filtered)
{
    if (!keeping || purr_shard_world_now()) return 0;
    uint64_t content = PURR_HASH_START;
    uint64_t version = PURR_HASH_START;
    const size_t size = kind == 2 ? sizeof(capsule) : kind == 3 ? sizeof(polygon) : kind == 4 ? sizeof(segment_shape) : sizeof(chain_shape);
    if (!purr_rows_same(rows, PURR_ROWS_ENTITIES, 0, 0, &content, &version)
        || !purr_rows_same(rows, 0, offsetof(body, id), sizeof(int64_t), &content, &version)
        || !purr_rows_same(rows, 1, 0, size, &content, &version)
        || (filtered && !purr_rows_same(rows, 2, 0, sizeof(collision_filter), &content, &version))) return 0;
    // A polygon's and a chain's points are a list, the first field of each
    if ((kind == 3 || kind == 5) && !purr_rows_lists_same(rows, 1, 0, &version)) return 0;
    // A chain is on a body that never moves of itself, and what kind a body is, is C's world's: a Body's type is
    // told it by Enter, and so is that of another entity's Body that names the same body. The number is another
    // whenever a body C's world knew the kind of is another kind (bridge.c, know).
    if (kind == 5) version = purr_hash_more(version, &active->kinds_at, sizeof active->kinds_at);
    return run_key(rows, (char)((filtered ? 'q' : '0') + kind), version);
}

// A polygon's fields as the function that makes one takes them: box2d.purr's PolygonShape
static void polygon_hull(const polygon *s, polygon_shape *hull)
{
    memset(hull, 0, sizeof *hull);
    hull->count = purr_list_count(s->points);
    hull->radius = s->radius;
    hull->density = s->density;
    hull->friction = s->friction;
    hull->bounce = s->bounce;
    hull->sensor = s->sensor;
    hull->off = s->off;
    if (hull->count < 3 || hull->count > 8) return;
    for (int32_t i = 0; i < hull->count; i++) {
        const purr_float2 *at = purr_list_at(s->points, i, sizeof *at);
        if (at) hull->points[i] = *at;
    }
}

// A chain's points side by side, as an extern is handed a list: where they are, or copied out of their chunks
static purr_float2 *chain_copy;
static int32_t chain_copy_room;
static const purr_float2 *chain_points(const purr_list points, const int32_t count)
{
    purr_list_cache cache = {0};
    const purr_float2 *first = purr_list_cached_at(&cache, points, 0, sizeof *first);
    if (!first) return NULL;
    if (cache.count >= (uint32_t)count) return first;
    if (count > chain_copy_room) {
        chain_copy = purr_realloc(chain_copy, (size_t)chain_copy_room * sizeof *chain_copy, (size_t)count * sizeof *chain_copy);
        chain_copy_room = count;
    }
    for (int32_t i = 0; i < count; i++) {
        const purr_float2 *at = purr_list_cached_at(&cache, points, i, sizeof *at);
        chain_copy[i] = at ? *at : (purr_float2){0};
    }
    return chain_copy;
}

static void note_shape_rows(purr_rows *rows, physics *p, const int kind, const bool filtered)
{
    const uint32_t count = purr_rows_count(rows);
    if (!count) return;
    const purr_entity *entities = purr_rows_entities(rows);
    if (!keeping) { // Each is looked at, as it was before any was left alone
        for (uint32_t i = 0; i < count; i++) {
            if (purr_rows_has(rows, i)) owe(kind, entities[i]);
        }
        return;
    }
    const uint64_t key = other_run_key(rows, kind, filtered);
    if (kept_has(key)) return;
    owed_asked += (int32_t)rows_live(rows);
    bool nothing = true; // No row rests on what C's world has now
    bool any = false;    // A row is owed a look
    const int32_t *lo = purr_rows_ints(rows, 0, offsetof(body, id));
    const int32_t *hi = purr_rows_ints(rows, 0, offsetof(body, id) + 4);
    map_walk fixtures = {.at = -1};
    const bool recorded = purr_map_entries(p->fixtures) > 0;
    for (uint32_t i = 0; i < count; i++) {
        if (!purr_rows_has(rows, i)) continue;
        const int64_t on = (int64_t)((uint64_t)(uint32_t)lo[i] | (uint64_t)(uint32_t)hi[i] << 32);
        const fixture_entry *entry = recorded ? fixtures_next(p, &fixtures, entities[i]) : NULL;
        const fixture_record *record = entry ? purr_list_at(entry->shapes, kind, sizeof(fixture_record)) : NULL;
        const fixture old = record ? record->state : (fixture){0};
        // A record with no shape is kept by no number (fixture_kept): what's asked of such a row is whether a shape
        // would be made, not which. A level being made is rows like that, each made by its look right after.
        uint64_t would = 0;
        uint64_t *const which = old.id ? &would : NULL;
        collision_filter filter = {0}; // Read by none of them for a shape with no filter, or where no number is asked for
        b2ShapeDef def;
        int plan;
        // A row with no shape and none to make isn't looked at by the function that would say why: it's said here
        const bool looked_at = old.id || old.signature;
        // The body first, as each of them asks it first: a row whose body isn't C's yet (every row, in the tick a
        // level is spawned) has nothing read of its shape
        const b2BodyId body_id = body_of(active, on);
        if (!b2Body_IsValid(body_id) || (kind == 5 && b2Body_GetType(body_id) == b2_dynamicBody)) {
            plan = SHAPE_NOT_NOW;
            if (kind == 5 && !looked_at && b2Body_IsValid(body_id)) {
                chain_shape s;
                purr_rows_get(rows, 1, i, &s);
                shape_said(entities[i], on, kind, &(chain_asked){.count = purr_list_count(s.points), .loop = s.loop, .off = s.off});
            }
        } else if (kind == 2) {
            capsule s;
            purr_rows_get(rows, 1, i, &s);
            if (filtered && which) purr_rows_get(rows, 2, i, &filter);
            plan = capsule_plan(on, &s, &filter, filtered, &def, which);
            if (plan == SHAPE_NEVER && !looked_at) shape_said(entities[i], on, kind, &s);
        } else if (kind == 3) {
            polygon s;
            polygon_shape hull;
            b2Polygon made;
            purr_rows_get(rows, 1, i, &s);
            if (filtered && which) purr_rows_get(rows, 2, i, &filter);
            polygon_hull(&s, &hull);
            plan = polygon_plan(on, &hull, &filter, filtered, &def, &made, which);
            if (plan == SHAPE_NEVER && !looked_at) shape_said(entities[i], on, kind, &hull);
        } else if (kind == 4) {
            segment_shape s;
            purr_rows_get(rows, 1, i, &s);
            if (filtered && which) purr_rows_get(rows, 2, i, &filter);
            plan = segment_plan(on, &s, &filter, filtered, &def, which);
            if (plan == SHAPE_NEVER && !looked_at) shape_said(entities[i], on, kind, &s);
        } else {
            chain_shape s;
            purr_rows_get(rows, 1, i, &s);
            if (filtered && which) purr_rows_get(rows, 2, i, &filter);
            const int32_t points = purr_list_count(s.points);
            // Its points are read where a chain can be made of that many, as the function that makes it reads them
            const bool read = points >= (s.loop ? 3 : 2) && points <= INT32_MAX / (int)sizeof(b2ChainSegment);
            const purr_float2 *const along = read ? chain_points(s.points, points) : NULL;
            plan = chain_plan(on, along, points, s.friction, s.bounce, s.loop, s.off, &filter, filtered, &def, which);
            if (plan == SHAPE_NEVER && !looked_at) {
                shape_said(entities[i], on, kind, &(chain_asked){.points = along, .count = points, .friction = s.friction, .bounce = s.bounce,
                                                                 .loop = s.loop, .off = s.off});
            }
        }
        // What the system does with what the function gives back: nothing, where that is the record's own shape,
        // and where it's no shape and the record has none
        const bool same = plan == SHAPE_MADE ? which && fixture_kept(&old, on, would, kind) : !old.id && !old.signature;
        if (!same) {
            owe(kind, entities[i]);
            owed_looks += 1;
            any = true;
        } else if (plan == SHAPE_NOT_NOW) nothing = false;
    }
    // A row owed a look has its record changed by it: another record for a run that's as it was
    if (any) purr_rows_touch(rows, 0, offsetof(body, id));
    else if (nothing) kept_add(key);
}
void b2t_note_capsule_rows(purr_rows *rows, physics *p) { note_shape_rows(rows, p, 2, false); }
void b2t_note_filtered_capsule_rows(purr_rows *rows, physics *p) { note_shape_rows(rows, p, 2, true); }
void b2t_note_polygon_rows(purr_rows *rows, physics *p) { note_shape_rows(rows, p, 3, false); }
void b2t_note_filtered_polygon_rows(purr_rows *rows, physics *p) { note_shape_rows(rows, p, 3, true); }
void b2t_note_segment_rows(purr_rows *rows, physics *p) { note_shape_rows(rows, p, 4, false); }
void b2t_note_filtered_segment_rows(purr_rows *rows, physics *p) { note_shape_rows(rows, p, 4, true); }
void b2t_note_chain_rows(purr_rows *rows, physics *p) { note_shape_rows(rows, p, 5, false); }
void b2t_note_filtered_chain_rows(purr_rows *rows, physics *p) { note_shape_rows(rows, p, 5, true); }
