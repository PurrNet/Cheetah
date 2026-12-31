// Included by bridge.c after changed.inc and before others.inc. A Part, a shape of an entity of its own on another entity's
// body, left alone where nothing it rests on changed. packages/box3d/parts.inc is the same for Box3D, a package being a
// folder of its own.
//
// Until 2026-12-30 every part was looked at every tick by systems written in Purr, which asked the world whose body its
// is, a lookup in the entity table and in another archetype's rows for each, and compared its shape with its record: 400 ns
// a part, in every tick of a level nothing moves in. And a world with one part in it looked at every body's owner and at
// every entity's shapes in each tick that anything came or went in (changed.inc said nothing of a part's).
//
// What's kept of a chunk of parts is kept by the version of its rows, as a chunk of bodies is (kept.inc), and by what
// isn't in them: the bodies its parts are on, each in a row of another table.
//
// - **Where the bodies are.** CheckBodies is asked for every chunk of Body rows in every tick, so it says where each
//   archetype's bodies are (`body_tables`): a part's body's id is read from there.
// - **Which bodies a chunk of parts is on.** Each chunk of bodies is in one of 64 groups, and a number for each group is
//   made of its chunks' versions, of their entities and of their ids (`groups`). A chunk of parts keeps which groups its
//   bodies are in, 64 bits, and is found again by its own version with the numbers of those groups. So it's looked at
//   again where a body in one of them came, went or got another id, and a crate that's spawned, whose chunk is most
//   often of none of them, sends it nowhere. A body that went from the end of its chunk wrote no row: how many rows the
//   chunk has is in its number too.
// - **A group with a chunk that was written in this tick** has no number: a chunk of parts on it is looked at, and isn't
//   kept.
// - In a sharded world, and with nothing kept, every part is looked at.
//
// Three looks ask: CheckParts, for Begin, which of them have a shape on another body than theirs (changed.inc, The bodies);
// the looks at the parts' shapes, a kind at a time, which of them have a shape to make, make again or drop (others.inc);
// and RecordParts, which of them have no body.

typedef struct part { purr_entity of; int64_t box, circle; } part;
_Static_assert(sizeof(part) == 32, "Part ABI changed");

// The Body rows of an archetype, for the running tick, in the archetypes' order
typedef struct body_table {
    const purr_table *table;
    const purr_columns *columns;
    uint32_t archetype, id; // The column of the first half of Body.id
} body_table;
static body_table *body_tables;
static int32_t body_table_count, body_table_room;

static struct {
    uint64_t at[64]; // Each group's number
    uint64_t written; // The groups with a chunk that was written in this tick
} groups;

// The parts found on no body in this tick
static purr_entity *dropped;
static int32_t dropped_count, dropped_room;

static uint32_t group_of(const uint32_t archetype, const uint32_t chunk)
{
    return (archetype * 0x9E3779B1u + chunk * 0x85EBCA77u) >> 26;
}

// From CheckBodies, for each chunk of them
static void body_table_seen(const purr_rows *rows)
{
    if (body_table_count && body_tables[body_table_count - 1].archetype == rows->archetype) return;
    body_tables = grown(body_tables, body_table_count, &body_table_room, sizeof *body_tables);
    body_tables[body_table_count++] = (body_table){rows->table, rows->columns, rows->archetype,
                                                   rows->components[0].column + (uint32_t)(offsetof(body, id) / 4u)};
}

// The id an entity's Body has, and the group it's in. False for an entity with no Body
static bool body_id_at(const purr_entities *entities, const purr_entity entity, int64_t *id, uint64_t *group)
{
    const purr_location at = purr_entity_location(entities, entity);
    int32_t low = 0, high = body_table_count;
    while (low < high) {
        const int32_t middle = low + (high - low) / 2;
        if (body_tables[middle].archetype < at.archetype) low = middle + 1;
        else high = middle;
    }
    if (low == body_table_count || body_tables[low].archetype != at.archetype) return false;
    const body_table *t = &body_tables[low];
    const uint32_t chunk = at.row >> t->columns->shift, row = at.row & ((1u << t->columns->shift) - 1u);
    const uint32_t *lo = purr_table_column(t->table, t->columns, chunk, t->id);
    const uint32_t *hi = purr_table_column(t->table, t->columns, chunk, t->id + 1u);
    *id = (int64_t)((uint64_t)lo[row] | (uint64_t)hi[row] << 32);
    *group |= UINT64_C(1) << group_of(at.archetype, chunk);
    return true;
}

// The groups' numbers, made for the first system of the tick that asks by them. Enter writes ids between one of those
// systems and the next, and so may a game's: for each of the others, once, the groups with a chunk that was written since
// have no number from then on.
enum { PARTS_NONE, PARTS_CHECKED, PARTS_RECORDED, PARTS_LOOKED }; // The looks at shapes are the numbers from the last on
static int groups_for;
static void groups_now(const int asking)
{
    if (groups_for == asking) return;
    const bool first = groups_for == PARTS_NONE;
    groups_for = asking;
    if (first) {
        memset(&groups, 0, sizeof groups);
        if (!keeping || !tick.following || tick.suspect) groups.written = UINT64_MAX;
    }
    if (groups.written == UINT64_MAX) return;
    for (int32_t i = 0; i < tick.mark_count; i++) {
        const body_marks *m = &tick.marks[i];
        const uint32_t group = group_of(m->archetype, m->entities.chunk);
        if (!m->said || !purr_rows_mark_holds(&m->entities) || !purr_rows_mark_holds(&m->ids)) {
            groups.written |= UINT64_C(1) << group;
            continue;
        }
        if (!first) continue;
        const uint64_t one[3] = {m->entities.version, m->ids.version, (uint64_t)m->entities.chunk << 32 | m->rows};
        groups.at[group] += purr_hash_end(purr_hash_more(PURR_HASH_START, one, sizeof one)); // In whatever order they're in
    }
}

// The handles the tick's looks gave parts for their boxes and their circles (RecordFixtures), which RecordParts writes
typedef struct part_handle {
    purr_entity entity;
    int64_t shape;
    int32_t kind;
    purr_location at; // Where its row is, once they're sorted by it
    int32_t order;    // ...and the last of one row's is the one it has
} part_handle;
static part_handle *part_handles;
static int32_t part_handle_count, part_handle_room;
static bool part_handles_sorted;

void b2t_part_handle(const purr_entity entity, const int32_t kind, const int64_t shape)
{
    part_handles = grown(part_handles, part_handle_count, &part_handle_room, sizeof *part_handles);
    part_handles[part_handle_count] = (part_handle){.entity = entity, .shape = shape, .kind = kind, .order = part_handle_count};
    part_handle_count++;
}

static int part_handle_by_row(const void *a, const void *b)
{
    const part_handle *x = a, *y = b;
    if (x->at.archetype != y->at.archetype) return x->at.archetype < y->at.archetype ? -1 : 1;
    if (x->at.row != y->at.row) return x->at.row < y->at.row ? -1 : 1;
    return x->order < y->order ? -1 : x->order > y->order;
}

// Before a tick's first system
static void parts_start(void)
{
    body_table_count = 0;
    groups_for = PARTS_NONE;
    dropped_count = part_handle_count = 0;
    part_handles_sorted = false;
}

// The number a chunk of parts is kept by, from which entities they are and whose body each is on: 0 where nothing can be
// said of its rows, or nothing is kept
static uint64_t part_key(const purr_rows *rows, const char tag)
{
    uint64_t content = PURR_HASH_START;
    uint64_t version = PURR_HASH_START;
    if (!keeping || !purr_rows_count(rows) || purr_shard_world_now()
        || !purr_rows_same(rows, PURR_ROWS_ENTITIES, 0, 0, &content, &version)
        || !purr_rows_same(rows, 0, offsetof(part, of), sizeof(purr_entity), &content, &version)) return 0;
    return run_key(rows, tag, version);
}

// ...and with the bodies its parts are on, in the groups `on`
static uint64_t part_key_on(const uint64_t key, const uint64_t on)
{
    uint64_t of = key;
    for (uint64_t left = on; left; left &= left - 1u) of = purr_hash_more(of, &groups.at[__builtin_ctzll(left)], sizeof(uint64_t));
    of = purr_hash_end(of);
    return of ? of : 1;
}

static bool parts_rest(const uint64_t key)
{
    uint32_t low, high;
    if (!key || !span_of(key, &low, &high)) return false;
    const uint64_t on = (uint64_t)low | (uint64_t)high << 32;
    return !(on & groups.written) && kept_has(part_key_on(key, on));
}

static void parts_keep(const uint64_t key, const uint64_t on)
{
    if (!key || (on & groups.written)) return;
    span_put(key, (uint32_t)on, (uint32_t)(on >> 32));
    kept_add(part_key_on(key, on));
}

static purr_entity part_of(const int32_t *const *of, const uint32_t row)
{
    const int32_t half[4] = {of[0][row], of[1][row], of[2][row], of[3][row]};
    purr_entity entity;
    memcpy(&entity, half, sizeof entity);
    return entity;
}

static void part_lanes(const purr_rows *rows, const int32_t **of)
{
    for (uint32_t k = 0; k < 4; k++) of[k] = purr_rows_ints(rows, 0, offsetof(part, of) + k * 4u);
}

// For Begin, in a tick with a change: the parts with a shape on another body than theirs, and the ones whose entry has no
// shape left, are noted, as the bodies with one are (changed.inc, follow_bodies). Nothing else of the tick asks.
//
// A game may order a system of its own between this and Begin that sets a part on another body: each chunk is marked, and
// Begin looks at every entry where one no longer holds, or couldn't be marked.
void b2t_check_parts(purr_rows *rows, physics *p)
{
    if (!p->topology_changed || !tick.following || !tick.parts_said || notes_unread(p) || !rows_live(rows)) return;
    tick.part_marks = grown(tick.part_marks, tick.part_mark_count, &tick.part_mark_room, sizeof *tick.part_marks);
    part_marks *mark = &tick.part_marks[tick.part_mark_count++];
    tick.parts_said = purr_rows_mark_of(rows, PURR_ROWS_ENTITIES, 0, 0, &mark->entities)
                      && purr_rows_mark_of(rows, 0, offsetof(part, of), sizeof(purr_entity), &mark->of);
    if (!tick.parts_said) return; // Begin goes through every entry
    groups_now(PARTS_CHECKED);
    const uint64_t key = part_key(rows, 'c');
    if (parts_rest(key)) return;
    if (!purr_map_entries(p->fixtures)) return; // No shape is recorded yet: there's nothing to look any up in
    const purr_entity *entities = purr_rows_entities(rows);
    const int32_t *of[4];
    part_lanes(rows, of);
    uint64_t on = 0;
    bool right = true;
    map_walk fixtures = {.at = -1};
    for (uint32_t i = 0; i < purr_rows_count(rows); i++) {
        if (!purr_rows_has(rows, i)) continue;
        int64_t id = 0;
        if (!body_id_at(rows->entities, part_of(of, i), &id, &on)) right = false; // It goes with its body (DropParts)
        const fixture_entry *entry = fixtures_next(p, &fixtures, entities[i]);
        if (!entry || fixtures_on(entry, id)) continue;
        right = false;
        tick.noted = grown(tick.noted, tick.noted_count, &tick.noted_room, sizeof *tick.noted);
        tick.noted[tick.noted_count++] = entities[i];
    }
    if (right) parts_keep(key, on);
}

// The parts' own fields: the handles RecordFixtures gave, written into their rows. And the parts whose entity has no Body,
// or one Box2D made nothing of, are named to DropParts, which destroys them: a system written in C can't. It does all it
// does as it's asked, in no order: no row is another's here.
void b2t_record_parts(purr_rows *rows, physics *p)
{
    (void)p;
    const uint32_t count = purr_rows_count(rows);
    if (part_handle_count && !part_handles_sorted) {
        for (int32_t k = 0; k < part_handle_count; k++) part_handles[k].at = purr_entity_location(rows->entities, part_handles[k].entity);
        qsort(part_handles, (size_t)part_handle_count, sizeof *part_handles, part_handle_by_row);
        part_handles_sorted = true;
    }
    const uint32_t first = rows->chunk << rows->columns->shift; // The chunk's first row in its table
    int32_t low = 0, high = part_handle_count;
    while (low < high) {
        const int32_t middle = low + (high - low) / 2;
        const purr_location at = part_handles[middle].at;
        if (at.archetype < rows->archetype || (at.archetype == rows->archetype && at.row < first)) low = middle + 1;
        else high = middle;
    }
    for (int32_t k = low; k < part_handle_count; k++) {
        const part_handle *h = &part_handles[k];
        if (h->at.archetype != rows->archetype || h->at.row - first >= count) break;
        const size_t at = h->kind == 0 ? offsetof(part, box) : offsetof(part, circle);
        purr_rows_ints_mut(rows, 0, at)[h->at.row - first] = (int32_t)(uint32_t)(uint64_t)h->shape;
        purr_rows_ints_mut(rows, 0, at + 4u)[h->at.row - first] = (int32_t)(uint32_t)((uint64_t)h->shape >> 32);
    }
    groups_now(PARTS_RECORDED);
    const uint64_t key = part_key(rows, 'D');
    if (parts_rest(key)) return;
    const purr_entity *entities = purr_rows_entities(rows);
    const int32_t *of[4];
    part_lanes(rows, of);
    uint64_t on = 0;
    bool right = true;
    for (uint32_t i = 0; i < count; i++) {
        int64_t id = 0;
        if (!purr_rows_has(rows, i) || (body_id_at(rows->entities, part_of(of, i), &id, &on) && id)) continue;
        right = false;
        dropped = grown(dropped, dropped_count, &dropped_room, sizeof *dropped);
        dropped[dropped_count++] = entities[i];
    }
    if (right) parts_keep(key, on);
}

// The parts found on no body, for DropParts, in the entities' order
static int lost_order(const void *a, const void *b)
{
    return purr_entity_compare(*(const purr_entity *)a, *(const purr_entity *)b);
}
int32_t b2t_lost_parts(void)
{
    if (dropped_count > 1) qsort(dropped, (size_t)dropped_count, sizeof *dropped, lost_order);
    return dropped_count;
}
purr_entity b2t_lost_part(const int32_t index)
{
    return index >= 0 && index < dropped_count ? dropped[index] : (purr_entity){0};
}
