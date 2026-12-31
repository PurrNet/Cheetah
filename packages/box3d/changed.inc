// Which entities changed, in a tick in which one did. packages/box2d/changed.inc is the same for Box2D, a
// package being a folder of its own.
//
// The package learns that an entity came, went or changed its components by comparing every slot of the entity
// table with the match's copy of them (Physics.topology), and until 2026-12-05 that was all it learned: the tick
// then went through every body's owner (Begin) and every shape's record (PruneShapes) to find what the change
// was. Here the comparison says which slots differ, and the two systems look at what those entities had.
//
// What Begin and PruneShapes would find also rests on what no slot says: a Body's id is a field, and code can
// write one (a Body put back as new, a copy of another entity's). So the bodies are followed too (CheckBodies,
// which has their rows), and the short way is only taken where that says it finds what the long way would. The
// long way is the code as it was, and is what runs otherwise, so a tick comes out the same either way: the
// tests play matches both ways and compare every tick (b3t_keep).
//
// What's here is the running tick's, from CheckTopology (which starts it) to the systems after it, like the
// bodies Enter made and the shapes that changed (bridge.c: one tick of one world at a time). Nothing is carried
// from one tick into the next: a match set back to a snapshot plays its ticks again and each finds its own.
// What is kept longer is kept by a version of rows (kept.inc), and is true of every world that has the rows at
// that version.
//
// - **The slots.** Structural changes wait for the end of the tick, so the slots CheckTopology
//   compares are the slots every later system of the tick sees, and the ones that differ from the copy are
//   exactly the ones written since the tick before compared them. Each is noted with the entity it had and
//   the one it has. The copy is the match's, so this is so in any world, set back or not.
// - **The bodies.** For each run of Body rows: how many are their own entity's (Physics.owners says whose a
//   body is), and which entities have something for PruneShapes to look at, which makes a row wrong: a shape
//   whose record is on another body than the row names. A run whose rows all have a body, are all their
//   entity's and none wrong is kept by the version of its entities and ids, and so is, each by a number of its
//   own, a run with a row that isn't its entity's and one with a row that's wrong: what follows says why that
//   holds.
// - **Still so.** Begin and PruneShapes run after systems a game may order between (a system before Begin that
//   writes a Body), so each run is marked (purr_rows_mark_of) and the marks are asked again where the numbers
//   are used. Rows written earlier in the tick can't be marked: the tick goes the long way.
//
// Begin's loop over the owners removes the entries whose entity no longer has a Body with that id (unsharded).
// Each row that is its entity's has one entry, and no two rows have the same (an entry names one entity, and
// an entity has one row), so the entries the loop would remove are as many as the owners less the rows that
// are their entity's: none where the two numbers are the same, and then the loop does nothing. Rows that
// weren't counted (a run passed by, below) make the rows fewer than they are, and so the loop run.
//
// PruneShapes drops the records whose entity no longer has the shape, or whose body is another than its
// entity's Body names (a part's: its body's entity's):
// - A record whose entity lost the shape, lost its Body, or went: the entity's slot changed when it did, so
//   the first tick after is this one or an earlier one that looked at it, and it's among this tick's slots or
//   was dropped then.
// - A record whose entity has the shape and a Body with another id: the entity's row is wrong, or has no body
//   yet, in a run that was gone through in this tick, and the entity is noted. (A run that's kept as all right
//   has none, and one kept as having one, in a tick that found its change after passing it by, sends the tick
//   the long way.)
// - A part's record that's on another body than its body's entity names, which that entity's rows say and the
//   part's say nothing of: CheckParts looks at every chunk of parts that rests on a body that changed, and notes
//   the part (parts.inc). It runs after the bodies were looked at, and its chunks are marked as theirs are.
// So the records of the changed slots' entities and of the noted ones are all there is to look at, and they're
// looked at as every record was: the same test, in the same order.
//
// Why what's kept of a run's rows by their version is so in every world that has the rows at that version, the
// one it was found in and any made from a snapshot of it or set back to one: nothing makes it so, or no longer
// so, while the rows are that version.
// - A row with no body gets one from Enter, which writes its id.
// - A row becomes its entity's when the match takes the body Enter made for it in the same tick (the id was
//   written). It stops being its entity's when the body's entry goes from Physics.owners while the row stays:
//   the entity went (the row went), the id was written, another shard owns it (nothing is followed in a
//   sharded world), or another entity with a copy of its Body was destroyed, which is an orphan (below).
// - A row becomes wrong where its id is written: its records are on the body it named. A part's records are on
//   its body's id, not its own Body's, so a row that has both is always one with something to look at.
// - A row that's wrong is put right by a look that makes the record again on the row's body (collider_slot):
//   a look that makes a record touches the ids of its run's bodies (shapes.inc, SHAPE_MADE). And by
//   PruneShapes, in a tick with a change, which drops what's wrong without writing a row. So a run with a
//   wrong row is touched by the tick that has a change, the long way or the short: by Enter, which comes to
//   every run of bodies after PruneShapes (touch_wrong), so that the marks the two systems ask are still what
//   they were. A match set back to before has the rows at a version nothing was kept by after.
//
// **An orphan** is a body that goes from under its owner while the owner's rows stay as they are: an entity
// whose Body was a copy of the owner's was destroyed (box3d.purr, Remove). Its id is in Physics.gone until the
// next Begin, in the world it happened in and every one made from it, and it's put down when it happens
// (shapes.inc, b3t_orphan). A tick that finds one of those ids in Physics.gone is suspect: it asks nothing that
// was kept of its bodies, goes through every run of them, takes the long way, and touches every run of bodies
// with a row that isn't its entity's (the owner's is one: Remove took its entry, and so is every other row
// that names the body). So no world keeps the owner's rows at a version something was kept by: whatever
// another world, with the same rows and no orphan, kept of them in between. That is what the shapes' runs rest
// on too, which are kept by the same ids (shapes.inc): Enter touches before any shape is looked at, so the
// tick that takes the body out of C's world goes through the runs with a row on it.

typedef struct slot_change {
    uint32_t slot;
    purr_entity was, now; // The null entity where there was none, or is none
} slot_change;

// A run of bodies for Enter to touch (touch_wrong)
typedef struct wrong_run {
    const purr_table *table;
    uint32_t chunk, first;
    bool always; // Whether or not the tick has a change: a row that isn't its entity's, in a suspect tick
} wrong_run;

// A chunk of bodies, as it was when the tick looked at it
typedef struct body_marks {
    purr_rows_mark entities, ids;
    uint32_t archetype, rows;
    bool said; // Both marks were made: nothing had written the chunk in this tick
} body_marks;

// ...and a chunk of parts
typedef struct part_marks {
    purr_rows_mark entities, of;
} part_marks;

enum { CHANGES_LEAST = 64 }; // More slots than this and an eighth of the table: the tick goes the long way

static struct {
    bool following; // The tick's bodies are followed: not in a sharded world
    bool exact;     // ...and every slot that changed is noted
    bool said;      // ...and every run of bodies could be marked
    bool unnoted;   // A run was passed by that has a wrong row, or may have: `noted` isn't all of them
    bool suspect;   // A body went from under its owner since the last step: nothing kept is asked (above)
    bool touch_all; // Nothing is kept: every run of bodies is touched in a tick with a change
    const purr_entities *entities;
    uint64_t moves;
    uint64_t owned; // Rows that are their entity's, of the runs that were counted
    uint64_t bodies; // Rows, of every run
    slot_change *changes;
    int32_t change_count, change_room;
    body_marks *marks; // Of every chunk of bodies, in the order they were looked at
    int32_t mark_count, mark_room;
    // The chunks of parts' (parts.inc), and whether each could be marked
    part_marks *part_marks;
    int32_t part_mark_count, part_mark_room;
    bool parts_said;
    purr_entity *noted; // The entities CheckBodies found something for PruneShapes to look at
    int32_t noted_count, noted_room;
    wrong_run *wrong;
    int32_t wrong_count, wrong_room;
    int32_t *found; // What a system asked for last: records to look at, in order
    int32_t found_count, found_room;
} tick;

// The match's copy of the slots is a list of bytes in chunks, and a slot can lie across two of them
static void copy_read(purr_list_cache *cache, const purr_list copy, const uint32_t at, void *out, const uint32_t bytes)
{
    for (uint32_t done = 0; done < bytes;) {
        const uint8_t *from = purr_list_cached_at(cache, copy, (int32_t)(at + done), 1);
        uint32_t n = cache->first + cache->count - (at + done);
        if (n > bytes - done) n = bytes - done;
        memcpy((uint8_t *)out + done, from, n);
        done += n;
    }
}

static void copy_write(purr_list_cache *cache, const purr_list copy, const uint32_t at, const void *in, const uint32_t bytes)
{
    for (uint32_t done = 0; done < bytes;) {
        uint8_t *to = purr_list_cached_at_mut(cache, copy, (int32_t)(at + done), 1);
        uint32_t n = cache->first + cache->count - (at + done);
        if (n > bytes - done) n = bytes - done;
        memcpy(to, (const uint8_t *)in + done, n);
        done += n;
    }
}

static const purr_entity_slot no_slots[1u << PURR_ENTITY_PAGE_SHIFT] = {0};

static const purr_entity_slot *slots_of(const purr_entities *entities, const uint32_t page)
{
    return entities->page[page] ? purr_page_data(entities->page[page]) : no_slots;
}

// The whole table into the match's copy, as it was done for every change before any was followed
static void copy_whole(physics *p, const purr_entities *entities, const uint64_t total)
{
    const uint32_t page_slots = 1u << PURR_ENTITY_PAGE_SHIFT;
    uint8_t *bytes = purr_alloc((size_t)total);
    for (uint32_t i = 0; i < entities->next_unused;) {
        const purr_entity_slot *slots = slots_of(entities, i >> PURR_ENTITY_PAGE_SHIFT);
        uint32_t n = entities->next_unused - i;
        if (n > page_slots) n = page_slots;
        memcpy(bytes + (size_t)i * sizeof(purr_entity_slot), slots, (size_t)n * sizeof(purr_entity_slot));
        i += n;
    }
    const uint64_t mark = purr_scratch_mark();
    const purr_list copy = purr_list_from(bytes, (int32_t)total, 1);
    purr_list_set(&p->topology, copy, 1, PURR_IN_MATCH);
    purr_scratch_reset(mark);
    free(bytes);
}

// The number a page of the entity table's slots and the copy's bytes of them are kept by (kept.inc, By place):
// which writing the page is, and which each page of the copy's that has bytes `begin` to `end` of it, with where
// in each those bytes are. Two pages at those writings hold what they held, in any world, so a page found the
// same as its copy is the same wherever the number is found again, and isn't read. 0 where nothing can be said:
// a page written since it was last hashed (a slot written in this tick, a world nothing hashes).
static uint64_t slots_key(const purr_entities *entities, const uint32_t page, const purr_list copy, const uint64_t begin,
                          const uint64_t end, purr_list_cache *cache)
{
    uint64_t of = PURR_HASH_START;
    if (!keeping || !purr_rows_page_same(entities->page[page], &of)) return 0;
    for (uint64_t at = begin; at < end;) {
        if (!purr_list_cached_at(cache, copy, (int32_t)at, 1) || !purr_rows_list_run_same(cache, &of)) return 0;
        const uint64_t run = (uint64_t)cache->first + cache->count;
        const uint64_t part[2] = {at - cache->first, (run < end ? run : end) - at};
        of = purr_hash_more(of, part, sizeof part);
        at = run;
    }
    return place_key(of, page, begin, end - begin);
}

// Exact metadata comparison is a per-world proof that no entity changed its
// component membership. No process identity, probabilistic hash or pointer is
// stored in simulation state.
//
// The slots that differ are noted for the tick's later systems, and written into the copy where they are: a
// list set to as many bytes keeps its block and its chunks (purr_list_set clears it and fills it again), and one
// that grows takes the blocks purr_list_set would have it take (both reserve room for the same count from the
// same list), so the copy is in the same memory holding the same bytes as when the whole table was copied
// over it. A table with fewer slots than the copy, and one most of whose slots differ, is copied whole.
void b3t_topology(purr_rows *rows, physics *p)
{
    // A tick starts: the kept table's time (kept.inc). One tick of one world runs at a time, so nothing else
    // counts it on
    __atomic_store_n(&kept_clock, kept_clock + 1u, __ATOMIC_RELAXED);
    tick.following = tick.exact = tick.unnoted = tick.suspect = tick.touch_all = false;
    tick.said = true;
    tick.owned = tick.bodies = 0;
    tick.parts_said = true;
    tick.part_mark_count = 0;
    parts_start();
    tick.change_count = tick.mark_count = tick.noted_count = tick.wrong_count = tick.found_count = 0;
    // In a sharded world, an entity that came or went is looked over as one that changed
    const int64_t moves = purr_shard_moves_now();
    const bool moved = moves != p->shard_moves;
    p->shard_moves = moves;
    const purr_entities *entities = rows->entities;
    if (!entities || moved) {
        p->topology_changed = true;
        if (!entities) return;
    }
    // Followed from here on: not in a sharded world, where a body goes with its entity to another shard
    // without a row or a slot of this one saying so. With nothing kept (b3t_keep) nothing is asked of the
    // bodies, and Enter touches every run of them in a tick with a change (touch_wrong): whatever Begin put
    // right in it, no run is the version it was
    tick.following = keeping && !moved && !purr_shard_world_now();
    tick.touch_all = !keeping && !purr_shard_world_now();
    tick.entities = entities;
    tick.moves = __atomic_load_n(&entities->moves, __ATOMIC_RELAXED);
    if (tick.following && orphaned_count) {
        const int32_t gone = purr_list_count(p->gone);
        purr_list_cache went = {0};
        for (int32_t i = 0; i < gone && !tick.suspect; i++) {
            const int64_t *id = purr_list_cached_at(&went, p->gone, i, sizeof *id);
            tick.suspect = orphaned_count > ORPHANS_MOST;
            for (int32_t k = 0; id && k < orphaned_count && !tick.suspect; k++) tick.suspect = orphaned[k] == *id;
        }
    }
    const uint64_t total = (uint64_t)entities->next_unused * sizeof(purr_entity_slot);
    if (total > (1u << 30)) purr_out_of_memory();
    const uint64_t had = (uint64_t)purr_list_count(p->topology);
    const uint32_t page_slots = 1u << PURR_ENTITY_PAGE_SHIFT;
    const uint32_t most = CHANGES_LEAST + entities->next_unused / 8u;
    bool same = total == had;
    // Whether every slot that differs is noted: not of a table that lost slots, nor where nothing is kept
    bool whole = keeping && total >= had && had % sizeof(purr_entity_slot) == 0;
    uint32_t next = 0; // The first slot not yet compared by itself
    purr_list_cache cache = {0};
    for (uint32_t i = 0; (same || whole) && i < entities->next_unused;) {
        const purr_entity_slot *slots = slots_of(entities, i >> PURR_ENTITY_PAGE_SHIFT);
        uint32_t n = entities->next_unused - i;
        if (n > page_slots) n = page_slots;
        const uint64_t begin = (uint64_t)i * sizeof(purr_entity_slot);
        const uint64_t end = begin + (uint64_t)n * sizeof(purr_entity_slot);
        // A page that was found the same as the copy's bytes of it, neither written since, is the same: a level's
        // scenery is compared once, and not again in the ticks something else comes or goes
        const uint32_t page = i >> PURR_ENTITY_PAGE_SHIFT;
        const uint64_t key = end <= had ? slots_key(entities, page, p->topology, begin, end, &cache) : 0;
        if (place_seen(PLACE_SLOTS, page, key)) {
            i += n;
            continue;
        }
        bool page_same = true;
        // Run by run of the copy's bytes, and slot by slot only where a run differs
        for (uint64_t at = begin; (same || whole) && at < end && at < had;) {
            const uint8_t *to = purr_list_cached_at(&cache, p->topology, (int32_t)at, 1);
            if (!to) purr_out_of_memory();
            uint64_t run = (uint64_t)cache.first + cache.count - at;
            if (run > end - at) run = end - at;
            if (run > had - at) run = had - at; // A list's last chunk is a run as long as the others
            if (memcmp(to, (const uint8_t *)slots + (at - begin), (size_t)run) != 0) {
                same = false;
                page_same = false;
                uint32_t s = (uint32_t)(at / sizeof(purr_entity_slot));
                const uint32_t last = (uint32_t)((at + run - 1u) / sizeof(purr_entity_slot));
                if (s < next) s = next;
                for (; whole && s <= last; s++) {
                    purr_entity_slot was;
                    copy_read(&cache, p->topology, s * (uint32_t)sizeof was, &was, sizeof was);
                    const purr_entity_slot *now = &slots[s - i];
                    if (memcmp(&was, now, sizeof was) == 0) continue;
                    if ((uint32_t)tick.change_count >= most) { whole = false; break; }
                    tick.changes = grown(tick.changes, tick.change_count, &tick.change_room, sizeof *tick.changes);
                    tick.changes[tick.change_count++] = (slot_change){s, was.entity, now->entity};
                }
                next = last + 1u;
            }
            at += run;
        }
        // The slots the copy doesn't have yet: each one that holds anything
        if (end > had) {
            same = false;
            static const purr_entity_slot none = {0};
            uint32_t s = (uint32_t)(had / sizeof(purr_entity_slot));
            if (s < i) s = i;
            if (s < next) s = next;
            for (; whole && s < i + n; s++) {
                const purr_entity_slot *now = &slots[s - i];
                if (memcmp(&none, now, sizeof none) == 0) continue;
                if ((uint32_t)tick.change_count >= most) { whole = false; break; }
                tick.changes = grown(tick.changes, tick.change_count, &tick.change_room, sizeof *tick.changes);
                tick.changes[tick.change_count++] = (slot_change){s, none.entity, now->entity};
            }
            next = i + n;
        }
        // Compared whole and found the same (a table that stopped being followed part of the way stopped
        // comparing: `same` and `whole` are both off then, and nothing is kept of the page it stopped in)
        if (page_same && (same || whole)) place_add(PLACE_SLOTS, page, key);
        i += n;
    }
    p->topology_changed = !same || moved;
    tick.exact = same || whole; // No slot differs, or each one that does is noted
    if (same) return;
    if (!whole) {
        copy_whole(p, entities, total);
        return;
    }
    if (total > had) purr_list_resize(&p->topology, (int32_t)total, 1, PURR_IN_MATCH);
    cache = (purr_list_cache){0};
    for (int32_t k = 0; k < tick.change_count; k++) {
        const uint32_t s = tick.changes[k].slot;
        const purr_entity_slot *now = &slots_of(entities, s >> PURR_ENTITY_PAGE_SHIFT)[s & (page_slots - 1u)];
        copy_write(&cache, p->topology, s * (uint32_t)sizeof *now, now, sizeof *now);
    }
}

// A map's entries are in the order they were added, and so, mostly, are the rows of a run: the entry after the
// one the row before had is looked at first, and the key is looked up only where that isn't the row's:
// through a view of the map's lists that is found once for the run (purr/map.h), as a level being made
// has a run of rows none of which has an entry yet, and each would find the lists again to learn that.
// Nothing adds to these maps while a run of bodies is looked at.
typedef struct map_walk {
    purr_list_cache cache;
    int32_t at; // The entry the last row had, -1 before any
    purr_map_view view; // None when all its bytes are 0, as purr_map_view_none leaves it
} map_walk;

// Whether `body` is `entity`'s (shapes.inc, owned)
static bool owned_next(const physics *p, map_walk *w, const purr_entity entity, const int64_t body)
{
    const int32_t guess = w->at + 1;
    if (guess < purr_map_entries(p->owners)) {
        const owner_entry *e = purr_list_cached_at(&w->cache, p->owners.entries, guess, sizeof *e);
        if (e && e->order > 0 && e->body == body) { // A body has one entry
            w->at = guess;
            return purr_entity_equal(e->entity, entity);
        }
    }
    const int32_t at = purr_map_find_in(&w->view, p->owners, &owner_kind, &body);
    const owner_entry *e = at >= 0 ? purr_map_view_entry(&w->view, at, &owner_kind) : NULL;
    if (!e) return false;
    w->at = at;
    return purr_entity_equal(e->entity, entity);
}

// Where the records of `entity`'s shapes are (Physics.colliderIndex), or NULL for an entity with none
static const shape_entry *shapes_next(const physics *p, map_walk *w, const purr_entity entity)
{
    const int32_t guess = w->at + 1;
    if (guess < purr_map_entries(p->collider_index)) {
        const shape_entry *e = purr_list_cached_at(&w->cache, p->collider_index.entries, guess, sizeof *e);
        if (e && e->order > 0 && purr_entity_equal(e->key, entity)) {
            w->at = guess;
            return e;
        }
    }
    const int32_t at = purr_map_find_in(&w->view, p->collider_index, &shape_kind, &entity);
    const shape_entry *e = at >= 0 ? purr_map_view_entry(&w->view, at, &shape_kind) : NULL;
    if (e) w->at = at;
    return e;
}

static void wrong_add(const purr_rows *rows, const bool always)
{
    tick.wrong = grown(tick.wrong, tick.wrong_count, &tick.wrong_room, sizeof *tick.wrong);
    tick.wrong[tick.wrong_count++] = (wrong_run){rows->table, rows->chunk, rows->first, always};
}

// For Enter, which comes to every run of bodies after PruneShapes: a run that had a wrong row counts as written
// in a tick with a change, where PruneShapes put it right or may have, and one with a row that isn't its
// entity's in a suspect tick (above).
static void touch_wrong(purr_rows *rows, const physics *p)
{
    if (tick.touch_all) {
        if (p->topology_changed && purr_rows_count(rows)) purr_rows_touch(rows, 0, offsetof(body, id));
        return;
    }
    for (int32_t i = 0; i < tick.wrong_count; i++) {
        const wrong_run *w = &tick.wrong[i];
        if (w->table != rows->table || w->chunk != rows->chunk || w->first != rows->first) continue;
        if (w->always || p->topology_changed) purr_rows_touch(rows, 0, offsetof(body, id));
        return;
    }
}

// The number a run of bodies is kept by as `tag`, from its marks' versions laid over each other: made here, with
// two multiplies, where run_key goes through the hash's words, as a world at rest asks for one of every run
// of bodies every tick. A run starts and ends within a chunk's 1,024 rows. Never 0.
static uint64_t body_key(const purr_rows *rows, const uint64_t tag, const uint64_t versions)
{
    uint64_t key = versions ^ rows->admitted_as ^ (tag << 56 | (uint64_t)rows->first << 28 | purr_rows_count(rows));
    key = (key ^ key >> 33) * UINT64_C(0xFF51AFD7ED558CCD);
    key = (key ^ key >> 33) * UINT64_C(0xC4CEB9FE1A85EC53);
    key ^= key >> 33;
    return key ? key : 1;
}

// Whether looking up the records of that many entities costs more than going through every one the match has:
// each changed slot is two to look up, and a lookup costs about what looking at one does (b3t_prune_some).
static bool too_many(const physics *p, const int32_t noted)
{
    return (int64_t)tick.change_count * 2 + noted > purr_list_count(p->colliders);
}

// Whether PruneShapes goes through every one whatever a look at the bodies notes from here on: nothing reads the
// notes then. Each of these stays so for the rest of the tick but the count, which `unnoted` is there for.
static bool notes_unread(const physics *p)
{
    return !tick.exact || !tick.said || tick.suspect || tick.unnoted || too_many(p, 0);
}

// A chunk of bodies, all of whose rows are one run here (CheckBodies is asked by chunk, and does all it does then:
// purr/rows.h, By chunk): marked, and counted (above). A body that isn't made yet makes the tick one with a change.
static void follow_bodies(purr_rows *rows, physics *p)
{
    const uint32_t count = purr_rows_count(rows);
    const uint32_t live = rows_live(rows);
    if (!live) return;
    tick.bodies += live;
    // Marked where the marks stay: a world at rest does this for every run of bodies every tick
    tick.marks = grown(tick.marks, tick.mark_count, &tick.mark_room, sizeof *tick.marks);
    body_marks *of = &tick.marks[tick.mark_count++];
    of->archetype = rows->archetype;
    of->rows = count;
    of->said = purr_rows_mark_of(rows, PURR_ROWS_ENTITIES, 0, 0, &of->entities)
               && purr_rows_mark_of(rows, 0, offsetof(body, id), sizeof(int64_t), &of->ids);
    if (!of->said) {
        // Written earlier in this tick: nothing says whether it's written again before Begin. And they're
        // another version from this tick on, as a run that's touched is
        tick.said = false;
        const int32_t *lo = purr_rows_ints(rows, 0, offsetof(body, id));
        const int32_t *hi = purr_rows_ints(rows, 0, offsetof(body, id) + 4);
        for (uint32_t i = 0; i < count && !p->topology_changed; i++) p->topology_changed = !lo[i] && !hi[i] && purr_rows_has(rows, i);
        return;
    }
    // What a run was found to be, each by a number of its own: all right, or with a row that isn't its entity's
    // and none wrong, or with a wrong row. Each has a body in every row
    uint64_t right = 0;
    uint64_t unowned = 0;
    uint64_t wrong = 0;
    if (keeping && !tick.suspect) {
        // A world at rest asks for the first of them and no more. Each version is a mixed number already
        // (rows.c), so the two laid over each other are one of the pair
        const uint64_t versions = of->entities.version ^ (of->ids.version << 32 | of->ids.version >> 32);
        right = body_key(rows, 'O', versions);
        if (kept_seen(right)) {
            kept_left_alone++;
            tick.owned += live;
            return;
        }
        unowned = body_key(rows, 'o', versions);
        wrong = body_key(rows, 'w', versions);
        // In a tick with no change so far, a run that isn't all right is left alone too, and what it would
        // have said isn't known. If the tick turns out to have a change (a body that isn't made yet, in a
        // later run): none of its rows is counted, so the owners are gone through unless no row of it was
        // its entity's; and what a wrong row of it has isn't noted (`unnoted`)
        if (!p->topology_changed && (kept_seen(unowned) || kept_seen(wrong))) {
            kept_left_alone++;
            if (kept_seen(wrong)) {
                tick.unnoted = true;
                wrong_add(rows, false);
            }
            return;
        }
        __atomic_add_fetch(&kept_gone, 1, __ATOMIC_RELAXED);
    }
    const int32_t *lo = purr_rows_ints(rows, 0, offsetof(body, id));
    const int32_t *hi = purr_rows_ints(rows, 0, offsetof(body, id) + 4);
    const purr_entity *entities = purr_rows_entities(rows);
    uint32_t own = 0;
    // A run with a body that isn't made yet is of a tick with a change, and isn't kept: all a look at its
    // entities' shapes says is which of them have something for PruneShapes to look at. A level being made is
    // runs of such rows, none with a shape yet, and more slots changed than the world has records: PruneShapes
    // goes through every one then, whatever is noted, and nothing is looked up here to note
    bool unmade = false;
    for (uint32_t i = 0; i < count && !unmade; i++) unmade = !lo[i] && !hi[i] && purr_rows_has(rows, i);
    const bool passed = unmade && notes_unread(p);
    if (passed) {
        tick.unnoted = true;
        runs_passed++;
    }
    bool is_wrong = false;
    map_walk owners = {.at = -1};
    map_walk shapes = {.at = -1};
    purr_list_cache records = {0};
    // ...and one with no shape recorded at all has nothing to look any of its entities up in
    const bool recorded = !passed && purr_map_entries(p->collider_index) > 0;
    for (uint32_t i = 0; i < count; i++) {
        if (!purr_rows_has(rows, i)) continue;
        const int64_t id = (int64_t)((uint64_t)(uint32_t)lo[i] | (uint64_t)(uint32_t)hi[i] << 32);
        // One with no body yet gets it from Enter this tick, which writes the row
        if (id && owned_next(p, &owners, entities[i], id)) own++;
        const shape_entry *entry = recorded ? shapes_next(p, &shapes, entities[i]) : NULL;
        if (!entry) continue;
        bool off = false;
        for (int j = 0; j < 6; j++) {
            if (entry->value.slot[j] <= 0) continue;
            const shape_record *r = purr_list_cached_at(&records, p->colliders, entry->value.slot[j] - 1, sizeof *r);
            off = off || (r && r->body && r->body != id);
        }
        if (!off) continue;
        // A shape on another body than the row names: PruneShapes's to look at
        if (id) is_wrong = true;
        tick.noted = grown(tick.noted, tick.noted_count, &tick.noted_room, sizeof *tick.noted);
        tick.noted[tick.noted_count++] = entities[i];
    }
    tick.owned += own;
    if (unmade) {
        p->topology_changed = true; // The old owner of an entity whose Body was put back as new is Begin's to find
        return;
    }
    const bool is_unowned = own != live;
    if (is_wrong || (is_unowned && tick.suspect)) wrong_add(rows, is_unowned && tick.suspect);
    kept_add(is_wrong ? wrong : is_unowned ? unowned : right);
}

void b3t_check_bodies(purr_rows *rows, physics *p)
{
    body_table_seen(rows);
    if (tick.following) {
        follow_bodies(rows, p);
        return;
    }
    if (p->topology_changed) return;
    // Whether a run has a body that isn't made yet is its ids alone: one that has none is kept by what they hold
    const uint64_t key = content_key(rows, 'C', 0, offsetof(body, id), sizeof(int64_t));
    if (kept_has(key)) return;
    const int32_t *lo = purr_rows_ints(rows, 0, offsetof(body, id));
    const int32_t *hi = purr_rows_ints(rows, 0, offsetof(body, id) + 4);
    for (uint32_t i = 0; i < purr_rows_count(rows); i++) {
        if (!lo[i] && !hi[i] && purr_rows_has(rows, i)) {
            p->topology_changed = true;
            return;
        }
    }
    kept_add(key);
}

// Whether nothing wrote a run of the tick's bodies since they were looked at, and no slot
static bool bodies_hold(void)
{
    if (!keeping || !tick.following || !tick.said || tick.suspect) return false;
    // No entity came, went or moved since: none does within a tick (above), and no test reaches this
    if (__atomic_load_n(&tick.entities->moves, __ATOMIC_RELAXED) != tick.moves) return false;
    for (int32_t i = 0; i < tick.mark_count; i++) {
        if (!purr_rows_mark_holds(&tick.marks[i].entities) || !purr_rows_mark_holds(&tick.marks[i].ids)) return false;
    }
    return true;
}

// ...and so whether what they were found to be is still so
static bool tick_holds(void)
{
    return tick.exact && bodies_hold();
}

// ...and the parts' chunks, since CheckParts looked at them
static bool parts_hold(void)
{
    if (!tick.parts_said) return false;
    for (int32_t i = 0; i < tick.part_mark_count; i++) {
        if (!purr_rows_mark_holds(&tick.part_marks[i].entities) || !purr_rows_mark_holds(&tick.part_marks[i].of)) return false;
    }
    return true;
}

// Whether no two entities' Bodies name one body of C's world, so that nothing done to a body for one row is anything
// to another: every row was its entity's as the tick's bodies were looked at, and none was written since. False where
// that can't be said, which it can't once Enter made a body.
static bool no_copies(void)
{
    return tick.owned == tick.bodies && bodies_hold();
}

// For Begin, in a tick with a change: whether every one of the `owners` bodies the match has an owner for is
// still its entity's, so that going through them would remove none (above).
bool b3t_owners_whole(const int32_t owners)
{
    return tick_holds() && tick.owned == (uint64_t)(uint32_t)owners;
}

static void found_add(const int32_t index)
{
    tick.found = grown(tick.found, tick.found_count, &tick.found_room, sizeof *tick.found);
    tick.found[tick.found_count++] = index;
}

static void find_records(const physics *p, const purr_entity entity)
{
    if (purr_entity_is_null(entity)) return;
    const int32_t at = purr_map_find(p->collider_index, &shape_kind, &entity);
    const shape_entry *entry = at >= 0 ? purr_map_entry(p->collider_index, at, &shape_kind) : NULL;
    if (!entry) return;
    for (int j = 0; j < 6; j++) {
        if (entry->value.slot[j] > 0) found_add(entry->value.slot[j] - 1);
    }
}

static int found_order(const void *a, const void *b)
{
    const int32_t x = *(const int32_t *)a;
    const int32_t y = *(const int32_t *)b;
    return x < y ? -1 : x > y;
}

// For PruneShapes, in a tick with a change: how many records there are to look at (b3t_found says
// which, in the order they're in), or -1 for every record, as before.
int32_t b3t_prune_some(void)
{
    const physics *p = shape_physics;
    if (!p || !tick_holds() || !parts_hold() || tick.unnoted) return -1;
    // Looking an entity's records up costs about what looking at a record does
    if (too_many(p, tick.noted_count)) return -1;
    tick.found_count = 0;
    for (int32_t i = 0; i < tick.change_count; i++) {
        // The entity the slot had is the one with something to look at. The one it has now, where that's
        // another, has nothing yet in a match whose copy was compared every tick (it came since the last
        // one, and shapes are made after this): it's looked up all the same, and no test reaches that
        find_records(p, tick.changes[i].was);
        if (!purr_entity_equal(tick.changes[i].was, tick.changes[i].now)) find_records(p, tick.changes[i].now);
    }
    for (int32_t i = 0; i < tick.noted_count; i++) find_records(p, tick.noted[i]);
    if (tick.found_count > 1) {
        qsort(tick.found, (size_t)tick.found_count, sizeof *tick.found, found_order);
        int32_t kept_count = 1;
        for (int32_t i = 1; i < tick.found_count; i++) {
            if (tick.found[i] != tick.found[kept_count - 1]) tick.found[kept_count++] = tick.found[i];
        }
        tick.found_count = kept_count;
    }
    ticks_followed++;
    return tick.found_count;
}

// For FilterColliders, in a tick with a change: the records a filter was applied to, which are the ones it has
// anything to ask of. Every record's flags are read here, 48 bytes apart, where the system read each record
// through the match; -1 for every record, as before.
//
// Not the changed slots' records alone: a record keeps its flag while its shape is one C refused (its fields
// were written to what no shape can be), and the system clears it in the first tick with a change after the
// shape is made, whichever entity changed.
//
// The records are gone through a run at a time (the list's chunks, 341 records each), and a run none of whose
// records had the flag is kept by which writing its page is (kept.inc, By place): its flags aren't read again
// while nothing has written a record of it, which is the scenery's in every tick something else comes or goes.
int32_t b3t_filtered_some(void)
{
    const physics *p = shape_physics;
    if (!p || !keeping) return -1;
    tick.found_count = 0;
    const int32_t count = purr_list_count(p->colliders);
    purr_list_cache cache = {0};
    for (int32_t i = 0; i < count;) {
        const shape_record *r = purr_list_cached_at(&cache, p->colliders, i, sizeof *r);
        if (!r) {
            i++;
            continue;
        }
        int32_t n = (int32_t)(cache.first + cache.count) - i;
        if (n > count - i) n = count - i;
        uint64_t of = PURR_HASH_START;
        const uint32_t place = (uint32_t)i / (uint32_t)(PURR_LIST_CHUNK / sizeof *r);
        const uint64_t key = purr_rows_list_run_same(&cache, &of) ? place_key(of, place, (uint32_t)i - cache.first, (uint32_t)n) : 0;
        if (!place_seen(PLACE_RECORDS, place, key)) {
            bool none = true;
            for (int32_t k = 0; k < n; k++) {
                if (!(r[k].kind & 64)) continue;
                found_add(i + k);
                none = false;
            }
            if (none) place_add(PLACE_RECORDS, place, key);
        }
        i += n;
    }
    return tick.found_count;
}

// For tests: how many pages of the entity table's slots CheckTopology left uncompared, and how many runs of the
// shapes' records FilterColliders left unread, and how many chunks of wheels were known to have nothing set of them
// (wheels.inc), since C's worlds were last forgotten.
int32_t b3t_places_left(const int32_t of)
{
    return of >= 0 && of < PLACES ? places_left[of] : 0;
}

int32_t b3t_found(const int32_t index)
{
    return index >= 0 && index < tick.found_count ? tick.found[index] : -1;
}

// For tests: how many ticks with a change looked at the changed entities' records alone, since C's worlds were
// last forgotten.
int32_t b3t_followed(void)
{
    return ticks_followed;
}

// ...and how many runs with a body that wasn't made yet had none of their entities looked up (follow_bodies).
int32_t b3t_passed(void)
{
    return runs_passed;
}
