// Which systems in the tick can run at the same time, and why the others
// wait: the schedule the tick's threads follow (purr/jobs.h), shown in editors
// (above each system, and on hover) and by `purrc --schedule`.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ast.h"
#include "made.h"
#include "say.h"
#include "schedule_text.h"

// How many of a system's waits through others, and of the systems it can run
// alongside, the analysis lists by name: a big game has thousands of each, and
// it counts the rest (decl.waits_unlisted, decl.alongside_count).
#define SCHEDULE_LISTED 32

#define ARCH_WORDS ((MAX_ARCHETYPES + 63) / 64)

// The archetypes a system runs on, as a bitset.
typedef struct arch_set {
    uint64_t words[ARCH_WORDS];
} arch_set;

// The archetypes whose entities a system can run for: those its filters admit,
// the components it needs that aren't sparse there and none it excludes, and
// the sparse ones it needs among what those entities can have (program.possible).
static arch_set archetypes_of(const program *prog, const decl *sys)
{
    arch_set set = {{0}};
    const comp_mask need = mask_andnot(sys->need_mask, prog->sparse_mask);
    const comp_mask without = mask_andnot(sys->without_mask, prog->sparse_mask);
    const comp_mask sparse_need = mask_and(sys->need_mask, prog->sparse_mask);
    for (int a = 0; a < prog->archetypes.count && a < MAX_ARCHETYPES; a++) {
        const comp_mask mask = prog->archetypes.items[a];
        if (prog->archetype_local.items[a] != sys->entity_local) continue; // Another world's
        if (mask_subset(need, mask) && !mask_intersects(mask, without) && mask_subset(sparse_need, prog->possible.items[a])) {
            set.words[a / 64] |= (uint64_t)1 << (a % 64);
        }
    }
    return set;
}

static bool share_archetypes(const arch_set *a, const arch_set *b)
{
    for (int i = 0; i < ARCH_WORDS; i++) {
        if (a->words[i] & b->words[i]) return true;
    }
    return false;
}

// Whether two systems can be at the same rows: they share an archetype. A
// sparse component one needs and the other excludes keeps them off the same
// entity, but not off the same pages, as it's the row's, not the archetype's:
// both go through the archetype's chunks, and a page of a chunk that a
// snapshot shares is replaced by whoever writes it (purr_table_lanes_begin),
// which loses what the other wrote there meanwhile. So those wait for each
// other like any two that write the same component.
static bool can_meet(const arch_set *sa, const arch_set *sb)
{
    return share_archetypes(sa, sb);
}

static bool add_conflict(system_wait *w, const conflict_kind kind)
{
    const conflict c = {NULL, kind, NULL, 0, NULL};
    if (w) vec_push(w->conflicts, c);
    return true;
}

int parallel_loops(const stmt *s)
{
    if (!s) return 0;
    if (s->kind == S_PARALLEL || (s->kind == S_FOREACH && s->value->type.kind == TY_GRID && s->parallel)) return 1;
    int count = 0;
    for (int i = 0; i < s->stmts.count; i++) count += parallel_loops(s->stmts.items[i]);
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) count += parallel_loops(s->cases.items[i].body.items[k]);
    }
    return count + parallel_loops(s->init) + parallel_loops(s->step) + parallel_loops(s->then_stmt)
         + parallel_loops(s->else_stmt);
}

// ---------------------------------------------------------------------------
// The schedule narrowed by typed references
//
// A call through the World was every entity's. One through an Entity<T> is of an entity that has a T as the call
// runs: generated code looks the entity's place up and asks whether its archetype holds T, or its row has the
// sparse T, before it touches the component (purr_get_<U>_through_<T> and the rest; check.c, note_through), and
// where it doesn't ask, the entity is known to have it (known_to_have) or every archetype that stores the
// component stores T. Nothing moves an entity to another archetype, or gives a row a sparse component, while
// systems run: Add, Remove, Spawn and Destroy are commands of the tick's end. So for the whole of a system's run
// such a call can only touch the component's lanes in the archetypes that hold both, which is a set the compiler
// knows (world_reach.where). The schedule holds the call against the systems that reach those archetypes, as it
// holds a parameter against the systems that run for the same ones, and no others: a table's pages are a chunk's
// and a column's, so two systems in different archetypes share none.

// program.holders, worked out once for all that's asked of it: a set of components a game has more than a few of
// is in the arena (comp_mask), so putting two of them together for each question would keep gigabytes of them
static void settle_holders(program *prog)
{
    prog->holders = NULL;
    if (prog->archetypes.count > MAX_ARCHETYPES || prog->possible.count < prog->archetypes.count) return;
    const size_t bytes = sizeof(uint64_t) * MAX_COMPONENTS * ARCH_WORDS;
    uint64_t *holders = arena_alloc(bytes);
    memset(holders, 0, bytes);
    for (int a = 0; a < prog->archetypes.count; a++) {
        const comp_mask *has[2] = {&prog->archetypes.items[a], &prog->possible.items[a]};
        for (int k = 0; k < 2; k++) {
            const uint64_t *words = mask_words(has[k]);
            for (int w = 0; w < has[k]->words; w++) {
                for (uint64_t left = words[w]; left; left &= left - 1u) {
                    const size_t component = (size_t)w * 64u + (size_t)__builtin_ctzll(left);
                    holders[component * ARCH_WORDS + (size_t)a / 64u] |= (uint64_t)1 << (a % 64);
                }
            }
        }
    }
    prog->holders = holders;
}

static const uint64_t *holders_of(const program *prog, const int component)
{
    return prog->holders + (size_t)component * ARCH_WORDS;
}

// The archetypes that hold every one of these components: all of them where there are none
static arch_set holders_of_all(const program *prog, const comp_mask *components)
{
    arch_set all;
    memset(&all, 0xFF, sizeof all);
    const uint64_t *words = mask_words(components);
    for (int w = 0; w < components->words; w++) {
        for (uint64_t left = words[w]; left; left &= left - 1u) {
            const uint64_t *holders = holders_of(prog, w * 64 + __builtin_ctzll(left));
            for (int i = 0; i < ARCH_WORDS; i++) all.words[i] &= holders[i];
        }
    }
    return all;
}

// The archetypes whose entities a use's calls can be of: those that hold the component and, for one of the
// reach's `needs`, every component of it (a sparse one among what the archetype's entities can have). NULL
// where the calls can be of any entity, or there are none.
static const uint64_t *reach_archetypes(const program *prog, const decl *component, const world_reach *reach)
{
    if (!reach->any || reach->every || (!reach->needs.count && !reach->above.count) || component->index < 0) return NULL;
    if (!prog->holders) return NULL;
    // Some call reads the Transforms above its entity (world_reach.above): those of the archetypes that can be
    // above an entity its reference can name, where who can be above whom is all known and the build's worlds
    // are held to it (program.above, program.above_settled; check.c, settle_position_typed). Any entity's else.
    if (reach->above.count && (!prog->above || !prog->above_settled)) return NULL;
    arch_set *set = arena_alloc(sizeof *set);
    memset(set, 0, sizeof *set);
    for (int k = 0; k < reach->needs.count; k++) {
        const arch_set in = holders_of_all(prog, &reach->needs.items[k]);
        for (int i = 0; i < ARCH_WORDS; i++) set->words[i] |= in.words[i];
    }
    for (int k = 0; k < reach->above.count; k++) { // (An entity with no Transform of its own has those above it all the same)
        const arch_set under = holders_of_all(prog, &reach->above.items[k]);
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (!(under.words[a / 64] >> (a % 64) & 1u) || prog->archetype_local.items[a]) continue;
            const uint64_t *above = prog->above + (size_t)a * ARCH_WORDS;
            for (int i = 0; i < ARCH_WORDS; i++) set->words[i] |= above[i];
        }
    }
    bool all = true;
    const uint64_t *holders = holders_of(prog, component->index);
    for (int i = 0; i < ARCH_WORDS; i++) {
        set->words[i] &= holders[i]; // (What is above an entity and holds no such component has none to read)
        all &= set->words[i] == holders[i];
    }
    // (Every entity that has the component: an Entity<Health>'s Health. Any entity's, as it was said.)
    return all ? NULL : set->words;
}

static bool bits_meet(const uint64_t *a, const uint64_t *b)
{
    for (int i = 0; i < ARCH_WORDS; i++) {
        if (a[i] & b[i]) return true;
    }
    return false;
}

static bool bits_within(const uint64_t *a, const uint64_t *b)
{
    for (int i = 0; i < ARCH_WORDS; i++) {
        if (a[i] & ~b[i]) return false;
    }
    return true;
}

// A reach's `needs` for what is said of them, or its `above`: each as its components, a NULL after each and one
// more at the end
static const decl *const *reach_kinds(const program *prog, const world_reach *reach, const bool above)
{
    const comp_mask *needs = above ? reach->above.items : reach->needs.items;
    const int lists = above ? reach->above.count : reach->needs.count;
    size_t count = 1;
    for (int k = 0; k < lists; k++) {
        for (int i = 0; i < prog->components.count; i++) count += mask_has(needs[k], i);
        count++;
    }
    const decl **kinds = arena_alloc(sizeof(*kinds) * count);
    size_t at = 0;
    for (int k = 0; k < lists; k++) {
        for (int i = 0; i < prog->components.count; i++) {
            if (mask_has(needs[k], i)) kinds[at++] = prog->components.items[i];
        }
        kinds[at++] = NULL;
    }
    kinds[at] = NULL;
    return kinds;
}

// A component a reference could say its entity has, 'Entity<T>', so that a call of `component` through it is of
// no entity in `others`: the T the most archetypes that hold the component have, of those none of which is in
// `others`. NULL where there's none: every entity that has the component is one of `others`, or can be. `code`
// is whose references they are: a package's code can say its own package's components and no game's.
static const decl *typed_apart(const program *prog, const decl *code, const decl *component, const uint64_t *others)
{
    if (component->index < 0 || !prog->holders) return NULL;
    const char *package = code->unit && code->unit->src ? code->unit->src->package : NULL;
    const uint64_t *holders = holders_of(prog, component->index);
    const decl *best = NULL;
    int most = 0;
    for (int t = 0; t < prog->components.count; t++) {
        const decl *of = prog->components.items[t];
        if (of == component || of->index != t || of->builtin || of->is_scene || of->is_local != component->is_local) continue;
        const char *home = of->unit && of->unit->src ? of->unit->src->package : NULL;
        if (package && (!home || strcmp(home, package) != 0)) continue;
        const uint64_t *with = holders_of(prog, t);
        int count = 0;
        bool reached = false;
        for (int i = 0; i < ARCH_WORDS && !reached; i++) {
            const uint64_t both = holders[i] & with[i];
            reached = (both & others[i]) != 0;
            count += __builtin_popcountll(both);
        }
        if (!reached && count > most) {
            most = count;
            best = of;
        }
    }
    return best;
}

// Whether a use is held to the archetypes its references say, some of it at least: all it has is calls through
// the World (a query reads every row it can, and position the entities above: world_use.above)
static bool world_use_narrowed(const world_use *u)
{
    if (!u->through_world || u->query_read || u->above || (u->writes && !u->writes_of.any)) return false;
    return (u->reads.any && u->reads.where) || (u->writes_of.any && u->writes_of.where);
}

// ...and all of it, to archetypes the system doesn't run for: no call of it through the World is of a row of
// the system's own
bool world_use_apart(const world_use *u)
{
    if (!world_use_narrowed(u)) return false;
    if (u->reads.any && (!u->reads.where || u->reads.own)) return false;
    return !u->writes_of.any || (u->writes_of.where && !u->writes_of.own);
}

// Whether a use's calls are of any entity only because their references are plain ones, `Entity`: one that
// said what its entity has would narrow them. (Not one that reads the Transforms above an entity.)
static bool world_use_plain(const world_use *u)
{
    if (!u->through_world || u->query_read || u->above || (!u->reads.any && !u->writes_of.any)) return false;
    if (u->reads.any && (!u->reads.every || u->reads.beyond)) return false;
    return !u->writes_of.any || (u->writes_of.every && !u->writes_of.beyond);
}

// Each use's reaches as archetypes, once those are known: of every system, view and handler, and of every
// function, whose own say what a system that reaches it puts off (gather_codegen.inc)
static void settle_reaches(program *prog)
{
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        for (int k = -1; k < d->methods.count; k++) {
            decl *code = k < 0 ? d : d->methods.items[k];
            if (!code->world_uses.count) continue;
            const bool runs = code->kind == DECL_SYSTEM;
            const arch_set own = runs ? archetypes_of(prog, code) : (arch_set){{0}};
            for (int j = 0; j < code->world_uses.count; j++) {
                world_use *u = &code->world_uses.items[j];
                world_reach *sides[2] = {&u->reads, &u->writes_of};
                for (int s = 0; s < 2; s++) {
                    sides[s]->where = reach_archetypes(prog, u->component, sides[s]);
                    sides[s]->own = sides[s]->where ? runs && bits_meet(sides[s]->where, own.words) : sides[s]->any;
                    sides[s]->said = sides[s]->where ? reach_kinds(prog, sides[s], false) : NULL;
                    sides[s]->said_above = sides[s]->where ? reach_kinds(prog, sides[s], true) : NULL;
                }
                u->read_unwritten = u->writes && u->reads.where && u->writes_of.where && !bits_meet(u->reads.where, u->writes_of.where);
                u->typed_own = runs && world_use_plain(u) ? typed_apart(prog, code, u->component, own.words) : NULL;
            }
        }
    }
}

#include "held_reads.inc"

// The components some code holds a changed copy of while it, or what it calls, reads that component of any entity
// through the World: a `mut` parameter of a system's or a handler's, or an Edit's block
static void find_world_held(const program *prog)
{
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        for (int k = -1; k < d->methods.count; k++) {
            const decl *code = k < 0 ? d : d->methods.items[k];
            for (int j = 0; j < code->world_uses.count; j++) {
                const world_use *u = &code->world_uses.items[j];
                if (!u->through_world || !u->takes_value) continue;
                if (u->component->above_read && !u->others && code->kind == DECL_SYSTEM && !u->writes) continue; // (Its own entity's position alone)
                bool held = u->writes && u->component->world_edit_used;
                for (int n = 0; n < code->params.count; n++) {
                    param *p = &code->params.items[n];
                    if (p->type.kind != TY_COMPONENT || p->mode != PARAM_MUT || p->type.decl != u->component || world_use_apart(u)) continue;
                    if (code->kind == DECL_SYSTEM && !code->is_async) {
                        p->held_late = reads_after_change(code, u->component);
                        held = held || p->held_late;
                    } else held = held || code->is_async;
                }
                if (held) u->component->world_held = true;
            }
        }
    }
}

bool world_reads_what_it_writes(const decl *code, const decl *component)
{
    for (int i = 0; i < code->world_uses.count; i++) {
        const world_use *u = &code->world_uses.items[i];
        if (u->component == component) return u->writes && !u->read_unwritten;
    }
    return false;
}

const world_use *world_reads_own_writes(const decl *sys)
{
    for (int i = 0; i < sys->world_uses.count; i++) {
        const world_use *u = &sys->world_uses.items[i];
        if (sys->row_scales && u->above_by) continue; // The scales above its entities, which none of its rows writes
        // All it reads of others' is what position of its own entities reads, the Transforms above them, or what
        // world.ParentToWorld(this) does, which is the same walk (world_use.above_by), and none of its entities
        // can be above another (world_use.above; check.c, settle_position_above): no row it reads through its
        // World is one it writes
        if (u->above && !u->above_own) continue;
        // Every call of it through its World is through a reference that says what its entity has, and no entity
        // the system runs for has that: the same (world_reach.own)
        if (world_use_apart(u)) continue;
        for (int k = 0; k < sys->params.count; k++) {
            const param *q = &sys->params.items[k];
            if (q->type.kind == TY_COMPONENT && q->mode == PARAM_MUT && q->type.decl == u->component) return u;
        }
    }
    return NULL;
}

// Direct system effects are not the routine-capability `acts` summary. Every
// modelled queued effect must commit sources in logical identity order.
static bool queued_stmt(const stmt *s);
static bool queued_expr(const expr *e)
{
    if (!e) return false;
    switch (e->call) {
    case CALL_SPAWN: case CALL_ADD: case CALL_REMOVE: case CALL_DESTROY:
    case CALL_PARENT: case CALL_SEND: case CALL_LOAD: case CALL_UNLOAD: case CALL_FINISH: case CALL_JOIN_AGAIN: case CALL_KEEP: case CALL_MOVE_SCENE: case CALL_SNAP: return true;
    default: break;
    }
    if (e->method && !e->method->is_extern && e->method->acts[0]) return true;
    if (queued_expr(e->object) || queued_expr(e->lhs) || queued_expr(e->rhs) || queued_expr(e->cond)) return true;
    for (int i = 0; i < e->args.count; i++) if (queued_expr(e->args.items[i])) return true;
    for (int i = 0; i < e->inits.count; i++) if (queued_expr(e->inits.items[i].value)) return true;
    return queued_stmt(e->block);
}
static bool queued_stmt(const stmt *s)
{
    if (!s) return false;
    if (queued_expr(s->cond) || queued_expr(s->value) || queued_expr(s->target)
        || queued_stmt(s->init) || queued_stmt(s->step) || queued_stmt(s->then_stmt) || queued_stmt(s->else_stmt)) return true;
    for (int i = 0; i < s->stmts.count; i++) if (queued_stmt(s->stmts.items[i])) return true;
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].labels.count; k++) if (queued_expr(s->cases.items[i].labels.items[k])) return true;
        for (int k = 0; k < s->cases.items[i].body.count; k++) if (queued_stmt(s->cases.items[i].body.items[k])) return true;
    }
    return false;
}

// Whether all a system changes of the match's own heap is visibility groups' audiences its own code sets, which its
// rows log in runs (visibility_match in visibility_check.inc)
bool system_logs_groups(const decl *sys)
{
    return sys->sets_groups && !sys->match_heap_written;
}

// What keeps a system that changes text, lists or grids from doing it in runs
// (purr/heap.h, A heap in runs), each run's blocks in a heap of its own: an
// owner in the match's one heap (C can write it, or the game has shards),
// which has no runs. NULL when nothing does. (A grid moves whole into the
// heap of the run that adds a chunk to it: purr/grid.h.) The match's own heap
// doesn't, where all the system changes of it is the visibility groups'
// audiences it sets: its rows log them (system_logs_groups).
static const decl *heap_keeps_order(const decl *sys)
{
    static const decl match_heap = {0}; // The match's own, when no owner is named
    for (int i = 0; i < sys->heap_owners.count; i++) {
        const decl *owner = sys->heap_owners.items[i];
        if (!owner && system_logs_groups(sys)) continue;
        if (!owner || !owner->heap_id) return owner ? owner : &match_heap;
    }
    return sys->heap_owners.count ? NULL : &match_heap;
}

// Whether a system's rows are independent of each other but for what they
// queue: no row reads or writes what another row writes.
static bool rows_independent(const decl *sys)
{
    if (sys->is_view || !sys->per_entity || sys->extern_system) return false;
    // (One that gathers changes its singletons, and their text and lists, from a log in its rows' order, on one
    // thread: nothing of its rows' own is in a heap)
    if (sys->writes_text && !sys->gathers && (sys->starts_tasks || heap_keeps_order(sys))) return false;
    if ((sys->task_access[0] | sys->task_access[1]) & 2u) return false;
    const bool object_runs = sys->objects_runs && !sys->gathers;
    if ((mask_any(sys->shared_allocs) || mask_any(sys->shared_rcs)) && !sys->gathers_shared_alloc && !object_runs) return false;
    if (mask_any(sys->shared_writes) && !sys->gathers_shared_store && !sys->objects_alone && !object_runs) return false;
    for (int i = 0; i < sys->params.count; i++) {
        const param *p = &sys->params.items[i];
        if (p->type.kind == TY_SINGLETON && p->mode == PARAM_MUT && !sys->gathers) return false;
    }
    // World.Set writes any entity's component; reading through World or a
    // query a component the system changes would read rows other threads change.
    // (One that gathers has every write through its World in its log, run once
    // its rows are done: decl.gathers_world)
    for (int i = 0; i < sys->world_uses.count; i++) {
        if (sys->world_uses.items[i].writes && !sys->gathers) return false;
    }
    return !world_reads_own_writes(sys);
}

static bool queues(const decl *sys)
{
    return sys->acts[0] || sys->spawns || sys->gathers || sys->gathers_shared_store || sys->gathers_shared_alloc || queued_stmt(sys->body);
}

bool system_splits(const decl *sys)
{
    return rows_independent(sys) && !queues(sys) && !sys->writes_text && !sys->objects_alone && !sys->objects_runs;
}

// A system whose rows are independent but queue changes (a Send, a Spawn, a
// Destroy) goes through its entities in identity order, so what it queues is
// in that order. Threads share that order out in runs, each run's queue its
// own, joined in the runs' order: the same queue as one thread makes. A
// spawn's identity is its row's entity and the place in the code, whatever
// ran before it. One that changes its rows' text or lists goes the same way,
// in runs that are the same however many threads there are, each run's blocks
// in a heap of its own (system_heap_runs). And so does one that changes its
// entities' own objects, whose rows have to go in that order as soon as two of
// them have the same one (objects_alone.inc). One that makes objects goes in
// those runs too, which say what number each gets.
bool system_splits_in_order(const decl *sys)
{
    return rows_independent(sys) && (queues(sys) || sys->writes_text || sys->objects_alone || sys->objects_runs);
}

// ...as its entities' own objects are changed on threads
bool system_objects_alone(const decl *sys)
{
    return sys->objects_alone && system_splits_in_order(sys);
}

// ...as it makes objects in runs (purr/store.h, A system's runs on threads), where its entities have enough to do
bool system_object_runs(const decl *sys)
{
    return sys->objects_runs && !sys->gathers && system_splits_in_order(sys);
}

bool system_heap_runs(const decl *sys)
{
    return sys->writes_text && !sys->gathers && system_splits_in_order(sys);
}

// One in runs whose rows queue nothing: no order but each run's own can tell, so its runs aren't shares of the
// order but each entity's own, by its identity (purr_entity_run in the generated C). An entity is then in the same
// run in every such system and tick, so its blocks stay in one run's heap, and the entities spawned last, which
// are the order's last and often the costly ones (chunks to make), are in every run, not in the last.
bool system_heap_runs_scattered(const decl *sys)
{
    return (system_heap_runs(sys) || system_object_runs(sys)) && !queues(sys);
}

// The components and singletons two systems both use, where at least one of
// them writes. Components only count if the systems can meet the same entity.
// What's the whole world's counts whatever entities they meet: changing its
// heap (reading it alongside is fine), and the entity IDs spawns hand out,
// which a system hands out as it runs unless it splits (its spawns get theirs
// once it's done, in the tick's order, without waiting), except for a system
// in C, which sees them. C is trusted, so calling it makes no system wait.
// The component or singleton a parameter reads or writes, or NULL.
static const decl *accessed(const param *p)
{
    if (p->mode != PARAM_READ && p->mode != PARAM_MUT) return NULL;
    return p->type.kind == TY_COMPONENT || p->type.kind == TY_SINGLETON ? p->type.decl : NULL;
}

// What a system reads or writes: a parameter's component or singleton, the
// entities' it runs for, or a component it reaches through its World
// (world.Get<Health>(e), Has and Set), which is every entity's. Or, of Transform,
// the entities' above the ones it runs for, where position of its own entities is
// all it reaches of others' (world_use.above): `above`, the archetypes those can
// be in, and then it isn't every entity's.
typedef struct access {
    const decl *data;
    bool writes;
    bool every;
    const uint64_t *above;
    // Where the system's code touches only some of it (system_param_bytes, system_query_bytes): the bytes of its
    // layout, and a bit a byte for those it can read and those it can write. A size of 0: all of it.
    int size;
    const uint64_t *reads, *written;
    // Through the World by references that say what their entity has: the archetypes it can be of
    // (world_reach.where), and then it isn't every entity's
    const uint64_t *where;
    // Every entity's because its references are plain ones (world_use_plain)
    bool plain;
    unsigned above_by; // Of `above`: how its code asks for them (world_use.above_by), for what a wait says
} access;

typedef struct access_list {
    access *items;
    int count;
    const arch_set *own; // The archetypes the system runs for
    const program *prog;
} access_list;

// An access with the bytes it touches, where those are known
static access access_of(const decl *data, const bool writes, const bool every, const data_bytes bytes)
{
    access a = {data, writes, every, NULL, 0, NULL, NULL};
    if (bytes.size <= 0 || !bytes.reads || !bytes.writes) return a;
    const size_t words = ((size_t)bytes.size + 63u) / 64u;
    uint64_t *reads = arena_alloc(sizeof(uint64_t) * words * 2u);
    uint64_t *written = reads + words;
    memset(reads, 0, sizeof(uint64_t) * words * 2u);
    bool any = false;
    for (int i = 0; i < bytes.size; i++) {
        if (bytes.reads[i]) reads[i >> 6] |= (uint64_t)1 << (i & 63);
        if (writes && bytes.writes[i]) written[i >> 6] |= (uint64_t)1 << (i & 63);
        any |= writes && bytes.writes[i];
    }
    a.writes = any; // One it takes `mut` and never writes only reads it
    a.size = bytes.size;
    a.reads = reads;
    a.written = written;
    return a;
}

// The bytes an access can write and read, 64 at a time: every one where it isn't known by bytes
static uint64_t written_word(const access *a, const size_t i)
{
    return a->size ? a->written[i] : a->writes ? ~(uint64_t)0 : 0;
}

static uint64_t read_word(const access *a, const size_t i)
{
    return a->size ? a->reads[i] : ~(uint64_t)0;
}

// Where two systems' accesses of the same data meet: the earlier's and the
// later's, one of which writes. False where no byte one writes is read or
// written by the other. With a `c`, what they meet over: both writing, or one
// writing what the other reads, and in which fields when that's not all of it.
static bool accesses_meet(const access *a, const access *b, conflict *c)
{
    if (!a->writes && !b->writes) return false;
    const conflict_kind whole = a->writes && b->writes ? CONFLICT_BOTH_WRITE : a->writes ? CONFLICT_EARLIER_WRITES : CONFLICT_EARLIER_READS;
    if ((!a->size && !b->size) || (a->size && b->size && a->size != b->size)) {
        if (c) *c = (conflict){(decl *)a->data, whole, NULL, 0, NULL};
        return true;
    }
    const int size = a->size ? a->size : b->size;
    const size_t words = ((size_t)size + 63u) / 64u;
    bool both = false, earlier_writes = false, earlier_reads = false;
    for (size_t i = 0; i < words; i++) {
        both |= (written_word(a, i) & written_word(b, i)) != 0;
        earlier_writes |= (written_word(a, i) & read_word(b, i)) != 0;
        earlier_reads |= (read_word(a, i) & written_word(b, i)) != 0;
        if (!c && (both || earlier_writes || earlier_reads)) return true;
    }
    if (!both && !earlier_writes && !earlier_reads) return false;
    const conflict_kind kind = both ? CONFLICT_BOTH_WRITE : earlier_writes ? CONFLICT_EARLIER_WRITES : CONFLICT_EARLIER_READS;
    *c = (conflict){(decl *)a->data, kind, NULL, 0, NULL};
    // The fields they meet in, by that kind
    int fields = 0, met = 0;
    for (int f = 0; f < a->data->fields.count; f++) {
        const field *fd = &a->data->fields.items[f];
        int off = 0, bytes = 0;
        if (fd->hidden) continue;
        if (!field_bytes(a->data, fd, &off, &bytes)) return true; // Can't say where it is: all of it
        fields++;
        bool meets = false;
        for (int at = off; at < off + bytes && at < size && !meets; at++) {
            const size_t i = (size_t)at >> 6;
            const uint64_t word = kind == CONFLICT_BOTH_WRITE ? written_word(a, i) & written_word(b, i)
                                : kind == CONFLICT_EARLIER_WRITES ? written_word(a, i) & read_word(b, i)
                                : read_word(a, i) & written_word(b, i);
            meets = (word >> (at & 63) & 1u) != 0;
        }
        if (!meets) continue;
        if (!met++) c->field = fd;
    }
    if (met == 0 || met == fields) c->field = NULL; // Every field, or only what no field names
    else c->more_fields = met - 1;
    return true;
}

// What a system reaches of a component beyond the entities it runs for: every entity's, or those above its own;
// or, where its calls through the World are through references that say what their entity has, those entities'
// (world_use_narrowed). What it writes so and what it reads so are then two accesses, each of its own
// archetypes, unless the writes cover the reads: a write waits for whatever a read would.
static void put_world_accesses(access_list *list, const program *prog, const decl *sys, const world_use *u)
{
    const data_bytes bytes = system_query_bytes(prog, sys, u->component);
    if (!world_use_narrowed(u)) {
        access a = access_of(u->component, u->writes, !u->above, bytes);
        a.above = u->above;
        a.above_by = u->above_by;
        a.plain = world_use_plain(u);
        list->items[list->count++] = a;
        return;
    }
    const uint64_t *read = u->reads.any ? u->reads.where : NULL, *written = u->writes ? u->writes_of.where : NULL;
    if (u->writes) {
        access a = access_of(u->component, true, !written, bytes);
        a.where = written;
        list->items[list->count++] = a;
        if (!u->reads.any || !written || (read && bits_within(read, written))) return;
    }
    access a = access_of(u->component, false, !read, bytes);
    a.where = read;
    list->items[list->count++] = a;
}

// The archetypes an access of a component can be of, for one that isn't every entity's: those above its
// system's own, those its references say, or those the system runs for
static const uint64_t *access_archetypes(const access *a, const access_list *as)
{
    return a->above ? a->above : a->where ? a->where : as->own->words;
}

// Whether two systems' accesses of a component can be of one entity's: both of the entities they run for, where
// those can be the same; one through the World by plain references, which reaches every entity; or one of the
// entities above its system's own, or of those its references say, where the other's can be among those.
static bool same_rows(const access *a, const access *b, const access_list *as, const access_list *bs, const bool same_entities)
{
    if (a->every || b->every) return true;
    if (a->above && b->above) return true; // (Both read: nothing to wait for, as accesses_meet finds)
    if (!a->above && !b->above && !a->where && !b->where) return same_entities;
    return bits_meet(access_archetypes(a, as), access_archetypes(b, bs));
}

// In parameter order, global accesses at the first World or query parameter.
// A system that takes its entities' input, or their devices, reads whose each
// is: its Owner, after its parameters, unless one of them is the Owner.
static access_list accesses_of(const program *prog, const decl *sys, const arch_set *own)
{
    access_list list = {arena_alloc(sizeof(access) * (size_t)(sys->params.count + 2 * sys->world_uses.count + 4)), 0, own, prog};
    bool any_entity = false;
    bool by_owner = false, takes_owner = false;
    for (int i = 0; i < sys->params.count; i++) {
        const param *p = &sys->params.items[i];
        for (int k = 0; !any_entity && (p->type.kind == TY_WORLD || p->type.kind == TY_QUERY) && k < sys->world_uses.count; k++) {
            put_world_accesses(&list, prog, sys, &sys->world_uses.items[k]);
        }
        any_entity |= p->type.kind == TY_WORLD || p->type.kind == TY_QUERY;
        by_owner |= p->type.kind == TY_INPUT || p->type.kind == TY_RECORD || p->view_time_param;
        const decl *data = accessed(p);
        if (data) list.items[list.count++] = access_of(data, p->mode == PARAM_MUT, false, system_param_bytes(prog, sys, i));
        takes_owner |= data && data == prog->owner;
    }
    if (by_owner && sys->per_entity && !takes_owner && prog->owner) list.items[list.count++] = (access){prog->owner, false, false, NULL, 0, NULL, NULL};
    if (!any_entity && sys->preparation_reads) {
        for (int k = 0; k < sys->world_uses.count; k++) {
            const world_use *u = &sys->world_uses.items[k];
            list.items[list.count++] = (access){u->component, u->writes, true, NULL, 0, NULL, NULL};
        }
    }
    // What its code reaches through a component's own `world`, with no World or query parameter to say so:
    // Transform.position reads its entity's ancestors, and a game's method can Get or Set any entity's
    // (check_world_passing brings those to the system's world_uses). Every entity's, as a World parameter's are,
    // but for position where it's all the system reaches of others' Transform (put_world_accesses).
    if (!any_entity && !sys->preparation_reads) {
        for (int k = 0; k < sys->world_uses.count; k++) put_world_accesses(&list, prog, sys, &sys->world_uses.items[k]);
    }
    for (int side = 0; side < 2; side++) {
        if (sys->task_access[side] && prog->task_slots[side])
            list.items[list.count++] = (access){prog->task_slots[side], (sys->task_access[side] & 2u) != 0, true, NULL, 0, NULL, NULL};
    }
    return list;
}

// Whether there are any; with a `w`, it lists them there, and without one it
// stops at the first.
static bool find_conflicts(const decl *earlier, const decl *later, const access_list *earlier_uses,
                           const access_list *later_uses, const bool same_entities, system_wait *w)
{
    bool any = false;
    // Starting a task runs its code until it first waits, which can spawn and
    // change text, and the match keeps its tasks in the order they start.
    // Spawns alone make nothing wait: every system that spawns registers its
    // entities once it's done and the spawner before it has (purr/jobs.h).
    if (earlier->starts_tasks || later->starts_tasks) {
        if ((earlier->writes_text || earlier->spawns) && (later->writes_text || later->spawns)) any = add_conflict(w, CONFLICT_TASKS);
    } else {
        // Each owner's text, lists and grids are in a heap of its own, which
        // one system changes at a time, whatever entities the two meet
        for (int i = 0; i < earlier->heap_owners.count; i++) {
            for (int k = 0; k < later->heap_owners.count; k++) {
                decl *a = earlier->heap_owners.items[i], *b = later->heap_owners.items[k];
                if ((a ? a->heap_id : 0) != (b ? b->heap_id : 0)) continue; // Not the same heap
                any = true;
                if (!w) return true;
                // One owner's, or two that share a heap: each said once
                decl *const owners[2] = {a, b};
                for (int o = 0; o < (a == b ? 1 : 2); o++) {
                    const conflict c = {owners[o], a == b && a ? CONFLICT_TEXT : CONFLICT_SHARED_HEAP, NULL, 0, NULL};
                    bool said = false;
                    for (int n = 0; n < w->conflicts.count; n++) said |= w->conflicts.items[n].kind == c.kind && w->conflicts.items[n].data == c.data;
                    if (!said) vec_push(w->conflicts, c);
                }
            }
        }
    }
    // ...but C can tell: a system in C is handed the entity table (purr_rows.entities), where a spawner's entities
    // are once it has registered them, which on threads is whenever its tasks are done. So the two keep their order,
    // and C sees the entities the systems before it spawned and none of the ones after it, as on one thread.
    if ((earlier->extern_system && later->spawns) || (earlier->spawns && later->extern_system)) {
        any = add_conflict(w, CONFLICT_ENTITIES);
    }
    if (any && !w) return true;
    for (int i = 0; i < earlier_uses->count; i++) {
        const access *a = &earlier_uses->items[i];
        for (int k = 0; k < later_uses->count; k++) {
            const access *b = &later_uses->items[k];
            if (b->data != a->data) continue;
            // A component only counts where both can meet the same entity; the World reaches every entity, and
            // position the entities above its system's own
            if (a->data->kind == DECL_COMPONENT && !same_rows(a, b, earlier_uses, later_uses, same_entities)) continue;
            // ...and only where one writes bytes of it the other reads or writes
            conflict c;
            if (!accesses_meet(a, b, w ? &c : NULL)) continue;
            if (!w) return true;
            any = true;
            // Met by position alone, one reading the Transforms above its own entities and the other writing its own
            // entities': in which of the writer's archetypes, for what the wait says (describe_wait)
            const access *up = a->every || b->every ? NULL : a->above ? a : b->above ? b : NULL;
            const bool component = a->data->kind == DECL_COMPONENT;
            if (component && (a->where || b->where)) {
                // Met where one's references say what their entity has: in which archetypes, the other's own, those
                // its own references say, or all of them where it's every entity's
                arch_set met = {{0}};
                const uint64_t *ours = a->every ? NULL : access_archetypes(a, earlier_uses), *theirs = b->every ? NULL : access_archetypes(b, later_uses);
                for (int i = 0; i < ARCH_WORDS; i++) met.words[i] = (ours ? ours[i] : ~(uint64_t)0) & (theirs ? theirs[i] : ~(uint64_t)0);
                c.among = archetype_kinds(earlier_uses->prog, met.words);
            } else if (up) {
                const arch_set *other = up == a ? later_uses->own : earlier_uses->own;
                arch_set met = {{0}};
                for (int i = 0; i < ARCH_WORDS; i++) met.words[i] = up->above[i] & other->words[i];
                c.above = archetype_kinds(earlier_uses->prog, met.words);
                c.above_by = up->above_by;
            } else if (component && a->plain != b->plain && !(a->plain ? b : a)->every) {
                // One's references are plain, any entity's, and the other's entities are known: what a reference
                // could say its entity has so that the two never meet (typed_apart)
                const access *known = a->plain ? b : a;
                c.typed = typed_apart(earlier_uses->prog, a->plain ? earlier : later, a->data,
                                      access_archetypes(known, a->plain ? later_uses : earlier_uses));
                c.typed_later = b->plain;
            }
            // Said once, where a parameter and a query of one system both meet the other's; and a wait over the
            // entities both run for says it for one over those above them, or over those a reference says, too
            bool said = false;
            for (int n = 0; n < w->conflicts.count; n++) {
                conflict *o = &w->conflicts.items[n];
                if (o->data != c.data || o->kind != c.kind || o->field != c.field || o->more_fields != c.more_fields) continue;
                if (!c.above && !c.among) o->above = o->among = NULL;
                else if (c.above && o->above) o->above_by |= c.above_by;
                if (!c.typed) o->typed = NULL;
                said = true;
            }
            if (!said) vec_push(w->conflicts, c);
        }
    }
    if (earlier_uses->prog->uses_shared) {
        const comp_mask a_mut = mask_or(earlier->shared_writes, mask_or(earlier->shared_allocs, earlier->shared_rcs));
        const comp_mask b_mut = mask_or(later->shared_writes, mask_or(later->shared_allocs, later->shared_rcs));
        const comp_mask a_any = mask_or(a_mut, earlier->shared_reads);
        const comp_mask b_any = mask_or(b_mut, later->shared_reads);
        const comp_mask hit = mask_or(mask_and(a_mut, b_any), mask_and(b_mut, a_any));
        if (mask_any(hit)) {
            if (!w) return true;
            any = true;
            for (int k = 0; k < earlier_uses->prog->shared_structs.count; k++) {
                if (!mask_has(hit, k)) continue;
                const bool both = mask_has(a_mut, k) && mask_has(b_mut, k);
                const conflict_kind ck = both ? CONFLICT_BOTH_WRITE
                                       : mask_has(a_mut, k) ? CONFLICT_EARLIER_WRITES : CONFLICT_EARLIER_READS;
                const conflict c = {earlier_uses->prog->shared_structs.items[k], ck, NULL, 0, NULL};
                vec_push(w->conflicts, c);
            }
        }
    }
    return any;
}

static bool contains(const decl *const *items, const int count, const decl *d)
{
    for (int i = 0; i < count; i++) {
        if (items[i] == d) return true;
    }
    return false;
}

// Systems as bits, by where they are in the tick: 64 a word.
static bool has_bit(const uint64_t *bits, const int i)
{
    return (bits[i >> 6] >> (i & 63)) & 1u;
}

// The lowest system of a word that has one, `word` words in.
static int first_bit(const size_t word, const uint64_t bits)
{
    return (int)(word * 64u) + __builtin_ctzll(bits);
}

// A game has thousands of systems, so this keeps who runs after whom as bits
// and only spells out the waits it lists: pair by pair, whether they conflict
// is a yes or no, and what each wait is over is worked out for those.
static void analyze(program *prog, decl *const *items, const int n)
{
    if (n == 0) return;
    const size_t words = ((size_t)n + 63u) / 64u;
    const size_t row_size = sizeof(uint64_t) * words;
    arch_set *sets = arena_alloc(sizeof(arch_set) * (size_t)n);
    access_list *uses = arena_alloc(sizeof(access_list) * (size_t)n);
    // before + j * words: the systems j runs after, directly or through others.
    uint64_t *before = arena_alloc(row_size * (size_t)n);
    uint64_t *waits = arena_alloc(row_size);                // The system's own: those it conflicts with or is ordered after
    uint64_t *indirect = arena_alloc(row_size);             // ...of which, those another of them already waits for
    int *through = arena_alloc(sizeof(int) * (size_t)n);    // ...and for each of those, the first that does
    int *followers = arena_alloc(sizeof(int) * (size_t)n);  // How many systems run after each
    memset(before, 0, row_size * (size_t)n);
    memset(followers, 0, sizeof(int) * (size_t)n);
    for (int i = 0; i < n; i++) { // (Run again for a build that copies rows whole: codegen.c)
        items[i]->waits.count = 0;
        items[i]->alongside.count = 0;
    }
    for (int i = 0; i < n; i++) sets[i] = archetypes_of(prog, items[i]);
    for (int i = 0; i < n; i++) uses[i] = accesses_of(prog, items[i], &sets[i]);

    // The systems are in tick order, so everything a system waits for comes first.
    for (int j = 0; j < n; j++) {
        decl *sys = items[j];
        uint64_t *row = before + (size_t)j * words;
        const size_t used = ((size_t)j + 63u) / 64u; // The words earlier systems are in
        memset(waits, 0, row_size);
        memset(indirect, 0, row_size);
        sys->stage = 1;
        sys->waits_unlisted = 0;
        for (int i = 0; i < j; i++) {
            const decl *earlier = items[i];
            if (!contains((const decl *const *)sys->after.items, sys->after.count, earlier)
                && !find_conflicts(earlier, sys, &uses[i], &uses[j], can_meet(&sets[i], &sets[j]), NULL)) {
                continue;
            }
            waits[i >> 6] |= (uint64_t)1 << (i & 63);
            if (earlier->stage + 1 > sys->stage) sys->stage = earlier->stage + 1;
        }
        // It runs after everything those run after. A wait goes through
        // another when that other system already waits for it: the first of
        // them in the tick that does.
        for (size_t w = 0; w < used; w++) {
            for (uint64_t left = waits[w]; left; left &= left - 1u) {
                const int i = first_bit(w, left);
                const uint64_t *theirs = before + (size_t)i * words;
                for (size_t k = 0; k <= w; k++) { // What it runs after comes before it
                    row[k] |= theirs[k];
                    uint64_t found = theirs[k] & waits[k] & ~indirect[k];
                    indirect[k] |= found;
                    for (; found; found &= found - 1u) through[first_bit(k, found)] = i;
                }
            }
        }
        for (size_t w = 0; w < used; w++) {
            row[w] |= waits[w];
            for (uint64_t left = row[w]; left; left &= left - 1u) followers[first_bit(w, left)]++;
        }
        // The waits it lists: every one that's its own, and the first few through others
        int listed = 0;
        for (size_t w = 0; w < used; w++) {
            for (uint64_t left = waits[w]; left; left &= left - 1u) {
                const int i = first_bit(w, left);
                const bool goes_through = has_bit(indirect, i);
                if (goes_through && listed++ >= SCHEDULE_LISTED) {
                    sys->waits_unlisted++;
                    continue;
                }
                decl *earlier = items[i];
                system_wait wait = {0};
                wait.on = earlier;
                find_conflicts(earlier, sys, &uses[i], &uses[j], can_meet(&sets[i], &sets[j]), &wait);
                wait.ordered = contains((const decl *const *)sys->after.items, sys->after.count, earlier);
                // What a reference that said what its entity has would spare is said where it would spare the
                // wait: where that's all the two meet over, nothing orders them, and no system between them
                // keeps them in order whatever the two do
                for (int c = 0; c < wait.conflicts.count; c++) {
                    if (wait.conflicts.count != 1 || wait.ordered || goes_through) wait.conflicts.items[c].typed = NULL;
                }
                wait.through = goes_through ? items[through[i]] : NULL;
                vec_push(sys->waits, wait);
            }
        }
    }

    // A system runs alongside those it neither waits for nor is waited for by
    for (int j = 0; j < n; j++) {
        decl *sys = items[j];
        const uint64_t *row = before + (size_t)j * words;
        int earlier = 0;
        for (size_t w = 0; w < words; w++) earlier += __builtin_popcountll(row[w]);
        sys->alongside_count = n - 1 - earlier - followers[j];
        const int list = sys->alongside_count < SCHEDULE_LISTED ? sys->alongside_count : SCHEDULE_LISTED;
        for (int k = 0; k < n && sys->alongside.count < list; k++) {
            if (k == j || (k < j ? has_bit(row, k) : has_bit(before + (size_t)k * words, j))) continue;
            vec_push(sys->alongside, items[k]);
        }
    }
}

// The owners a system changes in runs (decl.heap_runs): what code makes in their memory goes in the heap of the run
// it is on. Asked only here, once everything a system's rows are independent by is settled: where position of its
// own entities reaches (settle_position_roots in check.c), whose its references are (settle_reaches), and what it
// gathers. An owner left out would have one heap that every thread of such a system changes at once.
static void settle_heap_runs(program *prog)
{
    decl **const lists[] = {prog->components.items, prog->singletons.items, prog->events.items, prog->shared_structs.items};
    const int counts[] = {prog->components.count, prog->singletons.count, prog->events.count, prog->shared_structs.count};
    for (int l = 0; l < 4; l++) {
        for (int i = 0; i < counts[l]; i++) lists[l][i]->heap_runs = false;
    }
    for (int i = 0; i < prog->systems.count; i++) {
        const decl *sys = prog->systems.items[i];
        if (!system_heap_runs(sys)) continue;
        // (NULL, the match's own heap: the visibility groups its rows log, system_logs_groups; it has no runs)
        for (int k = 0; k < sys->heap_owners.count; k++) {
            if (sys->heap_owners.items[k]) sys->heap_owners.items[k]->heap_runs = true;
        }
    }
}

static void settle_task_reaches(program *prog); // task_schedule.inc

void analyze_parallelism(program *prog)
{
    // Whose each call through the World can be, as archetypes (world_reach.where): before anything goes by them
    settle_holders(prog);
    settle_reaches(prog);
    find_world_held(prog);
    settle_task_reaches(prog); // ...and of what a task that takes the World reaches before its first wait
    // What each system's code touches of what it takes, and which systems gather into their singletons
    // (codegen.c: schedule_bytes_codegen.inc, gather_codegen.inc), worked out anew for this program
    schedule_bytes_reset();
    for (int i = 0; i < prog->systems.count; i++) {
        decl *sys = prog->systems.items[i];
        if (!sys->row_scales) continue;
        sys->row_scales = !system_writes_scales(prog, sys);
        sys->row_keeps |= sys->row_scales; // (No row of the run writes what the next one's walk reads)
    }
    // (...and which functions those that put off World writes reach them through, decl.puts_off: none that an
    // earlier pass over this program found, for another kind of build)
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        d->puts_off = false;
        for (int k = 0; k < d->methods.count; k++) d->methods.items[k]->puts_off = false;
    }
    for (int i = 0; i < prog->systems.count; i++) {
        decl *sys = prog->systems.items[i];
        system_gather_check(prog, sys);
    }
    settle_heap_runs(prog);
    analyze(prog, prog->systems.items, prog->systems.count);
    // A frame's views the same way, among themselves: what each waits for of
    // those before it, were they run at once (the measured schedule's chain)
    analyze(prog, prog->views.items, prog->views.count);
}

// ---------------------------------------------------------------------------
// Text

// A declaration's name as code in `from`'s namespace writes it: short in the
// same namespace, qualified elsewhere. With no `from`, always qualified. One
// of several that share the name goes with its parameters' types, as code
// names it: Move(Position, with Player).
void put_decl_name(sb *out, const decl *d, const char *quote, const decl *from)
{
    const bool same_namespace = from && decl_home(d) && decl_home(from) && str_eq(decl_home(d)->ns, decl_home(from)->ns);
    const str name = same_namespace || d->qualified.len == 0 ? d->name : d->qualified;
    sb_put(out, quote);
    schedule_put_name(out, d->at, name);
    sb_printf(out, "%s%s", d->signature ? d->signature + d->name.len : "", quote);
}

// ...and that name in Purr to write, never marked as the schedule's names are (schedule_text.h)
static void put_plain_name(sb *out, const decl *d, const decl *from)
{
    const bool marked = schedule_mark(false);
    put_decl_name(out, d, "", from);
    (void)schedule_mark(marked);
}

// Whether a declaration directly names another in an ordering attribute.
// Phase-derived after links have no such declaration reference.
static bool has_order_attribute(const decl *sys, const decl *other, const char *name)
{
    for (int i = 0; i < sys->attributes.count; i++) {
        const attribute *a = &sys->attributes.items[i];
        if (!str_eq_c(a->name, name)) continue;
        for (int k = 0; k < a->args.count; k++) {
            if (a->args.items[k].decl == other) return true;
        }
    }
    return false;
}

// ...or every [Tick] system, where `other` is one
static bool orders_ticks(const decl *sys, const decl *other, const char *name)
{
    for (int i = 0; other->tick && i < sys->attributes.count; i++) {
        const attribute *a = &sys->attributes.items[i];
        for (int k = 0; str_eq_c(a->name, name) && k < a->args.count; k++) if (a->args.items[k].ticks) return true;
    }
    return false;
}

// What a wait is over: "Party", or where the two meet in only some of its
// fields, "Party.money" and how many more of them
static void put_conflict_data(sb *out, const conflict *c, const char *quote, const decl *from)
{
    if (!c->field) {
        put_decl_name(out, c->data, quote, from);
        return;
    }
    sb name = {0};
    put_decl_name(&name, c->data, "", from);
    sb_printf(out, "%s%s." STR_FMT "%s", quote, name.data, STR_ARG(c->field->name), quote);
    if (c->more_fields) sb_printf(out, " (and %d more of its fields)", c->more_fields);
}

// Archetypes for what is said of them, each as the components it is made of (one with none is left out)
const decl *const *archetype_kinds(const program *prog, const uint64_t *bits)
{
    const int n = prog->archetypes.count < MAX_ARCHETYPES ? prog->archetypes.count : MAX_ARCHETYPES;
    const decl **kinds = NULL;
    for (int pass = 0; pass < 2; pass++) { // How many, then which
        size_t count = 0;
        for (int a = 0; a < n; a++) {
            if (!(bits[a / 64] >> (a % 64) & 1u)) continue;
            const size_t start = count;
            for (int i = 0; i < prog->components.count; i++) {
                if (!mask_has(prog->archetypes.items[a], i)) continue;
                if (kinds) kinds[count] = prog->components.items[i];
                count++;
            }
            if (count == start) continue;
            if (kinds) kinds[count] = NULL;
            count++;
        }
        if (kinds) kinds[count] = NULL;
        else kinds = arena_alloc(sizeof(*kinds) * (count + 1u));
    }
    return kinds;
}

// Archetypes as the schedule names them, from archetype_kinds: "(Hull, Transform)", "(Mount, Transform) or
// (Hull, Transform)", and past three of them "(A), (B), (C) or 4 more kinds"; of one's components, four and
// how many more. `article` before each: "a ", or nothing.
static void put_archetypes(sb *out, const decl *const *kinds, const char *article, const char *quote, const decl *from)
{
    int count = 0;
    for (const decl *const *k = kinds; k && *k; k++) {
        while (*k) k++;
        count++;
    }
    const int shown = count > 3 ? 3 : count;
    int at = 0;
    for (const decl *const *k = kinds; at < shown; k++, at++) {
        sb_printf(out, "%s%s(", at == 0 ? "" : at == count - 1 ? " or " : ", ", article);
        int parts = 0;
        for (; *k; k++, parts++) {
            if (parts >= 4) continue;
            if (parts) sb_put(out, ", ");
            put_decl_name(out, *k, quote, from);
        }
        if (parts > 4) sb_printf(out, " and %d more", parts - 4);
        sb_put(out, ")");
    }
    if (count > shown) sb_printf(out, " or %d more kind%s", count - shown, count - shown == 1 ? "" : "s");
}

// How a system's code asks what is above its own entities (world_use.above_by), as the code says it: `position`,
// `world.ParentToWorld(this)` (where it asks for no matrix, `world.ParentTurn(this)` or `world.ParentFlips(this)`), or both.
// Whether that is one thing or two, for the verb.
static bool put_above_means(sb *out, const unsigned by, const char *quote)
{
    const bool matrix = (by & (ABOVE_MATRIX | ABOVE_TURN | ABOVE_FLIPS)) != 0, position = (by & ABOVE_POSITION) != 0 || !matrix;
    if (position) sb_printf(out, "%sposition%s", quote, quote);
    if (position && matrix) sb_put(out, " and ");
    if (matrix) sb_printf(out, "%sworld.%s(this)%s", quote, by & ABOVE_MATRIX ? "ParentToWorld" : by & ABOVE_TURN ? "ParentTurn" : "ParentFlips", quote);
    return position && matrix;
}

bool position_above_words(const decl *sys, const char *quote, const decl *from, sb *out, loc *at)
{
    *at = (loc){0};
    for (int i = 0; i < sys->world_uses.count; i++) {
        const world_use *u = &sys->world_uses.items[i];
        if (!u->under_at.line) continue;
        sb_put(out, put_above_means(out, u->above_by, quote) ? " read the " : " reads the ");
        put_decl_name(out, u->component, quote, from);
        sb_put(out, " of the entities above its own");
        if (!u->above) { // Who can be above whom isn't all known: any entity's
            sb_put(out, ", which can be any");
        } else if (u->above_kinds && *u->above_kinds) {
            sb_put(out, ", which can be ");
            put_archetypes(out, u->above_kinds, "", quote, from);
        }
        *at = u->under_at;
        return true;
    }
    return false;
}

// A wait over a component that is said by itself, with more than what it's over
static bool conflict_alone(const conflict *c)
{
    return c->above || c->among || c->typed;
}

// Whose a use's calls through the World are, where their references say (world_reach.needs): "entities with
// Enemy", "entities with Enemy or with Boss", and of what a system's own filters or a query's need, "entities with
// Tower and Body"
static void put_reach_kinds(sb *out, const decl *const *said, const char *quote, const decl *from)
{
    sb_put(out, "entities with ");
    int lists = 0, list = 0;
    for (const decl *const *k = said; k && *k; k++) {
        while (*k) k++;
        lists++;
    }
    for (const decl *const *k = said; k && *k; k++, list++) {
        if (list) sb_put(out, list == lists - 1 ? " or with " : ", with ");
        int count = 0, written = 0;
        while (k[count]) count++;
        for (; *k; k++, written++) {
            sb_put(out, written == 0 ? "" : written == count - 1 ? " and " : ", ");
            put_decl_name(out, *k, quote, from);
        }
    }
}

// ...and of the calls that read what is above their entity (world_reach.above): "entities with Enemy and the
// entities above them", "the entities above entities with Chaser"
static void put_reach(sb *out, const world_reach *reach, const char *quote, const decl *from)
{
    const bool own = reach->said && *reach->said, above = reach->said_above && *reach->said_above;
    if (own || !above) put_reach_kinds(out, reach->said, quote, from);
    if (!above) return;
    // (The same entities' as the calls that read their own: said once)
    bool same = own;
    for (const decl *const *a = reach->said, *const *b = reach->said_above; same; a++, b++) {
        same = *a == *b;
        if (same && !*a && (!a[1] || !b[1])) { // The end of a list of each: of all of one's, and then of the other's too
            same = !a[1] && !b[1];
            break;
        }
    }
    sb_put(out, own ? " and the entities above " : "the entities above ");
    if (same) sb_put(out, "them");
    else put_reach_kinds(out, reach->said_above, quote, from);
}

// How a use is said, for what it reads (writes = false) or what it writes: 0, not at all; 1, among what it reads
// or writes of any entity; 2, by itself, of the entities its references say. One that writes is said for what it
// writes, as it was, and for what it reads too where that isn't of the same entities.
static int world_use_said(const world_use *u, const bool writes)
{
    if (!u->through_world || u->above) return 0;
    if (!world_use_narrowed(u)) return u->writes == writes ? 1 : 0;
    if (writes) return !u->writes ? 0 : u->writes_of.where ? 2 : 1;
    if (!u->reads.any) return 0;
    if (!u->writes) return u->reads.where ? 2 : 1;
    if (!u->reads.where) return u->writes_of.where ? 1 : 0;
    return u->writes_of.where && bits_within(u->reads.where, u->writes_of.where) ? 0 : 2;
}

int world_reach_words(const decl *sys, const bool writes, const char *quote, const decl *from, sb *out)
{
    int count = 0;
    for (int i = 0; i < sys->world_uses.count; i++) {
        const world_use *u = &sys->world_uses.items[i];
        if (world_use_said(u, writes) != 2) continue;
        sb_put(out, count++ ? "; " : "");
        put_decl_name(out, u->component, quote, from);
        sb_put(out, " of ");
        put_reach(out, writes ? &u->writes_of : &u->reads, quote, from);
    }
    return count;
}

void describe_wait(const decl *sys, const system_wait *w, const char *quote, sb *out)
{
    static const char *const templates[] = {
        [CONFLICT_BOTH_WRITE] = "both write ",
        [CONFLICT_EARLIER_READS] = "it reads ",
        [CONFLICT_EARLIER_WRITES] = "it writes ",
    };
    static const char *const endings[] = {
        [CONFLICT_BOTH_WRITE] = "",
        [CONFLICT_EARLIER_READS] = ", which this writes",
        [CONFLICT_EARLIER_WRITES] = ", which this reads",
    };
    bool first_part = true;
    // What the whole world shares
    for (int i = 0; i < w->conflicts.count; i++) {
        if (w->conflicts.items[i].kind != CONFLICT_TASKS) continue;
        sb_put(out, first_part ? "" : "; ");
        // (One that counts or ends an entity's tasks is in that order too, and may start none)
        sb_put(out, sys->asks_tasks || w->on->asks_tasks ? "tasks start, are counted and are ended in one order, and spawn and change text as they start"
                                                         : "tasks start in order, and spawn and change text as they start");
        first_part = false;
    }
    for (int i = 0; i < w->conflicts.count; i++) {
        if (w->conflicts.items[i].kind != CONFLICT_ENTITIES) continue;
        sb_put(out, first_part ? "" : "; ");
        sb_put(out, sys->extern_system ? "it spawns entities, which this, in C, can see"
                                       : "it's in C, which can see the entities this spawns");
        first_part = false;
    }
    // Whose text, lists or grids both change: each owner's are in a heap of its own
    int heaps = 0, heaps_written = 0;
    for (int i = 0; i < w->conflicts.count; i++) heaps += w->conflicts.items[i].kind == CONFLICT_TEXT;
    for (int i = 0; i < w->conflicts.count; i++) {
        if (w->conflicts.items[i].kind != CONFLICT_TEXT) continue;
        if (heaps_written == 0) sb_printf(out, "%sboth change the text, lists or grids of ", first_part ? "" : "; ");
        else sb_put(out, heaps_written == heaps - 1 ? " and " : ", ");
        put_decl_name(out, w->conflicts.items[i].data, quote, sys);
        heaps_written++;
        first_part = false;
    }
    // ...and those kept in one heap: the match's own, for what C can write and the match's tasks
    int shared = 0, shared_written = 0;
    for (int i = 0; i < w->conflicts.count; i++) shared += w->conflicts.items[i].kind == CONFLICT_SHARED_HEAP;
    for (int i = 0; i < w->conflicts.count; i++) {
        if (w->conflicts.items[i].kind != CONFLICT_SHARED_HEAP) continue;
        if (shared_written == 0) sb_printf(out, "%sboth change text, lists or grids kept in one heap, those of ", first_part ? "" : "; ");
        else sb_put(out, shared_written == shared - 1 ? " and " : ", ");
        if (w->conflicts.items[i].data) put_decl_name(out, w->conflicts.items[i].data, quote, sys);
        else sb_put(out, "the match's tasks");
        shared_written++;
        first_part = false;
    }
    for (int kind = CONFLICT_BOTH_WRITE; kind <= CONFLICT_EARLIER_WRITES; kind++) {
        int count = 0;
        for (int i = 0; i < w->conflicts.count; i++) count += (int)w->conflicts.items[i].kind == kind && !conflict_alone(&w->conflicts.items[i]);
        if (count == 0) continue;
        sb_put(out, first_part ? "" : "; ");
        sb_put(out, templates[kind]);
        int written = 0;
        for (int i = 0; i < w->conflicts.count; i++) {
            if ((int)w->conflicts.items[i].kind != kind || conflict_alone(&w->conflicts.items[i])) continue;
            sb_put(out, written == 0 ? "" : written == count - 1 ? " and " : ", ");
            put_conflict_data(out, &w->conflicts.items[i], quote, sys);
            written++;
        }
        sb_put(out, endings[kind]);
        first_part = false;
    }
    // What one of the two reads by position of its own entities alone, which reads the Transforms above them, and
    // the other writes of its own entities: the writer's archetypes that can be above the reader's (conflict.above)
    for (int i = 0; i < w->conflicts.count; i++) {
        const conflict *c = &w->conflicts.items[i];
        if (!c->above) continue;
        const bool earlier_reads = c->kind == CONFLICT_EARLIER_READS;
        sb_put(out, first_part ? "" : "; ");
        sb_put(out, templates[c->kind]);
        put_conflict_data(out, c, quote, sys);
        sb_put(out, earlier_reads ? " through " : ", which this reads through ");
        (void)put_above_means(out, c->above_by, quote);
        sb_put(out, earlier_reads ? ", which this writes: " : ": ");
        put_archetypes(out, c->above, "a ", quote, sys);
        sb_printf(out, " can be above an entity %s runs for", earlier_reads ? "it" : "this");
        first_part = false;
    }
    // What one of the two reaches through its World by references that say what their entity has, 'Entity<T>':
    // the kinds of entity the two meet in (conflict.among)
    for (int i = 0; i < w->conflicts.count; i++) {
        const conflict *c = &w->conflicts.items[i];
        if (!c->among || c->above) continue;
        sb_put(out, first_part ? "" : "; ");
        sb_put(out, templates[c->kind]);
        put_conflict_data(out, c, quote, sys);
        if (*c->among) {
            sb_put(out, " of ");
            put_archetypes(out, c->among, "a ", quote, sys);
        }
        sb_put(out, endings[c->kind]);
        first_part = false;
    }
    // What one of the two reaches through its World by plain references, any entity's, where one that said what
    // its entity has would be of none the other reaches (conflict.typed): which of the two, and such a reference
    for (int i = 0; i < w->conflicts.count; i++) {
        const conflict *c = &w->conflicts.items[i];
        if (!c->typed || c->above || c->among) continue;
        // What the one whose references are plain does with it, and what the other does
        const bool writes = c->kind == CONFLICT_BOTH_WRITE || (c->kind == CONFLICT_EARLIER_WRITES) != c->typed_later;
        const bool other_writes = c->kind == CONFLICT_BOTH_WRITE || (c->kind == CONFLICT_EARLIER_WRITES) == c->typed_later;
        sb_put(out, first_part ? "" : "; ");
        sb_put(out, templates[c->kind]);
        put_conflict_data(out, c, quote, sys);
        sb_put(out, endings[c->kind]);
        sb name = {0};
        put_decl_name(&name, c->typed, "", sys);
        sb_printf(out, ": through an %sEntity<%s>%s %s would %s none %s %s", *quote ? quote : "'", name.data, *quote ? quote : "'",
                  c->typed_later ? "this" : "it", writes ? "write" : "read", c->typed_later ? "it" : "this",
                  other_writes ? "writes" : "reads");
        first_part = false;
    }
    if (w->conflicts.count == 0) {
        const bool after = has_order_attribute(sys, w->on, "After");
        if (after || has_order_attribute(w->on, sys, "Before")) {
            sb_printf(out, "%s%s", after ? "this has " : "it has ", quote);
            sb_put(out, after ? "[After(" : "[Before(");
            put_decl_name(out, after ? w->on : sys, "", after ? sys : w->on);
            sb_printf(out, ")]%s", quote);
        } else if (orders_ticks(sys, w->on, "After") || orders_ticks(w->on, sys, "Before")) {
            sb_printf(out, orders_ticks(sys, w->on, "After") ? "this has %s[After(Tick)]%s" : "it has %s[Before(Tick)]%s", quote, quote);
        } else {
            sb_put(out, "the stage order requires this to run after ");
            put_decl_name(out, w->on, quote, sys);
        }
    }
}

// The components or singletons a system reads (writes = false) or writes.
static void put_access(sb *out, const decl *sys, const bool writes)
{
    int count = 0;
    for (int i = 0; i < sys->params.count; i++) {
        const param *p = &sys->params.items[i];
        const decl *data = accessed(p);
        if (!data || p->mode != (writes ? PARAM_MUT : PARAM_READ)) continue;
        sb_put(out, count++ ? ", " : writes ? "         writes " : "         reads ");
        put_decl_name(out, data, "", NULL);
    }
    if (count) sb_put(out, "\n");
}

// Whether a use is one a system reads (writes = false) or writes of any entity, through its World or a query
static bool world_use_named(const world_use *u, const bool writes)
{
    if (world_use_narrowed(u)) return world_use_said(u, writes) == 1;
    return writes ? u->writes : (!u->writes || u->query_read) && !u->above;
}

int world_use_names(const decl *sys, const bool writes, const char *quote, const decl *from, sb *out)
{
    // (Not what position of its own entities reads, where that is known to be the entities' above them and not
    // every entity's: world_use.above, which position_above_words says)
    // (Nor what its references hold to the entities they say: world_reach_words says those)
    int count = 0;
    for (int i = 0; i < sys->world_uses.count; i++) count += world_use_named(&sys->world_uses.items[i], writes);
    int written = 0;
    for (int i = 0; i < sys->world_uses.count; i++) {
        const world_use *u = &sys->world_uses.items[i];
        if (!world_use_named(u, writes)) continue;
        sb_put(out, written == 0 ? "" : written == count - 1 ? " and " : ", ");
        put_decl_name(out, u->component, quote, from);
        written++;
    }
    return count;
}

// The components a system's queries bind `previous`, as text: how many.
int previous_read_names(const decl *sys, const char *quote, const decl *from, sb *out)
{
    const int count = sys->previous_reads.count;
    for (int i = 0; i < count; i++) {
        sb_put(out, i == 0 ? "" : i == count - 1 ? " and " : ", ");
        put_decl_name(out, sys->previous_reads.items[i], quote, from);
    }
    return count;
}

// " (bots.purr:212)": where in the code, by the file's name alone.
static void put_place(sb *out, const loc at)
{
    if (at.line <= 0) return;
    sb_put(out, " (");
    schedule_put_place(out, at);
    sb_put(out, ")");
}

// A function's name as code says it, or a method's with its type's: 'Hit', 'Gun.Fire'
static void put_routine_name(sb *out, const decl *m, const char *quote, const decl *from)
{
    if (!m->owner) {
        put_decl_name(out, m, quote, from);
        return;
    }
    const bool marked = schedule_mark(false); // One name, of the method's place
    sb name = {0};
    put_decl_name(&name, m->owner, "", from);
    sb_printf(&name, "." STR_FMT, STR_ARG(m->name));
    (void)schedule_mark(marked);
    sb_put(out, quote);
    schedule_put_name(out, m->at, (str){name.data, (int)name.len});
    sb_put(out, quote);
}

// What kind of function `m` is, where that's what keeps a statement that calls it from being put off
// (WORLD_KEPT_CALLEE; gather_codegen.inc, gather_callee): its code isn't known to be all that runs for the call.
// And where it's what keeps a write through the World in it from being put off (WORLD_KEPT_THROUGH,
// gather_through): it has no second form that logs.
static const char *callee_kept_words(const decl *m)
{
    if (m->is_override) return "which is an override";
    if (m->is_virtual || m->replaced_by) return "which is virtual";
    if (m->is_worker) return "which is a worker";
    if (m->view_context) return "which reads a frame's devices";
    if (m->borrows_queries) return "which takes a query";
    if (m->asks_tasks) return "which counts or ends an entity's tasks";
    if (m->is_async || m->starts_tasks) return "which starts tasks";
    return "which can't be put off";
}

// What keeps a per-entity system's entities on one thread: the first thing in
// it that does, as rows_independent finds it, and where.
bool system_one_thread(const decl *sys, const char *quote, const decl *from, sb *out, loc *at)
{
    *at = (loc){0};
    if (sys->is_view || !sys->per_entity || sys->extern_system || system_splits(sys) || system_splits_in_order(sys)) return false;
    const param *singleton = NULL;
    for (int i = 0; i < sys->params.count && !singleton; i++) {
        const param *p = &sys->params.items[i];
        if (p->type.kind == TY_SINGLETON && p->mode == PARAM_MUT) singleton = p;
    }
    const world_use *set = NULL;
    for (int i = 0; i < sys->world_uses.count && !set; i++) {
        if (sys->world_uses.items[i].writes) set = &sys->world_uses.items[i];
    }
    const world_use *own = NULL;
    for (int i = 0; i < sys->world_uses.count && !own; i++) {
        const world_use *u = &sys->world_uses.items[i];
        if (u->above && !u->above_own) continue; // (No row of its own is among what it reads: world_reads_own_writes)
        if (sys->row_scales && u->above_by) continue;
        if (world_use_apart(u)) continue;         // (...nor among what its references say)
        for (int k = 0; k < sys->params.count; k++) {
            const param *q = &sys->params.items[k];
            if (q->type.kind == TY_COMPONENT && q->mode == PARAM_MUT && q->type.decl == u->component) own = u;
        }
    }
    // (What's known to keep its World writes from being put off is said first: a singleton it gathers into
    // would be no reason by itself)
    if (singleton && !(set && sys->world_kept != WORLD_KEPT_NONE)) {
        sb_put(out, "it changes the singleton ");
        put_decl_name(out, singleton->type.decl, quote, from);
        if (sys->gathers_little) sb_put(out, ", and adding to it is most of what its rows do");
        *at = singleton->at;
    } else if (sys->writes_text && sys->asks_tasks) {
        sb_put(out, "it counts or ends an entity's tasks, which the match keeps in the order they start");
        *at = sys->starts_at;
    } else if (sys->writes_text && sys->starts_tasks) {
        sb_put(out, "it changes text or lists and starts tasks, which run in the order they start");
        *at = sys->writes_text_at;
    } else if ((sys->task_access[0] | sys->task_access[1]) & 2u) {
        // (Said before its heap, which a task it changes is in: that it's a task is what the code shows)
        sb_put(out, "it changes tasks, which the match keeps in the order they start");
        *at = sys->task_write_at;
    } else if (sys->writes_text && heap_keeps_order(sys)) {
        const decl *owner = heap_keeps_order(sys);
        if (owner && owner->qualified.len) {
            sb_put(out, "it changes the text, lists or grids of ");
            put_decl_name(out, owner, quote, from);
            sb_put(out, ", which share one heap, so its entities run in order");
        } else {
            sb_put(out, "it changes text, lists or grids, which share one heap, so its entities run in order");
        }
        *at = sys->writes_text_at;
    } else if (set) {
        sb_put(out, set->write_edits ? "it edits " : "it sets ");
        put_decl_name(out, set->component, quote, from);
        if (world_use_narrowed(set) && set->writes_of.where) {
            // (Two of its entities can name one such entity all the same)
            sb_put(out, " through its World, on ");
            put_reach(out, &set->writes_of, quote, from);
        } else {
            sb_put(out, " through its World, on any entity");
        }
        *at = set->write_at;
        // ...and what keeps that from being put off until its entities are done (gather_codegen.inc), and where:
        // in its own code, or in a function it calls, which is named
        const bool in = sys->world_kept != WORLD_KEPT_NONE && sys->world_kept != WORLD_KEPT_READS && sys->world_kept_in;
        if (in) {
            sb_put(out, ", and in ");
            put_routine_name(out, sys->world_kept_in, quote, from);
        }
        const char *and = in ? "" : ", and";
        switch (sys->world_kept) {
        case WORLD_KEPT_NONE: break;
        case WORLD_KEPT_READS: // (The function its own code calls is named, and the place is the read's)
            sb_put(out, ", and calls ");
            put_routine_name(out, sys->world_kept_by, quote, from);
            sb_put(out, ", which reads ");
            put_decl_name(out, sys->world_kept_of, quote, from);
            sb_put(out, " through the World");
            break;
        case WORLD_KEPT_THROUGH:
            sb_printf(out, "%s does it through ", and);
            put_routine_name(out, sys->world_kept_by, quote, from);
            sb_printf(out, ", %s", callee_kept_words(sys->world_kept_by));
            break;
        case WORLD_KEPT_GET:
            sb_put(out, ", and reads ");
            put_decl_name(out, sys->world_kept_of, quote, from);
            sb_put(out, " through its World too");
            break;
        case WORLD_KEPT_REACHES: // (The place is the code's the read reaches)
            sb_printf(out, "%s what it reads of ", and);
            put_decl_name(out, sys->world_kept_of, quote, from);
            sb_printf(out, " reaches code that %s", sys->world_kept_words);
            break;
        case WORLD_KEPT_PARAM: { // ...and what to write in its place, which doesn't keep them
            sb name = {0};
            put_plain_name(&name, sys->world_kept_of, from);
            sb_put(out, ", and takes ");
            put_decl_name(out, sys->world_kept_of, quote, from);
            sb instead = {0};
            if (sys->world_kept_words) { // `mut`
                sb_put(out, " as a parameter it changes");
                sb_printf(&instead, ": use 'world.Edit<%s>(this, ...) { ... }' for its own entity too", name.data);
            } else {
                sb_put(out, " as a parameter");
                sb_printf(&instead, ": read it with 'world.Get<%s>(this)' in the statement that writes, or with "
                                    "'world.GetPrevious<%s>(this)' anywhere, as the tick started", name.data, name.data);
            }
            schedule_put_purr(out, sys->at, instead.data);
            break;
        }
        case WORLD_KEPT_OWN: // (As it's said where that alone keeps them: below)
            sb_put(out, ", and it changes ");
            put_decl_name(out, sys->world_kept_of, quote, from);
            sb_put(out, " and reads other entities' through its World or a query");
            break;
        case WORLD_KEPT_QUERY: {
            sb name = {0};
            sb_put(&name, ": if it only reads it, take 'previous ");
            put_plain_name(&name, sys->world_kept_of, from);
            sb_put(&name, "'");
            sb_put(out, ", and a query of its has ");
            put_decl_name(out, sys->world_kept_of, quote, from);
            schedule_put_purr(out, sys->at, name.data);
            break;
        }
        case WORLD_KEPT_CALL:
            sb_printf(out, "%s calls ", and);
            put_routine_name(out, sys->world_kept_by, quote, from);
            sb_put(out, ", which reaches ");
            put_decl_name(out, sys->world_kept_of, quote, from);
            sb_put(out, " through the World");
            break;
        case WORLD_KEPT_COMPONENT:
            sb_put(out, ", and ");
            put_decl_name(out, sys->world_kept_of, quote, from);
            sb_printf(out, " %s", sys->world_kept_words);
            break;
        case WORLD_KEPT_CALLEE:
            sb_printf(out, "%s %s calls ", and, sys->world_kept_words);
            put_routine_name(out, sys->world_kept_by, quote, from);
            sb_printf(out, ", %s", callee_kept_words(sys->world_kept_by));
            break;
        case WORLD_KEPT_WORDS:
            sb_printf(out, "%s %s", and, sys->world_kept_words);
            break;
        }
        if (sys->world_kept != WORLD_KEPT_NONE && sys->world_kept_at.line > 0) *at = sys->world_kept_at;
    } else if (own && own->above && own->child_kinds && own->parent_kinds) {
        // All it reads of others' is what its own entities read above them, the Transforms there, and one of its
        // own can be above another: which under which, and where the link is made. What the author could change:
        // where no kind of them can be under itself (world_use.own_self), a system for each kind has no row above
        // another of its own; where one can, no filter tells the one below from the one above until the ones
        // below have a component of their own
        // (The words up to the second comma are what the C# front end holds its hint PCS0908 to, and the first
        // three its PCS0900: compiler/csharp/Lowering/Lowerer.Identity.Places.cs)
        sb_put(out, "it changes ");
        put_decl_name(out, own->component, quote, from);
        sb_put(out, ", and its entities can be under one another, where ");
        sb_put(out, put_above_means(out, own->above_by, quote) ? " of the one below read it" : " of the one below reads it");
        sb_put(out, own->own_self ? " (give the ones below a component of their own, and a system for each kind would run "
                                    "across threads): "
                                  : " (a system for each kind would run across threads): ");
        put_archetypes(out, own->child_kinds, "a ", quote, from);
        sb_put(out, " can be under ");
        put_archetypes(out, own->parent_kinds, "a ", quote, from);
        if (own->own_at.line > 0) sb_put(out, ", by the parent given here");
        *at = own->own_at.line > 0 ? own->own_at : own->at;
    } else if (own && world_use_narrowed(own) && own->reads.where) {
        // Its references say whose it reads, and its own entities are among those
        sb_put(out, "it changes ");
        put_decl_name(out, own->component, quote, from);
        sb_put(out, " and reads it through its World of ");
        put_reach(out, &own->reads, quote, from);
        sb_put(out, ", which its own entities can be");
        *at = own->at;
    } else if (own) {
        sb_put(out, "it changes ");
        put_decl_name(out, own->component, quote, from);
        sb_put(out, " and reads other entities' through its World or a query");
        // ...by plain references, where one that said what its entity has would read none of its own
        if (own->typed_own) {
            sb name = {0}, instead = {0};
            put_plain_name(&name, own->typed_own, from);
            sb_printf(&instead, ": through an %sEntity<%s>%s it would read none of its own entities', and could run across threads",
                      *quote ? quote : "'", name.data, *quote ? quote : "'");
            schedule_put_purr(out, sys->at, instead.data);
        }
        *at = own->at;
    } else if (sys->objects_kept) { // (objects_alone.inc)
        sb_put(out, sys->objects_kept);
        if (sys->objects_kept_of) put_decl_name(out, sys->objects_kept_of, quote, from);
        *at = sys->objects_kept_at;
    } else {
        sb_put(out, "its entities go in order");
    }
    return true;
}

// `placed`: with where in the code
static void put_one_thread(sb *out, const decl *sys, const bool placed)
{
    sb why = {0};
    loc at;
    if (!system_one_thread(sys, "", NULL, &why, &at)) return;
    sb_printf(out, "         on one thread: %s", why.data);
    if (placed) put_place(out, at);
    sb_put(out, "\n");
}

// "(per entity)", "(once)", "(once, in C, 2 parallel loops)"
static void put_system_kind(sb *out, const decl *sys)
{
    sb_put(out, sys->per_entity ? "(per entity" : "(once");
    if (sys->extern_system) sb_put(out, ", in C"); // Its code isn't Purr's: what it reads and writes is what it declares
    const int loops = parallel_loops(sys->body);
    if (loops) sb_printf(out, ", %d parallel loop%s", loops, loops == 1 ? "" : "s");
    sb_put(out, ")");
}

// A system that gathers (decl.gathers): its rows are on threads, and what they change of its singletons, and of
// other entities' components through its World (decl.gathers_world), is changed after them, in their order.
// Where the tick's threads may share out what's changed through the World (decl.gathers_shared), what holds of
// that is each entity's changes in their order: two entities' changes have no order between them, and nothing
// could tell one from another.
static void put_gathers(sb *out, const decl *sys)
{
    if (!sys->gathers) return;
    sb_put(out, "         across threads: what its entities change of ");
    int count = 0, written = 0;
    for (int i = 0; i < sys->params.count; i++) count += sys->params.items[i].type.kind == TY_SINGLETON && sys->params.items[i].mode == PARAM_MUT;
    for (int i = 0; i < sys->params.count; i++) {
        const param *p = &sys->params.items[i];
        if (p->type.kind != TY_SINGLETON || p->mode != PARAM_MUT) continue;
        sb_put(out, written == 0 ? "" : written == count - 1 ? " and " : ", ");
        put_decl_name(out, p->type.decl, "", NULL);
        written++;
    }
    if (sys->gathers_world) {
        if (count) sb_put(out, ", and of ");
        int writes = 0, named = 0;
        for (int i = 0; i < sys->world_uses.count; i++) writes += sys->world_uses.items[i].writes;
        for (int i = 0; i < sys->world_uses.count; i++) {
            if (!sys->world_uses.items[i].writes) continue;
            sb_put(out, named == 0 ? "" : named == writes - 1 ? " and " : ", ");
            put_decl_name(out, sys->world_uses.items[i].component, "", NULL);
            named++;
        }
        sb_put(out, count ? " through its World," : " through its World");
    }
    if (!sys->gathers_shared) sb_put(out, " is changed after them, in their order\n");
    else if (!count) sb_put(out, " is changed after them, each entity's changes in their order\n");
    else sb_put(out, " is changed after them, in their order: through its World, each entity's changes in their order\n");
}

// A system in runs whose rows set visibility groups' audiences (system_logs_groups): they're set after its rows, in
// their order
static void put_logged_groups(sb *out, const decl *sys)
{
    if (!system_logs_groups(sys) || !system_heap_runs(sys)) return;
    sb_put(out, "         across threads: the visibility groups' audiences its entities set are set after them, in their order\n");
}

// What a system reads or writes beyond its outer entity, through World or queries.
static void put_world_access(sb *out, const decl *sys, const bool writes)
{
    for (int pass = 0; pass < (writes ? 1 : 2); pass++) {
        sb names = {0};
        int count = 0;
        // (What position alone reads, of the entities above its own, isn't any entity's: said below)
        for (int i = 0; i < sys->world_uses.count; i++) {
            const world_use *u = &sys->world_uses.items[i];
            count += pass ? u->query_read : world_use_said(u, writes) == 1;
        }
        int written = 0;
        for (int i = 0; i < sys->world_uses.count; i++) {
            const world_use *u = &sys->world_uses.items[i];
            if (pass ? !u->query_read : world_use_said(u, writes) != 1) continue;
            sb_put(&names, written == 0 ? "" : written == count - 1 ? " and " : ", ");
            put_decl_name(&names, u->component, "", NULL);
            written++;
        }
        if (count) sb_printf(out, "         %s any entity's %s, through %s\n", writes ? "writes" : "reads", names.data,
                             pass ? "queries" : "World");
    }
    // What its references hold to the entities they say (world_reach), each by itself
    for (int i = 0; i < sys->world_uses.count; i++) {
        const world_use *u = &sys->world_uses.items[i];
        if (world_use_said(u, writes) != 2) continue;
        sb_printf(out, "         %s ", writes ? "writes" : "reads");
        put_decl_name(out, u->component, "", NULL);
        sb_put(out, " of ");
        put_reach(out, writes ? &u->writes_of : &u->reads, "", NULL);
        sb_put(out, ", through World\n");
    }
    // All it reaches of other entities' Transform is what position of its own entities reads, the Transforms above
    // them: the archetypes those can be in, and where code gives one of its own a parent (settle_position_roots and
    // settle_position_above in check.c)
    sb above = {0};
    loc above_at;
    if (!writes && position_above_words(sys, "", NULL, &above, &above_at)) {
        sb_printf(out, "         %s: one of its own is given a parent here", above.data);
        put_place(out, above_at);
        sb_put(out, "\n");
    }
    sb before = {0};
    if (!writes && previous_read_names(sys, "", NULL, &before)) {
        sb_printf(out, "         reads any entity's %s as the tick started: no wait over it\n", before.data);
    }
}

// The local handlers of a match's event that the game wrote: not the two purrc --embed adds for another program
// to hear it by (add_embed_taps), which are no part of the game and of no schedule's text
static int own_listeners(const decl *event)
{
    int count = 0;
    for (int k = 0; k < event->listeners.count; k++) count += !event->listeners.items[k]->embed_tap;
    return count;
}

// ...and its handlers without purrc --embed's own (add_embed_players)
static int own_handlers(const decl *event)
{
    int count = 0;
    for (int k = 0; k < event->handlers.count; k++) count += !event->handlers.items[k]->embed_own;
    return count;
}

#include "task_schedule.inc"

static void put_hints_place(sb *out, const decl *sys)
{
    const bool marked = schedule_mark(false);
    sb name = {0};
    put_decl_name(&name, sys, "", NULL);
    (void)schedule_mark(marked);
    schedule_put_hints(out, name.data);
}

// What the schedule's hints and the tools' tables go by, of each system and view (schedule_text.h)
static void put_schedule_facts(const program *prog, sb *facts)
{
    const bool marked = schedule_mark(false);
    schedule_put_files(facts);
    for (int i = 0; i < prog->systems.count; i++) {
        const decl *sys = prog->systems.items[i];
        sb name = {0}, kind = {0}, threads = {0};
        put_decl_name(&name, sys, "", NULL);
        put_system_kind(&kind, sys);
        put_one_thread(&threads, sys, false);
        if (!threads.len) {
            put_gathers(&threads, sys);
            put_logged_groups(&threads, sys);
        }
        const char *said = "";
        if (threads.len) {
            char *line = threads.data + strspn(threads.data, " ");
            line[strcspn(line, "\n")] = 0;
            said = line;
        }
        schedule_put_system(facts, sys->at, name.data, kind.data, said);
        // A change of other entities' component, one of the game's own: what an event sent there frees
        const bool one = strncmp(said, "on one thread: ", 15) == 0;
        for (int k = 0; one && k < sys->world_uses.count; k++) {
            const world_use *u = &sys->world_uses.items[k];
            if (!u->writes) continue;
            // (The first is the one the reason names: system_one_thread)
            const bool edits = strncmp(said + 15, "it edits ", 9) == 0 || strncmp(said + 15, "it sets ", 8) == 0;
            if (!edits || u->other_write_at.line <= 0) break;
            sb type = {0};
            put_decl_name(&type, u->component, "", NULL);
            schedule_put_edit(facts, name.data, u->other_write_at, u->component->at, type.data);
            break;
        }
    }
    for (int i = 0; i < prog->views.count; i++) {
        sb name = {0};
        put_decl_name(&name, prog->views.items[i], "", NULL);
        schedule_put_view(facts, prog->views.items[i]->at, name.data);
    }
    for (int i = 0; i < prog->untested_uses.count; i++) {
        const untested_use *u = &prog->untested_uses.items[i];
        const str code = u->code->qualified.len ? u->code->qualified : u->code->name;
        schedule_put_untested(facts, u->at, u->code->at, str_to_cstr(code), u->name, u->hint);
    }
    (void)schedule_mark(marked);
}

void print_schedule(const program *prog, const char *game, sb *facts, sb *out)
{
    if (facts) put_schedule_facts(prog, facts);
    int stages = 0;
    int parallel = 0;
    for (int i = 0; i < prog->systems.count; i++) {
        const decl *sys = prog->systems.items[i];
        if (sys->stage > stages) stages = sys->stage;
        if (sys->alongside_count > 0) parallel++;
    }
    sb_printf(out, "%s: %d system%s each tick, %d stage%s deep", game, prog->systems.count,
              prog->systems.count == 1 ? "" : "s", stages, stages == 1 ? "" : "s");
    if (prog->systems.count > 1) {
        if (parallel == 0) sb_put(out, "; none can run at the same time");
        else sb_printf(out, "; %d can run alongside others", parallel);
    }
    sb_put(out, ".\nA system starts once everything it runs after is done.\n\n");

    // Group the display by dependency depth, preserving tick order within a
    // stage. The program's system order still governs execution and effects.
    int *next = arena_alloc(sizeof(int) * ((size_t)stages + 1u));
    memset(next, 0, sizeof(int) * ((size_t)stages + 1u));
    for (int i = 0; i < prog->systems.count; i++) next[prog->systems.items[i]->stage]++;
    int start = 0;
    for (int stage = 1; stage <= stages; stage++) {
        const int count = next[stage];
        next[stage] = start;
        start += count;
    }
    const decl **systems = arena_alloc(sizeof(*systems) * (size_t)prog->systems.count);
    for (int i = 0; i < prog->systems.count; i++) {
        const decl *sys = prog->systems.items[i];
        systems[next[sys->stage]++] = sys;
    }
    for (int i = 0; i < prog->systems.count; i++) {
        const decl *sys = systems[i];
        if (i > 0 && sys->stage != systems[i - 1]->stage) sb_put(out, "\n");
        sb_printf(out, "stage %-2d ", sys->stage);
        put_decl_name(out, sys, "", NULL);
        sb_put(out, "  ");
        put_system_kind(out, sys);
        put_hints_place(out, sys);
        sb_put(out, "\n");
        put_access(out, sys, false);
        put_access(out, sys, true);
        put_world_access(out, sys, false);
        put_world_access(out, sys, true);
        put_task_starts(out, sys);
        if (sys->preparation_reads) sb_put(out, "         reads scene readiness\n");
        put_one_thread(out, sys, true);
        put_gathers(out, sys);
        put_logged_groups(out, sys);
        for (int k = 0; k < sys->waits.count; k++) {
            const system_wait *w = &sys->waits.items[k];
            sb_put(out, "         after ");
            put_decl_name(out, w->on, "", NULL);
            sb_put(out, ": ");
            describe_wait(sys, w, "", out);
            if (w->through) {
                sb_put(out, " (and through ");
                put_decl_name(out, w->through, "", NULL);
                sb_put(out, ")");
            }
            sb_put(out, "\n");
        }
        if (sys->waits_unlisted) sb_printf(out, "         after %d more, through those\n", sys->waits_unlisted);
        sb_put(out, "         alongside ");
        for (int k = 0; k < sys->alongside.count; k++) {
            if (k) sb_put(out, ", ");
            put_decl_name(out, sys->alongside.items[k], "", NULL);
        }
        if (sys->alongside_count > sys->alongside.count) {
            sb_printf(out, " and %d more", sys->alongside_count - sys->alongside.count);
        }
        sb_put(out, sys->alongside_count ? "\n" : "nothing\n");
    }

    // Whose text, lists and grids systems change, where those share a heap:
    // what makes systems that change different owners' wait for each other
    int shared = 0;
    for (int pass = 0; pass < 2; pass++) {
        const decl **said = arena_alloc(sizeof(*said) * (size_t)(prog->components.count + prog->singletons.count + prog->events.count + prog->shared_structs.count + 1));
        int count = 0;
        for (int i = 0; i < prog->systems.count; i++) {
            const decl *sys = prog->systems.items[i];
            for (int k = 0; k < sys->heap_owners.count; k++) {
                const decl *owner = sys->heap_owners.items[k];
                if (!owner || owner->heap_id || owner->is_local || contains(said, count, owner)) continue;
                said[count++] = owner;
                if (!pass) continue;
                sb_put(out, count == 1 ? "\nSystems that change the text, lists or grids of any of these wait for each other, as they're kept in one heap:\n" : "");
                sb_put(out, "         ");
                put_decl_name(out, owner, "", NULL);
                sb_printf(out, ": %s\n", prog->shards ? "the match is split across servers"
                                       : owner->c_written ? "C can write it"
                                       : owner->is_scene ? "it's a scene's"
                                       : "it's the engine's own");
            }
        }
        if (!pass) shared = count;
        if (shared < 2) break; // One alone shares with nothing
    }

    if (prog->views.count > 0) {
        sb_put(out, "\nViews, every frame in this order (they only read, so nothing waits):\n");
        for (int i = 0; i < prog->views.count; i++) {
            sb_put(out, "         ");
            put_decl_name(out, prog->views.items[i], "", NULL);
            sb_put(out, "\n");
        }
    }

    if (prog->preparing) {
        sb_put(out, "\nScene preparation, before EarlySpawned, with match ticks waiting:\n");
        for (int i = 0; i < prog->handlers.count; i++) {
            const decl *h = prog->handlers.items[i];
            if (!h->preparation_owner) continue;
            sb_put(out, "         ");
            put_decl_name(out, h->preparation_owner, "", NULL);
            sb_put(out, ": prepare\n");
        }
    }
    bool handled = false, heard = false;
    for (int i = 0; i < prog->events.count; i++) {
        // (purrc --embed's own event, add_embed_players, is no part of the game either)
        if (prog->events.items[i] == prog->preparing || prog->events.items[i]->embed_own) continue;
        handled |= own_handlers(prog->events.items[i]) > 0;
        heard |= own_listeners(prog->events.items[i]) > 0;
    }
    if (handled) {
        sb_put(out, "\nEvent handlers, at the end of the tick, as their events are sent:\n");
        for (int i = 0; i < prog->events.count; i++) {
            const decl *event = prog->events.items[i];
            if (own_handlers(event) == 0 || event == prog->preparing || event->embed_own) continue;
            sb_put(out, "         ");
            put_decl_name(out, event, "", NULL);
            sb_put(out, ": ");
            bool first = true;
            for (int k = 0; k < event->handlers.count; k++) {
                if (event->handlers.items[k]->embed_own) continue;
                if (!first) sb_put(out, ", ");
                first = false;
                put_decl_name(out, event->handlers.items[k], "", NULL);
                if (event->handlers.items[k]->is_async) sb_put(out, " (async)");
            }
            sb_put(out, "\n");
        }
    }
    // A match event's local handlers hear it on each machine, outside the tick
    if (heard) {
        sb_put(out, "\nLocal handlers of the match's events, at the start of a frame, for what the ticks since the last one sent:\n");
        for (int i = 0; i < prog->events.count; i++) {
            const decl *event = prog->events.items[i];
            if (own_listeners(event) == 0) continue;
            sb_put(out, "         ");
            put_decl_name(out, event, "", NULL);
            sb_put(out, ": ");
            bool first = true;
            for (int k = 0; k < event->listeners.count; k++) {
                if (event->listeners.items[k]->embed_tap) continue;
                if (!first) sb_put(out, ", ");
                first = false;
                put_decl_name(out, event->listeners.items[k], "", NULL);
                if (event->listeners.items[k]->listens_verified) sb_put(out, " (verified)");
            }
            sb_put(out, "\n");
        }
    }

    // Tasks go on in a pass of their own, once the tick's changes are in
    bool tasks = false;
    for (int i = 0; i < prog->decls.count && !tasks; i++) {
        const decl *d = prog->decls.items[i];
        tasks = d->is_async && (d->kind == DECL_SYSTEM ? !d->is_local : d->runs_in[0]);
    }
    if (tasks) {
        sb_put(out, "\nTasks go on after the tick's changes, in the order they started; what they change applies after.\n");
        put_task_worlds(out, prog);
    }
}

// ---------------------------------------------------------------------------
// The schedule against a run's measured times (`purrc --schedule --measured
// <report.json>`, the report `purr run --profile` writes): what the systems
// took one after another, and the longest chain of waits, which no number of
// threads makes a tick shorter than. A wait off that chain costs nothing.

// The number after `"key":` in [from, end), or `otherwise`.
static double profile_number(const char *from, const char *end, const char *key, const double otherwise)
{
    const size_t len = strlen(key);
    for (const char *p = from; p + len + 3 < end; p++) {
        if (*p == '"' && strncmp(p + 1, key, len) == 0 && p[len + 1] == '"' && p[len + 2] == ':') return strtod(p + len + 3, NULL);
    }
    return otherwise;
}

// A report row's name, unescaped, into `out`; where it ends in the text.
static const char *profile_name(const char *p, const char *end, sb *out)
{
    for (; p < end && *p != '"'; p++) {
        if (*p == '\\' && p + 1 < end) p++;
        sb_printf(out, "%c", *p);
    }
    return p;
}

// "  (on one thread: it changes the singleton Score (game.purr:4))", "  (across threads)" or "  (once)".
static void put_threads(sb *out, const decl *sys)
{
    sb why = {0};
    loc at;
    if (system_one_thread(sys, "", NULL, &why, &at)) {
        sb_printf(out, "  (on one thread: %s", why.data);
        put_place(out, at);
        sb_put(out, ")");
    } else if (system_splits(sys) || system_splits_in_order(sys)) {
        sb_put(out, "  (across threads)");
    } else if (!sys->per_entity) {
        sb_put(out, "  (once)");
    }
}

// One group of a report's rows (its systems, or its views) against the waits
// among `items`: what they took one after another, the longest chain of
// waits, and the costliest. `per` is how many ticks or frames the rows' totals
// are over. Returns how many rows the code hasn't got.
static int put_measured(sb *out, decl *const *items, const int count, const char *rows, const char *numbered,
                        const double per, const char *each, const char *what)
{
    // Its rows end at a "]," that ends a line (a name can hold one: `Fill(int[4], float)`), whichever way the
    // file's lines end: a checkout may have made them Windows'
    const char *rows_end = strstr(rows, "],");
    while (rows_end && rows_end[2] != '\n' && rows_end[2] != '\r') rows_end = strstr(rows_end + 2, "],");
    if (!rows_end) rows_end = rows + strlen(rows);
    double *cost = arena_alloc(sizeof(double) * (size_t)(count + 1));
    double *finish = arena_alloc(sizeof(double) * (size_t)(count + 1));
    int *before = arena_alloc(sizeof(int) * (size_t)(count + 1));
    bool *measured = arena_alloc(sizeof(bool) * (size_t)(count + 1));
    bool *said = arena_alloc(sizeof(bool) * (size_t)(count + 1));
    for (int i = 0; i < count; i++) {
        cost[i] = 0;
        measured[i] = said[i] = false;
    }
    static const char row_start[] = "{\"source\":{\"name\":\"";
    int unknown = 0;
    for (const char *p = strstr(rows, row_start); p && p < rows_end; p = strstr(p, row_start)) {
        sb name = {0};
        sb_put(&name, "");
        p = profile_name(p + sizeof row_start - 1, rows_end, &name);
        const char *row_end = strstr(p, "\"max_frame_ms\"");
        if (!row_end || row_end > rows_end) row_end = rows_end;
        const int line = (int)profile_number(p, row_end, "line", 0);
        const double total = profile_number(p, row_end, "total_ms", 0);
        // By its name as the profiler has it; a build with names left out says "system <n>"
        int found = -1;
        for (int i = 0; i < count && found < 0; i++) {
            const decl *d = items[i];
            sb own = {0};
            put_plain_name(&own, d, NULL);
            const diag_name named = diag_named(d->at, d->qualified);
            sb index = {0};
            sb_printf(&index, "%s %d", numbered, d->index);
            // (as the developer of a front end's has it, who can have written two of a name and a line as one)
            const bool theirs = named.name && strcmp(named.name, name.data) == 0 && (line == 0 || line == named.line);
            if ((strcmp(own.data, name.data) == 0 && (line == 0 || line == d->at.line)) || strcmp(index.data, name.data) == 0
                || (theirs && !measured[i])) found = i;
        }
        if (found < 0) unknown++;
        else {
            cost[found] += per > 0 ? total / per : 0;
            measured[found] = true;
        }
    }

    // They're in the order they run in, so what one waits for is before it
    double sum = 0, longest = 0;
    int last = -1, ran = 0;
    for (int i = 0; i < count; i++) {
        const decl *d = items[i];
        finish[i] = 0;
        before[i] = -1;
        for (int k = 0; k < d->waits.count; k++) {
            const int on = d->waits.items[k].on->index;
            if (on >= 0 && on < i && (before[i] < 0 || finish[on] > finish[i])) {
                finish[i] = finish[on];
                before[i] = on;
            }
        }
        finish[i] += cost[i];
        sum += cost[i];
        ran += measured[i];
        if (finish[i] > longest) {
            longest = finish[i];
            last = i;
        }
    }
    sb_printf(out, "         %d of %d %ss ran\n", ran, count, numbered);
    if (per <= 0 || sum <= 0) {
        sb_printf(out, "         nothing to go by: no %s was measured\n", each);
        return unknown;
    }
    sb_printf(out, "%9.3f ms a %s, the %ss one after another\n", sum, each, numbered);
    sb_printf(out, "%9.3f ms, the longest chain of %ss that wait for each other: %s\n", longest, numbered, what);

    sb_printf(out, "\nThat chain, last to first (a wait that isn't on it costs the %s nothing):\n", each);
    for (int i = last; i >= 0; i = before[i]) {
        const decl *d = items[i];
        sb_printf(out, "%9.3f ms  ", cost[i]);
        put_decl_name(out, d, "", NULL);
        if (!d->is_view) put_threads(out, d);
        sb_put(out, "\n");
        for (int k = 0; before[i] >= 0 && k < d->waits.count; k++) {
            const system_wait *w = &d->waits.items[k];
            if (w->on->index != before[i]) continue;
            sb_put(out, "               after ");
            put_decl_name(out, w->on, "", NULL);
            sb_put(out, ": ");
            describe_wait(d, w, "", out);
            sb_put(out, "\n");
            break;
        }
    }

    sb_printf(out, "\nThe costliest %ss:\n", numbered);
    for (int shown = 0; shown < 12; shown++) {
        int most = -1;
        for (int i = 0; i < count; i++) if (!said[i] && cost[i] > 0 && (most < 0 || cost[i] > cost[most])) most = i;
        if (most < 0) break;
        said[most] = true;
        sb_printf(out, "%9.3f ms  %2.0f%%  ", cost[most], cost[most] * 100.0 / sum);
        put_decl_name(out, items[most], "", NULL);
        if (!items[most]->is_view) put_threads(out, items[most]);
        bool on_chain = false;
        for (int i = last; i >= 0; i = before[i]) on_chain |= i == most;
        sb_put(out, on_chain ? ", on the chain\n" : "\n");
    }
    return unknown;
}

bool print_schedule_measured(const program *prog, const char *path, sb *out)
{
    FILE *f = fopen(path, "rb");
    sb text = {0};
    if (f) {
        char block[4096];
        size_t got;
        while ((got = fread(block, 1, sizeof block - 1, f)) > 0) {
            block[got] = 0;
            for (size_t i = 0; i < got; i++) if (!block[i]) block[i] = ' ';
            sb_put(&text, block);
        }
        fclose(f);
    }
    const char *rows = text.data ? strstr(text.data, "\"systems\":[") : NULL;
    const char *ticks_at = text.data ? strstr(text.data, "\"ticks\":{") : NULL;
    if (!f || !rows || !ticks_at || !strstr(text.data, "\"schema\":\"purr.profile\"")) {
        say_error("%s '%s'; --measured takes the report `purr run --profile <report.json>` writes",
                f ? "no measured systems in" : "can't read", path);
        return false;
    }
    const double ticks = profile_number(ticks_at, rows, "count", 0);
    const char *file = path;
    for (const char *p = path; *p; p++) if (*p == '/' || *p == '\\') file = p + 1;
    sb_printf(out, "\nMeasured (%s, %.0f tick%s):\n", file, ticks, ticks == 1 ? "" : "s");
    int unknown = put_measured(out, prog->systems.items, prog->systems.count, rows, "system", ticks, "tick",
                               "no tick is shorter, on any number of threads");
    sb_put(out, "         A system's time is from its start to its end, whatever threads its entities ran on.\n");

    // The frame's views the same way: they run in order on one thread, so
    // their chain is what running them at once would leave of them
    const char *views = strstr(rows, "\"views\":[");
    const char *frames_at = strstr(text.data, "\"frames\":{");
    const double frames = frames_at ? profile_number(frames_at, frames_at + 200, "measured", 0) : 0;
    if (views && prog->views.count && frames > 0) {
        sb_printf(out, "\nMeasured views (%.0f frame%s; they run one after another today):\n", frames, frames == 1 ? "" : "s");
        unknown += put_measured(out, prog->views.items, prog->views.count, views, "view", frames, "frame",
                                "what they'd take run at once");
        sb_put(out, "         Views wait over what their parameters read and write, and over the heap that holds this machine's own\n"
                    "         text and lists.\n");
    }
    if (unknown) {
        sb_printf(out, "\n         %d measured system%s or view%s not in this code: the report is from another build\n", unknown,
                  unknown == 1 ? "" : "s", unknown == 1 ? " is" : "s are");
    }
    return true;
}
