// Projection hashes that cost what changed (included by codegen.c before client_state_codegen.inc).
//
// purr_game_client_hashes works out, for every entity, what it hashes to with
// all it has (a sum: a term for what says which entity it is, and one for each
// component), and who may have it and each component that can be denied. A
// world of thousands of chunks has thousands of rows that were the same last
// tick, so what each row came to is kept (purr_client_kept, with the world's
// memo), at these grains:
//
// - A table chunk's rows are kept 64 at a time, a piece (purr_client_piece).
//   A table chunk none of whose columns' pages was written since (by their
//   hashes, which a page keeps until it changes: purr/page.h) has its pieces
//   kept by their heap pages alone; where some were, the runs of those columns
//   in each piece are hashed again, and a piece whose runs, rows' heap pages
//   (a grid's chunks, a list's blocks) and entity-table slot pages (their
//   snaps) all hash as they did is not read at all. What a row read is kept by
//   its blocks (purr_client_item): a heap page that hashes otherwise has the
//   blocks of it the piece's rows read hashed again, and where they're as they
//   were (another entity's block in the page changed) the piece is passed over
//   still, the page's hash now kept; a slot's page that does has its rows'
//   snaps looked at again.
// - A piece keeps a copy of its columns' runs beside their hashes: a run that
//   hashes otherwise is compared with it value by value, which says which rows
//   changed, and in which component (or the entity's or the scene's column).
//   Only those rows are looked at, and the piece's own arrays (its rows'
//   blocks, its pages) stand while none of them reads the heap again or is
//   another entity: the first that does has them made again from there.
// - Of a row looked at, a component no lane of which (nor its presence)
//   changed in the row is not hashed again, and one that holds anything in the
//   heap (a grid) is hashed again only when its lanes changed or a block its
//   row's values were read from changed. So a chunk whose small `Seen` changed
//   doesn't hash its 4,096 blocks again. A Visibility's policies are blocks in
//   the heap too, in every archetype that has one, though nothing a recipient
//   is sent: a policy set where it is changes a page of theirs, not the
//   Visibility's lanes. A row keeps every page it read, its first too where
//   that's the last of the row before (rows made together share pages).
// - Who may have a row goes by its groups' audiences, which are no part of the
//   row: the directory of groups is compared with the copy kept of it. A piece
//   whose rows' groups (their least and most, and a bit for each of 256) take
//   in none of those that changed, with no row restricted to a group or worked
//   out again, isn't looked at; in the others a row's audience is worked out
//   again only when its own group's, its scene's or a group one of its
//   components is restricted to changed, or when what it goes by in the row
//   did (its scene, its Visibility, which components it has). Every
//   row's is when a scene's root came, went, or has another Visibility. The
//   copy of the directory is entry by entry, a chunk of its list compared only
//   where its page changed.
// - What a piece's rows add to each player's sum is kept with it while none of
//   them was read again or had its audience worked out again.
//
// - A server's check with rows enough reads them in parts of a few pieces on the tick's pool, then works out who may
//   have what and each piece's routing in the same parts (purr_client_part, gen_client_rows_parts): each part writes
//   only its own pieces and rows, its lists of the journal's rows and a stage of the memo's entries, and they go
//   into the journal and the memo in the parts' order, as one thread reading them in turn leaves them.
//
// What's kept is only ever a shortcut to what the rows come to:
// PURR_CLIENT_SPANS_CHECK works every hash out both ways and stops the program
// where they differ, and PURR_CLIENT_MEMO_OFF keeps nothing.

static int client_deniable(const gen *g, int a, int *out); // client_state_codegen.inc
static void gen_input_walk(gen *g, int a, const char *prefix, bool kept);
static bool client_codec_heapy(const program *prog, type t);
static bool client_codec_raw_comp(const program *prog, const decl *d);
static int client_part_of(const gen *g, int a, int component);

// Whether a change written down for the repairs says which players it could be another for: where an Audience is
// small enough to keep one with each (128 players). Past that every change is every recipient's to look at.
static bool client_changes_masked(const program *prog)
{
    return prog->audience && prog->audience->fields.count <= 4;
}

static bool arch_scene_root(const gen *g, const int a)
{
    for (int c = 0; c < g->prog->components.count; c++) {
        if (g->prog->components.items[c]->is_scene && arch_stores(g, a, c)) return true;
    }
    return false;
}

// The components archetype `a` stores, in order: their count, and each one's index into the program's (`out`)
static int arch_parts(const gen *g, const int a, int *out)
{
    int n = 0;
    for (int c = 0; c < g->prog->components.count; c++) {
        if (arch_stores(g, a, c)) out[n++] = c;
    }
    return n;
}

// For each archetype, which of its components each of its columns is a lane (or the presence byte) of, by its place
// among the archetype's components; -1 for the entity's and the scene's columns: purr_client_part_of<a>
static void gen_client_part_tables(gen *g)
{
    sb *o = &g->c;
    const program *prog = g->prog;
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        const int columns = arch_column_count(g, a);
        int *part = malloc(((size_t)columns + 1u) * sizeof *part);
        if (!part) abort();
        for (int k = 0; k < columns; k++) part[k] = -1;
        int t = 0;
        for (int c = 0; c < prog->components.count; c++) {
            if (!arch_stores(g, a, c)) continue;
            const int from = arch_column(g, a, c), lanes = comp_lanes(prog->components.items[c]);
            for (int k = from; k < from + lanes && k < columns; k++) part[k] = t;
            if (comp_sparse(g, c)) part[arch_presence(g, a, c)] = t;
            t++;
        }
        sb_printf(o, "static const int32_t purr_client_part_of%d[%d] = {", a, columns > 0 ? columns : 1);
        for (int k = 0; k < columns; k++) sb_printf(o, "%s%d", k ? ", " : "", part[k]);
        if (!columns) sb_put(o, "-1");
        sb_put(o, "};\n");
        free(part);
    }
    sb_put(o, "\n");
}

// The types and helpers, once, after Audience is declared
static void gen_client_span_helpers(gen *g)
{
    sb *o = &g->c;
    const program *prog = g->prog;
    const int archetypes = prog->archetypes.count;
    const int groups = prog->visibility_state->fields.items[1].type.decl->index;
    sb_put(o, "// Flags of a kept row\n"
              "#define PURR_CLIENT_HASHED 1u    // Its terms are what its components came to\n"
              "#define PURR_CLIENT_SEEN 2u      // Its audience is what its groups came to\n"
              "#define PURR_CLIENT_BY_GROUP 4u  // ...and a component of it is restricted to a group\n\n"
              "// A table chunk's rows are kept this many at a time\n"
              "#define PURR_CLIENT_PIECE_SHIFT 6u\n#define PURR_CLIENT_PIECE (1u << PURR_CLIENT_PIECE_SHIFT)\n\n"
              "typedef struct purr_client_piece {\n"
              "    // Each column's run of its rows as they were last read: a copy, column after column, each its size times\n"
              "    // PURR_CLIENT_PIECE (purr_client_runs_bytes). What says which rows of a piece changed, and in which component\n"
              "    uint8_t *lanes;\n"
              "    // The heap pages its rows' values were read from, by place (its heap and its first place there:\n"
              "    // purr_client_place), then its slots' pages\n"
              "    uint64_t *pages;\n"
              "    uint64_t *page_hashes;\n"
              "    // ...and of each, the lines (purr/page.h, Lines written) its rows read: their blocks', their slots'; 0 where\n"
              "    // nothing says\n"
              "    uint64_t *page_lines;\n"
              "    uint32_t heap_pages, slot_pages, page_room, rows;\n"
              "    // Each row's own blocks and heap pages (purr_client_rows.page_from), with their hashes: where a page of the\n"
              "    // piece's changed, those of its blocks the rows read are hashed again before the piece is read\n"
              "    purr_client_item *row_pages;\n"
              "    uint32_t row_page_count, row_page_room;\n"
              "    // The groups its rows' audiences went by (their own and their scenes', those above 0): the least, the\n"
              "    // most, and a bit for each of 256 (purr_client_mix of its id); and whether a row of it is restricted to a\n"
              "    // group by one of its components' policies\n"
              "    int64_t low, high;\n    uint64_t bloom[4];\n    bool by_group;\n"
              "    bool kept;             // What the arrays hold for its rows is what they come to\n"
              "    bool fresh;            // ...a row of it has its audience to work out again in this call\n"
              "    // What its rows add to each player's sum (purr_client_hashes_work's routing): the players, and for each the\n"
              "    // sum of its rows' hashes as that player may have them and how many; kept while no row of it is read\n"
              "    // again or has its audience worked out again (`routed`)\n"
              "    uint32_t *route_players;\n    uint64_t *route_sums;\n    uint64_t route_all_sum, route_all_seen;\n    uint32_t route_count, route_room;\n    bool routed;\n"
              "    // The walk (purr_client_walk) as of which `page_hashes` were every one its page's: a page the walks found\n"
              "    // changed in none since is as it was, and isn't looked at. 0: none\n"
              "    uint64_t valid;\n"
              "} purr_client_piece;\n\n"
              "typedef struct purr_client_span {\n"
              "    uint64_t *lanes;       // Each column's page's hash, as the chunk's pieces were last read\n"
              "    uint32_t rows;         // ...with this many rows\n"
              "    bool kept;\n"
              "    purr_client_piece *pieces;\n    uint32_t piece_room;\n"
              "} purr_client_span;\n\n"
              "typedef struct purr_client_rows {\n"
              "    Audience *audience;    // Each row's: who may have it\n"
              "    uint64_t *has;         // ...which of the components that can be denied it has, and its hash's sum with all of it\n"
              "    Audience *denied;      // ...who may have each of those\n"
              "    uint64_t *terms;       // ...each component's term of the sum, `parts` a row\n"
              "    int64_t *groups;       // ...its own group and its scene's, as its audience was worked out\n"
              "    uint64_t *policies;    // ...its Visibility's policies, hashed (purr_client_policies_digest), 0 for none\n"
              "    uint32_t *page_from;   // ...its heap pages in its piece's row_pages; a count of UINT32_MAX: never kept\n"
              "    uint32_t *page_count;\n"
              "    uint32_t *fresh;       // ...the call its audience was last to be worked out again in (what it goes by changed)\n"
              "    uint32_t *snaps;       // ...its entity's snaps, as what says which entity it is was last hashed, and its slot\n"
              "    uint32_t *slot;\n"
              "    uint8_t *flags;\n"
              "    uint32_t room, parts, denials, was;  // (was: the table's rows the call before)\n    purr_client_span *spans;\n    uint32_t span_room;\n"
              "} purr_client_rows;\n\n");
    // What each check found changed, written down for the repairs (client_changes_codegen.inc)
    const bool masked = client_changes_masked(prog);
    if (masked) {
        static const char *const ops[2][2] = {{"or", "|="}, {"xor", "^="}};
        for (int op = 0; op < 2; op++) {
            sb_printf(o, "PURR_HELPER Audience purr_client_audience_%s(Audience a, const Audience b)\n{\n", ops[op][0]);
            for (int i = 0; i < prog->audience->fields.count; i++) {
                const char *name = str_to_cstr(prog->audience->fields.items[i].name);
                sb_printf(o, "    a.%s %s b.%s;\n", name, ops[op][1], name);
            }
            sb_put(o, "    return a;\n}\n\n");
        }
        sb_put(o, "PURR_HELPER bool purr_client_audience_any(const Audience a)\n{\n    return (");
        for (int i = 0; i < prog->audience->fields.count; i++)
            sb_printf(o, "%sa.%s", i ? " | " : "", str_to_cstr(prog->audience->fields.items[i].name));
        sb_put(o, ") != 0;\n}\n\n"
                  "// Who had a kept row: its audience, everyone where that wasn't worked out, nobody where nothing was kept of it\n"
                  "#define PURR_CLIENT_WAS(r, row) ((r)->flags[row] & PURR_CLIENT_SEEN ? (r)->audience[row] : (r)->flags[row] ? PURR_AUDIENCE_ALL : (Audience){0})\n\n");
    }
    sb_printf(o, "// The rows a check found changed since the check before, for a repair to look at them alone (purr_game_client_changes):\n"
                 "// a row is written down where anything a recipient's part of it goes by came out another (which entity it is, a\n"
                 "// term of its sum, which components it has, who may have it or a component of it), or it came or went%s.\n"
                 "// A check is a node: the world's hash as the check left it, and its rows. Two worlds that hash as two nodes do\n"
                 "// differ, for a recipient, only in the rows written down between them. A check writes two rows at most for each\n"
                 "// row of the world; a world most of whose rows change every tick (a battle) would write them all each check for\n"
                 "// repairs that then walk anyway, so after four checks in a row that each wrote more than half the world's rows\n"
                 "// (and PURR_CLIENT_CHANGES_LEAST), a check writes none and says only that everything may have changed, but\n"
                 "// each sixteenth, which writes, and ends the run if it wrote few. One or two such checks (a player joining,\n"
                 "// a whole view asked for) are kept as they are: most of their rows are one player's\n"
                 "#ifndef PURR_CLIENT_NODES\n#define PURR_CLIENT_NODES 256u\n#endif\n"
                 "#ifndef PURR_CLIENT_CHANGES_MOST\n#define PURR_CLIENT_CHANGES_MOST (1u << 19)\n#endif\n"
                 "#ifndef PURR_CLIENT_CHANGES_LEAST\n#define PURR_CLIENT_CHANGES_LEAST 64u\n#endif\n"
                 "typedef struct purr_client_change { uint32_t archetype, row;%s } purr_client_change;\n"
                 "// ...and one of the rows' part of a check, until who may have it is worked out: the components that can be denied\n"
                 "// whose terms moved (`parts`, a bit each), whether anything else of it did (`whole`), and who had it\n"
                 "typedef struct purr_client_pending { uint64_t parts; uint32_t archetype, row; bool whole;%s } purr_client_pending;\n"
                 "typedef struct purr_client_node { uint64_t world; uint32_t from, count; bool all; } purr_client_node;\n"
                 "typedef struct purr_client_journal {\n"
                 "    purr_client_change *items;\n    uint32_t count, room;\n"
                 "    purr_client_pending *pending;\n    uint32_t pending_count, pending_room;\n"
                 "    purr_client_node nodes[PURR_CLIENT_NODES];\n    uint32_t node_count;\n"
                 "    uint32_t from, heavy; // This check's: where its rows start, and how many are half the world's and some\n"
                 "    bool on, lost;        // ...whether it writes any (a server's, after its first), or none for the run it's in\n"
                 "    uint32_t heavy_run;   // The checks in a row that wrote more, or none for it\n"
                 "} purr_client_journal;\n\n",
              masked ? ", each with the players it could be another for" : "",
              masked ? " Audience who;" : "", masked ? " Audience was;" : "");
    sb_put(o, "PURR_HELPER void purr_client_journal_begin(purr_client_journal *j, const bool on, const uint64_t rows)\n{\n"
              "    j->on = on && j->node_count;\n    j->from = j->count;\n    j->pending_count = 0;\n"
              "    j->lost = j->on && j->heavy_run >= 4u && (j->heavy_run & 15u) != 0u;\n"
              "    j->heavy = (uint32_t)(rows / 2u < UINT32_MAX / 4u ? rows / 2u : UINT32_MAX / 4u) + PURR_CLIENT_CHANGES_LEAST;\n}\n\n");
    sb_printf(o, "PURR_HELPER void purr_client_journal_row(purr_client_journal *j, const uint32_t archetype, const uint32_t row, const uint64_t parts,\n"
                 "                                         const bool whole%s)\n{\n"
                 "    if (!j->on || j->lost) return;\n"
                 "    if (j->pending_count == j->pending_room) {\n"
                 "        j->pending_room = j->pending_room ? j->pending_room * 2u : 256u;\n"
                 "        j->pending = realloc(j->pending, (size_t)j->pending_room * sizeof *j->pending);\n"
                 "        if (!j->pending) purr_out_of_memory();\n    }\n"
                 "    j->pending[j->pending_count++] = (purr_client_pending){.parts = parts, .archetype = archetype, .row = row, .whole = whole%s};\n}\n\n",
              masked ? ", const Audience was" : "", masked ? ", .was = was" : "");
    sb_printf(o, "PURR_HELPER void purr_client_journal_add(purr_client_journal *j, const uint32_t archetype, const uint32_t row%s)\n{\n"
                 "    if (!j->on || j->lost) return;\n"
                 "    if (j->count == j->room) {\n"
                 "        j->room = j->room ? j->room * 2u : 256u;\n"
                 "        j->items = realloc(j->items, (size_t)j->room * sizeof *j->items);\n"
                 "        if (!j->items) purr_out_of_memory();\n    }\n"
                 "    j->items[j->count++] = (purr_client_change){.archetype = archetype, .row = row%s};\n}\n\n",
              masked ? ", const Audience who" : "", masked ? ", .who = who" : "");
    sb_put(o, "// The check is a node, the world hashing to `world` as it left it; the oldest go once there are too many nodes or\n"
              "// rows\n"
              "PURR_HELPER void purr_client_journal_end(purr_client_journal *j, const uint64_t world)\n{\n"
              "    const bool all = j->lost;\n"
              "    // (The same world checked again, as a hash asked for one player at a time is: the node it is already, and no\n"
              "    // check of a run's)\n"
              "    if (j->node_count && j->count == j->from && j->nodes[j->node_count - 1u].world == world) return;\n"
              "    if (j->on) j->heavy_run = !all && j->count - j->from <= j->heavy ? 0u : j->heavy_run == UINT32_MAX ? 16u : j->heavy_run + 1u;\n"
              "    uint32_t drop = j->node_count == PURR_CLIENT_NODES ? PURR_CLIENT_NODES / 2u : 0u;\n"
              "    if (j->count > PURR_CLIENT_CHANGES_MOST) {\n"
              "        while (drop < j->node_count && j->count - (drop ? j->nodes[drop].from : 0u) > PURR_CLIENT_CHANGES_MOST / 2u) drop++;\n    }\n"
              "    if (drop) {\n"
              "        // (What the node before the first kept wrote is gone with it: a node's rows are how it differs from the one before)\n"
              "        const uint32_t base = drop < j->node_count ? j->nodes[drop].from : j->from;\n"
              "        if (j->count > base) memmove(j->items, j->items + base, (size_t)(j->count - base) * sizeof *j->items); // (No rows written yet: no items)\n"
              "        j->count -= base;\n        j->from -= base;\n"
              "        for (uint32_t i = drop; i < j->node_count; i++) {\n"
              "            j->nodes[i - drop] = j->nodes[i];\n            j->nodes[i - drop].from -= base;\n        }\n"
              "        j->node_count -= drop;\n    }\n"
              "#ifdef PURR_CLIENT_COUNTS\n    __atomic_add_fetch(&purr_client_counts[27], j->count - j->from, __ATOMIC_RELAXED);\n#endif\n"
              "    j->nodes[j->node_count++] = (purr_client_node){.world = world, .from = j->from, .count = j->count - j->from, .all = all};\n}\n\n");
    sb_put(o, "// What's gathered for a piece: the heap pages its rows reached (their places, as keys), its slots' pages, or its\n"
              "// rows' own blocks and pages (purr_client_item)\n"
              "typedef struct purr_client_gathered { purr_client_item *items; uint32_t count, room; } purr_client_gathered;\n\n"
              "// One heap's pages, or the slots' pages, by place: each one's hash as the last walk found it (0: none there), and\n"
              "// the walk that last found it changed (purr_client_walk)\n"
              "typedef struct purr_client_walked { uint64_t *hash, *at; uint32_t room; } purr_client_walked;\n\n");
    sb_printf(o, "struct purr_client_kept {\n    purr_client_rows rows[%d];\n    purr_client_journal journal;\n"
                 "    uint64_t directory;     // The groups' audiences, as a hash of the pages they're kept in\n"
                 "    Audience came;          // The players a group's audience gained since they were last asked for (purr_game_client_came)\n"
                 "    void *group_entries;    // ...and a copy of the directory's entries, as they are in its list, live and dead\n"
                 "    uint32_t group_count, group_room;\n"
                 "    uint64_t group_list;    // ...the list as it was (its handle), 0 where its chunks' hashes aren't kept\n"
                 "    uint64_t *chunk_hashes; // ...and the hash of each of its chunks' pages\n    uint32_t chunk_count, chunk_room;\n"
                 "    int64_t *changed;       // The groups whose audience changed since the call before, by id\n"
                 "    uint32_t changed_count, changed_room;\n"
                 "    uint64_t *route_sums;   // Scratch for a piece's routing: a sum and a count for each player, zero between pieces\n"
                 "    uint32_t *route_touched;\n"
                 "    // Reusable scratch across single-threaded checks (freed with the kept state)\n"
                 "    purr_client_gathered scratch_reached, scratch_slots, scratch_store;\n"
                 "    uint8_t *scratch_out_data;\n    uint32_t scratch_out_cap;\n"
                 "    purr_client_item *scratch_reach;\n    uint32_t scratch_reach_room;\n"
                 "    // The world's heap pages (by its heaps' numbers: a slot's runs in a row) and its slots' pages as the walks\n"
                 "    // found them (purr_client_walk), and the walks\n"
                 "    purr_client_walked *walked;\n    uint32_t walked_count;\n    purr_client_walked slots_walked;\n    uint64_t walks;\n"
                 "    uint32_t call;\n    uint32_t tick;          // The world's tick they were kept at\n    bool any;\n};\n\n",
              archetypes > 0 ? archetypes : 1);
    sb_printf(o, "PURR_HELPER void purr_client_kept_free(struct purr_client_kept *k)\n{\n"
                 "    for (uint32_t a = 0; a < %du; a++) {\n        purr_client_rows *r = &k->rows[a];\n"
                 "        for (uint32_t i = 0; i < r->span_room; i++) {\n"
                 "            purr_client_span *s = &r->spans[i];\n"
                 "            for (uint32_t p = 0; p < s->piece_room; p++) {\n"
                 "                free(s->pieces[p].lanes);\n                free(s->pieces[p].pages);\n                free(s->pieces[p].page_hashes);\n                free(s->pieces[p].page_lines);\n"
                 "                free(s->pieces[p].row_pages);\n                free(s->pieces[p].route_players);\n                free(s->pieces[p].route_sums);\n            }\n"
                 "            free(s->pieces);\n            free(s->lanes);\n        }\n"
                 "        free(r->spans);\n        free(r->audience);\n        free(r->has);\n        free(r->denied);\n        free(r->terms);\n"
                 "        free(r->groups);\n        free(r->policies);\n        free(r->page_from);\n        free(r->page_count);\n"
                 "        free(r->fresh);\n        free(r->snaps);\n        free(r->slot);\n        free(r->flags);\n    }\n"
                 "    free(k->journal.items);\n    free(k->journal.pending);\n"
                 "    free(k->group_entries);\n    free(k->chunk_hashes);\n    free(k->changed);\n    free(k->route_sums);\n    free(k->route_touched);\n"
                 "    free(k->scratch_reached.items);\n    free(k->scratch_slots.items);\n    free(k->scratch_store.items);\n"
                 "    free(k->scratch_out_data);\n    free(k->scratch_reach);\n"
                 "    for (uint32_t n = 0; n < k->walked_count; n++) {\n        free(k->walked[n].hash);\n        free(k->walked[n].at);\n    }\n"
                 "    free(k->walked);\n    free(k->slots_walked.hash);\n    free(k->slots_walked.at);\n"
                 "    memset(k, 0, sizeof *k);\n}\n\n", archetypes > 0 ? archetypes : 1);
    sb_put(o, "PURR_HELPER void *purr_client_grow(void *p, const size_t had, const size_t room, const size_t each)\n{\n"
              "    uint8_t *grown = realloc(p, room * each);\n    if (!grown) purr_out_of_memory();\n"
              "    memset(grown + had * each, 0, (room - had) * each);\n    return grown;\n}\n\n"
              "// Room for a table's rows and chunks, what's kept staying where it is, a new row kept as nothing\n"
              "PURR_HELPER void purr_client_rows_room(purr_client_rows *r, const uint32_t rows, const uint32_t chunks, const uint32_t parts,\n"
              "                                       const uint32_t denials)\n{\n"
              "    r->parts = parts;\n    r->denials = denials;\n"
              "    if (rows > r->room) {\n"
              "        uint32_t room = r->room ? r->room : 256u;\n        while (room < rows) room *= 2u;\n"
              "        const size_t had = r->room;\n"
              "        r->audience = purr_client_grow(r->audience, had, room, sizeof *r->audience);\n"
              "        r->has = purr_client_grow(r->has, had * 2u, (size_t)room * 2u, sizeof *r->has);\n"
              "        if (denials) r->denied = purr_client_grow(r->denied, had * denials, (size_t)room * denials, sizeof *r->denied);\n"
              "        r->terms = purr_client_grow(r->terms, had * parts, (size_t)room * parts, sizeof *r->terms);\n"
              "        r->groups = purr_client_grow(r->groups, had * 2u, (size_t)room * 2u, sizeof *r->groups);\n"
              "        r->policies = purr_client_grow(r->policies, had, room, sizeof *r->policies);\n"
              "        r->page_from = purr_client_grow(r->page_from, had, room, sizeof *r->page_from);\n"
              "        r->page_count = purr_client_grow(r->page_count, had, room, sizeof *r->page_count);\n"
              "        r->fresh = purr_client_grow(r->fresh, had, room, sizeof *r->fresh);\n"
              "        r->snaps = purr_client_grow(r->snaps, had, room, sizeof *r->snaps);\n"
              "        r->slot = purr_client_grow(r->slot, had, room, sizeof *r->slot);\n"
              "        r->flags = purr_client_grow(r->flags, had, room, sizeof *r->flags);\n"
              "        r->room = room;\n    }\n"
              "    if (chunks > r->span_room) {\n"
              "        uint32_t room = r->span_room ? r->span_room : 4u;\n        while (room < chunks) room *= 2u;\n"
              "        r->spans = purr_client_grow(r->spans, r->span_room, room, sizeof *r->spans);\n"
              "        r->span_room = room;\n    }\n}\n\n");
    sb_put(o, "// The pages of a world that changed since the last walk: each one's hash now (purr_client_page_hash, as a piece keeps\n"
              "// it) against the one the walk before found at its place, and where they differ, or a page came or went there, this\n"
              "// walk is the one it changed in. A piece whose pages were all its pages' as of a walk (purr_client_piece.valid) then\n"
              "// passes over each that no walk since found changed, without reading it: it hashes as it did then. Every check\n"
              "// walks, so each change is found by the first walk after it (a page's hash is of its bytes, whichever world's\n"
              "// page it is, as everything kept here goes by)\n"
              "PURR_HELPER void purr_client_walked_room(purr_client_walked *s, const uint32_t places)\n{\n"
              "    if (places <= s->room) return;\n"
              "    uint32_t room = s->room ? s->room : 64u;\n    while (room < places) room *= 2u;\n"
              "    s->hash = purr_client_grow(s->hash, s->room, room, sizeof *s->hash);\n"
              "    s->at = purr_client_grow(s->at, s->room, room, sizeof *s->at);\n"
              "    s->room = room;\n}\n\n"
              "PURR_HELPER void purr_client_walked_set(purr_client_walked *s, const uint32_t place, const uint64_t hash, const uint64_t walk)\n{\n"
              "    if (s->hash[place] == hash) return;\n"
              "    s->hash[place] = hash;\n    s->at[place] = walk;\n}\n\n"
              "PURR_HELPER void purr_client_walk(struct purr_client_kept *k, purr_heaps *heaps, const purr_entities *entities)\n{\n"
              "    const uint64_t walk = ++k->walks;\n"
              "    const uint32_t numbers = purr_heap_count * PURR_HEAP_RUNS;\n"
              "    if (k->walked_count < numbers) {\n"
              "        k->walked = purr_client_grow(k->walked, k->walked_count, numbers, sizeof *k->walked);\n"
              "        k->walked_count = numbers;\n    }\n"
              "    purr_heap *all = __atomic_load_n(&heaps->all, __ATOMIC_ACQUIRE);\n"
              "    for (uint32_t slot = 0; slot < purr_heap_count; slot++) {\n"
              "        purr_heap *const base = all ? all + slot : NULL;\n"
              "        purr_heap *const runs = base ? __atomic_load_n(&base->runs, __ATOMIC_ACQUIRE) : NULL;\n"
              "        for (uint32_t r = 0; r < PURR_HEAP_RUNS; r++) {\n"
              "            purr_client_walked *s = &k->walked[slot * PURR_HEAP_RUNS + r];\n"
              "            purr_heap *const h = r ? (runs ? runs + (r - 1u) : NULL) : base;\n"
              "            const uint32_t pages = h ? h->pages : 0u;\n"
              "            if (!pages && !s->room) continue; // (Most runs' heaps are never made)\n"
              "            purr_client_walked_room(s, pages);\n"
              "            for (uint32_t i = 1; i < pages; i++) {\n"
              "                const purr_page *p = h->page[i];\n"
              "                purr_client_walked_set(s, i, p && p->first == i ? purr_client_page_hash(h, p) : 0u, walk);\n            }\n"
              "            for (uint32_t i = pages; i < s->room; i++) purr_client_walked_set(s, i, 0u, walk); // (Past its end now)\n"
              "        }\n    }\n"
              "    purr_client_walked *s = &k->slots_walked;\n"
              "    purr_client_walked_room(s, entities->pages);\n"
              "    for (uint32_t i = 0; i < s->room; i++) {\n"
              "        purr_client_walked_set(s, i, i < entities->pages ? purr_entities_slot_page_hash(entities, i) : 0u, walk);\n    }\n}\n\n"
              "// Whether a walk after `since` found the heap page at a place (purr_client_place) changed; so where nothing's known\n"
              "PURR_HELPER bool purr_client_walked_since(const struct purr_client_kept *k, const uint64_t place, const uint64_t since)\n{\n"
              "    const uint32_t heap = (uint32_t)(place >> 32), first = (uint32_t)place;\n"
              "    const uint32_t n = (uint32_t)purr_heap_slots[heap & (PURR_HEAP_IDS - 1u)] * PURR_HEAP_RUNS + (heap >> PURR_HEAP_ID_BITS & (PURR_HEAP_RUNS - 1u));\n"
              "    return n >= k->walked_count || first >= k->walked[n].room || k->walked[n].at[first] > since;\n}\n\n"
              "// ...or a slots' page\n"
              "PURR_HELPER bool purr_client_slots_walked_since(const struct purr_client_kept *k, const uint32_t page, const uint64_t since)\n{\n"
              "    return page >= k->slots_walked.room || k->slots_walked.at[page] > since;\n}\n\n");
    sb_put(o, "// A table chunk's pieces, room made for them: their count, the last one short where its rows end there\n"
              "PURR_HELPER uint32_t purr_client_span_pieces(purr_client_span *s, const uint32_t rows)\n{\n"
              "    const uint32_t pieces = (rows + PURR_CLIENT_PIECE - 1u) >> PURR_CLIENT_PIECE_SHIFT;\n"
              "    if (pieces > s->piece_room) {\n"
              "        s->pieces = purr_client_grow(s->pieces, s->piece_room, pieces, sizeof *s->pieces);\n"
              "        s->piece_room = pieces;\n    }\n"
              "    return pieces;\n}\n\n"
              "// Which of a table chunk's columns were written since its pieces were last read (a flag each, in `written`):\n"
              "// false where none was. All of them where nothing's kept of the chunk, or its rows are another number\n"
              "PURR_HELPER bool purr_client_span_written(const purr_client_span *s, const purr_table *t, const purr_columns *c, const uint32_t chunk,\n"
              "                                          const uint32_t rows, bool *written)\n{\n"
              "    bool all = !s->kept || s->rows != rows, any = false;\n"
              "#ifdef PURR_CLIENT_MEMO_OFF // For tests: every row read again\n    all = true;\n#endif\n"
              "    for (uint32_t k = 0; k < c->count; k++) {\n"
              "        written[k] = c->sizes[k] && (all || purr_page_hash(t->pages[chunk * c->count + k], rows * c->sizes[k]) != s->lanes[k]);\n"
              "        any |= written[k];\n    }\n"
              "    return any || all;\n}\n\n"
              "// ...and, its pieces read, its columns' pages as they are now. A piece past its rows isn't kept\n"
              "PURR_HELPER void purr_client_span_kept(purr_client_span *s, const purr_table *t, const purr_columns *c, const uint32_t chunk,\n"
              "                                       const uint32_t rows, const uint32_t pieces)\n{\n"
              "    if (!s->lanes) {\n        s->lanes = malloc((size_t)(c->count ? c->count : 1u) * sizeof *s->lanes);\n"
              "        if (!s->lanes) purr_out_of_memory();\n    }\n"
              "    for (uint32_t k = 0; k < c->count; k++) {\n"
              "        s->lanes[k] = c->sizes[k] ? purr_page_hash(t->pages[chunk * c->count + k], rows * c->sizes[k]) : 0u;\n    }\n"
              "    s->rows = rows;\n    s->kept = true;\n"
              "    for (uint32_t p = pieces; p < s->piece_room; p++) s->pieces[p].kept = s->pieces[p].routed = false;\n}\n\n"
              "// A table chunk past the table's end: nothing of it is kept\n"
              "PURR_HELPER void purr_client_span_forget(purr_client_span *s)\n{\n"
              "    s->kept = false;\n    for (uint32_t p = 0; p < s->piece_room; p++) s->pieces[p].kept = s->pieces[p].routed = false;\n}\n\n"
              "// A column's run of rows in a table chunk, from row `at` of it, where it is\n"
              "PURR_HELPER const uint8_t *purr_client_run(const purr_table *t, const purr_columns *c, const uint32_t chunk, const uint32_t k,\n"
              "                                           const uint32_t at)\n{\n"
              "    return (const uint8_t *)purr_page_data(t->pages[chunk * c->count + k]) + (size_t)at * c->sizes[k];\n}\n\n"
              "// Single-pass compare-and-copy of a column run: returns a bit for each row in [0, had) that differed,\n"
              "// updating only changed words in `was` and copying any newly grown tail [had, rows).\n");
    sb_put(o, "PURR_HELPER uint64_t purr_client_rows_diff_copy(const uint8_t *now, uint8_t *was, const uint32_t had, const uint32_t rows,\n"
              "                                                const uint32_t size)\n{\n"
              "    if (size == 4u) return purr_diff_copy_u32(now, was, had, rows);\n"
              "    if (!had || memcmp(now, was, (size_t)had * size) == 0) {\n"
              "        if (rows > had) memcpy(was + (size_t)had * size, now + (size_t)had * size, (size_t)(rows - had) * size);\n"
              "        return 0;\n    }\n"
              "    uint64_t differ = 0;\n"
              "    if (size == 8u) {\n"
              "        for (uint32_t i = 0; i < had; i++) {\n"
              "            uint64_t a, b;\n"
              "            memcpy(&a, now + (size_t)i * 8u, 8u);\n"
              "            memcpy(&b, was + (size_t)i * 8u, 8u);\n"
              "            differ |= (uint64_t)(a != b) << i;\n        }\n"
              "    } else if (size == 16u) {\n"
              "        for (uint32_t i = 0; i < had; i++) {\n"
              "            uint64_t a0, a1, b0, b1;\n"
              "            memcpy(&a0, now + (size_t)i * 16u, 8u);\n"
              "            memcpy(&a1, now + (size_t)i * 16u + 8u, 8u);\n"
              "            memcpy(&b0, was + (size_t)i * 16u, 8u);\n"
              "            memcpy(&b1, was + (size_t)i * 16u + 8u, 8u);\n"
              "            differ |= (uint64_t)(((a0 ^ b0) | (a1 ^ b1)) != 0u) << i;\n        }\n"
              "    } else if (size == 1u) {\n"
              "        for (uint32_t i = 0; i < had; i++) differ |= (uint64_t)(now[i] != was[i]) << i;\n"
              "    } else {\n"
              "        for (uint32_t i = 0; i < had; i++) differ |= (uint64_t)(memcmp(now + (size_t)i * size, was + (size_t)i * size, size) != 0) << i;\n"
              "    }\n"
              "    memcpy(was, now, (size_t)rows * size);\n"
              "    return differ;\n}\n\n"
              "// The bytes a piece's copy of its columns' runs takes: each column's size, PURR_CLIENT_PIECE rows of it\n"
              "PURR_HELPER size_t purr_client_runs_bytes(const purr_columns *c)\n{\n"
              "    size_t bytes = 0;\n    for (uint32_t k = 0; k < c->count; k++) bytes += (size_t)c->sizes[k] << PURR_CLIENT_PIECE_SHIFT;\n"
              "    return bytes ? bytes : 1u;\n}\n\n");
    sb_put(o, "// The hash of the heap page at a place (purr_client_place), where one starts there; else false\n"
              "PURR_HELPER bool purr_client_place_same(purr_heaps *heaps, const uint64_t place, const uint64_t hash)\n{\n"
              "    uint32_t size;\n    uint64_t now;\n"
              "    return purr_client_place_hash(heaps, place, &size, &now) && now == hash;\n}\n\n");
    sb_put(o, "// Whether a piece's rows, and all they were read from, are as they were when what's kept of them was worked\n"
              "// out: their columns' runs (those of the columns `written`, the rest unwritten), their heap pages and their\n"
              "// slots' pages. A written column's run that hashes otherwise than it did is compared with the piece's copy of it,\n"
              "// row by row: `changed` says, for each of the archetype's components (`part_of`, `parts` of them), which\n"
              "// rows of the piece a lane of it changed in (a bit a row), and `ids_rows` the same for the entity's and the scene's\n"
              "// columns; the copy is then the run as it is now, so the piece's rows must be read (those rows of it, at least).\n"
              "// `heap_moved` says whether one of their heap pages changed, and `slots_moved` whether one of their slots' pages\n"
              "// did (a row's snaps then say whether it's the entity it was: purr_client_row_slot_same).\n"
              "// A heap page that changed has the blocks of it the rows read hashed again (purr_client_item_same): where every one\n"
              "// is as it was, the page's hash now is kept in its place, and the piece isn't read for it\n"
              "PURR_HELPER bool purr_client_piece_blocks_same(purr_client_piece *s, const purr_heap *h, const purr_page *page, const uint64_t place,\n"
              "                                               const uint64_t now, const uint64_t kept)\n{\n"
              "    bool any = false;\n"
              "    for (uint32_t i = 0; i < s->row_page_count; i++) {\n"
              "        if (purr_client_key_place(s->row_pages[i].key) != place) continue;\n"
              "        if (!purr_client_item_same_by(h, page, now, &s->row_pages[i], kept)) return false;\n"
              "        any = true;\n    }\n"
              "    return any;\n}\n\n"
              "// ...for several such pages at once (`at`: each one's among the piece's pages), the rows' blocks gone through once:\n"
              "// every block of them as it was, and each page with one\n"
              "#define PURR_CLIENT_MOVED_MOST 16u\n"
              "typedef struct purr_client_moved { const purr_heap *h; const purr_page *page; uint64_t now; uint32_t at; } purr_client_moved;\n\n"
              "PURR_HELPER bool purr_client_piece_blocks_moved(purr_client_piece *s, const purr_client_moved *moved, const uint32_t count)\n{\n"
              "    uint32_t found = 0; // A bit for each page with a block\n"
              "    const uint64_t low = s->pages[moved[0].at], high = s->pages[moved[count - 1u].at]; // (In order, as the pages are)\n"
              "    for (uint32_t i = 0; i < s->row_page_count; i++) {\n"
              "        const uint64_t place = purr_client_key_place(s->row_pages[i].key);\n"
              "        if (place < low || place > high) continue;\n"
              "        for (uint32_t j = 0; j < count; j++) {\n"
              "            if (s->pages[moved[j].at] != place) continue;\n"
              "            if (!purr_client_item_same_by(moved[j].h, moved[j].page, moved[j].now, &s->row_pages[i], s->page_hashes[moved[j].at])) return false;\n"
              "            found |= 1u << j;\n            break;\n        }\n    }\n"
              "    return found == (count == 32u ? UINT32_MAX : (1u << count) - 1u);\n}\n\n");
    sb_put(o, "// ...and a slot's page that changed (an entity of it came or went) has the snaps of the piece's rows whose slots\n"
              "// are in it looked at again: where each one's are as they were kept, what says which entity it is hasn't moved\n"
              "// (its entity's column is as it was, or a run of it would have changed). A row's slot the page's lines written since\n"
              "// it hashed to `kept` (its hash before, purr/page.h) don't take in is as it was, and isn't read\n"
              "PURR_HELPER bool purr_client_piece_snaps_same(const purr_client_rows *r, const purr_world *w, const purr_table *t, const purr_columns *c,\n"
              "                                              const uint32_t first, const uint32_t rows, const uint32_t page, const uint64_t kept)\n{\n"
              "    bool any = false;\n"
              "    const purr_page *slots = page < w->entities.pages ? w->entities.page[page] : NULL;\n"
              "    for (uint32_t row = first; row < first + rows; row++) {\n"
              "        const purr_entity *e = (const purr_entity *)purr_table_get(t, c, row, 0u);\n"
              "        if (purr_row_gone(e)) continue;\n"
              "        if (!(r->flags[row] & PURR_CLIENT_HASHED)) return false;\n"
              "        if (r->slot[row] >> PURR_ENTITY_PAGE_SHIFT != page) continue;\n"
              "        any = true;\n"
              "        const uint32_t in = (r->slot[row] & ((1u << PURR_ENTITY_PAGE_SHIFT) - 1u)) * (uint32_t)sizeof(purr_entity_slot);\n"
              "        if (slots && kept && purr_page_same_since(slots, kept, in, (uint32_t)sizeof(purr_entity_slot))) {\n"
              "            PURR_CLIENT_COUNT(23);\n            continue;\n        }\n"
              "        // (The slot it was in, as its row says the same entity: still its own, with its snaps there)\n"
              "        const purr_entity_slot *slot = purr_entity_slot_of(&w->entities, r->slot[row]);\n"
              "        if (memcmp(&slot->entity, e, sizeof *e) != 0 || slot->snaps != r->snaps[row]) return false;\n    }\n"
              "    return any;\n}\n\n");
    sb_put(o, "PURR_HELPER bool purr_client_piece_same(purr_client_piece *s, const purr_client_rows *r, const purr_world *w, const purr_table *t,\n"
              "                                        const purr_columns *c, const uint32_t chunk, const uint32_t at, const uint32_t rows,\n"
              "                                        const bool *written, purr_heaps *heaps, const int32_t *part_of, const uint32_t parts,\n"
              "                                        uint64_t *changed, uint64_t *ids_rows, bool *heap_moved, bool *slots_moved,\n"
              "                                        const struct purr_client_kept *k)\n{\n"
              "    *heap_moved = *slots_moved = true;\n    *ids_rows = UINT64_MAX;\n"
              "    for (uint32_t i = 0; i < parts; i++) changed[i] = UINT64_MAX;\n"
              "#ifdef PURR_CLIENT_MEMO_OFF // For tests: every row read again\n"
              "    (void)s; (void)r; (void)w; (void)t; (void)c; (void)chunk; (void)at; (void)rows; (void)written; (void)heaps; (void)part_of; (void)k;\n"
              "    return false;\n#else\n"
              "    PURR_CLIENT_COUNT(1);\n"
              "    if (!s->lanes) {\n        PURR_CLIENT_COUNT(2);\n        return false;\n    }\n"
              "    // A piece that isn't kept whole (its rows are more or fewer, or a row of it can't be kept by its pages) still\n"
              "    // has its copy: the rows it had are compared, every column of them, and each then says for itself whether its\n"
              "    // own blocks and its slot are as they were (heap_moved, slots_moved)\n"
              "    const bool whole = s->kept && s->rows == rows;\n"
              "    const uint32_t had = s->rows < rows ? s->rows : rows;\n"
              "    const uint64_t fresh = had < rows ? UINT64_MAX << had : 0u; // (Rows it hadn't: everything of them)\n"
              "    for (uint32_t i = 0; i < parts; i++) changed[i] = fresh;\n"
              "    bool same = true, by_run = false;\n    *ids_rows = fresh;\n    (void)by_run;\n"
              "    size_t from = 0;\n"
              "    for (uint32_t k = 0; k < c->count; from += (size_t)c->sizes[k] << PURR_CLIENT_PIECE_SHIFT, k++) {\n"
              "        const uint32_t size = c->sizes[k];\n"
              "        if (!size || (whole && !(written && written[k]))) continue;\n"
              "        const uint8_t *now = purr_client_run(t, c, chunk, k, at);\n"
              "        uint8_t *was = s->lanes + from;\n"
              "        PURR_CLIENT_COUNT(17);\n        PURR_CLIENT_COUNT_BY(18, rows * size);\n"
              "        const uint64_t rows_of = purr_client_rows_diff_copy(now, was, had, rows, size);\n"
              "        if (!rows_of) continue;\n"
              "        same = false;\n        by_run = true;\n"
              "        if (part_of[k] >= 0) changed[part_of[k]] |= rows_of;\n"
              "        else *ids_rows |= rows_of; // The entity's or the scene's\n"
              "    }\n"
              "    if (!whole) {\n        PURR_CLIENT_COUNT(2);\n        return false;\n    }\n");
    sb_put(o, "    *heap_moved = false;\n"
              "    // A page no walk found changed since the one its hash was kept as of (`valid`) isn't looked at\n"
              "    const uint64_t since = s->valid;\n"
              "    // The pages that hash otherwise than kept, a few at a time, their blocks then looked at in one go\n"
              "    purr_client_moved moved[PURR_CLIENT_MOVED_MOST];\n    uint32_t moved_count = 0;\n"
              "    // (Its pages are in order, by heap: purr_client_piece_keep, so a heap is found once for its pages)\n"
              "    uint32_t id = UINT32_MAX;\n    purr_heap *h = NULL;\n"
              "    for (uint32_t i = 0; i < s->heap_pages; i++) {\n"
              "        const uint64_t place = s->pages[i];\n"
              "        if (since && !purr_client_walked_since(k, place, since)) continue;\n"
              "        PURR_CLIENT_COUNT(15);\n"
              "        if ((uint32_t)(place >> 32) != id) {\n            id = (uint32_t)(place >> 32);\n            h = purr_client_heap(heaps, id);\n        }\n"
              "        const uint32_t first = (uint32_t)place;\n"
              "        const purr_page *page = h && first < h->pages ? h->page[first] : NULL;\n"
              "        if (page && page->first == first) {\n"
              "            const uint64_t now = purr_client_page_hash(h, page);\n"
              "            if (now == s->page_hashes[i]) continue;\n"
              "            // Written since in none of the lines its blocks are in (another entity's block of the page changed)\n"
              "            if (s->page_lines[i] && page->size == 1u << PURR_HEAP_PAGE_SHIFT\n"
              "                && purr_page_lines_same_since(page, s->page_hashes[i], s->page_lines[i])) {\n"
              "                PURR_CLIENT_COUNT(32);\n                s->page_hashes[i] = now;\n                continue;\n            }\n"
              "            if (moved_count < PURR_CLIENT_MOVED_MOST) {\n"
              "                moved[moved_count++] = (purr_client_moved){h, page, now, i};\n                continue;\n            }\n"
              "            bool held;\n            PURR_CLIENT_TIMED(8, held = purr_client_piece_blocks_same(s, h, page, s->pages[i], now, s->page_hashes[i]));\n            if (held) {\n"
              "                s->page_hashes[i] = now;\n                continue;\n            }\n        }\n"
              "        *heap_moved = true;\n        same = false;\n        break;\n    }\n"
              "    if (!*heap_moved && moved_count) {\n"
              "        bool held;\n        PURR_CLIENT_TIMED(8, held = purr_client_piece_blocks_moved(s, moved, moved_count));\n"
              "        if (held) for (uint32_t j = 0; j < moved_count; j++) s->page_hashes[moved[j].at] = moved[j].now;\n"
              "        else {\n            *heap_moved = true;\n            same = false;\n        }\n    }\n");
    sb_put(o, "    *slots_moved = false;\n"
              "    for (uint32_t i = s->heap_pages; i < s->heap_pages + s->slot_pages; i++) {\n"
              "        if (since && !purr_client_slots_walked_since(k, (uint32_t)s->pages[i], since)) continue;\n"
              "        PURR_CLIENT_COUNT(16);\n"
              "        const uint64_t now = purr_entities_slot_page_hash(&w->entities, (uint32_t)s->pages[i]);\n"
              "        if (now == s->page_hashes[i]) continue;\n"
              "        // Written since in none of the lines its rows' slots are in (other entities came or went there): its rows are\n"
              "        // the entities they were, with their snaps, their entities' column being as it was\n"
              "        const purr_page *slots = s->pages[i] < w->entities.pages ? w->entities.page[s->pages[i]] : NULL;\n"
              "        if (!*ids_rows && s->page_lines[i] && slots && slots->size == (1u << PURR_ENTITY_PAGE_SHIFT) * (uint32_t)sizeof(purr_entity_slot)\n"
              "            && purr_page_lines_same_since(slots, s->page_hashes[i], s->page_lines[i])) {\n"
              "            PURR_CLIENT_COUNT(33);\n            s->page_hashes[i] = now;\n            continue;\n        }\n"
              "        bool held = false;\n        if (!*ids_rows) PURR_CLIENT_TIMED(9, held = purr_client_piece_snaps_same(r, w, t, c, (chunk << c->shift) + at, rows, (uint32_t)s->pages[i], s->page_hashes[i]));\n        if (held) {\n"
              "            s->page_hashes[i] = now;\n            continue;\n        }\n"
              "        *slots_moved = true;\n        same = false;\n        break;\n    }\n"
              "    // Every page's hash is kept as it is now, as of this walk\n"
              "    if (!*heap_moved && !*slots_moved) s->valid = k->walks;\n"
              "    if (!same) PURR_CLIENT_COUNT(by_run ? 3 : *heap_moved ? 4 : 5);\n"
              "    return same;\n#endif\n}\n\n");
    sb_put(o, "// The hash a kept piece has of one of its heap pages (its items are as of it), or `or` where it hasn't one\n"
              "PURR_HELPER uint64_t purr_client_piece_page_hash(const purr_client_piece *s, const uint64_t place, const uint64_t or)\n{\n"
              "    if (!s->kept || !s->page_hashes) return or;\n"
              "    uint32_t lo = 0, hi = s->heap_pages;\n"
              "    while (lo < hi) {\n        const uint32_t mid = lo + (hi - lo) / 2u;\n"
              "        if (s->pages[mid] < place) lo = mid + 1u;\n        else hi = mid;\n    }\n"
              "    return lo < s->heap_pages && s->pages[lo] == place ? s->page_hashes[lo] : or;\n}\n\n");
    sb_put(o, "// Whether a row's own blocks and heap pages are as they were (a row never kept, or that read outside the match's\n"
              "// heaps, never is): purr_client_item_same\n"
              "PURR_HELPER bool purr_client_row_pages_same(purr_client_piece *s, const purr_client_rows *r, const uint32_t row, purr_heaps *heaps)\n{\n"
              "#ifdef PURR_CLIENT_MEMO_OFF\n    (void)s; (void)r; (void)row; (void)heaps;\n    return false;\n#else\n"
              "    const uint32_t from = r->page_from[row], count = r->page_count[row];\n"
              "    if (!count) return true; // (Nothing of it in the heap)\n"
              "    if (count == UINT32_MAX || !s->row_pages || from > s->row_page_count || count > s->row_page_count - from) return false;\n"
              "    for (uint32_t i = from; i < from + count; i++) {\n"
              "        purr_client_item *it = &s->row_pages[i];\n"
              "        if (!purr_client_item_same_as(heaps, it, purr_client_piece_page_hash(s, purr_client_key_place(it->key), it->page))) return false;\n"
              "    }\n"
              "    return true;\n#endif\n}\n\n");
    sb_put(o, "PURR_HELPER void purr_client_gathered_room(purr_client_gathered *g, const uint32_t count)\n{\n"
              "    if (g->count + count <= g->room) return;\n"
              "    uint32_t room = g->room ? g->room : 256u;\n    while (room < g->count + count) room *= 2u;\n"
              "    g->items = realloc(g->items, (size_t)room * sizeof *g->items);\n"
              "    if (!g->items) purr_out_of_memory();\n"
              "    g->room = room;\n}\n\n"
              "// `count` of them (`items` may be NULL where there are none), one alike the one before it dropped where that's at or\n"
              "// after `floor`: a row's own blocks keep their first where it's the row before's last (purr_client_row_keep)\n"
              "PURR_HELPER void purr_client_gather(purr_client_gathered *g, const purr_client_item *items, const uint32_t count, const uint32_t floor)\n{\n"
              "    purr_client_gathered_room(g, count);\n"
              "    for (uint32_t i = 0; i < count; i++) {\n"
              "        if (g->count > floor && g->items[g->count - 1u].key == items[i].key) continue; // One after another alike, as rows made together are\n"
              "        g->items[g->count++] = items[i];\n    }\n}\n\n"
              "// ...numbers (a slot's page) as keys\n"
              "PURR_HELPER void purr_client_gather_numbers(purr_client_gathered *g, const uint64_t *numbers, const uint32_t count)\n{\n"
              "    purr_client_gathered_room(g, count);\n"
              "    for (uint32_t i = 0; i < count; i++) {\n"
              "        if (g->count && g->items[g->count - 1u].key == numbers[i]) continue;\n"
              "        g->items[g->count++] = (purr_client_item){numbers[i], 0, 0};\n    }\n}\n\n"
              "// ...or the pages items are in, by their places\n"
              "PURR_HELPER void purr_client_gather_pages(purr_client_gathered *g, const purr_client_item *items, const uint32_t count)\n{\n"
              "    purr_client_gathered_room(g, count);\n"
              "    for (uint32_t i = 0; i < count; i++) {\n"
              "        const uint64_t place = purr_client_key_place(items[i].key);\n"
              "        if (g->count && g->items[g->count - 1u].key == place) continue;\n"
              "        g->items[g->count++] = (purr_client_item){place, 0, 0};\n    }\n}\n\n"
              "// Each number gathered once, the first of each where it was (the order says nothing: they're only compared). By a\n"
              "// table on the stack for the few hundred a piece's rows reach, by sorting past that (a test may say fewer, so a\n"
              "// sort is what every piece goes by)\n"
              "#ifndef PURR_CLIENT_ONCE_MOST\n#define PURR_CLIENT_ONCE_MOST 512u\n#endif\n"
              "_Static_assert(PURR_CLIENT_ONCE_MOST >= 2u && (PURR_CLIENT_ONCE_MOST & (PURR_CLIENT_ONCE_MOST - 1u)) == 0,\n"
              "               \"the table's slots are a power of two up to twice PURR_CLIENT_ONCE_MOST\");\n"
              "PURR_HELPER uint32_t purr_client_gathered_once(purr_client_gathered *g)\n{\n"
              "    if (g->count <= 1u) return g->count;\n"
              "    uint32_t unique = 0;\n"
              "    if (g->count > PURR_CLIENT_ONCE_MOST) {\n"
              "        qsort(g->items, g->count, sizeof *g->items, purr_client_item_order);\n"
              "        for (uint32_t i = 0; i < g->count; i++) if (!unique || g->items[unique - 1u].key != g->items[i].key) g->items[unique++] = g->items[i];\n"
              "        g->count = unique;\n        return unique;\n    }\n"
              "    uint64_t seen[2u * PURR_CLIENT_ONCE_MOST]; // Each key + 1 (a key is never all ones), 0 for an empty slot\n"
              "    uint32_t slots = 4u;\n    while (slots < 2u * g->count) slots *= 2u;\n"
              "    memset(seen, 0, (size_t)slots * sizeof *seen);\n"
              "    for (uint32_t i = 0; i < g->count; i++) {\n"
              "        const uint64_t item = g->items[i].key;\n"
              "        uint32_t s = (uint32_t)purr_client_mix(item) & (slots - 1u);\n"
              "        while (seen[s] && seen[s] != item + 1u) s = (s + 1u) & (slots - 1u);\n"
              "        if (seen[s]) continue;\n"
              "        seen[s] = item + 1u;\n        g->items[unique++] = g->items[i];\n    }\n"
              "    g->count = unique;\n    return unique;\n}\n\n");
    sb_put(o, "// Keeps a row's own blocks and heap pages (hs->reach, or its old ones) in `store`, where the piece's row pages go\n"
              "// next, their hashes worked out where they weren't. Every one of them: one alike the last of the row before is the\n"
              "// row's too (a bag's small list in the page the one before's is)\n"
              "PURR_HELPER void purr_client_row_keep(purr_client_gathered *store, purr_client_rows *r, const uint32_t row, const purr_client_item *items,\n"
              "                                      const uint32_t count, purr_heaps *heaps)\n{\n"
              "    const uint32_t from = store->count;\n"
              "    purr_client_gather(store, items, count, from); // (dropping repeats next to each other in the row)\n"
              "    for (uint32_t i = from; i < store->count; i++) {\n"
              "        if (store->items[i].page || purr_client_item_fill(heaps, &store->items[i])) continue;\n"
              "        store->count = from; // A piece of a bigger page: the row isn't kept by its pages\n"
              "        r->page_count[row] = UINT32_MAX;\n        return;\n    }\n"
              "    r->page_from[row] = from;\n    r->page_count[row] = store->count - from;\n}\n\n"
              "// ...or the pages its piece kept of it, none of which changed\n"
              "PURR_HELPER void purr_client_row_keep_kept(purr_client_gathered *store, purr_client_rows *r, const uint32_t row, const purr_client_piece *s,\n"
              "                                           purr_heaps *heaps)\n{\n"
              "    const uint32_t from = r->page_from[row], count = r->page_count[row];\n"
              "    if (!count) {\n        r->page_from[row] = store->count;\n        return;\n    }\n"
              "    if (count == UINT32_MAX || !s->row_pages || from > s->row_page_count || count > s->row_page_count - from) {\n"
              "        r->page_count[row] = UINT32_MAX; // (Never so: a row kept is in its piece's arrays)\n        return;\n    }\n"
              "    purr_client_row_keep(store, r, row, s->row_pages + from, count, heaps);\n}\n\n");
    sb_put(o, "#define PURR_CLIENT_LINES_TABLE 256u\n");
    sb_put(o, "// The lines of its slots' pages its rows' slots are in (each row's slot kept, purr_client_rows.slot)\n"
              "PURR_HELPER void purr_client_piece_slot_lines(purr_client_piece *s, const purr_client_rows *r, const uint32_t first, const uint32_t rows)\n{\n"
              "    const uint32_t size = (1u << PURR_ENTITY_PAGE_SHIFT) * (uint32_t)sizeof(purr_entity_slot);\n"
              "    const uint32_t end = s->heap_pages + s->slot_pages;\n"
              "    uint32_t at = end;\n"
              "    for (uint32_t row = first; row < first + rows; row++) {\n"
              "        if (!(r->flags[row] & PURR_CLIENT_HASHED) || r->slot[row] == UINT32_MAX) continue;\n"
              "        const uint64_t page = r->slot[row] >> PURR_ENTITY_PAGE_SHIFT;\n"
              "        if (at == end || s->pages[at] != page) {\n"
              "            for (at = s->heap_pages; at < end && s->pages[at] != page; at++) {\n            }\n"
              "            if (at == end) continue; // (Never so: its page is the piece's)\n        }\n"
              "        s->page_lines[at] |= purr_page_lines(size, (r->slot[row] & ((1u << PURR_ENTITY_PAGE_SHIFT) - 1u)) * (uint32_t)sizeof(purr_entity_slot),\n"
              "                                             (uint32_t)sizeof(purr_entity_slot));\n"
              "    }\n}\n\n");
    sb_put(o, "// Keeps what a piece's rows were read from, now that they're worked out: its columns' runs (copied where nothing\n"
              "// was kept; the written ones of a kept piece are purr_client_piece_same's already), the union of its rows' heap\n"
              "// pages and its slots' pages, and each row's own pages (`store`, which the piece takes). A piece a row of which\n"
              "// read outside the match's heaps (`poisoned`) isn't kept\n"
              "PURR_HELPER void purr_client_piece_keep(purr_client_piece *s, const purr_client_rows *r, const purr_world *w, const purr_table *t,\n"
              "                                        const purr_columns *c,\n"
              "                                        const uint32_t chunk, const uint32_t at, const uint32_t rows,\n"
              "                                        purr_heaps *heaps, purr_client_gathered *reached,\n"
              "                                        purr_client_gathered *slots, purr_client_gathered *store, const bool poisoned,\n"
              "                                        const uint64_t walk)\n{\n"
              "#ifndef PURR_CLIENT_MEMO_OFF // (With nothing kept, nothing is compared with the copy: none is made)\n"
              "    if (!s->kept || s->rows != rows || !s->lanes) {\n"
              "        if (!s->lanes) {\n            s->lanes = malloc(purr_client_runs_bytes(c));\n"
              "            if (!s->lanes) purr_out_of_memory();\n        }\n"
              "        size_t from = 0;\n"
              "        for (uint32_t k = 0; k < c->count; from += (size_t)c->sizes[k] << PURR_CLIENT_PIECE_SHIFT, k++) {\n"
              "            if (!c->sizes[k]) continue;\n"
              "            const uint8_t *now = purr_client_run(t, c, chunk, k, at);\n"
              "            memcpy(s->lanes + from, now, (size_t)rows * c->sizes[k]);\n        }\n    }\n"
              "#else\n    (void)t; (void)c; (void)chunk; (void)at;\n#endif\n"
              "    const uint32_t heap_pages = purr_client_gathered_once(reached), slot_pages = purr_client_gathered_once(slots);\n"
              "    // (By heap, then place: a few dozen, for the most part in order already)\n"
              "    if (heap_pages > 64u) qsort(reached->items, heap_pages, sizeof *reached->items, purr_client_item_order);\n"
              "    else for (uint32_t i = 1; i < heap_pages; i++) {\n"
              "        const purr_client_item item = reached->items[i];\n"
              "        uint32_t j = i;\n"
              "        for (; j && reached->items[j - 1u].key > item.key; j--) reached->items[j] = reached->items[j - 1u];\n"
              "        reached->items[j] = item;\n    }\n"
              "    if (heap_pages + slot_pages > s->page_room) {\n"
              "        s->page_room = heap_pages + slot_pages;\n"
              "        s->pages = realloc(s->pages, (size_t)s->page_room * sizeof *s->pages);\n"
              "        s->page_hashes = realloc(s->page_hashes, (size_t)s->page_room * sizeof *s->page_hashes);\n"
              "        s->page_lines = realloc(s->page_lines, (size_t)s->page_room * sizeof *s->page_lines);\n"
              "        if (!s->pages || !s->page_hashes || !s->page_lines) purr_out_of_memory();\n    }\n"
              "    if (heap_pages + slot_pages) memset(s->page_lines, 0, (size_t)(heap_pages + slot_pages) * sizeof *s->page_lines);\n"
              "    bool whole = !poisoned;\n"
              "    for (uint32_t i = 0; i < heap_pages; i++) {\n"
              "        const uint64_t place = reached->items[i].key;\n"
              "        uint32_t size;\n"
              "        // Only a page that starts at its own place is kept by it: the pieces of a bigger one aren't read again\n"
              "        if (!purr_client_place_hash(heaps, place, &size, &s->page_hashes[i])) { whole = false; continue; }\n"
              "        s->pages[i] = place;\n    }\n"
              "    for (uint32_t i = 0; i < slot_pages; i++) {\n"
              "        s->pages[heap_pages + i] = slots->items[i].key;\n"
              "        s->page_hashes[heap_pages + i] = purr_entities_slot_page_hash(&w->entities, (uint32_t)slots->items[i].key);\n    }\n"
              "    s->heap_pages = heap_pages;\n    s->slot_pages = slot_pages;\n    s->rows = rows;\n"
              "    s->kept = whole;\n    s->valid = whole ? walk : 0u;\n");
    sb_put(o, "    // The lines each page's blocks are in, which are in one heap page's place (a page's whole: all of them)\n"
              "    // (Each page's number found by a table on the stack where there are a few hundred, else by halves)\n"
              "    uint16_t numbers[PURR_CLIENT_LINES_TABLE]; // Its number + 1 by its place, 0 for an empty slot\n"
              "    const bool table = whole && heap_pages <= PURR_CLIENT_LINES_TABLE / 2u;\n"
              "    if (table) {\n        memset(numbers, 0, sizeof numbers);\n"
              "        for (uint32_t i = 0; i < heap_pages; i++) {\n"
              "            uint32_t to = (uint32_t)purr_client_mix(s->pages[i]) & (PURR_CLIENT_LINES_TABLE - 1u);\n"
              "            while (numbers[to]) to = (to + 1u) & (PURR_CLIENT_LINES_TABLE - 1u);\n"
              "            numbers[to] = (uint16_t)(i + 1u);\n        }\n    }\n"
              "    uint32_t lo = 0; // (A row's blocks are mostly in the page the one before's was)\n"
              "    for (uint32_t k = 0; whole && k < store->count; k++) {\n"
              "        const uint64_t key = store->items[k].key, place = purr_client_key_place(key);\n"
              "        if (lo >= heap_pages || s->pages[lo] != place) {\n"
              "            if (table) {\n"
              "                uint32_t to = (uint32_t)purr_client_mix(place) & (PURR_CLIENT_LINES_TABLE - 1u);\n"
              "                while (numbers[to] && s->pages[numbers[to] - 1u] != place) to = (to + 1u) & (PURR_CLIENT_LINES_TABLE - 1u);\n"
              "                if (!numbers[to]) continue; // (Never so: its page is the piece's)\n"
              "                lo = numbers[to] - 1u;\n"
              "            } else {\n"
              "                uint32_t hi = heap_pages;\n                lo = 0;\n"
              "                while (lo < hi) {\n                    const uint32_t mid = lo + (hi - lo) / 2u;\n"
              "                    if (s->pages[mid] < place) lo = mid + 1u;\n                    else hi = mid;\n                }\n"
              "                if (lo == heap_pages || s->pages[lo] != place) continue;\n            }\n        }\n"
              "        // (A page of its heap is 64 lines of 256 bytes: purr_page_lines)\n"
              "        const uint32_t tag = (uint32_t)(key >> 10) & 15u, from = (uint32_t)(key & 1023u) << 4;\n"
              "        s->page_lines[lo] |= tag ? purr_page_lines(1u << PURR_HEAP_PAGE_SHIFT, from, 16u << (tag - 1u)) : PURR_PAGE_ALL_LINES;\n    }\n"
              "    purr_client_piece_slot_lines(s, r, (chunk << c->shift) + at, rows);\n"
              "    // Its rows' own pages: the store's, and the store has the piece's old arrays to fill next time\n"
              "    purr_client_item *items = s->row_pages;\n    const uint32_t room = s->row_page_room;\n"
              "    s->row_pages = store->items;\n    s->row_page_count = store->count;\n    s->row_page_room = store->room;\n"
              "    store->items = items;\n    store->room = room;\n    store->count = 0;\n}\n\n");
    sb_put(o, "// A piece read again keeps its own arrays (its rows' blocks, its pages) while no row of it is read from the heap\n"
              "// again or is another entity than it was: a row whose small lanes changed (who has it) moves its terms where they\n"
              "// are, and the rows nothing of which changed aren't looked at. Whether a row is the entity it was, with the snaps\n"
              "// it had, where a slot's page of the piece's changed: its slot says so (its entity's and its scene's columns are\n"
              "// compared with the piece's copy)\n"
              "PURR_HELPER bool purr_client_row_slot_same(const purr_client_rows *r, const purr_world *w, const uint32_t row, const purr_entity e)\n{\n"
              "    if (r->slot[row] == UINT32_MAX) return false;\n"
              "    const purr_entity_slot *slot = purr_entity_slot_of(&w->entities, r->slot[row]);\n"
              "    return memcmp(&slot->entity, &e, sizeof e) == 0 && slot->snaps == r->snaps[row];\n}\n\n"
              "// ...and the first row that is read again, or is another entity, has the piece's arrays made again: the rows\n"
              "// before it (`from` up to `to`), which are as they were, give the blocks they had and their slots' pages. True\n"
              "// where one of them can't be kept by its pages (never so: the piece was kept)\n"
              "PURR_HELPER bool purr_client_piece_rows_again(purr_client_gathered *store, purr_client_gathered *reached, purr_client_gathered *slots,\n"
              "                                              purr_client_rows *r, const purr_client_piece *s, const uint32_t from, const uint32_t to,\n"
              "                                              purr_heaps *heaps)\n{\n"
              "    bool poisoned = false;\n"
              "    for (uint32_t row = from; row < to; row++) {\n"
              "        if (!(r->flags[row] & PURR_CLIENT_HASHED)) continue; // A hole\n"
              "        purr_client_row_keep_kept(store, r, row, s, heaps);\n"
              "        if (r->page_count[row] == UINT32_MAX) poisoned = true;\n"
              "        else if (r->page_count[row]) purr_client_gather_pages(reached, store->items + r->page_from[row], r->page_count[row]);\n"
              "        if (r->slot[row] == UINT32_MAX) poisoned = true;\n"
              "        else {\n            const uint64_t slot = r->slot[row] >> PURR_ENTITY_PAGE_SHIFT;\n"
              "            purr_client_gather_numbers(slots, &slot, 1u);\n        }\n    }\n"
              "    return poisoned;\n}\n\n"
              "// ...and a piece whose arrays stood keeps its slots' pages as they are now: every row of it is the entity it\n"
              "// was, with its snaps (its columns' runs are purr_client_piece_same's already), and its heap pages' were each found\n"
              "// as they are (purr_client_piece_same went through them all): every one of its pages' hashes is as of this walk\n"
              "PURR_HELPER void purr_client_piece_keep_slots(purr_client_piece *s, const purr_world *w, const uint64_t walk)\n{\n"
              "    for (uint32_t i = s->heap_pages; i < s->heap_pages + s->slot_pages; i++)\n"
              "        s->page_hashes[i] = purr_entities_slot_page_hash(&w->entities, (uint32_t)s->pages[i]);\n"
              "    s->valid = walk;\n"
              "    PURR_CLIENT_COUNT(19);\n}\n\n");
    sb_put(o, "// A piece's groups, gathered again from its rows' as they're looked at\n"
              "PURR_HELPER void purr_client_piece_groups_none(purr_client_piece *s)\n{\n"
              "    s->low = INT64_MAX;\n    s->high = 0;\n    memset(s->bloom, 0, sizeof s->bloom);\n    s->by_group = false;\n}\n\n"
              "PURR_HELPER void purr_client_piece_groups_add(purr_client_piece *s, const uint8_t flags, const int64_t *groups)\n{\n"
              "    if (flags & PURR_CLIENT_BY_GROUP) s->by_group = true;\n"
              "    for (uint32_t i = 0; i < 2u; i++) {\n"
              "        const int64_t id = groups[i];\n"
              "        if (id <= 0) continue; // All players, or a client's own: no group's audience\n"
              "        if (id < s->low) s->low = id;\n        if (id > s->high) s->high = id;\n"
              "        const uint32_t bit = (uint32_t)purr_client_mix((uint64_t)id) & 255u;\n"
              "        s->bloom[bit >> 6] |= 1ull << (bit & 63u);\n    }\n}\n\n");
    // A Visibility's policies, as what they say rather than the pages they're in
    const int overrides = prog->visibility->fields.items[1].type.decl->index;
    sb_printf(o, "// A Visibility's policies (its overrides), hashed: what a row's components' audiences go by besides its groups\n"
                 "PURR_HELPER uint64_t purr_client_policies_digest(const purr_map m)\n{\n"
                 "    uint64_t h = purr_hash_more(0x6a09e667f3bcc909ull, &m.live, sizeof m.live);\n"
                 "    int64_t order = 0;\n    int32_t next = 0, i;\n"
                 "    while ((i = purr_map_next(m, &purr_map%d_kind, &order, &next)) >= 0) {\n"
                 "        const purr_map%d_entry *entry = purr_map_entry(m, i, &purr_map%d_kind);\n"
                 "        h = purr_hash_more(h, &entry->key, sizeof entry->key);\n"
                 "        h = purr_hash_more(h, &entry->value, sizeof entry->value);\n    }\n"
                 "    return h | 1u; // (Never 0, which is none)\n}\n\n",
              overrides, overrides, overrides);
    // The directory of groups against the copy kept of it
    sb_printf(o, "PURR_HELPER void purr_client_changed_add(struct purr_client_kept *k, const int64_t id)\n{\n"
                 "    if (k->changed_count == k->changed_room) {\n"
                 "        k->changed_room = k->changed_room ? k->changed_room * 2u : 64u;\n"
                 "        k->changed = realloc(k->changed, (size_t)k->changed_room * sizeof *k->changed);\n"
                 "        if (!k->changed) purr_out_of_memory();\n    }\n"
                 "    k->changed[k->changed_count++] = id;\n}\n\n"
                 "static int purr_client_id_order(const void *a, const void *b)\n{\n"
                 "    const int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;\n    return (x > y) - (x < y);\n}\n\n"
                 "// The groups whose audience is another than the copy kept says, or that came or went, into k->changed by id, in\n"
                 "// order, and the copy made the directory's. Entry by entry, as they are in the directory's list (an entry keeps its\n"
                 "// place until the map packs its live ones together); where the list is in chunks and is the one kept, a chunk whose\n"
                 "// page hashes as it did has the entries it had, and isn't read. A list that isn't the one kept (it packed) goes by\n"
                 "// its entries' orders: those that moved as it packed are what they were, and only what changed is taken as changed\n"
                 "PURR_HELPER void purr_client_groups_diff(struct purr_client_kept *k, const purr_world *w, purr_heaps *heaps)\n{\n"
                 "    typedef purr_map%d_entry entry;\n"
                 "    const purr_map m = w->purr_visibility_state.groups;\n"
                 "    const purr_list l = m.entries;\n"
                 "    const uint32_t n = (uint32_t)purr_map_entries(m), had = k->group_count, per = PURR_LIST_CHUNK / (uint32_t)sizeof(entry);\n"
                 "    k->changed_count = 0;\n"
                 "    if (n > k->group_room) {\n"
                 "        k->group_entries = purr_client_grow(k->group_entries, k->group_room, n, sizeof(entry));\n        k->group_room = n;\n    }\n"
                 "    entry *kept = k->group_entries;\n"
                 "    purr_heap *h = NULL;\n    const purr_block *b = NULL;\n"
                 "    if (l.at && purr_handle_world(l.at) == PURR_IN_MATCH && (h = purr_client_heap(heaps, purr_client_heap_of(l.at))) != NULL\n"
                 "        && purr_handle_offset(l.at) >> PURR_HEAP_PAGE_SHIFT < h->pages) b = purr_heap_block(h, purr_handle_offset(l.at));\n"
                 "    const uint32_t chunks = b && b->b != PURR_LIST_ASSET && (b->b & PURR_LIST_CHUNKED) ? b->b & ~PURR_LIST_CHUNKED : 0u;\n"
                 "    const bool same = chunks && l.at == k->group_list;\n"
                 "    if (chunks > k->chunk_room) {\n"
                 "        k->chunk_hashes = purr_client_grow(k->chunk_hashes, k->chunk_room, chunks, sizeof *k->chunk_hashes);\n        k->chunk_room = chunks;\n    }\n"
                 "    bool hashed = chunks > 0;\n    purr_list_cache cache = {0};\n", groups);
    sb_put(o,
                 "    if (!same && had) {\n"
                 "        // Another list than the one kept (the map packed its live entries together, or it's small): entry by\n"
                 "        // entry by their orders, which an entry keeps wherever it is and which go up along the list, dead ones\n"
                 "        // too (purr/map.h). An entry of one order in both is compared; one in either alone came or went\n"
                 "        for (uint32_t c = 0; c < chunks; c++) {\n"
                 "            const uint64_t chunk = ((const uint64_t *)(const void *)(b + 1))[c];\n"
                 "            const purr_page *page = chunk >> PURR_HEAP_PAGE_SHIFT < h->pages ? h->page[chunk >> PURR_HEAP_PAGE_SHIFT] : NULL;\n"
                 "            if (page) k->chunk_hashes[c] = purr_client_page_hash(h, page);\n"
                 "            else hashed = false;\n        }\n"
                 "        uint32_t i = 0, j = 0;\n"
                 "        while (i < had || j < n) {\n"
                 "            const entry *now = j < n ? purr_list_cached_at(&cache, l, (int32_t)j, sizeof *now) : NULL;\n"
                 "            if (j < n && !now) {\n                j++;\n                continue;\n            }\n"
                 "            const uint64_t was_order = i < had ? (kept[i].purr_order < 0 ? 0u - (uint64_t)kept[i].purr_order : (uint64_t)kept[i].purr_order) : UINT64_MAX;\n"
                 "            const uint64_t now_order = now ? (now->purr_order < 0 ? 0u - (uint64_t)now->purr_order : (uint64_t)now->purr_order) : UINT64_MAX;\n"
                 "            if (was_order < now_order) { // Gone as the map packed (dead before), or gone\n"
                 "                if (kept[i].purr_order > 0) purr_client_changed_add(k, kept[i].key);\n"
                 "                i++;\n                continue;\n            }\n"
                 "            const bool both = was_order == now_order;\n"
                 "            if (both && memcmp(&kept[i], now, sizeof *now) == 0) {\n                i++;\n                j++;\n                continue;\n            }\n"
                 "            if (both && kept[i].purr_order > 0) purr_client_changed_add(k, kept[i].key);\n"
                 "            if (now->purr_order > 0) {\n"
                 "                purr_client_changed_add(k, now->key);\n"
                 "                const bool was = both && kept[i].purr_order > 0 && kept[i].key == now->key;\n"
                 "                const uint8_t *to = (const uint8_t *)&now->value, *from = (const uint8_t *)&kept[i < had ? i : 0].value;\n"
                 "                uint8_t *came = (uint8_t *)&k->came;\n"
                 "                for (size_t at = 0; at < sizeof(Audience); at++) came[at] |= (uint8_t)(to[at] & (was ? ~from[at] : 0xFFu));\n"
                 "            }\n"
                 "            if (both) i++;\n"
                 "            j++;\n        }\n"
                 "        // The copy made the list's, place by place\n"
                 "        for (uint32_t at = 0; at < n; at++) {\n"
                 "            const entry *now = purr_list_cached_at(&cache, l, (int32_t)at, sizeof *now);\n"
                 "            if (now) kept[at] = *now;\n        }\n"
                 "    }\n");
    sb_put(o,
                 "    for (uint32_t c = 0, lo = 0; lo < n && (same || !had); c++, lo += per) {\n"
                 "        const uint32_t hi = n - lo < per ? n : lo + per;\n"
                 "        if (c < chunks) {\n"
                 "            const uint64_t chunk = ((const uint64_t *)(const void *)(b + 1))[c];\n"
                 "            uint64_t hash = 0;\n"
                 "            const purr_page *page = chunk >> PURR_HEAP_PAGE_SHIFT < h->pages ? h->page[chunk >> PURR_HEAP_PAGE_SHIFT] : NULL;\n"
                 "            if (page) hash = purr_client_page_hash(h, page);\n"
                 "            else hashed = false;\n"
                 "            if (same && hashed && c < k->chunk_count && hi <= had && hash == k->chunk_hashes[c]) continue;\n"
                 "            k->chunk_hashes[c] = hash;\n"
                 "        } else hashed = false;\n"
                 "        for (uint32_t i = lo; i < hi; i++) {\n"
                 "            const entry *now = purr_list_cached_at(&cache, l, (int32_t)i, sizeof *now);\n"
                 "            if (!now) continue;\n"
                 "            if (i < had && memcmp(&kept[i], now, sizeof *now) == 0) continue;\n");
    sb_put(o,
                 "            if (i < had && kept[i].purr_order > 0) purr_client_changed_add(k, kept[i].key); // Gone, or its audience another\n"
                 "            if (now->purr_order > 0) {\n"
                 "                purr_client_changed_add(k, now->key); // New, or its audience another\n"
                 "                // Who it came to: what a group's entities are now theirs that weren't. (An entry that moved as the\n"
                 "                // map packed counts whole: said of more players, never of fewer)\n"
                 "                const bool was = i < had && kept[i].purr_order > 0 && kept[i].key == now->key;\n"
                 "                const uint8_t *to = (const uint8_t *)&now->value, *from = (const uint8_t *)&kept[i].value;\n"
                 "                uint8_t *came = (uint8_t *)&k->came;\n"
                 "                for (size_t at = 0; at < sizeof(Audience); at++) came[at] |= (uint8_t)(to[at] & (was ? ~from[at] : 0xFFu));\n"
                 "            }\n"
                 "            kept[i] = *now;\n"
                 "        }\n    }\n"
                 "    for (uint32_t i = n; i < had && (same || !had); i++) if (kept[i].purr_order > 0) purr_client_changed_add(k, kept[i].key);\n"
                 "    k->group_count = n;\n    k->group_list = hashed ? l.at : 0u;\n    k->chunk_count = chunks;\n"
                 "    if (k->changed_count > 1u) {\n"
                 "        qsort(k->changed, k->changed_count, sizeof *k->changed, purr_client_id_order);\n"
                 "        uint32_t unique = 0;\n"
                 "        for (uint32_t i = 0; i < k->changed_count; i++) if (!unique || k->changed[unique - 1u] != k->changed[i]) k->changed[unique++] = k->changed[i];\n"
                 "        k->changed_count = unique;\n    }\n}\n\n");
    sb_put(o, "PURR_HELPER bool purr_client_changed_has(const struct purr_client_kept *k, const int64_t id)\n{\n"
                 "    if (id <= 0) return false; // All players, or a client's own: no group's audience\n"
                 "    uint32_t lo = 0, hi = k->changed_count;\n"
                 "    while (lo < hi) {\n        const uint32_t mid = lo + (hi - lo) / 2u;\n"
                 "        if (k->changed[mid] < id) lo = mid + 1u;\n        else hi = mid;\n    }\n"
                 "    return lo < k->changed_count && k->changed[lo] == id;\n}\n\n"
                 "// Whether a group that changed may be one a piece's rows go by: one between its least and most whose bit it has\n"
                 "// (k->changed is in order: purr_client_groups_diff)\n"
                 "PURR_HELPER bool purr_client_changed_in(const struct purr_client_kept *k, const purr_client_piece *s)\n{\n"
                 "    if (s->high <= 0) return false;\n"
                 "    uint32_t lo = 0, hi = k->changed_count;\n"
                 "    while (lo < hi) {\n        const uint32_t mid = lo + (hi - lo) / 2u;\n"
                 "        if (k->changed[mid] < s->low) lo = mid + 1u;\n        else hi = mid;\n    }\n"
                 "    for (; lo < k->changed_count && k->changed[lo] <= s->high; lo++) {\n"
                 "        const uint32_t bit = (uint32_t)purr_client_mix((uint64_t)k->changed[lo]) & 255u;\n"
                 "        if (s->bloom[bit >> 6] >> (bit & 63u) & 1u) return true;\n    }\n"
                 "    return false;\n}\n\n");
    gen_client_part_tables(g);
}

// Where component `c` is among an archetype's components that can be denied (`deniable`, `n` of them), or -1
static int client_deniable_at(const int *deniable, const int n, const int c)
{
    for (int k = 0; k < n; k++) {
        if (deniable[k] == c) return k;
    }
    return -1;
}

// A term worked out again (`now`, against term[t]) that came out another, for the repairs: a component that can be
// denied (`k` among them) is another for those who may have it, any other for everyone who has the row
static void gen_client_term_moved(sb *o, const int t, const int k, const char *pad)
{
    if (k >= 0) sb_printf(o, "%sif (now != term[%d]) parts_moved |= 1ull << %d;\n", pad, t, k);
    else sb_printf(o, "%sif (now != term[%d]) whole_moved = true;\n", pad, t);
}

// The flags for the columns of a table chunk the rows' part goes by (the most any archetype has), and the changed rows of
// each component of a piece (the most components any archetype has)
static void client_rows_scratch(const gen *g, int *parts, int *most_columns, int *most_parts)
{
    const program *prog = g->prog;
    *most_columns = *most_parts = 1;
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        if (arch_column_count(g, a) > *most_columns) *most_columns = arch_column_count(g, a);
        const int m = arch_parts(g, a, parts);
        if (m > *most_parts) *most_parts = m;
    }
}

// purr_client_rows_chunk<a>: the rows' part of purr_game_client_hashes for pieces `from` up to `to` of table chunk
// `chunk` of archetype `a`, for a game whose values hold anything in the heap. It writes those pieces, their rows'
// kept arrays, what it notes for the journal (`noted`), `roots` (a scene's root came, went or has another
// Visibility), the hasher's own state and the memo through it, and the scratch it's given: nothing another table
// chunk's call, or another piece's, reads or writes, so the calls are parts that run on any thread at once
// (purr_client_part) where the hasher writes the memo's entries into a stage of the part's own. `moved` is the chunk's
// columns written since its pieces were read (purr_client_span_written), NULL where none was.
static void gen_client_rows_chunk(gen *g, const int a, int *deniable, int *parts, const int most_columns, const int most_parts)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const bool masked = client_changes_masked(prog);
    {
        const int n = client_deniable(g, a, deniable);
        const int m = arch_parts(g, a, parts);
        const char *table = arch_name(g, a);
        const char *columns = arch_columns(g, a);
        const bool root = arch_scene_root(g, a);
        // A scene's root: which of its components is the Visibility its scene's entities go by
        int root_visibility = -1;
        for (int t = 0; root && t < m; t++) {
            if (parts[t] == prog->visibility->index) root_visibility = t;
        }
        sb_printf(o, "static void purr_client_rows_chunk%d(const purr_world *w, struct purr_client_kept *kept, purr_client_hasher *hs,\n"
                     "                                     purr_client_noted *noted, const bool again, const uint32_t call, const uint32_t chunk,\n"
                     "                                     const bool *moved, const uint32_t from, const uint32_t to, purr_client_gathered *reached_in,\n"
                     "                                     purr_client_gathered *slots_in, purr_client_gathered *store_in, bool *roots)\n{\n"
                     "    purr_client_rows *const kept%d = &kept->rows[%d];\n"
                     "    uint64_t *const has%d = kept%d->has;\n"
                     "    uint64_t *const terms%d = kept%d->terms;\n    (void)terms%d;\n"
                     "    purr_client_gathered reached = *reached_in, slots = *slots_in, store = *store_in;\n"
                     "    bool roots_fresh = false;\n"
                     "    uint64_t changed[%d]; // For each component of a piece's archetype, the rows of the piece it changed in\n",
                  a, a, a, a, a, a, a, a, most_parts);
        (void)most_columns;
        const bool has_scene = arch_scene_column(g, a);
        sb_printf(o, "    {\n"
                     "        const uint32_t first = chunk << (%s)->shift, here = purr_table_rows(&w->%s, (%s)->shift, chunk);\n"
                     "        const purr_entity *const entities = purr_table_column(&w->%s, %s, chunk, 0u);\n"
                     "        const bool whole_chunk = purr_table_whole(&w->%s, chunk);\n",
                  columns, table, columns, table, columns, table);
        if (has_scene) sb_printf(o, "        const purr_entity *const scenes = purr_table_column(&w->%s, %s, chunk, 1u);\n", table, columns);
        for (int t = 0; t < m; t++) {
            const int c = parts[t];
            const decl *d = prog->components.items[c];
            if (comp_sparse(g, c)) {
                sb_printf(o, "        const uint8_t *const pres_%d = purr_table_column(&w->%s, %s, chunk, %du);\n",
                          c, table, columns, (unsigned)arch_presence(g, a, c));
            }
            if (!client_codec_heapy(prog, (type){TY_COMPONENT, (decl *)d}) && client_codec_raw_comp(prog, d)
                && comp_lanes(d) > 0 && comp_lanes(d) < LANES_LOOPED
                && (comp_width(d) == 4 || comp_width(d) == 8) && comp_lanes(d) * comp_width(d) == decl_layout(d).size) {
                const int col = arch_column(g, a, c), lanes = comp_lanes(d);
                sb_printf(o, "        const uint8_t *const lanes_%d[%d] = {", c, lanes);
                for (int k = 0; k < lanes; k++) {
                    sb_printf(o, "%spurr_table_column(&w->%s, %s, chunk, %du)", k ? ", " : "", table, columns, (unsigned)(col + k));
                }
                sb_put(o, "};\n");
            }
        }
        sb_printf(o, "        uint32_t slot_hint = 0;\n"
                     "        purr_client_span *span = &kept%d->spans[chunk];\n"
                     "        for (uint32_t p = from; p < to; p++) {\n"
                     "            purr_client_piece *piece = &span->pieces[p];\n"
                     "            const uint32_t at = p << PURR_CLIENT_PIECE_SHIFT, count = here - at < PURR_CLIENT_PIECE ? here - at : PURR_CLIENT_PIECE;\n"
                     "            bool heap_moved = true, slots_moved = true;\n            uint64_t ids_rows = UINT64_MAX;\n            piece->fresh = false;\n"
                     "            if (again) {\n                for (uint32_t i = 0; i < %du; i++) changed[i] = UINT64_MAX;\n            }\n"
                     "            else if (purr_client_piece_same(piece, kept%d, w, &w->%s, %s, chunk, at, count, moved, hs->heaps, purr_client_part_of%d, %du,\n"
                     "                                            changed, &ids_rows, &heap_moved, &slots_moved, kept)) {\n                PURR_CLIENT_MARK(5);\n                continue;\n            }\n            PURR_CLIENT_MARK(5);\n"
                     "            piece->routed = false;\n            reached.count = slots.count = store.count = 0;\n            bool poisoned = false, any_fresh = false;\n"
                     "            // Its arrays stand while its rows read nothing from the heap again and are the entities they were (a\n"
                     "            // piece with nothing kept, or a heap page of whose rows changed, says heap_moved: made again), and\n"
                     "            // while they do, only the rows something changed in are looked at (every one, where a slot's page did)\n"
                     "            bool inplace = !again && !heap_moved;\n"
                     "            uint64_t look = slots_moved ? UINT64_MAX : ids_rows;\n"
                     "            for (uint32_t i = 0; i < %du; i++) look |= changed[i];\n"
                     "            for (uint32_t row = first + at; row < first + at + count; row++) {\n"
                     "                const uint32_t bit = row - (first + at);\n"
                     "                if (inplace && !(look >> bit & 1u)) continue;\n"
                     "                const uint32_t r = row - first;\n                (void)r;\n",
                  a, (unsigned)(m ? m : 1), a, table, columns, a, (unsigned)(m ? m : 1), (unsigned)(m ? m : 1));
        sb_put(o, "                if (!whole_chunk && purr_row_gone(&entities[r])) { // A hole (purr_table_remove): nothing kept of it\n");
        if (root) sb_printf(o, "                    if (kept%d->flags[row]) roots_fresh = true;\n", a);
        // (The entity that was there went: whoever had it)
        if (masked) sb_printf(o, "                    if (kept%d->flags[row]) purr_client_noted_row(noted, %du, row, 0u, true, PURR_CLIENT_WAS(kept%d, row));\n", a, a, a);
        else sb_printf(o, "                    if (kept%d->flags[row]) purr_client_noted_row(noted, %du, row, 0u, true);\n", a, a);
        sb_printf(o, "                    kept%d->flags[row] = 0;\n                    kept%d->page_count[row] = UINT32_MAX;\n                    continue;\n                }\n",
                  a, a);
        sb_put(o, "                const purr_entity e = entities[r];\n");
        sb_printf(o, "                const purr_location loc = {%du, row};\n                (void)loc;\n                uint64_t mask = 0;\n                PURR_CLIENT_COUNT(6);\n", a);
        for (int k = 0; k < n; k++) {
            if (comp_sparse(g, deniable[k])) sb_printf(o, "                if (pres_%d[r]) mask |= 1ull << %d;\n", deniable[k], k);
            else sb_printf(o, "                mask |= 1ull << %d;\n", k);
        }
        // What says which entity a row is is hashed again where its entity's or its scene's column changed in the row, or
        // a slot's page of the piece's changed and the row's slot says another entity, or other snaps
        sb term = {0};
        sb_put(&term, "");
        if (m) sb_printf(&term, "                uint64_t *const term = &terms%d[(size_t)row * %du];\n", a, (unsigned)m);
        sb_printf(o, "                const bool all = again || !(kept%d->flags[row] & PURR_CLIENT_HASHED);\n"
                     "%s"
                     "                bool fresh = all;\n"
                     "                uint64_t moved_by = 0; // What the terms worked out again add to its sum\n"
                     "                const bool ids_again = all || (ids_rows >> bit & 1u) || (slots_moved && !purr_client_row_slot_same(kept%d, w, row, e));\n"
                     "                // For the repairs: whether anything of it every recipient's part goes by came out another, and\n"
                     "                // which of the components that can be denied had their terms move\n"
                     "                bool whole_moved = ids_again;\n                uint64_t parts_moved = 0;\n",
                  a, term.data, a);
        if (root) sb_put(o, "                if (all) roots_fresh = true;\n");
        // Each component: whether a lane of it (or its presence byte, for a sparse one) changed in the row
        bool any_heapy = false;
        for (int t = 0; t < m; t++) {
            const int c = parts[t];
            const decl *d = prog->components.items[c];
            const bool heapy = client_codec_heapy(prog, (type){TY_COMPONENT, (decl *)d});
            any_heapy |= heapy;
            sb_printf(o, "                const bool lanes%d = all || (changed[%d] >> bit & 1u);\n", t, t);
        }
        // Who may have it is worked out again (`seen`) only where what that goes by in the row changed: its scene (its
        // entity's and scene's columns), its Visibility (lanes or policies), or which components it has; a row whose
        // other values changed has the audience it had (its groups' audiences are the directory's: purr_client_groups_diff)
        sb_put(o, "                bool seen = ids_again;\n");
        for (int t = 0; t < m; t++) {
            if (parts[t] == prog->visibility->index) sb_printf(o, "                if (lanes%d) seen = true;\n", t);
        }
        // A Visibility's policies (its overrides) are blocks in the heap, though no part of what a recipient is sent of it
        // (they're private: client_codec_heapy says it holds nothing there), and who may have the row's components goes
        // by them: a policy set where it is changes nothing of its lanes, only a page of its heap
        int visibility = -1;
        for (int t = 0; t < m; t++) {
            if (parts[t] == prog->visibility->index) visibility = t;
        }
        // What holds anything in the heap is hashed again together, when its lanes or a page it was read from changed
        if (any_heapy || visibility >= 0) {
            // (A piece whose heap pages are as they were has every row's pages kept: purr_client_piece_keep)
            sb_printf(o, "                bool heap_again = all || kept%d->page_count[row] == UINT32_MAX", a);
            for (int t = 0; t < m; t++) {
                if (t == visibility || client_codec_heapy(prog, (type){TY_COMPONENT, prog->components.items[parts[t]]}))
                    sb_printf(o, " || lanes%d", t);
            }
            sb_printf(o, ";\n                if (!heap_again && heap_moved && !purr_client_row_pages_same(piece, kept%d, row, hs->heaps)) {\n"
                         "                    heap_again = true;\n                    PURR_CLIENT_COUNT(8);\n                }\n"
                         "                if (inplace && (heap_again || ids_again)) {\n                    inplace = false;\n"
                         "                    poisoned |= purr_client_piece_rows_again(&store, &reached, &slots, kept%d, piece, first + at, row, hs->heaps);\n"
                         "                }\n", a, a);
            sb_put(o, "                if (heap_again) {\n                    PURR_CLIENT_COUNT(7); PURR_CLIENT_FROM(read_from);\n"
                      "                    hs->reached = 0;\n                    hs->floor = 0;\n                    hs->poisoned = false;\n");
            for (int t = 0; t < m; t++) {
                const int c = parts[t];
                if (!client_codec_heapy(prog, (type){TY_COMPONENT, prog->components.items[c]})) continue;
                char pres_expr[64];
                if (comp_sparse(g, c)) snprintf(pres_expr, sizeof pres_expr, "pres_%d[r] != 0", c);
                else snprintf(pres_expr, sizeof pres_expr, "true");
                sb_printf(o, "                    {\n                        const uint64_t now = purr_client_term%d_%d(w, e, loc, %s, hs);\n",
                          a, c, pres_expr);
                if (t == root_visibility) sb_printf(o, "                        if (now != term[%d] || lanes%d) roots_fresh = true;\n", t, t);
                gen_client_term_moved(o, t, client_deniable_at(deniable, n, c), "                        ");
                sb_printf(o, "                        moved_by += now - term[%d];\n                        term[%d] = now;\n                    }\n",
                          t, t);
            }
            if (visibility >= 0) {
                // A Visibility's own policies are read as who may have it is worked out: their pages are the row's too
                // (its lanes changing reads them again: the map made, grown or moved), and what they say is kept beside
                // it, so pages that changed under them (other blocks of theirs) don't make its audience go again
                sb_printf(o, "                    {\n                        Visibility policy = {0};\n                        uint64_t policies = 0;\n"
                             "                        if (purr_load_Visibility_at(w, loc, &policy) && policy.overrides.live) {\n"
                             "                            purr_client_reach_list(hs, policy.overrides.entries);\n"
                             "                            purr_client_reach_list(hs, policy.overrides.index);\n"
                             "                            policies = purr_client_policies_digest(policy.overrides);\n                        }\n"
                             "                        if (policies != kept%d->policies[row]) fresh = seen = true;\n"
                             "                        kept%d->policies[row] = policies;\n                    }\n",
                          a, a);
            }
            // (Fresh where a term or a policy came out another, or the row is new: its sum says the first)
            sb_printf(o, "                    if (hs->poisoned) kept%d->page_count[row] = UINT32_MAX;\n"
                         "                    else purr_client_row_keep(&store, kept%d, row, hs->reach, hs->reached, hs->heaps); PURR_CLIENT_TO(13, read_from);\n"
                         "                } else if (!inplace) purr_client_row_keep_kept(&store, kept%d, row, piece, hs->heaps);\n"
                         "                // (A row whose pages aren't all kept leaves its piece read again each call)\n"
                         "                if (!inplace && kept%d->page_count[row] == UINT32_MAX) poisoned = true;\n"
                         "                else if (!inplace && kept%d->page_count[row]) purr_client_gather_pages(&reached, store.items + kept%d->page_from[row], kept%d->page_count[row]);\n",
                      a, a, a, a, a, a, a);
        } else {
            sb_printf(o, "                if (inplace && ids_again) {\n                    inplace = false;\n"
                         "                    poisoned |= purr_client_piece_rows_again(&store, &reached, &slots, kept%d, piece, first + at, row, hs->heaps);\n"
                         "                }\n"
                         "                kept%d->page_count[row] = 0;\n                kept%d->page_from[row] = store.count;\n", a, a, a);
        }
        // ...and what doesn't, each on its own
        for (int t = 0; t < m; t++) {
            const int c = parts[t];
            const decl *d = prog->components.items[c];
            const type ct = (type){TY_COMPONENT, (decl *)d};
            if (client_codec_heapy(prog, ct)) continue;
            char pres_expr[64];
            if (comp_sparse(g, c)) snprintf(pres_expr, sizeof pres_expr, "pres_%d[r] != 0", c);
            else snprintf(pres_expr, sizeof pres_expr, "true");
            sb_printf(o, "                if (lanes%d) {\n", t);
            if (client_codec_minbytes(prog, ct) == 0) {
                sb_printf(o, "                    const uint64_t now = (%s) ? purr_client_mix(purr_hash_inline(NULL, 0u) + 0x9e3779b97f4a7c15ull * %du) : 0u;\n",
                          pres_expr, (unsigned)c + 1u);
            } else if (client_codec_raw_comp(prog, d) && comp_lanes(d) > 0 && comp_lanes(d) < LANES_LOOPED
                       && (comp_width(d) == 4 || comp_width(d) == 8) && comp_lanes(d) * comp_width(d) == decl_layout(d).size) {
                sb_printf(o, "                    const uint64_t now = (%s) ? purr_client_mix(purr_hash_lanes%d(PURR_HASH_START, lanes_%d, r, %du, true) + 0x9e3779b97f4a7c15ull * %du) : 0u;\n",
                          pres_expr, comp_width(d), c, (unsigned)comp_lanes(d), (unsigned)c + 1u);
            } else {
                sb_printf(o, "                    const uint64_t now = purr_client_term%d_%d(w, e, loc, %s, &hs->out);\n",
                          a, c, pres_expr);
            }
            gen_client_term_moved(o, t, client_deniable_at(deniable, n, c), "                    ");
            sb_printf(o, "                    moved_by += now - term[%d];\n                    term[%d] = now;\n"
                         "                    fresh = true;\n",
                      t, t);
            if (t == root_visibility) sb_put(o, "                    roots_fresh = true;\n");
            sb_put(o, "                }\n");
        }
        // Its sum: what says which entity it is and its terms; where that's as it was, the sum it had and what its
        // terms worked out again moved by (a kept row's sum is always its own: wrapping sums are exact)
        sb_printf(o, "                uint64_t sum = has%d[row * 2u + 1u] + moved_by;\n"
                     "                if (ids_again) {\n"
                     "                    const uint32_t slot = purr_entity_slot_hinted(&w->entities, e, slot_hint);\n"
                     "                    kept%d->slot[row] = slot;\n"
                     "                    const uint32_t snaps = slot != UINT32_MAX ? purr_entity_slot_of(&w->entities, slot)->snaps : 0u;\n"
                     "                    if (slot != UINT32_MAX) slot_hint = slot + 1u;\n"
                     "                    kept%d->snaps[row] = snaps;\n"
                     "                    sum = purr_client_entity_id_of%d(e, snaps%s);\n",
                  a, a, a, a, has_scene ? ", scenes[r]" : "");
        for (int t = 0; t < m; t++) sb_printf(o, "                    sum += term[%d];\n", t);
        // (A row whose entity has no slot here has no slot page to keep it by: its piece isn't kept, as one that read
        // outside the heaps isn't, so the slot it gets later is seen)
        sb_printf(o, "                }\n"
                     "                if (!inplace && kept%d->slot[row] == UINT32_MAX) poisoned = true;\n"
                     "                else if (!inplace) {\n"
                     "                    const uint64_t slot = kept%d->slot[row] >> PURR_ENTITY_PAGE_SHIFT;\n"
                     "                    purr_client_gather_numbers(&slots, &slot, 1u);\n                }\n", a, a);
        // (Which of those components it has, changing, is their terms' and their audiences' to say: a term moves, and who
        // may have each is worked out again below)
        if (masked) sb_printf(o, "                if (whole_moved || parts_moved) purr_client_noted_row(noted, %du, row, parts_moved, whole_moved, PURR_CLIENT_WAS(kept%d, row));\n", a, a);
        else sb_printf(o, "                if (whole_moved || parts_moved) purr_client_noted_row(noted, %du, row, parts_moved, whole_moved);\n", a);
        sb_printf(o, "                if (sum != has%d[row * 2u + 1u]) fresh = true;\n"
                     "                if (mask != has%d[row * 2u]) fresh = seen = true;\n"
                     "                has%d[row * 2u] = mask;\n                has%d[row * 2u + 1u] = sum;\n"
                     "                kept%d->flags[row] |= PURR_CLIENT_HASHED;\n"
                     "                if (fresh) PURR_CLIENT_COUNT(11);\n"
                     "                if (seen) {\n                    kept%d->fresh[row] = call;\n                    any_fresh = true;\n                }\n"
                     "            }\n",
                  a, a, a, a, a, a);
        sb_printf(o, "            PURR_CLIENT_MARK(6);\n"
                     "            if (inplace) purr_client_piece_keep_slots(piece, w, kept->walks);\n"
                     "            else purr_client_piece_keep(piece, kept%d, w, &w->%s, %s, chunk, at, count, hs->heaps, &reached, &slots, &store, poisoned, kept->walks);\n"
                     "            piece->fresh = any_fresh;\n            PURR_CLIENT_MARK(7);\n"
                     "        }\n"
                     "    }\n"
                     "    *reached_in = reached;\n    *slots_in = slots;\n    *store_in = store;\n"
                     "    if (roots_fresh) *roots = true;\n}\n\n",
                  a, table, columns);
    }
}

// purr_client_seen_chunk<a>: who may have what, for pieces `from` up to `to` of table chunk `chunk` of archetype `a`:
// again for the rows that changed, for the rows whose groups' audiences changed, and for every row when a scene's root
// came, went or has another Visibility (`everyone`). It writes those pieces' groups and their rows' audiences, what it
// adds for the journal (`added`) and its walk: a part's own, as purr_client_rows_chunk<a>'s are
static void gen_client_seen_chunk(gen *g, const int a, int *deniable)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const bool masked = client_changes_masked(prog);
    const int n = client_deniable(g, a, deniable);
    const char *table = arch_name(g, a);
    sb_printf(o, "static void purr_client_seen_chunk%d(const purr_world *w, struct purr_client_kept *kept, purr_client_added *added, const bool client,\n"
                 "                                    const bool any_hidden, const bool everyone, const bool groups_changed, const uint32_t call,\n"
                 "                                    const uint32_t chunk, const uint32_t pieces_from, const uint32_t pieces_to, purr_visibility_walk *walk)\n{\n"
                 "    (void)any_hidden;\n"
                 "    purr_client_rows *const kept%d = &kept->rows[%d];\n"
                 "    Audience *const audience%d = kept%d->audience;\n    uint64_t *const has%d = kept%d->has;\n    (void)has%d;\n",
              a, a, a, a, a, a, a, a);
    if (n) sb_printf(o, "    Audience *const denied%d = kept%d->denied;\n", a, a);
    sb_printf(o, "    const uint32_t first = chunk << (%s)->shift, here = purr_table_rows(&w->%s, (%s)->shift, chunk);\n"
                 "    const purr_entity *const entities = purr_table_column(&w->%s, %s, chunk, 0u);\n"
                 "    const bool whole_chunk = purr_table_whole(&w->%s, chunk);\n"
                 "    for (uint32_t number = pieces_from; number < pieces_to; number++) {\n"
                 "        const uint32_t at = number << PURR_CLIENT_PIECE_SHIFT;\n"
                 "        purr_client_piece *piece = &kept%d->spans[chunk].pieces[number];\n"
                 "        if (!everyone && !piece->fresh && !(groups_changed && (piece->by_group || purr_client_changed_in(kept, piece)))) continue;\n"
                 "        const uint32_t end = first + (here - at < PURR_CLIENT_PIECE ? here : at + PURR_CLIENT_PIECE);\n"
                 "        purr_client_piece_groups_none(piece);\n        piece->routed = false;\n"
                 "        for (uint32_t row = first + at; row < end; row++) {\n",
              arch_columns(g, a), table, arch_columns(g, a), table, arch_columns(g, a), table, a);
    sb_put(o, "            if (!whole_chunk && purr_row_gone(&entities[row - first])) continue;\n");
    sb_printf(o, "            const uint8_t flags = kept%d->flags[row];\n"
                 "            int64_t *const groups = &kept%d->groups[row * 2u];\n"
                 "            if (!everyone && (flags & PURR_CLIENT_SEEN) && kept%d->fresh[row] != call\n"
                 "                && !(groups_changed && ((flags & PURR_CLIENT_BY_GROUP) || purr_client_changed_has(kept, groups[0])\n"
                 "                                        || purr_client_changed_has(kept, groups[1])))) {\n"
                 "                purr_client_piece_groups_add(piece, flags, groups);\n                continue;\n            }\n",
              a, a, a);
    sb_put(o, "            const purr_entity e = entities[row - first];\n");
    sb_printf(o, "            const purr_location loc = {%du, row};\n            Visibility policy = {0};\n            bool has_policy = false;\n"
                 "            const Audience seen_was = audience%d[row];\n"
                 "            audience%d[row] = !client ? purr_visibility_base_at(w, e, loc, &policy, &has_policy, walk, groups)\n"
                 "                : (any_hidden && purr_visibility_client_hidden_at(w, e, loc, walk)) ? (Audience){0} : PURR_AUDIENCE_ALL;\n"
                 "            kept%d->flags[row] = (uint8_t)((flags & PURR_CLIENT_HASHED) | PURR_CLIENT_SEEN\n"
                 "                | (!client && has_policy && purr_visibility_by_groups(&policy) ? PURR_CLIENT_BY_GROUP : 0u));\n"
                 "            purr_client_piece_groups_add(piece, kept%d->flags[row], groups);\n",
              a, a, a, a, a);
    // For the repairs: the players it came to or left, or a component of it did. (A row never seen is written down
    // already, as its terms were worked out: who has it now is added to it once every row's audience is known)
    if (masked) sb_printf(o, "            Audience who = purr_client_audience_xor(seen_was, audience%d[row]);\n", a);
    else sb_printf(o, "            bool who = added->on && (flags & PURR_CLIENT_SEEN) && !purr_audience_equal(seen_was, audience%d[row]);\n", a);
    for (int k = 0; k < n; k++) {
        sb_printf(o, "            {\n                const Audience to = client || !((has%d[row * 2u] >> %d) & 1u) ? PURR_AUDIENCE_ALL\n"
                     "                    : purr_visibility_denied_at(w, &policy, has_policy, audience%d[row], %du);\n",
                  a, k, a, (unsigned)deniable[k]);
        if (masked) sb_printf(o, "                who = purr_client_audience_or(who, purr_client_audience_xor(denied%d[row * %du + %du], to));\n", a, (unsigned)n, (unsigned)k);
        else sb_printf(o, "                who = who || (added->on && (flags & PURR_CLIENT_SEEN) && !purr_audience_equal(denied%d[row * %du + %du], to));\n", a, (unsigned)n, (unsigned)k);
        sb_printf(o, "                denied%d[row * %du + %du] = to;\n            }\n", a, (unsigned)n, (unsigned)k);
    }
    if (masked) sb_printf(o, "            if ((flags & PURR_CLIENT_SEEN) && purr_client_audience_any(who)) purr_client_added_add(added, %du, row, who);\n", a);
    else sb_printf(o, "            if (who) purr_client_added_add(added, %du, row);\n", a);
    sb_put(o, "        }\n    }\n}\n\n");
}

// purr_client_route_chunk<a>: what the rows of pieces `from` up to `to` of table chunk `chunk` of archetype `a` add to
// each player's sum, for each piece that hasn't it kept (`routed`): with the scratch `route_sums` (a sum and a count for
// each player, zero between pieces) and `route_touched`, a part's own. It writes those pieces' routes alone
static void gen_client_route_chunk(gen *g, const int a, int *deniable)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const int n = client_deniable(g, a, deniable);
    const char *table = arch_name(g, a);
    sb_printf(o, "static void purr_client_route_chunk%d(const purr_world *w, struct purr_client_kept *kept, const bool client, const bool any_hidden,\n"
                 "                                     const uint32_t chunk, const uint32_t pieces_from, const uint32_t pieces_to,\n"
                 "                                     uint64_t *route_sums, uint32_t *route_touched)\n{\n"
                 "    const purr_client_rows *const kept%d = &kept->rows[%d];\n"
                 "    const Audience *const audience%d = kept%d->audience;\n    const uint64_t *const has%d = kept%d->has;\n",
              a, a, a, a, a, a, a);
    if (n) sb_printf(o, "    const Audience *const denied%d = kept%d->denied;\n    const uint64_t *const terms%d = kept%d->terms;\n", a, a, a, a);
    sb_printf(o, "    const uint32_t first = chunk << (%s)->shift, here = purr_table_rows(&w->%s, (%s)->shift, chunk);\n"
                 "    const purr_entity *const entities = purr_table_column(&w->%s, %s, chunk, 0u);\n"
                 "    const bool whole_chunk = purr_table_whole(&w->%s, chunk);\n"
                 "    for (uint32_t number = pieces_from; number < pieces_to; number++) {\n"
                 "        const uint32_t at = number << PURR_CLIENT_PIECE_SHIFT;\n"
                 "        purr_client_piece *piece = &kept%d->spans[chunk].pieces[number];\n"
                 "        if (piece->routed) continue;\n"
                 "        const uint32_t end = first + (here - at < PURR_CLIENT_PIECE ? here : at + PURR_CLIENT_PIECE);\n"
                 "        uint64_t all_sum = 0, all_seen = 0;\n"
                 "        if (client) {\n"
                 "            if (!any_hidden) {\n"
                 "                for (uint32_t row = first + at; row < end; row++) {\n"
                 "                    if (!whole_chunk && purr_row_gone(&entities[row - first])) continue;\n"
                 "                    all_sum += purr_client_mix(has%d[row * 2u + 1u]);\n"
                 "                    all_seen++;\n                }\n"
                 "            } else {\n"
                 "                for (uint32_t row = first + at; row < end; row++) {\n"
                 "                    if (!whole_chunk && purr_row_gone(&entities[row - first])) continue;\n"
                 "                    if (purr_audience_any(audience%d[row])) {\n"
                 "                        all_sum += purr_client_mix(has%d[row * 2u + 1u]);\n"
                 "                        all_seen++;\n                    }\n                }\n"
                 "            }\n"
                 "            piece->route_all_sum = all_sum;\n            piece->route_all_seen = all_seen;\n"
                 "            piece->route_count = 0;\n"
                 "#ifndef PURR_CLIENT_MEMO_OFF\n            piece->routed = true;\n#endif\n"
                 "            continue;\n        }\n"
                 "        uint32_t touched = 0;\n"
                 "        for (uint32_t row = first + at; row < end; row++) {\n",
              arch_columns(g, a), table, arch_columns(g, a), table, arch_columns(g, a), table, a, a, a, a);
    sb_put(o, "            if (!whole_chunk && purr_row_gone(&entities[row - first])) continue;\n");
    sb_printf(o, "            const Audience aud = audience%d[row];\n"
                 "            bool all = purr_audience_equal(aud, PURR_AUDIENCE_ALL);\n", a);
    if (n) {
        sb_put(o, "            if (all && !client) {\n");
        for (int k = 0; k < n; k++) {
            sb_printf(o, "                if (((has%d[row * 2u] >> %d) & 1u) && !purr_audience_covers(denied%d[row * %du + %du], PURR_AUDIENCE_ALL)) all = false;\n",
                      a, k, a, (unsigned)n, (unsigned)k);
        }
        sb_put(o, "            }\n");
    }
    sb_printf(o, "            if (all) {\n                all_sum += purr_client_mix(has%d[row * 2u + 1u]);\n                all_seen++;\n                continue;\n            }\n"
                 "            uint32_t words[sizeof(Audience) / sizeof(uint32_t)];\n            memcpy(words, &aud, sizeof words);\n", a);
    sb_put(o, "            for (uint32_t word = 0; word < sizeof words / sizeof words[0]; word++) {\n"
              "                for (uint32_t bits = words[word]; bits; bits &= bits - 1u) {\n"
              "                    const uint32_t p = word * 32u + (uint32_t)__builtin_ctz(bits);\n"
              "                    if (p >= PURR_GAME_PLAYERS) continue;\n"
              "                    const purr_player_id recipient = {p + 1u};\n"
              "                    (void)recipient;\n");
    sb_printf(o, "                    uint64_t h = has%d[row * 2u + 1u];\n", a);
    int stride = 0;
    for (int c = 0; c < prog->components.count; c++) stride += arch_stores(g, a, c);
    if (!stride) stride = 1;
    for (int k = 0; k < n; k++) {
        sb_printf(o, "                    if (!client && ((has%d[row * 2u] >> %d) & 1u) && !purr_audience_contains(denied%d[row * %du + %du], recipient))\n"
                     "                        h -= terms%d[(size_t)row * %du + %du];\n",
                  a, k, a, (unsigned)n, (unsigned)k, a, (unsigned)stride, (unsigned)client_part_of(g, a, deniable[k]));
    }
    sb_put(o, "                    uint64_t *const to = &route_sums[p * 2u];\n"
              "                    if (!to[1]) route_touched[touched++] = p;\n"
              "                    to[0] += purr_client_mix(h);\n                    to[1]++;\n"
              "                }\n            }\n        }\n"
              "        if (touched > piece->route_room) {\n"
              "            piece->route_players = realloc(piece->route_players, (size_t)touched * sizeof *piece->route_players);\n"
              "            piece->route_sums = realloc(piece->route_sums, (size_t)touched * 2u * sizeof *piece->route_sums);\n"
              "            if (!piece->route_players || !piece->route_sums) purr_out_of_memory();\n"
              "            piece->route_room = touched;\n        }\n"
              "        for (uint32_t j = 0; j < touched; j++) {\n"
              "            uint64_t *const from = &route_sums[route_touched[j] * 2u];\n"
              "            piece->route_players[j] = route_touched[j];\n"
              "            piece->route_sums[j * 2u] = from[0];\n            piece->route_sums[j * 2u + 1u] = from[1];\n"
              "            from[0] = from[1] = 0;\n        }\n"
              "        piece->route_all_sum = all_sum;\n        piece->route_all_seen = all_seen;\n"
              "        piece->route_count = touched;\n"
              "#ifndef PURR_CLIENT_MEMO_OFF\n        piece->routed = true;\n#endif\n"
              "    }\n}\n\n");
}

// For tests (PURR_CLIENT_CHECK_DIGEST): purr_client_check_digest(world), a hash of everything the checks of `world`
// keep that's said by its values rather than by where it's allocated: its memo's entries in the order of their
// containers, and its kept rows, pieces, walks and journal. Two worlds checked alike, one on one thread and one in parts
// on the pool, have the same
static void gen_client_check_digest(gen *g, int *deniable, const bool masked)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    sb_put(o, "#ifdef PURR_CLIENT_CHECK_DIGEST\n"
              "#define PURR_CLIENT_DIGEST(h, v) ((h) = purr_hash_more((h), &(v), sizeof(v)))\n"
              "static int purr_client_entry_order(const void *a, const void *b)\n{\n"
              "    const purr_client_memo_entry *x = *(const purr_client_memo_entry *const *)a, *y = *(const purr_client_memo_entry *const *)b;\n"
              "    if (x->at != y->at) return x->at < y->at ? -1 : 1;\n"
              "    return (x->type > y->type) - (x->type < y->type);\n}\n\n"
              "static uint64_t purr_client_walked_digest(uint64_t h, const purr_client_walked *s)\n{\n"
              "    PURR_CLIENT_DIGEST(h, s->room);\n"
              "    for (uint32_t i = 0; i < s->room; i++) {\n        PURR_CLIENT_DIGEST(h, s->hash[i]);\n        PURR_CLIENT_DIGEST(h, s->at[i]);\n    }\n"
              "    return h;\n}\n\n"
              "static uint64_t purr_client_items_digest(uint64_t h, const purr_client_item *items, const uint32_t count)\n{\n"
              "    PURR_CLIENT_DIGEST(h, count);\n"
              "    for (uint32_t i = 0; i < count; i++) {\n"
              "        PURR_CLIENT_DIGEST(h, items[i].key);\n        PURR_CLIENT_DIGEST(h, items[i].page);\n        PURR_CLIENT_DIGEST(h, items[i].block);\n    }\n"
              "    return h;\n}\n\n");
    sb_put(o, "static uint64_t purr_client_piece_digest(uint64_t h, const purr_client_piece *s, const purr_columns *c)\n{\n"
              "    PURR_CLIENT_DIGEST(h, s->rows);\n    PURR_CLIENT_DIGEST(h, s->kept);\n    PURR_CLIENT_DIGEST(h, s->fresh);\n"
              "    PURR_CLIENT_DIGEST(h, s->routed);\n    PURR_CLIENT_DIGEST(h, s->valid);\n    PURR_CLIENT_DIGEST(h, s->low);\n"
              "    PURR_CLIENT_DIGEST(h, s->high);\n    PURR_CLIENT_DIGEST(h, s->bloom);\n    PURR_CLIENT_DIGEST(h, s->by_group);\n"
              "    const bool lanes = s->lanes != NULL;\n    PURR_CLIENT_DIGEST(h, lanes);\n"
              "    size_t from = 0;\n"
              "    for (uint32_t k = 0; lanes && k < c->count; from += (size_t)c->sizes[k] << PURR_CLIENT_PIECE_SHIFT, k++) {\n"
              "        // (A column's copy, as far as the piece's rows go)\n"
              "        h = purr_hash_more(h, s->lanes + from, (size_t)(s->rows < PURR_CLIENT_PIECE ? s->rows : PURR_CLIENT_PIECE) * c->sizes[k]);\n    }\n"
              "    if (s->kept) { // (Its pages are what it keeps only where it's kept)\n"
              "        PURR_CLIENT_DIGEST(h, s->heap_pages);\n        PURR_CLIENT_DIGEST(h, s->slot_pages);\n"
              "        for (uint32_t i = 0; i < s->heap_pages + s->slot_pages; i++) {\n"
              "            PURR_CLIENT_DIGEST(h, s->pages[i]);\n            PURR_CLIENT_DIGEST(h, s->page_hashes[i]);\n            PURR_CLIENT_DIGEST(h, s->page_lines[i]);\n        }\n"
              "        h = purr_client_items_digest(h, s->row_pages, s->row_page_count);\n    }\n"
              "    if (s->routed) {\n        PURR_CLIENT_DIGEST(h, s->route_all_sum);\n        PURR_CLIENT_DIGEST(h, s->route_all_seen);\n        PURR_CLIENT_DIGEST(h, s->route_count);\n"
              "        for (uint32_t i = 0; i < s->route_count; i++) {\n"
              "            PURR_CLIENT_DIGEST(h, s->route_players[i]);\n            PURR_CLIENT_DIGEST(h, s->route_sums[i * 2u]);\n            PURR_CLIENT_DIGEST(h, s->route_sums[i * 2u + 1u]);\n        }\n    }\n"
              "    return h;\n}\n\n"
              "static uint64_t purr_client_rows_digest(uint64_t h, const purr_client_rows *r, const purr_columns *c)\n{\n"
              "    PURR_CLIENT_DIGEST(h, r->was);\n    PURR_CLIENT_DIGEST(h, r->parts);\n    PURR_CLIENT_DIGEST(h, r->denials);\n"
              "    for (uint32_t row = 0; row < r->was && row < r->room; row++) {\n"
              "        PURR_CLIENT_DIGEST(h, r->flags[row]);\n"
              "        if (!r->flags[row]) continue; // (Nothing kept of it)\n"
              "        PURR_CLIENT_DIGEST(h, r->audience[row]);\n        PURR_CLIENT_DIGEST(h, r->has[row * 2u]);\n        PURR_CLIENT_DIGEST(h, r->has[row * 2u + 1u]);\n"
              "        for (uint32_t k = 0; k < r->denials; k++) PURR_CLIENT_DIGEST(h, r->denied[row * r->denials + k]);\n"
              "        for (uint32_t k = 0; k < r->parts; k++) PURR_CLIENT_DIGEST(h, r->terms[(size_t)row * r->parts + k]);\n"
              "        PURR_CLIENT_DIGEST(h, r->groups[row * 2u]);\n        PURR_CLIENT_DIGEST(h, r->groups[row * 2u + 1u]);\n"
              "        PURR_CLIENT_DIGEST(h, r->policies[row]);\n        PURR_CLIENT_DIGEST(h, r->page_from[row]);\n        PURR_CLIENT_DIGEST(h, r->page_count[row]);\n"
              "        PURR_CLIENT_DIGEST(h, r->fresh[row]);\n        PURR_CLIENT_DIGEST(h, r->snaps[row]);\n        PURR_CLIENT_DIGEST(h, r->slot[row]);\n    }\n"
              "    for (uint32_t i = 0; i < r->span_room; i++) {\n"
              "        const purr_client_span *s = &r->spans[i];\n"
              "        PURR_CLIENT_DIGEST(h, s->kept);\n        PURR_CLIENT_DIGEST(h, s->rows);\n"
              "        for (uint32_t k = 0; s->kept && k < c->count; k++) PURR_CLIENT_DIGEST(h, s->lanes[k]);\n"
              "        for (uint32_t p = 0; p < s->piece_room; p++) h = purr_client_piece_digest(h, &s->pieces[p], c);\n    }\n"
              "    return h;\n}\n\n");
    sb_put(o, "uint64_t purr_client_check_digest(const void *world);\n"
              "uint64_t purr_client_check_digest(const void *world)\n{\n"
              "    uint64_t h = PURR_HASH_START;\n"
              "    const purr_client_memo *m = NULL;\n"
              "    for (uint32_t i = 0; i < purr_client_memo_count && !m; i++) {\n"
              "        if (purr_client_memos[i]->world == world) m = purr_client_memos[i];\n    }\n"
              "    if (!m) return purr_hash_end(h);\n"
              "    // (Which call of all the memos' it was isn't the world's: whether an entry was used in its last is)\n"
              "    PURR_CLIENT_DIGEST(h, m->count);\n    PURR_CLIENT_DIGEST(h, m->kept);\n    PURR_CLIENT_DIGEST(h, m->swept);\n"
              "    const purr_client_memo_entry **entries = malloc(((size_t)m->count + 1u) * sizeof *entries);\n"
              "    if (!entries) purr_out_of_memory();\n"
              "    uint32_t n = 0;\n"
              "    for (uint32_t i = 0; i < m->room; i++) {\n        if (m->slots[i].at && n < m->count) entries[n++] = &m->slots[i];\n    }\n"
              "    PURR_CLIENT_DIGEST(h, n);\n"
              "    if (n > 1u) qsort(entries, n, sizeof *entries, purr_client_entry_order);\n"
              "    for (uint32_t i = 0; i < n; i++) {\n"
              "        const purr_client_memo_entry *e = entries[i];\n"
              "        PURR_CLIENT_DIGEST(h, e->at);\n        PURR_CLIENT_DIGEST(h, e->type);\n        PURR_CLIENT_DIGEST(h, e->hash);\n"
              "        const bool used = e->used == m->call;\n        PURR_CLIENT_DIGEST(h, used);\n        PURR_CLIENT_DIGEST(h, e->broken);\n"
              "        h = purr_client_items_digest(h, e->items, e->count);\n"
              "        PURR_CLIENT_DIGEST(h, e->sum_room);\n"
              "        for (uint32_t k = 0; k < e->sum_room; k++) {\n"
              "            PURR_CLIENT_DIGEST(h, e->sums[k].page);\n            PURR_CLIENT_DIGEST(h, e->sums[k].sum);\n            PURR_CLIENT_DIGEST(h, e->sums[k].count);\n        }\n    }\n"
              "    free(entries);\n"
              "    const struct purr_client_kept *k = m->rows;\n"
              "    if (!k) return purr_hash_end(h);\n"
              "    const purr_client_journal *j = &k->journal;\n"
              "    PURR_CLIENT_DIGEST(h, j->count);\n"
              "    for (uint32_t i = 0; i < j->count; i++) {\n        PURR_CLIENT_DIGEST(h, j->items[i].archetype);\n        PURR_CLIENT_DIGEST(h, j->items[i].row);\n");
    if (masked) sb_put(o, "        PURR_CLIENT_DIGEST(h, j->items[i].who);\n");
    sb_put(o, "    }\n    PURR_CLIENT_DIGEST(h, j->pending_count);\n"
              "    for (uint32_t i = 0; i < j->pending_count; i++) {\n"
              "        PURR_CLIENT_DIGEST(h, j->pending[i].parts);\n        PURR_CLIENT_DIGEST(h, j->pending[i].archetype);\n"
              "        PURR_CLIENT_DIGEST(h, j->pending[i].row);\n        PURR_CLIENT_DIGEST(h, j->pending[i].whole);\n");
    if (masked) sb_put(o, "        PURR_CLIENT_DIGEST(h, j->pending[i].was);\n");
    sb_put(o, "    }\n    PURR_CLIENT_DIGEST(h, j->node_count);\n"
              "    for (uint32_t i = 0; i < j->node_count; i++) {\n"
              "        PURR_CLIENT_DIGEST(h, j->nodes[i].world);\n        PURR_CLIENT_DIGEST(h, j->nodes[i].from);\n"
              "        PURR_CLIENT_DIGEST(h, j->nodes[i].count);\n        PURR_CLIENT_DIGEST(h, j->nodes[i].all);\n    }\n"
              "    PURR_CLIENT_DIGEST(h, j->from);\n    PURR_CLIENT_DIGEST(h, j->heavy);\n    PURR_CLIENT_DIGEST(h, j->on);\n"
              "    PURR_CLIENT_DIGEST(h, j->lost);\n    PURR_CLIENT_DIGEST(h, j->heavy_run);\n"
              "    PURR_CLIENT_DIGEST(h, k->directory);\n    PURR_CLIENT_DIGEST(h, k->came);\n    PURR_CLIENT_DIGEST(h, k->group_count);\n"
              "    PURR_CLIENT_DIGEST(h, k->group_list);\n    PURR_CLIENT_DIGEST(h, k->chunk_count);\n"
              "    for (uint32_t i = 0; i < k->chunk_count; i++) PURR_CLIENT_DIGEST(h, k->chunk_hashes[i]);\n"
              "    PURR_CLIENT_DIGEST(h, k->changed_count);\n"
              "    for (uint32_t i = 0; i < k->changed_count; i++) PURR_CLIENT_DIGEST(h, k->changed[i]);\n"
              "    PURR_CLIENT_DIGEST(h, k->walked_count);\n"
              "    for (uint32_t i = 0; i < k->walked_count; i++) h = purr_client_walked_digest(h, &k->walked[i]);\n"
              "    h = purr_client_walked_digest(h, &k->slots_walked);\n"
              "    PURR_CLIENT_DIGEST(h, k->walks);\n    PURR_CLIENT_DIGEST(h, k->call);\n    PURR_CLIENT_DIGEST(h, k->tick);\n    PURR_CLIENT_DIGEST(h, k->any);\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (!arch_local(g, a)) sb_printf(o, "    h = purr_client_rows_digest(h, &k->rows[%d], %s);\n", a, arch_columns(g, a));
    }
    sb_put(o, "    return purr_hash_end(h);\n}\n#endif\n\n");
    (void)deniable;
}

// What a check's rows' part notes for the journal (purr_client_journal_row's pending rows), by a table chunk's pieces
// at a time: into the journal's own list where they're read in order here, or a part's (purr_client_part), whose
// lists go into the journal's in the parts' order. Then the parts: every table chunk's pieces, a few at a time
// (PURR_CLIENT_PART_PIECES), on the pool's threads at once where the check has enough rows (PURR_CLIENT_SPLIT_ROWS)
// and a frame's pool was handed to this thread (purr_loops_enter: a server's session does, around its checks). Each
// part is a call of purr_client_rows_chunk<a> with a hasher of its own whose memo's entries are its stage's
// (purr_client_stage), and once they're all done, here, in the parts' order: their noted rows into the journal's,
// their stages into the memo, their roots, and each table chunk's columns kept (purr_client_span_kept) once its
// parts are. Which thread read which part changes nothing of it: what a part reads is the world, the kept state of
// the check before (its own pieces' and rows', and the walk's, which this check's parts only read) and the memo as
// the check began, which the parts never write; each writes only its own pieces, rows, noted list, stage and scratch
static void gen_client_rows_parts(gen *g, int *deniable, int *parts)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const bool masked = client_changes_masked(prog);
    int most_columns = 1, most_parts = 1;
    client_rows_scratch(g, parts, &most_columns, &most_parts);
    sb_printf(o, "typedef struct purr_client_noted { purr_client_pending *items; uint32_t count, room; bool on; } purr_client_noted;\n\n"
                 "PURR_HELPER void purr_client_noted_row(purr_client_noted *j, const uint32_t archetype, const uint32_t row, const uint64_t parts,\n"
                 "                                       const bool whole%s)\n{\n"
                 "    if (!j->on) return;\n"
                 "    if (j->count == j->room) {\n"
                 "        j->room = j->room ? j->room * 2u : 256u;\n"
                 "        j->items = realloc(j->items, (size_t)j->room * sizeof *j->items);\n"
                 "        if (!j->items) purr_out_of_memory();\n    }\n"
                 "    j->items[j->count++] = (purr_client_pending){.parts = parts, .archetype = archetype, .row = row, .whole = whole%s};\n}\n\n",
              masked ? ", const Audience was" : "", masked ? ", .was = was" : "");
    sb_put(o, "// The journal's pending rows, to note into in order, and back\n"
              "PURR_HELPER purr_client_noted purr_client_noted_of(const purr_client_journal *j)\n{\n"
              "    return (purr_client_noted){j->pending, j->pending_count, j->pending_room, j->on && !j->lost};\n}\n\n"
              "PURR_HELPER void purr_client_noted_back(purr_client_journal *j, const purr_client_noted *n)\n{\n"
              "    j->pending = n->items;\n    j->pending_count = n->count;\n    j->pending_room = n->room;\n}\n\n"
              "// A part's noted rows after the ones before it\n"
              "PURR_HELPER void purr_client_noted_add(purr_client_noted *to, const purr_client_noted *from)\n{\n"
              "    if (!from->count) return;\n"
              "    if (to->count + from->count > to->room) {\n"
              "        uint32_t room = to->room ? to->room : 256u;\n        while (room < to->count + from->count) room *= 2u;\n"
              "        to->items = realloc(to->items, (size_t)room * sizeof *to->items);\n"
              "        if (!to->items) purr_out_of_memory();\n        to->room = room;\n    }\n"
              "    memcpy(to->items + to->count, from->items, (size_t)from->count * sizeof *from->items);\n"
              "    to->count += from->count;\n}\n\n");
    // ...and the rows whose audiences moved (purr_client_journal_add's), the same way
    sb_printf(o, "typedef struct purr_client_added { purr_client_change *items; uint32_t count, room; bool on; } purr_client_added;\n\n"
                 "PURR_HELPER void purr_client_added_add(purr_client_added *j, const uint32_t archetype, const uint32_t row%s)\n{\n"
                 "    if (!j->on) return;\n"
                 "    if (j->count == j->room) {\n"
                 "        j->room = j->room ? j->room * 2u : 256u;\n"
                 "        j->items = realloc(j->items, (size_t)j->room * sizeof *j->items);\n"
                 "        if (!j->items) purr_out_of_memory();\n    }\n"
                 "    j->items[j->count++] = (purr_client_change){.archetype = archetype, .row = row%s};\n}\n\n",
              masked ? ", const Audience who" : "", masked ? ", .who = who" : "");
    sb_put(o, "PURR_HELPER purr_client_added purr_client_added_of(const purr_client_journal *j)\n{\n"
              "    return (purr_client_added){j->items, j->count, j->room, j->on && !j->lost};\n}\n\n"
              "PURR_HELPER void purr_client_added_back(purr_client_journal *j, const purr_client_added *a)\n{\n"
              "    j->items = a->items;\n    j->count = a->count;\n    j->room = a->room;\n}\n\n"
              "PURR_HELPER void purr_client_added_append(purr_client_added *to, const purr_client_added *from)\n{\n"
              "    if (!from->count) return;\n"
              "    if (to->count + from->count > to->room) {\n"
              "        uint32_t room = to->room ? to->room : 256u;\n        while (room < to->count + from->count) room *= 2u;\n"
              "        to->items = realloc(to->items, (size_t)room * sizeof *to->items);\n"
              "        if (!to->items) purr_out_of_memory();\n        to->room = room;\n    }\n"
              "    memcpy(to->items + to->count, from->items, (size_t)from->count * sizeof *from->items);\n"
              "    to->count += from->count;\n}\n\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        gen_client_rows_chunk(g, a, deniable, parts, most_columns, most_parts);
        gen_client_seen_chunk(g, a, deniable);
        gen_client_route_chunk(g, a, deniable);
    }
    sb_printf(o, "// A check's rows on the pool's threads where it has at least this many, a part being this many pieces of a table\n"
                 "// chunk (tests say fewer, so every check of a small world goes in parts)\n"
                 "#ifndef PURR_CLIENT_SPLIT_ROWS\n#define PURR_CLIENT_SPLIT_ROWS 4096u\n#endif\n"
                 "#ifndef PURR_CLIENT_PART_PIECES\n#define PURR_CLIENT_PART_PIECES 4u\n#endif\n"
                 "typedef struct purr_client_part {\n"
                 "    uint32_t archetype, chunk, from, to; // Its pieces of the table chunk\n"
                 "    bool moved;                          // Whether `written` says the chunk's columns written since\n"
                 "    bool written[%d];\n"
                 "    purr_client_noted noted;\n    purr_client_stage stage;\n    bool roots;\n"
                 "    purr_client_added added; // ...and, who may have what worked out, the rows whose audiences moved\n"
                 "} purr_client_part;\n\n"
                 "// Scratch for a part's routing (purr_client_route_chunk<a>), zero between pieces: one for each part at once\n"
                 "typedef struct purr_client_route_scratch { uint64_t *sums; uint32_t *touched; } purr_client_route_scratch;\n\n"
                 "typedef struct purr_client_parts {\n"
                 "    const purr_world *w;\n    struct purr_client_kept *kept;\n    purr_heaps *heaps;\n"
                 "    uint32_t call;\n    bool on, counting;\n"
                 "    bool client, any_hidden, everyone, groups_changed; // Who may have what (purr_client_parts_seen)\n"
                 "    purr_client_part *parts;\n    uint32_t count, room, taken;\n"
                 "    purr_client_route_scratch *spares; // Not in a part's hands now\n"
                 "    uint32_t spare_count, spare_lock;\n} purr_client_parts;\n\n",
              most_columns);
    sb_put(o, "static void purr_client_part_work(void *context, const uint32_t task)\n{\n"
              "    const purr_client_parts *s = context;\n"
              "    purr_client_part *part = &s->parts[task];\n"
              "    const purr_world *w = s->w;\n"
              "    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL); // (The thread's, for the values read: a pool's thread has another's)\n"
              "#ifdef PURR_CLIENT_COUNTS\n"
              "    const bool counting = purr_client_counting;\n    purr_client_counting = s->counting;\n    purr_client_mark_at = purr_client_now();\n"
              "#endif\n"
              "    purr_client_hasher hasher = {.out = {.grows = true}, .heaps = s->heaps, .stage = &part->stage};\n"
              "    purr_client_gathered reached = {0}, slots = {0}, store = {0};\n");
    gen_client_values_by(g, o, "w", "PURR_VALUE_NONE", "    ");
    sb_put(o, "    part->noted.on = s->on;\n"
              "    switch (part->archetype) {\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    case %du:\n        purr_client_rows_chunk%d(w, s->kept, &hasher, &part->noted, false, s->call, part->chunk, part->moved ? part->written : NULL,\n"
                     "                               part->from, part->to, &reached, &slots, &store, &part->roots);\n        break;\n",
                  (unsigned)a, a);
    }
    sb_put(o, "    default: break;\n    }\n");
    if (objects_keyed(prog)) sb_put(o, "    purr_value_by = values_by;\n");
    sb_put(o, "    free(reached.items);\n    free(slots.items);\n    free(store.items);\n    free(hasher.out.data);\n    free(hasher.reach);\n"
              "#ifdef PURR_CLIENT_COUNTS\n    purr_client_counting = counting;\n#endif\n}\n\n"
              "// Whether the check's rows go in parts on the pool: a frame's pool handed to this thread (asked of\n"
              "// purr_loops_enter, which gives the one there is, and put back), a check with the memo and the walk, and rows enough\n"
              "PURR_HELPER bool purr_client_parts_begin(purr_client_parts *s, const purr_world *w, struct purr_client_kept *kept,\n"
              "                                        const purr_client_hasher *hs, const bool again, const uint32_t call, const uint32_t parts,\n"
              "                                        const uint64_t rows)\n{\n"
              "    memset(s, 0, sizeof *s);\n"
              "#ifdef PURR_CLIENT_MEMO_OFF\n    (void)w; (void)kept; (void)hs; (void)again; (void)call; (void)parts; (void)rows;\n    return false;\n#else\n"
              "    if (again || !hs->memo || parts < 2u || rows < PURR_CLIENT_SPLIT_ROWS) return false;\n"
              "    const purr_jobs *pool = purr_loops_enter(NULL);\n    purr_loops_leave(pool);\n"
              "#ifndef PURR_CLIENT_PARTS_ALWAYS // (For tests: in parts, here in order where there's no pool)\n"
              "    if (!pool || pool->threads < 2u) return false;\n"
              "#endif\n"
              "    s->w = w;\n    s->kept = kept;\n    s->heaps = hs->heaps;\n    s->call = call;\n"
              "    s->on = kept->journal.on && !kept->journal.lost;\n"
              "#ifdef PURR_CLIENT_COUNTS\n    s->counting = purr_client_counting;\n#endif\n"
              "    s->parts = calloc(parts, sizeof *s->parts);\n    if (!s->parts) purr_out_of_memory();\n"
              "    s->room = parts;\n"
              "    for (uint32_t i = 0; i < parts; i++) s->parts[i].stage.memo = hs->memo;\n"
              "    return true;\n#endif\n}\n\n"
              "// A table chunk's parts, its columns written since (`moved`, as purr_client_span_written says, or NULL)\n"
              "PURR_HELPER void purr_client_parts_add(purr_client_parts *s, const uint32_t archetype, const uint32_t chunk, const uint32_t pieces,\n"
              "                                      const bool *moved, const uint32_t columns)\n{\n"
              "    for (uint32_t from = 0; from < pieces && s->count < s->room; from += PURR_CLIENT_PART_PIECES) {\n"
              "        purr_client_part *part = &s->parts[s->count++];\n"
              "        part->archetype = archetype;\n        part->chunk = chunk;\n        part->from = from;\n"
              "        part->to = pieces - from < PURR_CLIENT_PART_PIECES ? pieces : from + PURR_CLIENT_PART_PIECES;\n"
              "        part->moved = moved != NULL;\n"
              "        if (moved) memcpy(part->written, moved, columns * sizeof *moved);\n    }\n}\n\n"
              "PURR_HELPER uint32_t purr_client_part_count(const uint32_t pieces)\n{\n"
              "    return (pieces + PURR_CLIENT_PART_PIECES - 1u) / PURR_CLIENT_PART_PIECES;\n}\n\n"
              "// A table chunk's parts done, in order: what they noted after what's noted already, their stages into the memo\n"
              "PURR_HELPER void purr_client_parts_take(purr_client_parts *s, const uint32_t archetype, const uint32_t chunk, purr_client_noted *noted,\n"
              "                                       purr_client_memo *memo, bool *roots)\n{\n"
              "    for (; s->taken < s->count && s->parts[s->taken].archetype == archetype && s->parts[s->taken].chunk == chunk; s->taken++) {\n"
              "        purr_client_part *part = &s->parts[s->taken];\n"
              "        purr_client_noted_add(noted, &part->noted);\n"
              "        free(part->noted.items);\n        part->noted = (purr_client_noted){0};\n"
              "        purr_client_stage_merge(memo, &part->stage);\n"
              "        if (part->roots) *roots = true;\n    }\n}\n\n"
              "PURR_HELPER void purr_client_parts_end(purr_client_parts *s)\n{\n"
              "    for (uint32_t i = 0; i < s->count; i++) {\n"
              "        free(s->parts[i].noted.items); // (Taken already)\n        free(s->parts[i].added.items);\n    }\n"
              "    for (uint32_t i = 0; i < s->spare_count; i++) {\n        free(s->spares[i].sums);\n        free(s->spares[i].touched);\n    }\n"
              "    free(s->spares);\n    free(s->parts);\n    memset(s, 0, sizeof *s);\n}\n\n");
    // Who may have what, and then each piece's routing, a part at a time on the pool's threads (the parts of the
    // rows' part, which are done and taken: a part's pieces' audiences and routes are its own to work out)
    sb_put(o, "PURR_HELPER purr_client_route_scratch purr_client_spare_take(purr_client_parts *s)\n{\n"
              "    while (__atomic_exchange_n(&s->spare_lock, 1u, __ATOMIC_ACQUIRE)) {\n    }\n"
              "    purr_client_route_scratch r = {0};\n"
              "    if (s->spare_count) r = s->spares[--s->spare_count];\n"
              "    __atomic_store_n(&s->spare_lock, 0u, __ATOMIC_RELEASE);\n"
              "    if (!r.sums) {\n"
              "        r.sums = calloc(PURR_GAME_PLAYERS, 2u * sizeof *r.sums);\n"
              "        r.touched = malloc(PURR_GAME_PLAYERS * sizeof *r.touched);\n"
              "        if (!r.sums || !r.touched) purr_out_of_memory();\n    }\n"
              "    return r;\n}\n\n"
              "PURR_HELPER void purr_client_spare_give(purr_client_parts *s, const purr_client_route_scratch r)\n{\n"
              "    while (__atomic_exchange_n(&s->spare_lock, 1u, __ATOMIC_ACQUIRE)) {\n    }\n"
              "    s->spares[s->spare_count++] = r; // (Room for one a part: never more are taken at once)\n"
              "    __atomic_store_n(&s->spare_lock, 0u, __ATOMIC_RELEASE);\n}\n\n"
              "static void purr_client_part_seen(void *context, const uint32_t task)\n{\n"
              "    purr_client_parts *s = context;\n"
              "    purr_client_part *part = &s->parts[task];\n"
              "    const purr_world *w = s->w;\n"
              "    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);\n"
              "    purr_visibility_walk walk = {0};\n    purr_map_view_none(&walk.groups);\n"
              "    part->added.on = s->on;\n"
              "    const purr_client_route_scratch scratch = purr_client_spare_take(s);\n"
              "    switch (part->archetype) {\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    case %du:\n"
                     "        purr_client_seen_chunk%d(w, s->kept, &part->added, s->client, s->any_hidden, s->everyone, s->groups_changed, s->call, part->chunk,\n"
                     "                                 part->from, part->to, &walk);\n"
                     "        purr_client_route_chunk%d(w, s->kept, s->client, s->any_hidden, part->chunk, part->from, part->to, scratch.sums, scratch.touched);\n"
                     "        break;\n",
                  (unsigned)a, a, a);
    }
    sb_put(o, "    default: break;\n    }\n"
              "    purr_client_spare_give(s, scratch);\n}\n\n"
              "PURR_HELPER void purr_client_parts_seen(purr_client_parts *s, const bool client, const bool any_hidden, const bool everyone, const bool groups_changed)\n{\n"
              "    s->client = client;\n    s->any_hidden = any_hidden;\n    s->everyone = everyone;\n    s->groups_changed = groups_changed;\n"
              "    s->spares = calloc(s->count ? s->count : 1u, sizeof *s->spares);\n    if (!s->spares) purr_out_of_memory();\n"
              "    s->taken = 0;\n"
              "    purr_parallel_for(s->count, purr_client_part_seen, s, (uint64_t)1u << 40);\n}\n\n"
              "// A table chunk's parts' rows whose audiences moved, in order, after those added already\n"
              "PURR_HELPER void purr_client_parts_take_seen(purr_client_parts *s, const uint32_t archetype, const uint32_t chunk, purr_client_added *added)\n{\n"
              "    for (; s->taken < s->count && s->parts[s->taken].archetype == archetype && s->parts[s->taken].chunk == chunk; s->taken++) {\n"
              "        purr_client_part *part = &s->parts[s->taken];\n"
              "        purr_client_added_append(added, &part->added);\n"
              "        free(part->added.items);\n        part->added = (purr_client_added){0};\n    }\n}\n\n");
    gen_client_check_digest(g, deniable, masked);
}

// The rows' part of purr_game_client_hashes for a game whose values hold anything in the heap: declares, for each
// archetype `a`, rows<a>, audience<a>, has<a> and, where some component can be denied, denied<a> and terms<a> (every
// component's term, the archetype's parts a row), as the loops after it read them, and the input slots' audiences.
// In scope: w, hs, client, kept (a purr_client_kept), again. `deniable` and `parts` are scratch the size of the
// program's components.
static void gen_client_hash_rows(gen *g, int *deniable, int *parts)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    int most_columns = 1, most_parts = 1;
    client_rows_scratch(g, parts, &most_columns, &most_parts);
    const bool masked = client_changes_masked(prog);
    // What changed is written down for the repairs: by a server's check with its world's memo
    sb_put(o, "    purr_client_journal *const journal = &kept->journal;\n"
              "    const bool journaling = !own && !client && !again;\n"
              "    purr_client_journal_begin(journal, journaling, 0u");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (!arch_local(g, a)) sb_printf(o, " + (uint64_t)w->%s.count", arch_name(g, a));
    }
    sb_put(o, ");\n");
    sb_printf(o, "    // Each entity's hash and what it has: again only for what changed\n"
                 "    const uint32_t call = ++kept->call;\n    (void)call;\n"
                 "    // Which pages changed since the check before (the pieces go by it)\n"
                 "#ifndef PURR_CLIENT_MEMO_OFF\n    PURR_CLIENT_TIMED(15, purr_client_walk(kept, hs->heaps, &w->entities));\n#endif\n"
                 "    purr_client_gathered reached = kept->scratch_reached, slots = kept->scratch_slots, store = kept->scratch_store;\n"
                 "    reached.count = slots.count = store.count = 0;\n"
                 "    // A scene's root came, went, or has another Visibility: every entity of its scene goes by its group\n"
                 "    bool roots_fresh = false;\n"
                 "    bool written[%d]; // For each column of a table chunk: written since its pieces were read\n"
                 "    uint32_t part_count = 0;\n    uint64_t check_rows = 0;\n",
              most_columns);
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        const int n = client_deniable(g, a, deniable);
        const int m = arch_parts(g, a, parts);
        const char *table = arch_name(g, a);
        const char *columns = arch_columns(g, a);
        sb_printf(o, "    const uint32_t rows%d = w->%s.count;\n"
                     "    purr_client_rows *const kept%d = &kept->rows[%d];\n"
                     "    purr_client_rows_room(kept%d, rows%d, w->%s.chunks, %du, %du);\n"
                     "    Audience *const audience%d = kept%d->audience;\n    uint64_t *const has%d = kept%d->has;\n"
                     "    uint64_t *const terms%d = kept%d->terms;\n    (void)audience%d;\n    (void)has%d;\n    (void)terms%d;\n",
                  a, table, a, a, a, a, table, (unsigned)(m ? m : 1), (unsigned)n, a, a, a, a, a, a, a, a, a);
        if (n) sb_printf(o, "    Audience *const denied%d = kept%d->denied;\n    (void)denied%d;\n", a, a, a);
        // (Room for each table chunk's pieces before any is read: a part's pieces are where they are)
        sb_printf(o, "    for (uint32_t chunk = 0; chunk < w->%s.chunks; chunk++)\n"
                     "        part_count += purr_client_part_count(purr_client_span_pieces(&kept%d->spans[chunk], purr_table_rows(&w->%s, (%s)->shift, chunk)));\n"
                     "    check_rows += rows%d;\n",
                  table, a, table, columns, a);
    }
    sb_put(o, "    // The rows: on the pool's threads in parts where there are enough of them, else here, a table chunk after another\n"
              "    purr_client_parts split;\n"
              "    const bool parted = purr_client_parts_begin(&split, w, kept, hs, again, call, part_count, check_rows);\n"
              "    if (parted) {\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        const char *table = arch_name(g, a);
        const char *columns = arch_columns(g, a);
        sb_printf(o, "        for (uint32_t chunk = 0; chunk < w->%s.chunks; chunk++) {\n"
                     "            purr_client_span *span = &kept%d->spans[chunk];\n"
                     "            const uint32_t here = purr_table_rows(&w->%s, (%s)->shift, chunk);\n"
                     "            const bool moved = purr_client_span_written(span, &w->%s, %s, chunk, here, written);\n"
                     "            purr_client_parts_add(&split, %du, chunk, purr_client_span_pieces(span, here), moved ? written : NULL, (%s)->count);\n"
                     "        }\n",
                  table, a, table, columns, table, columns, (unsigned)a, columns);
    }
    sb_put(o, "        // (Work enough for the pool's threads, whatever was measured: the parts are a check's whole rows)\n"
              "        purr_parallel_for(split.count, purr_client_part_work, &split, (uint64_t)1u << 40);\n"
              "    }\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        const char *table = arch_name(g, a);
        const char *columns = arch_columns(g, a);
        const bool root = arch_scene_root(g, a);
        sb_printf(o, "    {\n        purr_client_noted noted = purr_client_noted_of(journal);\n"
                     "        for (uint32_t chunk = 0; chunk < w->%s.chunks; chunk++) {\n"
                     "            purr_client_span *span = &kept%d->spans[chunk];\n"
                     "            const uint32_t here = purr_table_rows(&w->%s, (%s)->shift, chunk), pieces = purr_client_span_pieces(span, here);\n"
                     "            if (parted) purr_client_parts_take(&split, %du, chunk, &noted, hs->memo, &roots_fresh);\n"
                     "            else {\n"
                     "                // (The chunk's columns first: where none was written, its pieces are kept by their pages alone)\n"
                     "                const bool *const moved = !again && purr_client_span_written(span, &w->%s, %s, chunk, here, written) ? written : NULL;\n"
                     "                purr_client_rows_chunk%d(w, kept, hs, &noted, again, call, chunk, moved, 0u, pieces, &reached, &slots, &store, &roots_fresh);\n"
                     "            }\n"
                     "            purr_client_span_kept(span, &w->%s, %s, chunk, here, pieces);\n"
                     "        }\n"
                     "        purr_client_noted_back(journal, &noted);\n    }\n",
                  table, a, table, columns, (unsigned)a, table, columns, a, table, columns);
        // What's kept of rows and chunks past the table's end now is nothing: they were worked out under groups no call
        // since has looked at, and a table that grows again reads them afresh
        sb_printf(o, "    for (uint32_t chunk = w->%s.chunks; chunk < kept%d->span_room; chunk++) purr_client_span_forget(&kept%d->spans[chunk]);\n"
                     "    for (uint32_t row = rows%d; row < kept%d->was && row < kept%d->room; row++) {\n",
                  table, a, a, a, a, a);
        if (root) sb_printf(o, "        if (kept%d->flags[row]) roots_fresh = true;\n", a);
        if (masked) sb_printf(o, "        if (kept%d->flags[row]) purr_client_journal_row(journal, %du, row, 0u, true, PURR_CLIENT_WAS(kept%d, row));\n", a, a, a);
        else sb_printf(o, "        if (kept%d->flags[row]) purr_client_journal_row(journal, %du, row, 0u, true);\n", a, a);
        sb_printf(o, "        kept%d->flags[row] = 0;\n    }\n"
                     "    kept%d->was = rows%d;\n", a, a, a);
    }
    sb_put(o, "    kept->scratch_reached = reached;\n    kept->scratch_slots = slots;\n    kept->scratch_store = store;\n    PURR_CLIENT_MARK(1);\n"
              "    // Who may have what: again for the rows that changed, for the rows whose groups' audiences changed, and for every\n"
              "    // row when a scene's root came, went or has another Visibility\n"
              "    const bool any_hidden = client && purr_visibility_client_any_hidden(w);\n"
              "    hs->reached = 0;\n    hs->floor = 0;\n    hs->poisoned = false;\n"
              "    purr_client_reach_list(hs, w->purr_visibility_state.groups.entries);\n"
              "    purr_client_reach_list(hs, w->purr_visibility_state.groups.index);\n"
              "    uint64_t directory = purr_client_mix((uint64_t)w->purr_visibility_state.groups.entries.at\n"
              "        ^ (uint64_t)w->purr_visibility_state.groups.index.at * 0x9e3779b97f4a7c15ull ^ w->purr_visibility_state.groups.live);\n"
              "    for (uint32_t i = 0; i < hs->reached; i++) {\n"
              "        uint32_t size = 0;\n        uint64_t hash = 0;\n"
              "        (void)purr_client_place_hash(hs->heaps, purr_client_key_place(hs->reach[i].key), &size, &hash);\n"
              "        directory = purr_client_mix(directory ^ hash ^ size) + hs->reach[i].key;\n    }\n"
              "    const bool groups_changed = !kept->any || directory != kept->directory;\n"
              "    bool everyone = again || !kept->any || hs->poisoned || roots_fresh;\n"
              "    if (groups_changed) purr_client_groups_diff(kept, w, hs->heaps);\n"
              "    kept->directory = directory;\n    kept->any = true;\n    kept->tick = (uint32_t)w->Time.tick;\n"
              "    PURR_CLIENT_MARK(2);\n"
              "    purr_visibility_walk walk = {0};\n    purr_map_view_none(&walk.groups);\n"
              "    // (In parts, each piece's routing too: what its rows add to each player's sum, which goes by their audiences)\n"
              "    if (parted) purr_client_parts_seen(&split, client, any_hidden, everyone, groups_changed);\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        const char *table = arch_name(g, a);
        sb_printf(o, "    {\n        purr_client_added added = purr_client_added_of(journal);\n"
                     "        for (uint32_t chunk = 0; chunk < w->%s.chunks; chunk++) {\n"
                     "            if (parted) purr_client_parts_take_seen(&split, %du, chunk, &added);\n"
                     "            else purr_client_seen_chunk%d(w, kept, &added, client, any_hidden, everyone, groups_changed, call, chunk, 0u,\n"
                     "                                         purr_client_span_pieces(&kept%d->spans[chunk], purr_table_rows(&w->%s, (%s)->shift, chunk)), &walk);\n"
                     "        }\n"
                     "        purr_client_added_back(journal, &added);\n    }\n",
                  table, (unsigned)a, a, a, table, arch_columns(g, a));
    }
    // The rows written down as their terms were worked out, now that who may have each is: the players each could be
    // another for. Then the check is a node of the journal, by the world's hash
    sb_put(o, "    for (uint32_t i = 0; journal->on && !journal->lost && i < journal->pending_count; i++) {\n"
              "        const purr_client_pending *c = &journal->pending[i];\n        switch (c->archetype) {\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        const int n = client_deniable(g, a, deniable);
        sb_printf(o, "        case %d: {\n", a);
        if (masked) {
            sb_printf(o, "            const bool here = c->row < rows%d && (kept%d->flags[c->row] & PURR_CLIENT_SEEN);\n"
                         "            const Audience now = here ? audience%d[c->row] : (Audience){0};\n"
                         "            Audience who = c->whole ? purr_client_audience_or(c->was, now) : purr_client_audience_xor(c->was, now);\n",
                      a, a, a);
            // (A term that moved is another's who may have that component, and nobody else's)
            for (int k = 0; k < n; k++) {
                sb_printf(o, "            if (here && (c->parts >> %d & 1u)) who = purr_client_audience_or(who, denied%d[c->row * %du + %du]);\n",
                          k, a, (unsigned)n, (unsigned)k);
            }
            sb_printf(o, "            if (purr_client_audience_any(who)) purr_client_journal_add(journal, %du, c->row, who);\n", a);
        } else sb_printf(o, "            purr_client_journal_add(journal, %du, c->row);\n", a);
        sb_put(o, "            break;\n        }\n");
    }
    sb_put(o, "        default: break;\n        }\n    }\n"
              "    if (journaling) {\n        uint64_t node;\n        PURR_CLIENT_TIMED(14, node = world_hash ? *world_hash : purr_world_hash(w));\n"
              "#ifdef PURR_CLIENT_SPANS_CHECK\n"
              "        if (world_hash && node != purr_world_hash(w)) {\n"
              "            fprintf(stderr, \"purr: the projection journal was given another world's hash\\n\");\n"
              "            abort();\n        }\n#endif\n"
              "        purr_client_journal_end(journal, node);\n    }\n"
              "    PURR_CLIENT_MARK(3);\n");
    if (!prog->input) return;
    // Each input slot's audience: every row's, which are kept, so this only reads them (skipped on a client, which takes all)
    sb_put(o, "    if (!client) {\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        gen_input_walk(g, a, "slot_", true);
    }
    sb_put(o, "    }\n");
}

// What the routing loop subtracts for a component denied a recipient: its term, as the rows' part keeps it. `k` is its
// place among the archetype's deniable components; the term's place among all its components is found here.
static int client_part_of(const gen *g, const int a, const int component)
{
    int t = 0;
    for (int c = 0; c < component; c++) t += arch_stores(g, a, c);
    return t;
}
