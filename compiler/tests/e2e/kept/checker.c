// Looks for predicted ticks a client kept (purr_game.near_same) that running them again would have made otherwise.
//
// The same match is played twice in lockstep, with the same seeds, inputs, datagrams and clock: `kept` as it ships, and
// `again` with near_same taken away, so that every confirmed tick has the predicted ones after it run again. Nothing here
// goes by how a world keeps its rows: only by what a view packet says of it, and which entities are tagged as far
// (purr_has_purr_far). After each update of each client:
//
// - The two must be at the same ticks, and the confirmed worlds the same by their hash. Only after a
//   burst may one confirm a tick some frames later: an update runs so many ticks at most (catch_up_room in session.c), and
//   `kept` runs some that `again` has as predicted. Counted, and wrong once they are apart for three seconds.
//   From there on they don't send the same, nor does the network lose the same, so an input may come too late in one alone:
//   where they learn of that at different ticks, or confirm worlds that differ, the seed ends, counted too.
// - Of the last predicted world and the one before it (what a view blends), every field of every entity that is near in
//   both, every singleton, and the input of each player who owns something near must be the same. The worlds between
//   them aren't seen, but these two were run from them.
// - What is far in `kept` must be, all of it, as one confirmed tick of the last quarter of a second had it, and be just
//   what is far from the player in that tick; in `again`, as the last confirmed tick has it. So a far row isn't left
//   out of the comparison: it is held against the match itself. All but one marked `touched` of late: near code, a task or
//   code that runs for nothing in particular wrote it in a predicted tick.
// - Each time near_same says a confirmed tick came out as predicted (each third with Prediction.Owned), every field of every near entity and of
//   every singleton that predicted ticks write must be the same in the two worlds it was asked about, and no near entity may be in one
//   alone: of those only the confirmed one has, by where that world has them. Nothing marked is left out of this: how
//   something far changed what's near is known once the tick is confirmed.
// - In the balls' matches, a predicted tick that isn't as confirmed, though the one before was and the inputs of all near are,
//   must be as confirmed in every near row that isn't marked: the two clients may be wrong together (check_guess).
// - What each client draws is made as an engine makes it, a frame (purr_frame) and then its view packet, with a purr_local
//   of its player's that stays from frame to frame. A drawn world is one of its own, of near things from the predicted
//   worlds and far ones from the confirmed, so nothing in it has a place of either's: all goes by what an entity is, its
//   birth and lineage. In both clients each near thing must be just as the predicted worlds drawn alone have it, and each
//   far one just as the confirmed ones do: every field, its owner's flags, its parent. Nothing twice, nothing that is in
//   neither, and nothing missing (check_drawn says which two are). What the games' views saw must be what the packet has.
// - In the games whose inputs' cameras move (looks, whose match reads none of it, and turns, which reads how one is turned):
//   a predicted world has, of each other player with something near, the camera the last confirmed tick has, or a later one
//   that came early, and never an older one, nor one older than run again has; and so has what a view sees. Where the match reads the turn, near_same never says
//   yes to a tick that had another. (Who is far away has theirs as old as
//   all that is far, and in a frame as the confirmed world has it that what is far is drawn from.)
// - In a sharded world, a frame and a packet of all the worlds a machine draws, its player's shard's and the others it follows:
//   nothing is there twice, though two of them can own it for a moment, and nothing near that one owns is missing, but
//   what a predicted tick made out there. What the views saw must be what the packet has (check_shards_drawn).
// - What the last predicted tick made is tagged as far where predict_far would tag it, and only there (check_born).
// - Then what the two draw must be the same, and the events local handlers hear.
//
// - In the game of things under others, every tree of every world must hold: no ring, each entity once among the children of
//   what it is under, and in a split world a tree wholly one shard's (check_trees, in the clients' worlds and each shard's).
//
// By design, and so not wrong:
// - What a predicted tick makes too far away to be predicted is tagged as far at once, and drawn once it is confirmed. A
//   confirmed tick may then have it, or not, with the predicted ticks kept.
// - Where a drawn thing's row or slot is, and in what order: each of the worlds has its own, kept ones others than made anew.
// - For some seconds, how far behind the confirmed ticks the two draw what is far: the clock for that goes by how many
//   stood ready in each frame, and one of the two may have run fewer in one. Each is still held against its own worlds.
//
// The edge of predictionRange waits (purr_row_waits in the game's C; take this paragraph, `waiting` and all that asks for it out
// with that rule): in a tick near_same keeps, the values of what is in the outermost tenth of the range, in the predicted
// world and the confirmed one both and no farther apart in them than a hundredth of the range (astray), may differ, until the predictions run again, a quarter of a second after they last did
// at most (or half a one with --spread: the old ones stand, and what waits in them does, until others have taken their place.
// So each run of them from a confirmed world has a number, which its worlds carry, and what waits is noted by it). The checker has its own idea of where that is (box_of, held against what predict_far tags), asks each time
// near_same says yes, and lets nothing else differ: not what is there, what it's made of, what it's under, whose it is, nor
// anything the player's own, of a player not predicted, or a singleton. (Not looked at: an entity's snaps, of which a packet says
// nothing, and its scene, as these games have one.) Such a row is marked as `tainted` in both clients'
// predicted ticks, and what it may have changed is as with what is far. The end tells how many waited, how long, and
// the farthest what waited was drawn from where it is drawn with all run again.
//
// Left out, each counted and told at the end:
// - An entity far in one and near in the other, or ended there. It crossed the edge since the tick `kept` has what's far
//   from, which the check above holds to a quarter of a second. Only with predictionRange, and never one the player owns. In
//   a sharded world so is one only one of the two has here, where a neighbour's predicted ticks have it as far (far_beside).
//   While there is one: what only one of the two has that isn't the player's own, as what crossed may have made it or hit it,
//   and singletons. Each is still held against the worlds it is drawn from.
// - A near row marked `tainted` (base.purr): something far was close enough to change it. That it may differ is a
//   finding of its own (`--strict` has it fail). So with what is gone in one of the two, where something far was close
//   enough to end it (far_close), what lies by the way something went that is far in one and near in the other
//   (crossed_by: the marks leave room for a quarter of a second, and that one moved all predicted ticks), and what was given or taken in one alone, by code that chooses among all there are: the
//   player's own is never far in a kept tick but where a predicted one took it from them.
// - In the predicted worlds, a singleton that predicted ticks don't write in either (purr_predicts_<Singleton> in the game's
//   C says which): it must be as the last confirmed tick has it, and drawn just as confirmed. One that has objects has those of
//   an earlier tick in them where no predicted tick ever uses it: views alone are asked for these.
// - What a predicted tick gave the player while it was far, until that is confirmed: it goes on from as old as it was, or
//   without it (`--strict-given` has it fail).
// - With predictionRange, what became far in a predicted tick, when nothing was in the confirmed one: left as that tick had
//   it, which is no confirmed one's. In a sharded world, what comes from another shard or back from it too (went_over), what
//   is near by that shard's predicted ticks, and another player's things while the two guess that player's inputs otherwise
//   (guessed_apart).
// - In a sharded world with ties (ties.purr), by what the worlds of every shard near show. The marks go along with what a
//   neighbour hands over or shows, and a tie that was far when it came is marked, as it goes on from as old as it was
//   (marks_after). What one of the two alone has here may be in the other's client of another shard, where it has to be the
//   same (same_elsewhere), or come of something that was far in the other's run of that tick (spun_by_crossed). And `again`
//   has of a neighbour what `kept` had when it ran that tick (copies_from), as kept ticks aren't told when it runs its own again.
// - With early inputs, the near rows after a frame shorter than a tick: what came of others' inputs has ticks run again once
//   a tick at most (early_predict_from in session_early.h), or sooner with any other run, so `again` may have used it a
//   frame before `kept`. After a frame of a tick or longer nothing waits, and those are compared. And, with them, where the
//   two confirmed ticks in other frames, until all ticks they had predicted then are confirmed: the server goes by what each
//   says it has in what it tells it of others' inputs, so one may hear of a press some frames before the other.
// - In a sharded world, a frame after an update that left something one client predicted to go to another shard out of that
//   one's predicted world: an update looks for what its ticks hand over four times at most, and the next finds the rest
//   (hands_over_yet). `again` has to find more of it at once than `kept`, which has most from the updates before.
// - [Native] fields: a C library's own handles, and the marks.
// - The last bit of a blend, between two ways to draw the same (only_rounded). Between the two clients nothing.
//
// Not looked at: how a view eases what a run again moved (purr_local_correct; predict_draw_test.c), and from which of the
// worlds drawn a thing is that two of them own (shards_twice_test.c).
//
//     purrc_kept_ticks_<game>_<mode> [--seeds n] [--from seed] [--seed seed] [--frames n] [--seconds n] [--strict]
//                              [--strict-given] [--spread] [--pools] [--broken] [--broken-drawn guess|late|frame] [--broken-edge inside|long|astray]
//                              [--broken-camera given|read] [--tell n]
//
// --seed plays one and tells every line. --seconds goes on with new seeds until then. --spread has `kept` run its predicted
// ticks again for their age a few an update (session_anew.h), as a machine they're too much for in one: they may be twice as
// old. --pools has the server and each client run their ticks on another number of threads: one, two, three, eight, or what the
// machine has. --broken has every confirmed tick
// keep the predicted ones, and --broken-drawn has `kept` draw all from the predicted worlds, all a tick late, or its frame
// alone without the confirmed ones: each is then wrong if nothing is found. So with --broken-edge, which has what is just inside
// the edge, in the tenth of the range before it, wait too, what is farther from its confirmed place than may, or what waits go on
// with its old values when the predictions run again; and with --broken-camera, where kept ticks aren't given the others' cameras,
// or stand though one was turned otherwise, which the match reads.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "inspect_value.h"
#include "jobs_in_turn.h"
#include "purr/embed_game.h"
#include "purr/events.h"
#include "purr/inspect.h"
#include "purr/jobs.h"
#include "purr/session.h"
#if KEPT_SHARDS
#include "purr/shard_client.h"
#include "purr/shards.h"
#endif
#include "purr/time.h"
#if KEPT_THREADS
#include "purr/platform.h"
#define KEPT_POOL purr_platform_jobs()
#else
#define KEPT_THREADS 0
#define KEPT_POOL NULL
#endif

extern const purr_embed_game purr_game_embed;
extern const purr_layout purr_game_layout;

// How a packet has each type. In a game with objects that several places have, a field with one has a plain value there, all
// that the object holds, so the layout isn't the worlds'. Only the schema is made from it: the build has the game call this
// for purr_schema_json (compiler/tests/CMakeLists.txt)
static const purr_layout *packets;
uint32_t purr_schema_json(const purr_layout *layout, const purr_embed_game *embed, uint64_t hash, uint64_t types_hash, const char *title,
                          uint32_t tick_rate, const purr_dev_command *dev, char *out, uint32_t capacity)
{
    (void)embed, (void)hash, (void)types_hash, (void)title, (void)tick_rate, (void)dev, (void)out, (void)capacity;
    packets = layout;
    return 0;
}

#ifndef KEPT_OWNED
#define KEPT_OWNED 0
#endif
#ifndef KEPT_SHARDS
#define KEPT_SHARDS 0
#endif

#ifndef KEPT_MINTS
#define KEPT_MINTS 0
#endif
#ifndef KEPT_ALL
#define KEPT_ALL 0
#endif
#ifndef KEPT_PLAIN
#define KEPT_PLAIN 0
#endif
#ifndef KEPT_FILTERS
#define KEPT_FILTERS 0
#endif
#define KEPT_RANGE (!KEPT_OWNED && !KEPT_PLAIN) // What is near goes by where it is, and waits at the edge
#define KEPT_CROSSES (!KEPT_OWNED || KEPT_FILTERS) // What is far changes with the confirmed ticks, which kept ones don't follow at once
#ifndef KEPT_LOOKS
#define KEPT_LOOKS 0
#endif
#ifndef KEPT_TURNS
#define KEPT_TURNS 0
#endif
#if KEPT_ALL
static bool purr_has_purr_far(const void *world, purr_entity e)
{
    (void)world;
    (void)e;
    return false;
}
#endif

#define PLAYERS 4u
#define RING 64u
#define STALE_SECONDS (spreads ? 0.5 : 0.25) // session.c's FAR_STALE_SECONDS, or twice that
#define NAMES 256u
#define RANGE 20.0 // base.purr's predictionRange
#define EDGE (RANGE / 10.0)
#define WITHIN (RANGE / 100.0) // How far from its confirmed place what waits may be predicted
#define WAITING 256u

// What may be marked, in each game
#if KEPT_KIND_CROWD
#define EACH_MARKED(X) X(Hero) X(Unit)
#elif KEPT_KIND_SHOTS
#define EACH_MARKED(X) X(Hero) X(Shot) X(Mob) X(Nest)
#elif KEPT_KIND_LINKS
#define EACH_MARKED(X) X(Hero) X(Thing) X(Follower)
#elif KEPT_KIND_OWNERS
#define EACH_MARKED(X) X(Hero) X(Crate)
#elif KEPT_KIND_MANAGERS
#define EACH_MARKED(X) X(Hero) X(Leaf) X(Lamp)
#elif KEPT_KIND_SIGHT
#define EACH_MARKED(X) X(Hero) X(Ghost) X(Post)
#elif KEPT_KIND_BAGS
#if KEPT_MINTS
#define EACH_MARKED(X) X(Hero) X(Carrier) X(Rack) X(Chain) X(Purse) X(Dropped) X(Shelf) X(Mint)
#else
#define EACH_MARKED(X) X(Hero) X(Carrier) X(Rack) X(Chain) X(Purse) X(Dropped) X(Shelf)
#endif
#elif KEPT_KIND_HUNTS
#define EACH_MARKED(X) X(Hero) X(Mob) X(Rocket) X(Part)
#elif KEPT_KIND_CARRIED
#define EACH_MARKED(X) X(Hero) X(Cart) X(Box) X(Label)
#elif KEPT_KIND_CHORES
#define EACH_MARKED(X) X(Hero) X(Worker)
#elif KEPT_KIND_TIES
#define EACH_MARKED(X) X(Hero) X(Bob) X(Tie)
#elif KEPT_KIND_BALLS
#define EACH_MARKED(X) X(Hero) X(Ball) X(Pusher) X(Floor) X(Strip)
#endif

static int frames_each = 480, tell_most = 6;
static bool spreads; // --spread
static bool pools;   // --pools
static bool strict, strict_given, broken;
static enum { DRAWS_RIGHT, DRAWS_GUESS, DRAWS_LATE, DRAWS_FRAME } draws; // What --broken-drawn has `kept` draw wrong
static enum { EDGE_RIGHT, EDGE_INSIDE, EDGE_LONG, EDGE_ASTRAY } edges; // ...and --broken-edge has wait
static enum { CAMERA_RIGHT, CAMERA_GIVEN, CAMERA_READ } cameras;           // ...and --broken-camera has it miss of the others' cameras

#define MUST(condition) \
    do { \
        if (!(condition)) { \
            printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            exit(2); \
        } \
    } while (0)

// ---------------------------------------------------------------------------
// A world as a view packet of it alone has it, unblended: what an engine's inspector shows

typedef struct entry {
    purr_entity entity;
    uint32_t place;
} entry;

enum { MARK_GHOST = 2 };

typedef struct seen {
    bool there;
    uint32_t tick, ahead; // Of the match's, and past the last confirmed
    purr_packet match;
    uint32_t count, room;
    entry *sorted;
    uint8_t *far, *marked, *touched; // By place
    uint64_t clock; // The birth the next thing made gets
} seen;

static purr_local quiet; // A machine's local state with nothing in it but whose machine it is
static int32_t mark_at[NAMES], touch_at[NAMES]; // Where a type has its `tainted` and its `touched`, -1 for none
static uint8_t writers[NAMES][64]; // A singleton's: the systems that write it, by number, as KEPT_C has them (learn_predicted)
static bool always[NAMES];         // ...and code that isn't a system's may
static bool skipped_field[NAMES][64], skipped_type[NAMES], of_match[NAMES]; // ...and a singleton that is the match's, not a machine's
static bool held_field[NAMES][64]; // Has an object that several places can have
static int32_t mark_in[NAMES];     // A singleton whose `tainted` is in one beside it, <Name>Mark
static int32_t looked_at[NAMES]; // Where a component has the position views tell of (base.purr): -1 for none
static int32_t placed_at[NAMES]; // ...or any
static uint8_t placed_dims[NAMES];

static int by_entity(const void *x, const void *y)
{
    const purr_entity *a = &((const entry *)x)->entity, *b = &((const entry *)y)->entity;
    if (a->birth != b->birth) return a->birth < b->birth ? -1 : 1;
    if (a->lineage != b->lineage) return a->lineage < b->lineage ? -1 : 1;
    return 0;
}

static uint32_t place_in(const seen *s, const purr_entity e)
{
    const entry key = {e, 0};
    const entry *at = bsearch(&key, s->sorted, s->count, sizeof key, by_entity);
    return at ? at->place : UINT32_MAX;
}

// Which singletons a predicted tick may write: purr_predicts_<Singleton> in the game's C, a return of true, false or some of
// the systems it runs. (What follows from that is checked, not that it's right)
static void learn_predicted(void)
{
    if (KEPT_ALL) return;
    FILE *f = fopen(KEPT_C, "rb");
    MUST(f);
    static char line[65536];
    int32_t type = -1;
    uint32_t found = 0;
    static const char start[] = "PURR_HELPER bool purr_predicts_";
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, start, sizeof start - 1u)) {
            type = -1;
            for (uint32_t t = 0; t < packets->type_count; t++) {
                char name[128];
                snprintf(name, sizeof name, "%s(", packets->types[t].name);
                for (char *c = name; *c; c++) if (*c == '.') *c = '_';
                if (!strncmp(line + sizeof start - 1u, name, strlen(name))) type = (int32_t)t;
            }
            MUST(type >= 0);
        } else if (type >= 0 && strstr(line, "return ")) {
            always[type] = strstr(line, "return true") != NULL;
            for (const char *at = line; (at = strstr(at, "purr_selected[")) != NULL;) {
                const uint32_t system = (uint32_t)atoi(at += 14);
                MUST(system / 8u < sizeof writers[0]);
                writers[type][system / 8u] |= (uint8_t)(1u << system % 8u);
            }
            type = -1;
            found++;
        }
    }
    fclose(f);
    MUST(found);
}

static bool predicts(const void *world, const uint32_t type)
{
#if KEPT_ALL
    (void)world;
    (void)type;
    return true;
#else
    const purr_world *w = world;
    if (!strcmp(packets->types[type].name, "Time")) return true;
    bool any = always[type];
    for (uint32_t i = 0; i < sizeof w->purr_selected; i++) any |= w->purr_selected[i] && (writers[type][i / 8u] >> i % 8u & 1u);
    return any;
#endif
}

#if KEPT_KIND_BAGS
static bool predicts_named(const void *world, const char *name)
{
    for (uint32_t t = 0; t < packets->type_count; t++) if (!strcmp(packets->types[t].name, name)) return predicts(world, t);
    return false;
}
#endif

static void learn_types(void)
{
    MUST(packets->type_count <= NAMES);
    for (uint32_t i = 0; i < purr_game_layout.match.singleton_count; i++) of_match[purr_game_layout.match.singletons[i].type] = true;
    purr_local_init(&quiet);
    // A package's own handles, which its C keeps ([Native]), and the marks
    static const char *const natives[] = {"tainted", "unsure", "touched", "run", "id", "cache", "settingsApplied", "box", "sphere", "capsule", "mesh", "hull",
                                          "heightField", "body"};
    for (uint32_t t = 0; t < packets->type_count; t++) {
        const purr_layout_type *type = &packets->types[t];
        mark_at[t] = touch_at[t] = looked_at[t] = placed_at[t] = mark_in[t] = -1;
        skipped_type[t] = !strcmp(type->name, "purr_far"); // (Tags are compared by themselves)
        bool own = false; // Box3D's Physics: all of it from `bodies` on is its C's
        for (uint32_t f = 0; f < type->field_count && f < 64u; f++) {
            if (!strcmp(type->fields[f].name, "tainted")) mark_at[t] = (int32_t)type->fields[f].offset;
            if (!strcmp(type->fields[f].name, "touched")) touch_at[t] = (int32_t)type->fields[f].offset;
            if (type->fields[f].kind == PURR_LAYOUT_FLOAT && type->fields[f].dim >= 2
                && (!strcmp(type->fields[f].name, "at") || !strcmp(type->fields[f].name, "localPosition"))) looked_at[t] = (int32_t)type->fields[f].offset;
            if (looked_at[t] == (int32_t)type->fields[f].offset || (!strcmp(type->name, "Box3D.Body") && !strcmp(type->fields[f].name, "position"))) {
                placed_at[t] = (int32_t)type->fields[f].offset;
                placed_dims[t] = (uint8_t)(type->fields[f].dim < 3u ? type->fields[f].dim : 3u);
            }
            for (uint32_t n = 0; n < sizeof natives / sizeof *natives; n++) {
                if (!strcmp(type->fields[f].name, natives[n]) && type->fields[f].kind == PURR_LAYOUT_LONG) skipped_field[t][f] = true;
                if ((n == 5u || n == 6u) && !strcmp(type->fields[f].name, natives[n])) skipped_field[t][f] = true;
            }
            own |= !strcmp(type->name, "Box3D.Physics") && !strcmp(type->fields[f].name, "bodies");
            own |= !strcmp(type->name, "purr_shard_state"); // What a shard has for others, of far things too: a client sends none
            if (own) skipped_field[t][f] = true;
            // What's told of by itself: their keys are numbers of objects (bags.h)
            if ((!strcmp(type->name, "Rack") && !strcmp(type->fields[f].name, "weights")) || (!strcmp(type->name, "Shelf") && !strcmp(type->fields[f].name, "won"))) skipped_field[t][f] = true;
            MUST(!strcmp(type->fields[f].name, purr_game_layout.types[t].fields[f].name));
            held_field[t][f] = purr_game_layout.types[t].fields[f].kind == PURR_LAYOUT_OBJECT;
        }
    }
    for (uint32_t t = 0; t < packets->type_count; t++) {
        char name[128];
        snprintf(name, sizeof name, "%sMark", packets->types[t].name);
        for (uint32_t m = 0; m < packets->type_count; m++) if (mark_at[m] >= 0 && !strcmp(packets->types[m].name, name)) mark_in[t] = (int32_t)m;
    }
}

// The tick a singleton is marked as of, one up (0: it isn't)
static bool section_of(const purr_packet *p, uint32_t kind, uint32_t type, purr_packet_part *out);
static int64_t singleton_mark(const purr_packet *p, const uint32_t type)
{
    const uint32_t in = mark_in[type] >= 0 ? (uint32_t)mark_in[type] : type;
    int64_t mark = 0;
    purr_packet_part part;
    if (mark_at[in] >= 0 && section_of(p, PURR_PACKET_SINGLETON, in, &part) && part.count) memcpy(&mark, part.values + mark_at[in], sizeof mark);
    return mark;
}

// Marks are the tick they were made in, one up. One from before what `kept` has far things from changes nothing now
static bool mark_counts(const int64_t mark, const uint32_t tick, const uint32_t ahead)
{
    return mark > (int64_t)tick - (int64_t)ahead - (int64_t)(STALE_SECONDS * 60.0) - 1;
}

// `world` says what is far: NULL for what the packet itself has as far
static void see_entities(seen *s, const void *world)
{
    s->count = purr_packet_entities(s->match.bytes, s->match.size);
    if (s->count > s->room) {
        s->room = s->count + 64u;
        s->sorted = realloc(s->sorted, s->room * sizeof *s->sorted);
        s->far = realloc(s->far, s->room);
        s->marked = realloc(s->marked, s->room);
        s->touched = realloc(s->touched, s->room);
        MUST(s->sorted && s->far && s->marked && s->touched);
    }
    for (uint32_t i = 0; i < s->count; i++) {
        const purr_entity e = purr_packet_entity(s->match.bytes, s->match.size, i, NULL);
        s->sorted[i] = (entry){e, i};
        s->far[i] = world && purr_has_purr_far(world, e);
        s->marked[i] = s->touched[i] = 0;
    }
    qsort(s->sorted, s->count, sizeof *s->sorted, by_entity);
    uint32_t at = 0;
    purr_packet_part part;
    while (purr_packet_next(s->match.bytes, s->match.size, &at, &part)) {
        const bool tags = !world && part.kind == PURR_PACKET_COMPONENT && !strcmp(packets->types[part.type].name, "purr_far");
        for (uint32_t i = 0; tags && i < part.count; i++) s->far[part.rows[i]] = 1;
        for (int n = 0; part.kind == PURR_PACKET_COMPONENT && n < 2; n++) {
            const int32_t where = n ? touch_at[part.type] : mark_at[part.type];
            for (uint32_t i = 0; where >= 0 && i < part.count; i++) {
                int64_t mark;
                memcpy(&mark, part.values + (size_t)i * part.stride + where, sizeof mark);
                if (mark && mark_counts(mark, s->tick, s->ahead)) (n ? s->touched : s->marked)[part.rows[i]] = 1;
            }
        }
    }
#if KEPT_SHARDS
    for (uint32_t i = 0; i < s->count; i++) { // Gone to another shard in a predicted tick: its marks, which are this one's alone, went
        if (world && purr_has_purr_ghost(world, purr_packet_entity(s->match.bytes, s->match.size, i, NULL))) s->marked[i] |= MARK_GHOST;
    }
#endif
    for (uint32_t i = 0; i < s->count; i++) { // What's under one goes with it
        uint32_t up = i;
        for (int depth = 0; depth < 64 && up < s->count; depth++) {
            s->marked[i] |= s->marked[up];
            s->touched[i] |= s->touched[up];
            memcpy(&up, s->match.bytes + PURR_PACKET_HEADER + (size_t)up * PURR_PACKET_ENTITY + 24u, sizeof up);
        }
    }
}

// ...with what is far as `tags` has it, a copy of `world`
static void see_blended(seen *s, const void *world, const void *previous, const float alpha, const void *tags, const uint32_t tick, const uint32_t ahead)
{
    s->there = world != NULL;
    s->tick = tick;
    s->ahead = ahead;
    s->count = 0;
    if (!world) return;
    s->clock = ((const purr_world *)world)->purr_identity_clock;
    s->match.unheard = true;
    purr_game_embed.view(world, previous, alpha, &quiet, tick, &s->match);
    see_entities(s, tags);
}

static void see(seen *s, const void *world, const uint32_t tick, const uint32_t ahead) { see_blended(s, world, NULL, 1.0f, world, tick, ahead); }

static void unsee(seen *s)
{
    purr_packet_free(&s->match);
    free(s->sorted);
    free(s->far);
    free(s->marked);
    free(s->touched);
    *s = (seen){0};
}

static bool section_of(const purr_packet *p, const uint32_t kind, const uint32_t type, purr_packet_part *out)
{
    uint32_t at = 0;
    while (purr_packet_next(p->bytes, p->size, &at, out)) if (out->kind == kind && out->type == type) return true;
    return false;
}

// ---------------------------------------------------------------------------
// What is found

typedef struct tally {
    char name[96];
    uint64_t count;
    uint64_t seed;
} tally;

typedef struct found {
    uint64_t seeds, frames, rows, far_rows, edge, marked, marked_off, views, inputs, events, confirmed, kept, whole, newer, plain, given, later, waiting, apart, said, guessed, two, births, births_out, objects, numbered, pairs, pairs_off;
    uint64_t wrong, wrong_seeds, first_seed;
    uint32_t oldest;
    uint64_t waited, waited_ticks, waited_drawn; // Rows that waited, the ticks kept with one, and frames that drew one elsewhere
    uint64_t went, went_far, followed, came;     // What goes with what it holds
    uint64_t handing;                            // Frames in which an update left hand-overs for the next to find
    uint64_t twos, two_frames;                   // Things two worlds of a machine own, and the frames with any
    uint64_t elsewhere, spun, copies;            // ...in one shard's client or another's, made by what is far in one, and neighbours `again` was given as `kept` had them
    uint32_t waited_most;                        // Ticks one waited
    uint64_t waited_tenth, waited_half, waited_unit; // ...those off by more than a tenth of a unit, than half a one and than one
    double waited_off, waited_own;               // How far one was drawn from where it is, and how far something of the player's own
    double waited_long, waited_lit;              // For how many seconds, and how many of them confirmed ticks came in
    uint64_t cameras, cameras_early, cameras_apart;             // Of the others that were looked at, and those later than the confirmed tick's
    uint64_t yes, no, no_near;                   // What filters said of the things of confirmed ticks, and of the last those still predicted
    uint64_t handed;                             // Another's rows whose inputs the two guess otherwise, in a sharded world
    double waited_near;                          // How near the player's own one was that was off by more than a tenth
    uint64_t waited_seed;
    tally wrongs[32], marks[32];
} found;

static found all;
static uint64_t now_seed;
static bool two_matches; // Nothing more of this seed can be compared
static bool been_apart;  // The two were at other ticks: from there what they send isn't the same, nor what the network loses
static double now_time;
static int now_frame, now_client, told, seed_wrong;
static bool verbose;

static void count_in(tally *list, const char *name)
{
    for (int i = 0; i < 32; i++) {
        if (list[i].count && strcmp(list[i].name, name)) continue;
        if (!list[i].count) {
            snprintf(list[i].name, sizeof list[i].name, "%s", name);
            list[i].seed = now_seed;
        }
        list[i].count++;
        return;
    }
}

static void wrong(const char *what, const uint32_t tick, const char *name, const char *more)
{
    all.wrong++;
    if (!all.first_seed) all.first_seed = now_seed;
    if (!seed_wrong++) all.wrong_seeds++;
    char key[96];
    snprintf(key, sizeof key, "%s: %s", what, name);
    count_in(all.wrongs, key);
    if (told++ < tell_most || verbose) {
        printf("  seed %llu frame %d client %d tick %u %s: %s%s%s\n", (unsigned long long)now_seed, now_frame, now_client, tick, what,
               name, *more ? " " : "", more);
    }
}

// Whether two of a field's floats are one blend worked out by two loops, a packet's with confirmed worlds and one's without:
// the last bit of the numbers blended may differ
static bool rounding; // Only where a packet is held against another way to make it
static bool only_rounded(const purr_layout_field *f, const uint8_t *x, const uint8_t *y)
{
    float a[8], b[8], most = 40.0f; // As large as what was blended may be: the fields are that wide
    const uint32_t n = !strcmp(f->type, "quaternion") ? 4u : f->kind == PURR_LAYOUT_FLOAT ? f->dim : 0u;
    if (!rounding || !n || n > 8u) return false;
    memcpy(a, x, n * sizeof *a);
    memcpy(b, y, n * sizeof *b);
    for (uint32_t i = 0; i < n; i++) most = fmaxf(most, fmaxf(fabsf(a[i]), fabsf(b[i])));
    for (uint32_t i = 0; i < n; i++) if (!(fabsf(a[i] - b[i]) <= most * 3e-7f)) return false;
    return true;
}

// Whether the fields of `type` at `x` in `a` and at `y` in `b` are the same. Tells of each that isn't through `say`
typedef void say_fn(const char *what, uint32_t tick, const char *name, const char *more);
static bool far_raw; // A predicted world's far rows: an object one has may be something near's too, which changes it there (bags.purr)
static bool same_fields(const seen *a, const purr_packet *pa, const purr_packet *pb, const uint32_t type, const uint8_t *x, const uint8_t *y,
                        const purr_entity e, const char *what, say_fn *say)
{
    const purr_layout_type *t = &packets->types[type];
    const uint16_t *shapes = purr_shapes_of(&purr_game_embed.shapes, packets, (int32_t)type);
    if (!shapes) return true;
    const purr_inspect_source sa = {packets, &purr_game_embed.shapes, pa->bytes, pa->size, NULL}, sb = {packets, &purr_game_embed.shapes, pb->bytes, pb->size, NULL};
    bool same = true;
    for (uint32_t f = 0; f < t->field_count; f++) {
        if (f < 64u && (skipped_field[type][f] || (far_raw && held_field[type][f]))) continue;
        const purr_embed_shape *held = purr_shape_at(&purr_game_embed.shapes, shapes[f]);
        const uint32_t at = t->fields[f].offset;
        if (!held || purr_inspect_same(&sa, &sb, held, x + at, y + at)) continue;
        if (only_rounded(&t->fields[f], x + at, y + at)) continue;
        same = false;
        if (!say) return false;
        char name[96], more[400];
        snprintf(name, sizeof name, "%s.%s", t->name, t->fields[f].name);
        purr_writer ja = {.grows = true}, jb = {.grows = true};
        purr_inspect_value(&ja, &sa, held, x + at);
        purr_inspect_value(&jb, &sb, held, y + at);
        snprintf(more, sizeof more, "of %llu/%llu: %.*s vs %.*s", (unsigned long long)e.birth, (unsigned long long)e.lineage,
                 ja.size > 120u ? 120 : (int)ja.size, (const char *)ja.data, jb.size > 120u ? 120 : (int)jb.size, (const char *)jb.data);
        say(what, a->tick, name, more);
        free(ja.data);
        free(jb.data);
    }
    return same;
}

static void marked_off(const char *what, const uint32_t tick, const char *name, const char *more)
{
    all.marked_off++;
    count_in(all.marks, name);
    if (strict) wrong(what, tick, name, more);
    else if (verbose) printf("  (marked) seed %llu frame %d client %d tick %u %s: %s %s\n", (unsigned long long)now_seed, now_frame,
                             now_client, tick, what, name, more);
}

static purr_entity parent_in(const seen *s, const uint32_t place)
{
    uint32_t up;
    memcpy(&up, s->match.bytes + PURR_PACKET_HEADER + (size_t)place * PURR_PACKET_ENTITY + 24u, sizeof up);
    return up < s->count ? purr_packet_entity(s->match.bytes, s->match.size, up, NULL) : (purr_entity){0};
}

// Who is under whom is all in one singleton, which has what's near as predicted and what's far as confirmed: each entity's
// parent is compared with its rows
static bool is_links(const uint32_t type)
{
    return !strcmp(packets->types[type].name, "purr_hierarchy");
}

// Each row of `a` against `b`'s of the same entity and component, where `rows` says how: 0 leaves it out, 1 it has to be
// the same, 2 it may not be, 3 it's far. Whether all of kind 3 are the same; those say nothing.
static bool explaining; // far_of says why
static bool same_rows(const seen *a, const purr_packet *pa, const seen *b, const purr_packet *pb, const uint8_t *rows, const bool far,
                      const char *what)
{
    bool same = true;
    static uint32_t *row_of;
    static uint32_t row_room;
    for (int back = 0; back < 2; back++) { // ...and which `b` has that `a` hasn't
        const seen *o = back ? a : b;
        const purr_packet *ps = back ? pb : pa, *po = back ? pa : pb;
        if (row_room < o->count + 1u) {
            row_room = o->count * 2u + 2u;
            row_of = realloc(row_of, row_room * sizeof *row_of);
            MUST(row_of);
        }
        uint32_t at = 0;
        purr_packet_part part, other;
        while (purr_packet_next(ps->bytes, ps->size, &at, &part)) {
            if (part.kind != PURR_PACKET_COMPONENT || skipped_type[part.type]) continue;
            memset(row_of, 0xff, o->count * sizeof *row_of);
            const bool any = section_of(po, PURR_PACKET_COMPONENT, part.type, &other);
            for (uint32_t i = 0; any && i < other.count; i++) row_of[other.rows[i]] = i;
            for (uint32_t i = 0; i < part.count; i++) {
                const purr_entity e = purr_packet_entity(ps->bytes, ps->size, part.rows[i], NULL);
                const uint32_t place = place_in(o, e), mine = back ? place : part.rows[i];
                if (place == UINT32_MAX) continue; // (same_entities says so)
                const uint8_t how = rows[mine];
                if (!how || (far != (how == 3))) continue;
                if (!back) {
                    if (far) all.far_rows++;
                    else if (how == 2) all.marked++;
                    else all.rows++;
                }
                say_fn *say = far ? explaining ? wrong : NULL : how == 2 ? marked_off : wrong;
                if (row_of[place] == UINT32_MAX) {
                    same = false;
                    if (say) say(what, a->tick, packets->types[part.type].name, back ? "only run again" : "only kept");
                    if (!say) return false;
                } else if (!back) {
                    same &= same_fields(a, pa, pb, part.type, part.values + (size_t)i * part.stride,
                                        other.values + (size_t)row_of[place] * other.stride, e, what, say);
                    if (!same && !say) return false;
                }
            }
        }
    }
    for (uint32_t i = 0; i < a->count; i++) { // ...and what each is under
        const purr_entity e = purr_packet_entity(pa->bytes, pa->size, i, NULL);
        const uint32_t place = place_in(b, e);
        if (place == UINT32_MAX || !rows[i] || far != (rows[i] == 3)) continue;
        const purr_entity up = parent_in(a, i), other = parent_in(b, place);
        if (purr_entity_equal(up, other) || (!up.birth && place_in(a, other) == UINT32_MAX)) continue; // (Under none where that one isn't there)
        same = false;
        say_fn *say = far ? explaining ? wrong : NULL : rows[i] == 2 ? marked_off : wrong;
        if (!say) return false;
        char name[64];
        snprintf(name, sizeof name, "entity %llu/%llu", (unsigned long long)e.birth, (unsigned long long)e.lineage);
        say(what, a->tick, "an entity's parent", name);
    }
    return same;
}

#if KEPT_KIND_BAGS
#include "bags.h"

// Whether what the rows of `x` that `how` has as 1 lead to is the same in the two worlds, and the same places have one object in both
static void same_objects(const seen *x, const void *wx, const void *wy, const uint8_t *how, const bool vault, const char *what)
{
    static telling a, b;
    a.size = b.size = a.count = b.count = 0;
    for (uint32_t i = 0; i <= x->count; i++) {
        const size_t from[2] = {a.size, b.size};
        purr_entity e = {0};
        if (i < x->count) {
            e = purr_packet_entity(x->match.bytes, x->match.size, x->sorted[i].place, NULL);
            if (how[x->sorted[i].place] != 1) continue;
            tell_entity(&a, wx, e);
            tell_entity(&b, wy, e);
#if KEPT_MINTS
            if (purr_has_Mint(wx, e) && purr_has_Mint(wy, e)) all.numbered += purr_get_Mint(wx, e).bag.id != purr_get_Mint(wy, e).bag.id;
#endif
        } else if (vault) {
            tell_vault(&a, wx);
            tell_vault(&b, wy);
        }
        all.objects += a.size > from[0];
        if (a.size - from[0] == b.size - from[1] && (a.size == from[0] || !memcmp(a.text + from[0], b.text + from[1], a.size - from[0]))) continue;
        char more[420];
        snprintf(more, sizeof more, "of %llu/%llu: %.*s vs %.*s", (unsigned long long)e.birth, (unsigned long long)e.lineage,
                 a.size - from[0] > 160u ? 160 : (int)(a.size - from[0]), a.text + from[0], b.size - from[1] > 160u ? 160 : (int)(b.size - from[1]), b.text + from[1]);
        wrong(what, x->tick, i < x->count ? "what something has an object of" : "what the vault has objects of", more);
        return;
    }
}

// What no predicted tick changes: as the last confirmed one has it, in kept ticks too, but for its object (drawn_as_held)
static void same_stock(const void *world, const void *sure, const uint32_t tick, const char *what)
{
    if (!predicts_named(world, "Stock") && ((const purr_world *)world)->Stock.count != ((const purr_world *)sure)->Stock.count) wrong(what, tick, "the stock isn't as confirmed", "");
}
#else
static void same_stock(const void *world, const void *sure, const uint32_t tick, const char *what) { (void)world, (void)sure, (void)tick, (void)what; }

static void same_objects(const seen *x, const void *wx, const void *wy, const uint8_t *how, const bool vault, const char *what)
{
    (void)x, (void)wx, (void)wy, (void)how, (void)vault, (void)what;
}
#endif

// Where an entity's root is, if anywhere
static bool root_is(const seen *s, uint32_t place, double at[3])
{
    for (uint32_t up = place, depth = 0; depth < 64u && up < s->count; depth++) {
        place = up;
        memcpy(&up, s->match.bytes + PURR_PACKET_HEADER + (size_t)place * PURR_PACKET_ENTITY + 24u, sizeof up);
    }
    uint32_t from = 0;
    for (purr_packet_part part; purr_packet_next(s->match.bytes, s->match.size, &from, &part);) {
        if (part.kind != PURR_PACKET_COMPONENT || placed_at[part.type] < 0) continue;
        for (uint32_t i = 0; i < part.count; i++) {
            if (part.rows[i] != place) continue;
            float is[3] = {0};
            memcpy(is, part.values + (size_t)i * part.stride + placed_at[part.type], placed_dims[part.type] * sizeof *is);
            for (int k = 0; k < 3; k++) at[k] = (double)is[k];
            return true;
        }
    }
    return false;
}

// Whose an entity is, itself or by what it is under
static purr_player_id whose(const seen *s, uint32_t place, const void *world)
{
    for (int depth = 0; depth < 64 && place < s->count; depth++) {
        const purr_entity e = purr_packet_entity(s->match.bytes, s->match.size, place, NULL);
        if (purr_has_Owner(world, e)) return purr_get_Owner(world, e).player;
        memcpy(&place, s->match.bytes + PURR_PACKET_HEADER + (size_t)place * PURR_PACKET_ENTITY + 24u, sizeof place);
    }
    return purr_player_from_index(-1);
}

// Whether anything is far in one and near in the other: what is gone there, though the last confirmed tick has it, ended
// there, and so ran
static const seen *confirmed;
static bool any_waits; // Something waits at the edge in the client looked at
static bool any_crossed(const seen *s, const seen *o)
{
    for (int n = 0; KEPT_CROSSES && n < 2; n++) {
        const seen *x = n ? o : s, *y = n ? s : o;
        for (uint32_t i = 0; i < x->count; i++) {
            const purr_entity e = purr_packet_entity(x->match.bytes, x->match.size, i, NULL);
            const uint32_t j = place_in(y, e);
            if (j != UINT32_MAX ? x->far[i] != y->far[j] : x->far[i] && confirmed && place_in(confirmed, e) != UINT32_MAX) return true;
        }
    }
    return false;
}

// Whether what is at `place` in `s`, which `o` hasn't, may be there for what crossed the edge: that made it, or hit what
// is gone in `o`. Never one of the client's own
static bool of_what_crossed(const seen *s, const void *world, const uint32_t place, const bool crossed, const purr_player_id me)
{
    return crossed && !purr_player_equal(whose(s, place, world), me);
}

#if KEPT_SHARDS
static const purr_shard_client *beside[2]; // The two compared, with their clients of the other shards near

// Whether another shard's predicted world has it as far in either of the two. It's as old there as those ticks are, and so is
// what they gave this shard or kept from it: one of the two may have it here and the other not
static bool far_beside(const purr_entity e)
{
    for (int n = 0; n < 2; n++) {
        for (uint32_t shard = 0; beside[n] && shard < purr_shard_client_room(beside[n]); shard++) {
            const purr_client *const c = purr_shard_client_session(beside[n], shard);
            const purr_world *const world = c ? purr_client_view(c).current : NULL;
            if (world && purr_entity_alive(&world->entities, e) && purr_has_purr_far(world, e)) return true;
        }
    }
    return false;
}

// The predicted world of the client whose shard has it as its own, in the one compared
static const purr_world *own_beside(const purr_entity e, const int n)
{
    for (uint32_t shard = 0; beside[n] && shard < purr_shard_client_room(beside[n]); shard++) {
        const purr_client *const c = purr_shard_client_session(beside[n], shard);
        const purr_world *const world = c ? purr_client_view(c).current : NULL;
        if (world && purr_entity_alive(&world->entities, e) && !purr_has_purr_ghost(world, e)) return world;
    }
    return NULL;
}

// Whether that one predicts it. What this one is given of it then goes by that one's answer, whose confirmed tick may be a
// later one, or hear of a change before the other shards do
static bool near_beside(const purr_entity e, const int n)
{
    const purr_world *const world = own_beside(e, n);
    return world && !purr_has_purr_far(world, e);
}
#else
static bool near_beside(const purr_entity e, const int n) { (void)e, (void)n; return false; }
#endif

#if KEPT_SHARDS && KEPT_KIND_TIES
// The marks are [Native], so what a neighbour hands over or shows comes without them, and what it does in this shard would
// pass for sure. The checker puts them on again as they were in the shard it was in. It also marks a tie that is near now and
// was far when it came, or until this tick as something near came that it holds: it goes on as old as it was, and so does all it
// pulls at. (Take in ties.purr marks that within a shard.) Each is told by the worlds of the ticks it happened in, never by
// how old or how far off something is
typedef struct marked_row {
    purr_entity entity;
    int64_t tainted, unsure;
    bool far, ghost;
} marked_row;
typedef struct marked_tick {
    marked_row *rows;
    uint32_t count, room, tick;
} marked_tick;
#define MARKED_SHARDS 16u
#define COPIES 128u // Ticks a machine has its neighbours of: more than it ever predicts
typedef struct marks_kept { marked_tick ticks[MARKED_SHARDS][RING]; } marks_kept;
static marks_kept every_mark[2][PLAYERS], *marking; // By shard and tick, of the last run of each; and those of the machine that updates now

static const marked_row *marked_then(const marks_kept *const of, const uint32_t shard, const uint32_t tick, const purr_entity e)
{
    const marked_tick *const at = &of->ticks[shard][tick % RING];
    for (uint32_t i = 0; at->tick == tick && i < at->count; i++) if (purr_entity_equal(at->rows[i].entity, e)) return &at->rows[i];
    return NULL;
}

// Whether the run of one of the two had it as far in that tick, in the shard it was in: -1 where it was in none
static int far_then(const int n, const uint32_t tick, const purr_entity e)
{
    for (uint32_t shard = 0; now_client >= 0 && shard < MARKED_SHARDS; shard++) {
        const marked_row *const row = marked_then(&every_mark[n][now_client], shard, tick, e);
        if (row && !row->ghost) return row->far;
    }
    return -1;
}

static purr_view_worlds looked[2]; // The predicted worlds of the two that are compared, in the shard played in: none between

// Whether what only one of the two has here is in the other's client of another shard, as that one's own: what ties hold
// together goes whole to where the first of it is, and far ties say what that is too, which are older in kept ticks. It has
// to be the same there, in each tick both have
static bool same_elsewhere(const purr_entity e, const int n)
{
    const purr_client *of = NULL;
    for (uint32_t shard = 0; beside[!n] && shard < purr_shard_client_room(beside[!n]); shard++) {
        const purr_client *const c = purr_shard_client_session(beside[!n], shard);
        const purr_world *const world = c ? purr_client_view(c).current : NULL;
        if (world && purr_entity_alive(&world->entities, e) && !purr_has_purr_ghost(world, e) && !purr_has_purr_far(world, e)) of = c;
    }
    if (!of || !looked[n].current) return false;
    const purr_view_worlds other = purr_client_view(of);
    for (int i = 0; i < 4; i++) {
        const purr_world *const x = i & 1 ? looked[n].previous : looked[n].current, *const y = i & 2 ? other.previous : other.current;
        if (!x || !y || x->Time.tick != y->Time.tick || !purr_entity_alive(&x->entities, e) || !purr_entity_alive(&y->entities, e)) continue;
        if (purr_has_purr_ghost(x, e) || purr_has_purr_ghost(y, e)) continue;
        if (purr_has_Bob(x, e) && purr_has_Bob(y, e)) {
            const Bob u = purr_get_Bob(x, e), v = purr_get_Bob(y, e);
            if (!u.tainted && !v.tainted && (u.at.x != v.at.x || u.at.y != v.at.y || u.pulls != v.pulls || u.left != v.left)) return false;
        } else if (purr_has_Tie(x, e) && purr_has_Tie(y, e)) {
            const Tie u = purr_get_Tie(x, e), v = purr_get_Tie(y, e);
            if (!u.tainted && !v.tainted && (!purr_entity_equal(u.a, v.a) || !purr_entity_equal(u.b, v.b) || u.ticks != v.ticks)) return false;
        }
    }
    all.elsewhere++;
    return true;
}

// Whether a tie only one of the two has was made in a predicted tick (Spin) by something that was far in the other's run of that tick
static bool spun_by_crossed(const void *world, const purr_entity e)
{
    if (!world || !purr_has_Tie(world, e) || !e.birth) return false;
    const int number = purr_get_Tie(world, e).number, tick = (int)e.birth - 1;
    for (uint32_t shard = 0; beside[0] && shard < purr_shard_client_room(beside[0]); shard++) {
        const purr_client *const c = purr_shard_client_session(beside[0], shard);
        const purr_world *const w = c ? purr_client_view(c).current : NULL;
        for (uint32_t i = 0; w && i < purr_entity_slots_used(&w->entities); i++) {
            const purr_entity by = purr_entity_in_slot(&w->entities, i);
            if (!purr_entity_alive(&w->entities, by) || !purr_has_Bob(w, by)) continue;
            const int is = purr_get_Bob(w, by).number;
            if (is % 18 != number || (tick + is * 13) % 150) continue;
            const int one = far_then(0, (uint32_t)tick, by), other = far_then(1, (uint32_t)tick, by);
            if (one >= 0 && other >= 0 && one != other) return ++all.spun;
        }
    }
    return false;
}
#else
static bool same_elsewhere(const purr_entity e, const int n) { (void)e, (void)n; return false; }
static bool spun_by_crossed(const void *world, const purr_entity e) { (void)world, (void)e; return false; }
#endif

// Whether an entity is far in one of the two and near in the other
static bool one_crossed(const seen *const *now, const purr_entity e)
{
    const uint32_t i = now ? place_in(now[0], e) : UINT32_MAX, j = now ? place_in(now[1], e) : UINT32_MAX;
#if KEPT_SHARDS
    if (i == UINT32_MAX || j == UINT32_MAX) return far_beside(e);
#endif
    return KEPT_CROSSES && i != UINT32_MAX && j != UINT32_MAX && now[0]->far[i] != now[1]->far[j];
}

// Whether something drawn as near is far in the predicted world it's drawn from: it's there for what's near on it, or as what
// it was on ended (check_drawn holds it to that), and what's on it is compared by itself
static bool drawn_along(const seen *now, const purr_entity e)
{
    const uint32_t i = now ? place_in(now, e) : UINT32_MAX;
    return i != UINT32_MAX && now->far[i];
}

static bool where_is(const seen *s, const uint32_t place, float at[2])
{
    uint32_t from = 0;
    for (purr_packet_part part; purr_packet_next(s->match.bytes, s->match.size, &from, &part);) {
        if (part.kind != PURR_PACKET_COMPONENT || looked_at[part.type] < 0) continue;
        for (uint32_t i = 0; i < part.count; i++) {
            if (part.rows[i] != place) continue;
            memcpy(at, part.values + (size_t)i * part.stride + looked_at[part.type], 2u * sizeof *at);
            return true;
        }
    }
    return false;
}

// Whether something far in `o` is close enough to what is at `place` in `s`, and gone in `o`, to have ended it there. What
// is gone has no mark to say so
static bool far_close(const seen *s, const uint32_t place, const seen *o)
{
    float at[2], there[2];
    if (!o || !o->there || !where_is(s, place, at)) return false;
    for (uint32_t i = 0; i < o->count; i++) { // (Within, in base.purr, of a shot's reach)
        if ((o->far[i] || (any_waits && o->marked[i])) && where_is(o, i, there) && hypotf(at[0] - there[0], at[1] - there[1]) < 5.0f) return true;
    }
    return false;
}

// Whether what is at `place` in `s` lies by the way from where something is in one of the two predicted worlds to where it is
// in the other, far in one and near in the other: it stood still in one of them, and in the other moved for all predicted ticks
static bool crossed_by(const seen *s, const uint32_t place, const seen *x, const seen *y)
{
    float at[2], from[2], to[2];
    if (!KEPT_CROSSES || !where_is(s, place, at)) return false;
    for (uint32_t i = 0; i < x->count; i++) {
        const uint32_t j = place_in(y, purr_packet_entity(x->match.bytes, x->match.size, i, NULL));
        if (j == UINT32_MAX || x->far[i] == y->far[j] || !where_is(x, i, from) || !where_is(y, j, to)) continue;
        const float way[2] = {to[0] - from[0], to[1] - from[1]}, long2 = way[0] * way[0] + way[1] * way[1];
        const float along = long2 > 0.0f ? fminf(1.0f, fmaxf(0.0f, ((at[0] - from[0]) * way[0] + (at[1] - from[1]) * way[1]) / long2)) : 0.0f;
        if (hypotf(at[0] - from[0] - along * way[0], at[1] - from[1] - along * way[1]) < 5.0f) return true; // (As far_close)
    }
    return false;
}

// Whether another player's thing is guessed on from other inputs in the two worlds, in a sharded world. What a player far
// away presses changes no predicted tick, so none looks at it; when their hero is handed over near in the middle of a run,
// it goes on with what that run last had of them, until the next confirmed tick has their inputs count (seed 600023)
static bool guessed_apart(const void *x, const void *y, const purr_player_id of, const purr_player_id other, const purr_player_id me)
{
#if KEPT_SHARDS
    const int32_t who = purr_player_index(of);
    if (!x || !y || who < 0 || !purr_player_equal(of, other) || purr_player_equal(of, me)) return false;
    Controls u, v;
    purr_game_api.world_input(x, (uint32_t)who, &u);
    purr_game_api.world_input(y, (uint32_t)who, &v);
    if (!memcmp(&u, &v, sizeof u)) return false;
    all.handed++;
    return true;
#else
    (void)x; (void)y; (void)of; (void)other; (void)me;
    return false;
#endif
}

static int says_of(const seen *s, uint32_t place, const void *world, const purr_player_id me, uint32_t *by);

// How same_rows is to take each entity of the kept world: and tells of those only one has, or that crossed
// (`now`: the predicted worlds the two were drawn from, or NULL)
static uint8_t *kinds_of(const seen *k, const seen *a, const seen *kb, const seen *ab, const seen *const *now, const void *sure, const void *guessed, const void *guessed2, const purr_player_id me,
                         const char *what)
{
    static uint8_t *how;
    static uint32_t room;
    if (room < k->count + 1u) {
        room = k->count * 2u + 1u;
        how = realloc(how, room);
        MUST(how);
    }
    const bool any = any_crossed(k, a) || (now && any_crossed(now[0], now[1]));
    for (uint32_t i = 0; i < k->count; i++) {
        const purr_entity e = purr_packet_entity(k->match.bytes, k->match.size, i, NULL);
        char name[64];
        snprintf(name, sizeof name, "entity %llu/%llu", (unsigned long long)e.birth, (unsigned long long)e.lineage);
        const uint32_t j = place_in(a, e);
        how[i] = 0;
        if (j == UINT32_MAX) {
            if (one_crossed(now, e) || (!k->far[i] && (same_elsewhere(e, 0) || spun_by_crossed(guessed, e))) || (!k->far[i] && (drawn_along(now ? now[0] : NULL, e) || of_what_crossed(k, guessed, i, any, me)))) all.edge++;
            else if (!k->far[i]) (k->marked[i] || far_close(k, i, now ? now[1] : a) || far_close(k, i, ab) ? marked_off : wrong)(what, k->tick, "an entity only kept", name);
            continue;
        }
        // The player's, unless a predicted tick took it from them, and may have given it back: the next one finds it near.
        // What the confirmed tick gave them has no such mark in the kept ones
        // (A filter's no has it left out all the same)
        const bool mine = sure && purr_has_Owner(sure, e) && purr_player_equal(purr_get_Owner(sure, e).player, me) && !k->touched[i]
                          && says_of(k, i, sure, me, NULL) != 0;
        const bool given = !strict_given && ((k->touched[i] && purr_player_equal(whose(k, i, guessed), me))
                                             || (a->touched[j] && purr_player_equal(whose(a, j, guessed2), me)));
        all.given += given;
        // Given or taken in one alone: what did that chose among all there are, far ones too
        bool marked = k->marked[i] || a->marked[j] || given || k->touched[i] != a->touched[j]
                      || (!k->far[i] && !a->far[j] && guessed_apart(guessed, guessed2, whose(k, i, guessed), whose(a, j, guessed2), me)), far = k->far[i], crossed = k->far[i] != a->far[j];
#if KEPT_SHARDS
        // A predicted handover can replace a confirmed ghost. Its [Native] marks stay on the shard it left. Between two
        // other shards it can be in no confirmed world of this one for a tick
        marked |= sure && (purr_has_purr_ghost(sure, e)
                           || (e.birth < ((const purr_world *)sure)->purr_identity_clock && !purr_entity_alive(&((const purr_world *)sure)->entities, e)));
#endif
        for (int n = 0; n < 2; n++) { // The tick before, where a view blends the two
            const seen *s = n ? ab : kb, *o = n ? kb : ab;
            const uint32_t p = s ? place_in(s, e) : UINT32_MAX, q = o ? place_in(o, e) : UINT32_MAX;
            if (p == UINT32_MAX) continue;
            marked |= s->marked[p];
            if (q != UINT32_MAX) crossed |= s->far[p] != o->far[q];
        }
        if (crossed) {
            all.edge++;
            if (k->far[i] && !a->far[j] && mine) {
                wrong(what, k->tick, "the player's own, and left out", name);
            }
#if !KEPT_CROSSES
            else (marked ? marked_off : wrong)(what, k->tick, "far in one alone", name);
#endif
            continue;
        }
        // By either's place for it: one that went after what crossed is still by its way, where the other has it walk off (seed 930140)
        if (!marked && !far && any) marked = crossed_by(k, i, now ? now[0] : k, now ? now[1] : a) || crossed_by(a, j, now ? now[0] : k, now ? now[1] : a);
        how[i] = marked && !far ? 2 : far ? 3 : 1;
    }
    for (uint32_t j = 0; j < a->count; j++) {
        const purr_entity e = purr_packet_entity(a->match.bytes, a->match.size, j, NULL);
        if (a->far[j] || place_in(k, e) != UINT32_MAX) continue;
        if (one_crossed(now, e) || same_elsewhere(e, 1) || spun_by_crossed(guessed2, e) || drawn_along(now ? now[1] : NULL, e) || of_what_crossed(a, guessed2, j, any, me)) {
            all.edge++;
            continue;
        }
        char name[64];
        snprintf(name, sizeof name, "entity %llu/%llu", (unsigned long long)e.birth, (unsigned long long)e.lineage);
        (a->marked[j] || far_close(a, j, now ? now[0] : k) || far_close(a, j, kb) ? marked_off : wrong)(what, a->tick, "an entity only run again", name);
    }
    return how;
}

// ---------------------------------------------------------------------------
// A match

typedef struct bot {
    uint64_t seed;
    uint32_t hold, fires, acts;
    bool still;
} bot;

typedef struct heard_event {
    uint32_t tick;
    uint16_t event;
    uint8_t as;
    bool excused, met;
    purr_entity target;
    uint64_t same;
    int frame;
} heard_event;

typedef struct heard_list {
    heard_event *items;
    uint32_t count, room;
} heard_list;

typedef struct side {
    purr_game game;
    purr_loopback *net;
    purr_server *server;
    purr_client *clients[PLAYERS]; // In a sharded world, of the shard its player is in now
#if KEPT_SHARDS
    purr_shards *shards;
    purr_shard_game api;
    purr_shard_client *players[PLAYERS];
    struct reaching { purr_loopback *net; uint32_t player; } reaches[PLAYERS];
#endif
    purr_event_log logs[PLAYERS];
    heard_list heard[PLAYERS];
    seen drawn[PLAYERS];
    purr_local locals[PLAYERS]; // What each player's machine keeps between frames
} side;

typedef struct sure_tick { // A confirmed tick, with what is far from the player in it tagged
    bool there;
    seen has;
    int8_t *says; // ...and what the game's filters say of each (says_of), by the thing at this place
    uint32_t *by;
} sure_tick;

typedef struct watched {
    sure_tick ring[RING];
    double apart;    // Seconds in a row the two were at other ticks
    double seen_at;  // When they were last looked at
    uint32_t unlike; // Until this tick is confirmed the two may have been told other early inputs
    uint32_t same_moment; // The confirmed tick of the last frame the two drew the same moment of the confirmed ones
    seen now[2], before[2];
    purr_entity *odd; // Far or marked in either's predicted world of the frame before: an event heard now may be of that one
    uint32_t odds, odd_room;
    // What waited and was drawn elsewhere in the last frame: since when in this run of predicted ticks, and how long of that no
    // confirmed tick came though one was due, which leaves all that is predicted as it is, in every mode
    struct off { purr_entity entity; int32_t run; uint32_t sure; double from, stood, dark; } off[WAITING];
    uint32_t offs;
} watched;

static uint64_t mix(uint64_t x)
{
    x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
    return x ^ (x >> 31);
}

static uint64_t rolls;
static uint32_t roll(const uint32_t below)
{
    rolls += UINT64_C(0x9e3779b97f4a7c15);
    return (uint32_t)(mix(rolls) % below);
}

#if !KEPT_SHARDS
// What a server takes from the system: the same for both, so that both have one seed and the same cookies
static uint64_t saying;
static uint64_t said(void) { return mix(saying += UINT64_C(0x9e3779b97f4a7c15)); }
#endif

// Where a player looks from: each part of it by itself changes every tick, never, or in some stretches of 16 ticks and not in
// others. It says how often it has, so of two the older is known
static void look(const bot *b, const uint32_t tick, Controls *c)
{
#if KEPT_LOOKS
    int32_t changes[3] = {0};
    for (uint32_t part = 0; part < 3u; part++) {
        const uint64_t own = mix(b->seed * 7u + part);
        const uint32_t kind = (uint32_t)(own % (part < 2u ? 4u : 8u));
        for (uint32_t from = 0; from <= tick; from += 16u) {
            if (kind == 1u || (kind > 1u && mix(own + from) % (part < 2u ? 2u : 16u))) continue;
            changes[part] += (int32_t)(tick - from < 16u ? tick - from + 1u : 16u);
        }
    }
    const uint64_t place = mix(b->seed + (uint64_t)changes[0] * 5u), turn = mix(b->seed * 11u + (uint64_t)changes[1]);
    c->purrCamera.position = (purr_int3){changes[0] * 10000, (int32_t)(place % 100000u), (int32_t)(place >> 40)};
    c->purrCamera.angles = (purr_int3){(int32_t)(turn % 0xFFFFFFu), changes[1] << 14, 0};
    c->purrCamera.lens.fieldOfView = changes[2];
#else
    (void)b; (void)tick; (void)c;
#endif
}

static void press(void *user, const uint32_t tick, void *input)
{
    const bot *b = user;
    const uint64_t way = mix(b->seed + tick / b->hold * 77u), tap = mix(b->seed * 3u + tick);
    Controls *c = input;
    *c = (Controls){0};
    if (!b->still) c->move = purr_f2((float)((int)(way % 3u) - 1), (float)((int)(way / 3u % 3u) - 1));
    c->fire = tap % 100u < b->fires;
    c->act = (tap >> 20) % 100u < b->acts;
    look(b, tick, c);
}

static void note_odd(watched *w)
{
    w->odds = 0;
    for (int n = 0; n < 2; n++) {
        const seen *s = &w->now[n];
        for (uint32_t i = 0; s->there && i < s->count; i++) {
            if (!s->far[i] && !s->marked[i]) continue;
            if (w->odds == w->odd_room) {
                w->odd_room = w->odd_room * 2u + 64u;
                w->odd = realloc(w->odd, w->odd_room * sizeof *w->odd);
                MUST(w->odd);
            }
            w->odd[w->odds++] = purr_packet_entity(s->match.bytes, s->match.size, i, NULL);
        }
    }
}

static void hear(const watched *w, side *s, const uint32_t c, const seen *now, const seen *other, const bool waiting)
{
    purr_event_log *log = &s->logs[c];
    heard_list *list = &s->heard[c];
    uint32_t at = 0;
    for (const purr_heard *h; (h = purr_event_log_next(log, &at));) {
        if (h->event >= PURR_HEARD_DESTROYED_CAUSE || (h->wants & (PURR_HEARD_AVAILABILITY | PURR_HEARD_LIFECYCLE))) continue;
        if (list->count == list->room) {
            list->room = list->room * 2u + 64u;
            list->items = realloc(list->items, list->room * sizeof *list->items);
            MUST(list->items);
        }
        const uint32_t place = now->there ? place_in(now, h->target) : UINT32_MAX;
        // Of something marked, far or gone in either: a predicted event of it may be the other's alone
        const uint32_t there = other->there ? place_in(other, h->target) : UINT32_MAX;
        bool excused = waiting || place == UINT32_MAX || now->far[place] || now->marked[place]
            || there == UINT32_MAX || other->far[there] || other->marked[there];
        for (uint32_t i = 0; !excused && i < w->odds; i++) excused = purr_entity_equal(w->odd[i], h->target);
        list->items[list->count++] = (heard_event){h->tick, h->event, h->as, excused, false, h->target, h->same, now_frame};
        all.events++;
    }
    log->size = log->count = 0;
}

static void compare_heard(const heard_list *kept, const heard_list *again)
{
    for (int n = 0; n < 2; n++) {
        const heard_list *a = n ? again : kept, *b = n ? kept : again;
        for (uint32_t i = 0; i < a->count; i++) {
            heard_event *x = &a->items[i];
            for (uint32_t k = 0; !x->met && k < b->count; k++) {
                heard_event *y = &b->items[k];
                if (y->met || x->tick != y->tick || x->event != y->event || x->as != y->as || x->same != y->same
                    || !purr_entity_equal(x->target, y->target)) continue;
                x->met = y->met = true;
            }
            if (x->met || (x->as != PURR_HEARD_VERIFIED && x->excused)) continue;
            char more[96];
            snprintf(more, sizeof more, "%s %s, of %llu/%llu", x->as == PURR_HEARD_VERIFIED ? "confirmed" : "predicted",
                     n ? "only run again" : "only kept", (unsigned long long)x->target.birth, (unsigned long long)x->target.lineage);
            now_frame = x->frame;
            wrong("events", x->tick, "an event heard", more);
        }
    }
}

// The singletons of the two that both predict: where something `crossed`, one alone may have what that wrote. One that isn't predicted must be as the last confirmed tick has it in both,
// ticks kept or run again (`sure`; NULL: not asked): the next tick may use it (purr_game.near_carry)
static void compare_singletons(const seen *k, const seen *a, const seen *sure, const void *guessed, const void *guessed2, const bool crossed, const char *what)
{
    const purr_packet *const pk = &k->match, *const pa = &a->match;
    uint32_t at = 0;
    purr_packet_part x, y, z;
    while (purr_packet_next(pk->bytes, pk->size, &at, &x)) {
        if (x.kind != PURR_PACKET_SINGLETON || !x.count || !of_match[x.type] || is_links(x.type) || !section_of(pa, PURR_PACKET_SINGLETON, x.type, &y)) continue;
        const bool one = predicts(guessed, x.type), other = predicts(guessed2, x.type);
        if (!one && sure && section_of(&sure->match, PURR_PACKET_SINGLETON, x.type, &z))
            same_fields(k, pk, &sure->match, x.type, x.values, z.values, (purr_entity){0}, "not predicted, kept", wrong);
        if (!other && sure && section_of(&sure->match, PURR_PACKET_SINGLETON, x.type, &z))
            same_fields(a, pa, &sure->match, x.type, y.values, z.values, (purr_entity){0}, "not predicted, run again", wrong);
        if (!one || !other) {
            all.plain++;
            continue;
        }
        const int64_t marks[2] = {singleton_mark(pk, x.type), singleton_mark(pa, x.type)};
        same_fields(k, pk, pa, x.type, x.values, y.values, (purr_entity){0}, what, crossed || (marks[0] && mark_counts(marks[0], k->tick, k->ahead)) || (marks[1] && mark_counts(marks[1], a->tick, a->ahead)) ? marked_off : wrong);
    }
}

// Whether the singletons with objects must be the same in the two: nothing crossed, and they aren't marked
static bool singletons_hold(const seen *k, const seen *a)
{
    bool is = !any_crossed(k, a);
    for (uint32_t t = 0; t < packets->type_count; t++) {
        if (mark_in[t] < 0) continue;
        const int64_t marks[2] = {singleton_mark(&k->match, t), singleton_mark(&a->match, t)};
        is &= !(marks[0] && mark_counts(marks[0], k->tick, k->ahead)) && !(marks[1] && mark_counts(marks[1], a->tick, a->ahead));
    }
    return is;
}

#if KEPT_KIND_CARRIED
#if KEPT_SHARDS
#define TREES_IN_SHARDS
#endif
#include "../world_trees.h"

static void check_trees(const char *what, const void *world, const uint32_t tick)
{
    purr_entity who = {0};
    const char *const is = world ? trees_wrong(world, &who) : NULL;
    if (!is) return;
    char name[64];
    snprintf(name, sizeof name, "entity %llu/%llu", (unsigned long long)who.birth, (unsigned long long)who.lineage);
    wrong(what, tick, is, name);
}
#else
static void check_trees(const char *what, const void *world, const uint32_t tick) { (void)what, (void)world, (void)tick; }
#endif

static double tick_seconds;

#if KEPT_SHARDS
// Whether a confirmed tick from `tick` on has something as another shard's that this row has as this one's own, or the other
// way, or one before it that a neighbour's ticks, which gave it to this shard, may have begun from: at most a quarter of a second.
// Or a predicted tick has: it can go over and come back before any is confirmed, and is then as the neighbour's ticks had it
static bool went_over(const watched *w, const seen *s, const purr_entity e, const uint8_t marked, const uint32_t tick, const uint32_t verified)
{
#if KEPT_KIND_TIES
    const int n = s == &w->now[1];
    for (uint32_t at = (n ? verified : tick) + 1u; now_client >= 0 && beside[n] && at < s->tick; at++) {
        const marked_row *const then = marked_then(&every_mark[n][now_client], purr_shard_client_home_shard(beside[n]) + 1u, at, e);
        if (then && then->ghost != !!(marked & MARK_GHOST)) return true;
    }
#else
    (void)s;
#endif
    const uint32_t older = (uint32_t)(STALE_SECONDS / tick_seconds + 1e-6) + 1u;
    for (uint32_t at = tick > older ? tick - older : 0u; at <= verified; at++) {
        const sure_tick *const sure = &w->ring[at % RING];
        const uint32_t place = sure->there && sure->has.tick == at ? place_in(&sure->has, e) : UINT32_MAX;
        if (place != UINT32_MAX && ((marked ^ sure->has.marked[place]) & MARK_GHOST)) return true;
    }
    return false;
}
#endif

// The confirmed tick all that is far in a predicted world is as of: NULL where there is none in the ring
static const seen *far_of(watched *w, const seen *s, const uint32_t verified, const uint32_t only)
{
    static uint8_t *how;
    static uint32_t room;
    if (room < s->count + 1u) {
        room = s->count * 2u + 1u;
        how = realloc(how, room);
        MUST(how);
    }
    for (uint32_t back = 0; back < RING && back <= verified; back++) { // From the newest
        const uint32_t tick = verified - back;
        if ((only != UINT32_MAX && tick != only)) continue;
        const sure_tick *sure = &w->ring[tick % RING];
        if (!sure->there || sure->has.tick != tick) continue;
        bool is = true;
        for (uint32_t i = 0; (is || explaining) && i < s->count; i++) {
            const uint32_t j = place_in(&sure->has, purr_packet_entity(s->match.bytes, s->match.size, i, NULL));
            how[i] = s->far[i] && !s->touched[i] ? 3 : 0;
#if KEPT_SHARDS
            // A handover replaces a row with one from the other shard, with its own tag. So does one that brings back what this
            // shard's old far row still has as its own. And what a neighbour predicts near is near here, though it is far as
            // confirmed: each of the two goes by its own confirmed tick.
            if (j != UINT32_MAX && (went_over(w, s, purr_packet_entity(s->match.bytes, s->match.size, i, NULL), s->marked[i], tick, verified)
                                    || (!s->far[i] && sure->has.far[j] && (s->marked[i] & MARK_GHOST)))) {
                how[i] = 0;
                continue;
            }
#endif
            if (s->far[i] && j == UINT32_MAX) { // Only what a predicted tick made since, out there, may be
                // In a sharded world, what was there before is a neighbour's, whose ticks gave it to this shard: they may have
                // begun before this one's or after them, and may be wrong. It's drawn once it is confirmed (check_drawn)
                if (!KEPT_SHARDS && purr_packet_entity(s->match.bytes, s->match.size, i, NULL).birth < sure->has.clock) is = false;
                how[i] = 0;
            }
#if !KEPT_OWNED
            else if (s->far[i] != (j != UINT32_MAX && sure->has.far[j])) is = false;
#endif
        }
#if !KEPT_OWNED
        for (uint32_t j = 0; is && j < sure->has.count; j++) {
            const uint32_t i = sure->has.far[j]
                ? place_in(s, purr_packet_entity(sure->has.match.bytes, sure->has.match.size, j, NULL)) : 0u;
            bool gone = i == UINT32_MAX; // Far, and gone from the predicted world
#if KEPT_SHARDS
            // (A neighbour's went where that one's ticks have it. So did one that an earlier run gave a neighbour, whose ticks
            // go on from there: it is that one's until they run again)
            gone = gone && !(sure->has.marked[j] & MARK_GHOST)
                && !own_beside(purr_packet_entity(sure->has.match.bytes, sure->has.match.size, j, NULL), s == &w->now[1]);
#endif
            if (gone) is = false;
        }
#endif
        if (explaining && !is) wrong("far", s->tick, "other things are far than in the confirmed tick", "");
        far_raw = true;
        is = is && same_rows(s, &s->match, &sure->has, &sure->has.match, how, true, "far");
        far_raw = false;
        if (is) return &sure->has;
    }
    return NULL;
}

// A client may run its predictions again in the middle of the confirmed ticks one update brings, and what's far is then of
// one no frame shows. Such a run starts from the confirmed world, which it is asked what's far in first
typedef struct starts {
    void *worlds[RING];
    uint32_t ticks[RING], count;
    struct run { // Of predicted ticks, from a confirmed world on
        int32_t number;    // Hero.run in each of its worlds
        uint32_t again_at; // The confirmed tick it started from
        struct waiting { purr_entity entity; uint32_t since; } waits[WAITING]; // At the edge, and not as confirmed in the last tick kept
        uint32_t wait_count;
        uint32_t right; // The last confirmed tick that came out as predicted, or the one it started from
        void *held; // --broken-edge long: the predicted world they were in
    } runs[RING];
    int32_t numbers;
    struct run *used, *last; // The one the client goes by after its update, and the one near_same was last asked about
} starts;

#if KEPT_SHARDS
static purr_shard_client *updating; // With a client of each shard near: only the one it plays in counts
#else
static purr_client *updating;
#endif
static starts *started;

// The number of the run a world is of, or gives it that
static int32_t run_in(void *world, const int32_t gives)
{
    const purr_world *w = world;
    int32_t number = 0;
    for (uint32_t i = 0; w && (gives || !number) && i < purr_entity_slots_used(&w->entities); i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e) || !purr_has_Hero(w, e)) continue;
        Hero hero = purr_get_Hero(w, e);
        number = (int32_t)hero.run;
        if (!gives) continue;
        hero.run = gives;
        purr_set_Hero(world, e, hero);
    }
    return number;
}

static struct run *run_of(starts *of, const void *world)
{
    const int32_t number = run_in((void *)world, 0);
    struct run *at = &of->runs[(uint32_t)number % RING];
    return number && at->number == number ? at : NULL;
}

// A run starts in `world`. Those in use stay, however many start beside them
static struct run *run_starts(starts *of, void *world, const uint32_t tick)
{
    if (of->used && (uint32_t)(of->numbers + 1) % RING == (uint32_t)of->used->number % RING) of->numbers++;
    struct run *at = &of->runs[(uint32_t)++of->numbers % RING];
    if (at->held) {
        purr_game_api.free_world(at->held);
        free(at->held);
    }
    *at = (struct run){.number = of->numbers, .again_at = tick, .right = tick};
    run_in(world, of->numbers);
    return at;
}

static void runs_end(starts *of)
{
    for (uint32_t i = 0; i < RING; i++) {
        if (of->runs[i].held) {
            purr_game_api.free_world(of->runs[i].held);
            free(of->runs[i].held);
        }
        of->runs[i] = (struct run){0};
    }
    of->used = of->last = NULL;
}

#if KEPT_SHARDS && KEPT_KIND_TIES
static void mark(void *world, purr_entity e, int64_t at);

static bool marks_in(const void *world, const purr_entity e, int64_t *tainted, int64_t *unsure)
{
    *tainted = *unsure = 0;
    if (!purr_entity_alive(&((const purr_world *)world)->entities, e)) return false;
    if (purr_has_Tie(world, e)) *tainted = purr_get_Tie(world, e).tainted, *unsure = purr_get_Tie(world, e).unsure;
    else if (purr_has_Bob(world, e)) *tainted = purr_get_Bob(world, e).tainted;
    else if (purr_has_Hero(world, e)) *tainted = purr_get_Hero(world, e).tainted;
    else return false;
    return true;
}

static void marks_give(void *world, const purr_entity e, const int64_t tainted, const int64_t unsure)
{
    int64_t had, was;
    if (!marks_in(world, e, &had, &was) || (had == tainted && was == unsure)) return;
    mark(world, e, tainted);
    if (!purr_has_Tie(world, e)) return;
    Tie tie = purr_get_Tie(world, e);
    tie.unsure = unsure;
    purr_set_Tie(world, e, tie);
}

static void marks_note(const void *world)
{
    const purr_world *const w = world;
    const uint32_t tick = (uint32_t)w->Time.tick, shard = (uint32_t)w->purr_shard_state.shard;
    MUST(shard < MARKED_SHARDS);
    marked_tick *const at = &marking->ticks[shard][tick % RING];
    at->tick = tick;
    at->count = 0;
    for (uint32_t i = 0; i < purr_entity_slots_used(&w->entities); i++) {
        marked_row row = {.entity = purr_entity_in_slot(&w->entities, i)};
        if (!marks_in(w, row.entity, &row.tainted, &row.unsure)) continue;
        row.far = purr_has_purr_far(w, row.entity);
        row.ghost = purr_has_purr_ghost(w, row.entity);
        if (at->count == at->room) {
            at->room = at->room * 2u + 64u;
            at->rows = realloc(at->rows, at->room * sizeof *at->rows);
            MUST(at->rows);
        }
        at->rows[at->count++] = row;
    }
}

// The client asks each world it has run what it has sent, when all of that tick is in it
static uint32_t marks_after(const void *world)
{
    const purr_world *const w = world;
    for (uint32_t i = 0; marking && w->purr_predicting && i < purr_entity_slots_used(&w->entities); i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        int64_t tainted, unsure;
        if (!marks_in(w, e, &tainted, &unsure) || purr_has_purr_ghost(w, e) || purr_has_purr_far(w, e)) continue;
        const uint32_t tick = (uint32_t)w->Time.tick, here = (uint32_t)w->purr_shard_state.shard;
        const marked_row *const before = marked_then(marking, here, tick - 1u, e);
        bool old = before && !before->ghost && before->far;
        for (uint32_t shard = 0; (!before || before->ghost) && shard < MARKED_SHARDS; shard++) { // (What it was in has it as a ghost now)
            const marked_row *const from = shard == here ? NULL : marked_then(marking, shard, tick - 1u, e), *const left = marked_then(marking, shard, tick, e);
            if (!from || from->ghost) continue;
            if (from->tainted > tainted) tainted = from->tainted;
            if (from->unsure > unsure) unsure = from->unsure;
            old |= from->far || (left && left->ghost && left->far);
        }
        if (old) tainted = unsure = (int64_t)tick;
        marks_give((void *)(uintptr_t)world, e, tainted, unsure);
    }
    if (marking && w->purr_predicting) marks_note(world);
    return purr_game_api.shards->sent(world);
}

// What `kept` had of its neighbours when it ran a tick. One that stands isn't told when a neighbour runs its own again: that costs
// a third more and comes no nearer to the server. So `again` runs the tick with the very same, and what differs then is no copy's
typedef struct copies_then {
    uint32_t tick;
    int frame; // Of the update that ran it
    bool ran, from[MARKED_SHARDS];
    void *worlds[MARKED_SHARDS];
    purr_entity *asked; // What it asked for one by one: a neighbour's the confirmed world had by then (Owned)
    uint32_t asked_count, asked_room;
} copies_then;
static copies_then every_copy[PLAYERS][MARKED_SHARDS][COPIES], (*copies)[COPIES]; // By shard and tick; and those of the machine that updates now
static const void *copies_for; // The world `kept` runs on now that has asked for some
static bool copies_again;      // `again` takes them, `kept` leaves them

static copies_then *copies_of(const void *world)
{
    const purr_world *const w = world;
    const uint32_t shard = (uint32_t)w->purr_shard_state.shard;
    MUST(shard < MARKED_SHARDS);
    return &copies[shard][(uint32_t)w->Time.tick % COPIES];
}

static void copies_start(const void *world)
{
    copies_then *const then = copies_of(world);
    then->tick = (uint32_t)((const purr_world *)world)->Time.tick;
    then->frame = now_frame;
    then->ran = true;
    then->asked_count = 0;
    memset(then->from, 0, sizeof then->from);
}

// The neighbour's world to go by, for `e` alone where there is one: NULL where `kept` had none, which
// only a tick of an earlier update may: in this one it has to ask for what `again` does
static const void *copies_from(const void *world, const void *home, const uint32_t source, const purr_entity *e)
{
    if (!copies) return home;
    MUST(source < MARKED_SHARDS);
    copies_then *const then = copies_of(world);
    if (copies_again) {
        if (!then->ran || then->tick != (uint32_t)((const purr_world *)world)->Time.tick) return home; // It didn't run that tick
        all.copies++;
        uint32_t at = 0;
        while (e && at < then->asked_count && !purr_entity_equal(then->asked[at], *e)) at++;
        if (then->from[source] && !(e && at == then->asked_count)) return then->worlds[source];
        return then->frame == now_frame ? home : NULL;
    }
    if (copies_for != world) copies_start(world);
    copies_for = world;
    if (e) {
        if (then->asked_count == then->asked_room) {
            then->asked_room = then->asked_room * 2u + 16u;
            then->asked = realloc(then->asked, then->asked_room * sizeof *then->asked);
            MUST(then->asked);
        }
        then->asked[then->asked_count++] = *e;
        if (then->from[source]) return home; // The same for each
    }
    if (!then->worlds[source]) then->worlds[source] = purr_alloc_zeroed(1, purr_game_api.world_size);
    purr_game_api.copy_world(then->worlds[source], home);
    if (purr_game_api.share_filters) purr_game_api.share_filters(then->worlds[source], home);
    then->from[source] = true;
    return home;
}

static void copies_tick(void *world, const purr_jobs *jobs)
{
    if (copies && !copies_again) {
        if (copies_for != world && ((const purr_world *)world)->purr_predicting) copies_start(world); // It asked for none
        copies_for = NULL;
    }
    purr_game_api.tick(world, jobs);
}

static void marks_shown(void *world, const purr_world *home, const purr_entity e)
{
    int64_t tainted, unsure;
    if (purr_entity_alive(&((const purr_world *)world)->entities, e) && purr_has_purr_ghost(world, e) && !purr_has_purr_far(world, e)
        && marks_in(home, e, &tainted, &unsure) && !purr_has_purr_ghost(home, e) && !purr_has_purr_far(home, e)) marks_give(world, e, tainted, unsure);
}

static int pulls_marks(void *to, const void *here, const void *home, const purr_entity e, const uint32_t source)
{
    if (to) home = copies_from(to, home, source, &e);
    if (!home) return 0;
    const int did = purr_game_api.shards->pull(to, here, home, e, source);
    if (marking && to && did >= 0) marks_shown(to, home, e);
    return did;
}

static bool border_marks(void *world, const void *home, const uint32_t source, const purr_player_id player, purr_player_set *near)
{
    home = copies_from(world, home, source, NULL);
    if (!home) return false;
    const bool did = purr_game_api.shards->pull_border(world, home, source, player, near);
    const purr_world *const s = home;
    for (uint32_t i = 0; marking && i < purr_entity_slots_used(&s->entities); i++) marks_shown(world, s, purr_entity_in_slot(&s->entities, i));
    return did;
}
#endif

// What is far as a run of predicted ticks starts
static bool tags_from(void *world, const purr_player_id player, purr_player_set *near)
{
    const bool any = purr_game_api.predict_far(world, player, near);
#if KEPT_SHARDS && KEPT_KIND_TIES
    if (marking) marks_note(world);
#endif
    return any;
}

static struct run *seeding; // Whose waiting things the client that runs all again marks as it starts to

static void *copied(const void *world)
{
    void *copy = calloc(1, purr_game_api.world_size);
    MUST(copy);
    purr_game_api.copy_world(copy, world);
    if (purr_game_api.share_filters) purr_game_api.share_filters(copy, world); // What a game's filters say of a confirmed one goes with it
    return copy;
}

// What a game's filters say of something, or of the nearest thing above it that one matches, which is at `by`: -1 where none
// does. Asked of a world by the rules of the game's own file, written here once more
static int says_of(const seen *s, uint32_t place, const void *world, const purr_player_id me, uint32_t *by)
{
    (void)me;
#if KEPT_FILTERS
    for (int depth = 0; depth < 64 && place < s->count; depth++) {
        if (by) *by = place;
        const purr_entity e = purr_packet_entity(s->match.bytes, s->match.size, place, NULL);
        if (!purr_entity_alive(&((const purr_world *)world)->entities, e)) return -1;
#if KEPT_KIND_CROWD
        if (purr_has_Unit(world, e)) return purr_get_Unit(world, e).walked / 30 % 2 == 0;
#elif KEPT_KIND_CARRIED
        if (purr_has_Cart(world, e)) return (((const purr_world *)world)->Time.tick / 50 + purr_get_Cart(world, e).number) % 3 != 0;
        if (purr_has_Label(world, e)) return purr_get_Label(world, e).moved % 2 == 0;
#elif KEPT_KIND_CHORES
        if (purr_has_Worker(world, e)) {
            const Worker it = purr_get_Worker(world, e);
            return it.begun % 3 == 0 ? ((const purr_world *)world)->Time.tick / 70 % 2 == 0 : it.done % 2 == 0;
        }
#elif KEPT_KIND_MANAGERS
        if (purr_has_Lamp(world, e)) return purr_get_Lamp(world, e).times % 2 == 0;
        if (purr_has_Leaf(world, e)) return purr_get_Leaf(world, e).at.x > 0.0f;
#elif KEPT_KIND_BAGS
        if (purr_has_Carrier(world, e)) return purr_get_Carrier(world, e).done % 2 == 0;
        if (purr_has_Purse(world, e)) return purr_get_Purse(world, e).given % 3 != 1;
        if (purr_has_Rack(world, e)) return purr_get_Rack(world, e).until / 8 % 2 == 0;
#elif KEPT_KIND_SIGHT
        if (purr_has_Ghost(world, e) && purr_has_Secret(world, e)) return purr_get_Secret(world, e).value / 25 % 2 == 0;
        if (purr_has_Post(world, e)) return purr_get_Post(world, e).rung / 8 % 2 == 0;
#elif KEPT_KIND_TIES
        if (purr_has_Bob(world, e)) return (((const purr_world *)world)->Time.tick / 50 + purr_get_Bob(world, e).number) % 3 != 0;
#elif KEPT_KIND_BALLS
        if (purr_has_Ball(world, e)) return purr_get_Ball(world, e).met % 3 != 0;
#elif KEPT_KIND_HUNTS
        if (purr_has_Mob(world, e) && !purr_has_Lost(world, e)) return purr_player_equal(purr_get_Mob(world, e).target, me);
        if (purr_has_Rocket(world, e)) {
            const Rocket it = purr_get_Rocket(world, e);
            if (purr_player_equal(it.shooter, me)) return 1;
            return purr_entity_alive(&((const purr_world *)world)->entities, it.prey) && purr_player_equal(purr_get_Mob(world, it.prey).target, me);
        }
        if (purr_has_Alarm(world, e)) return purr_player_equal(((const purr_world *)world)->Call.whose, me);
        if (purr_has_Chest(world, e)) return purr_get_Chest(world, e).open;
#endif
        memcpy(&place, s->match.bytes + PURR_PACKET_HEADER + (size_t)place * PURR_PACKET_ENTITY + 24u, sizeof place);
    }
#else
    (void)s, (void)place, (void)world, (void)me, (void)by;
#endif
    return -1;
}

#if KEPT_KIND_TIES
// What a tie holds, and is there
static int held_by(const void *world, const purr_entity e, purr_entity of[3])
{
    const Tie tie = purr_get_Tie(world, e);
    const purr_entity each[3] = {tie.a, tie.b, purr_has_Knot(world, e) ? purr_get_Knot(world, e).of : (purr_entity){0}};
    int count = 0;
    for (int i = 0; i < 3; i++) if (purr_entity_alive(&((const purr_world *)world)->entities, each[i])) of[count++] = each[i];
    return count;
}

static bool owns(const void *world, const purr_entity e, const purr_player_id me)
{
    return purr_has_Owner(world, e) && purr_player_equal(purr_get_Owner(world, e).player, me);
}

// Whether what has no place of its own is far: where all it holds is. One that holds a tie asks for that one alone, and a
// player's own never is. With nothing to go by it's as what goes with nothing: near, but for Prediction.Owned. -1 for
// what has a place
static int goes_far(const void *world, const purr_entity e, const purr_player_id me)
{
    purr_entity of[3];
    if (!purr_has_Tie(world, e)) return -1;
    const int count = held_by(world, e, of);
    if (owns(world, e, me)) return 0;
    for (int i = 0; i < count; i++) {
        if (purr_has_Tie(world, of[i]) ? !KEPT_OWNED || owns(world, of[i], me) : !purr_has_purr_far(world, of[i])) return 0;
    }
    return count || KEPT_OWNED;
}
#else
static int goes_far(const void *world, const purr_entity e, const purr_player_id me) { (void)world, (void)e, (void)me; return -1; }
#endif

// ...in a world whose tags are for the tick it's at
static void check_goes(const char *what, const void *world, const uint32_t tick, const purr_player_id me)
{
    const purr_world *const w = world;
    for (uint32_t i = 0; i < purr_entity_slots_used(&w->entities); i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e)) continue;
        const int far = goes_far(world, e, me);
        if (far < 0) continue;
        all.went++;
        all.went_far += far;
        if (far != purr_has_purr_far(world, e)) wrong(what, tick, far ? "far with all it holds, and predicted" : "near with what it holds, and left out", "");
    }
}

static void *tagged_copy(const void *world, const purr_player_id me)
{
    void *copy = copied(world);
    if (!KEPT_ALL) purr_game_api.predict_far(copy, me, NULL);
    return copy;
}

static void let_go(void *world)
{
    purr_game_api.free_world(world);
    free(world);
}

// ---------------------------------------------------------------------------
// The edge of predictionRange

typedef struct box { double lo[3], hi[3]; bool placed; purr_player_id me; } box;

// What a player predicts by where it is: RANGE from any of their own
static box box_of(const seen *s, const void *world, const purr_player_id me)
{
    box of = {.me = me};
    for (uint32_t i = 0; i < s->count; i++) {
        const purr_entity e = purr_packet_entity(s->match.bytes, s->match.size, i, NULL);
        double at[3];
        if (!purr_has_Owner(world, e) || !purr_player_equal(purr_get_Owner(world, e).player, me) || !root_is(s, i, at)) continue;
        for (int k = 0; k < 3; k++) {
            if (!of.placed || at[k] - RANGE < of.lo[k]) of.lo[k] = at[k] - RANGE;
            if (!of.placed || at[k] + RANGE > of.hi[k]) of.hi[k] = at[k] + RANGE;
        }
        of.placed = true;
    }
    return of;
}

// Whether what is at `place` is in the box, and not in the one `deep` smaller on each side. A tie is where all it holds
// that is in the box is
static bool in_edge(const seen *s, const void *world, const uint32_t place, const box *of, const double deep)
{
    double at[3];
#if KEPT_KIND_TIES
    const purr_entity e = purr_packet_entity(s->match.bytes, s->match.size, place, NULL);
    if (of->placed && purr_has_Tie(world, e)) {
        purr_entity holds[3];
        const int count = held_by(world, e, holds);
        const box inner = {{of->lo[0] + deep, of->lo[1] + deep, of->lo[2] + deep}, {of->hi[0] - deep, of->hi[1] - deep, of->hi[2] - deep}, true, of->me};
        bool any = false;
        if (owns(world, e, of->me)) return false;
        for (int i = 0; i < count; i++) {
            const uint32_t to = place_in(s, holds[i]);
            if (to == UINT32_MAX || purr_has_Tie(world, holds[i]) || in_edge(s, world, to, &inner, 1e9)) return false;
            if (!KEPT_FILTERS || !purr_has_Bob(world, holds[i])) any |= in_edge(s, world, to, of, deep);
            else if (!s->far[to]) return false; // No edge has it near
        }
        return any;
    }
#else
    (void)world;
#endif
    if (!of->placed || !root_is(s, place, at)) return false;
    bool in = true, inner = true;
    for (int k = 0; k < 3; k++) {
        in &= at[k] >= of->lo[k] && at[k] <= of->hi[k];
        inner &= at[k] >= of->lo[k] + deep && at[k] <= of->hi[k] - deep;
    }
    return in && !inner;
}

// Marks what is marked in the games themselves. What has no mark of its own has the one of what it is under
static void mark(void *world, const purr_entity e, const int64_t at)
{
#define X(T) if (purr_has_##T(world, e)) { T v = purr_get_##T(world, e); v.tainted = at; purr_set_##T(world, e, v); }
    EACH_MARKED(X)
#undef X
}

// How far apart two worlds have the roots of something
static double astray(const seen *x, const uint32_t i, const seen *y, const uint32_t j)
{
    double a[3], b[3];
    if (!root_is(x, i, a) || !root_is(y, j, b)) return 0.0;
    return sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

static void mark_place(void *world, const seen *s, uint32_t place, const int64_t at)
{
    for (int depth = 0; depth < 64 && place < s->count; depth++) {
        mark(world, purr_packet_entity(s->match.bytes, s->match.size, place, NULL), at);
        memcpy(&place, s->match.bytes + PURR_PACKET_HEADER + (size_t)place * PURR_PACKET_ENTITY + 24u, sizeof place);
    }
}

static void mark_waiting(void *world, const struct run *of, const uint32_t tick)
{
    static seen s;
    if (!of->wait_count) return;
    see(&s, world, tick, 0);
    for (uint32_t i = 0; i < of->wait_count; i++) mark_place(world, &s, place_in(&s, of->waits[i].entity), (int64_t)tick + 1);
}

// Which near rows of `x` aren't as in `y`: 1 where only values are, 2 where it is more than that
static uint8_t *unlike_in(const seen *x, const void *predicted, const seen *y, const void *confirmed_world, const purr_player_set *near, const purr_player_id me)
{
    static uint8_t *how;
    static uint32_t room, row_room;
    static uint32_t *row_of;
    if (room < x->count + 1u) how = realloc(how, room = x->count * 2u + 1u);
    if (row_room < y->count + 1u) row_of = realloc(row_of, (row_room = y->count * 2u + 1u) * sizeof *row_of);
    MUST(how && row_of);
    memset(how, 0, x->count);
    uint32_t *had = calloc(x->count + 1u, sizeof *had); // Components, in the one less in the other
    MUST(had);
    uint32_t at = 0;
    purr_packet_part part, other;
    while (purr_packet_next(x->match.bytes, x->match.size, &at, &part)) {
        if (part.kind != PURR_PACKET_COMPONENT || skipped_type[part.type]) continue;
        const bool owner = !strcmp(packets->types[part.type].name, "Owner");
        memset(row_of, 0xff, y->count * sizeof *row_of);
        if (section_of(&y->match, PURR_PACKET_COMPONENT, part.type, &other)) for (uint32_t i = 0; i < other.count; i++) row_of[other.rows[i]] = i;
        for (uint32_t i = 0; i < part.count; i++) {
            const uint32_t place = part.rows[i];
            const purr_entity e = purr_packet_entity(x->match.bytes, x->match.size, place, NULL);
            const uint32_t to = place_in(y, e);
            if (x->far[place] || to == UINT32_MAX) continue;
            had[place]++;
            if (row_of[to] == UINT32_MAX) how[place] = 2;
            else if (!same_fields(x, &x->match, &y->match, part.type, part.values + (size_t)i * part.stride,
                                  other.values + (size_t)row_of[to] * other.stride, e, "", NULL)) how[place] = owner ? 2 : how[place] ? how[place] : 1;
        }
    }
    at = 0;
    while (purr_packet_next(y->match.bytes, y->match.size, &at, &part)) {
        if (part.kind != PURR_PACKET_COMPONENT || skipped_type[part.type]) continue;
        for (uint32_t i = 0; i < part.count; i++) {
            const uint32_t place = place_in(x, purr_packet_entity(y->match.bytes, y->match.size, part.rows[i], NULL));
            if (place != UINT32_MAX && !x->far[place]) had[place]--;
        }
    }
    for (uint32_t i = 0; i < x->count; i++) {
        const uint32_t to = place_in(y, purr_packet_entity(x->match.bytes, x->match.size, i, NULL));
        if (!how[i] || to == UINT32_MAX) continue;
        const purr_player_id is = whose(y, to, confirmed_world);
        const int32_t who = purr_player_index(is);
        const purr_entity up = parent_in(x, i), up2 = parent_in(y, to);
        if (had[i] || up.birth != up2.birth || up.lineage != up2.lineage || purr_player_equal(is, me) || purr_player_equal(whose(x, i, predicted), me)
            || (near && who >= 0 && !purr_players_has(near, (uint32_t)who))) how[i] = 2;
    }
    free(had);
    return how;
}

// Whether two inputs are the same, but for what no code of the match reads of the camera
static bool same_input(const Controls *x, const Controls *y)
{
    Controls was = *x;
#if KEPT_LOOKS
    was.purrCamera.position = y->purrCamera.position;
    was.purrCamera.lens = y->purrCamera.lens;
    if (!KEPT_TURNS) was.purrCamera.angles = y->purrCamera.angles;
#endif
    return !memcmp(&was, y, sizeof was);
}

// Two worlds near_same said are the same, or would have, held against each other. What may wait at the edge is noted
static bool check_said(struct run *of, const void *predicted, const void *sure, const purr_player_set *near, const purr_player_id me, const double deep, const double within, const bool asks)
{
    static seen worlds[2];
    static uint8_t *how;
    static uint32_t room;
    seen *const x = &worlds[0], *const y = &worlds[1];
    const uint32_t tick = (uint32_t)((const purr_world *)sure)->Time.tick;
    see(x, predicted, tick, 0);
    void *tagged = tagged_copy(sure, me); // (By its own places)
    check_goes("kept", tagged, tick, me);
    see(y, tagged, tick, 0);
    let_go(tagged);
    uint8_t *const unlike = KEPT_RANGE ? unlike_in(x, predicted, y, sure, near, me) : NULL;
    for (uint32_t i = 0; KEPT_FILTERS && unlike && i < x->count; i++) if (unlike[i] && says_of(x, i, sure, me, NULL) >= 0) unlike[i] = 2; // No edge has it near
    const box was = box_of(x, predicted, me), is = box_of(y, sure, me);
    if (asks) { // --broken-edge inside: whether all that isn't the same is at an edge that much wider
        for (uint32_t i = 0; i < x->count; i++) {
            const uint32_t j = place_in(y, purr_packet_entity(x->match.bytes, x->match.size, i, NULL));
            if (x->far[i] && (j == UINT32_MAX || y->far[j] || !purr_player_equal(whose(y, j, sure), me))) continue;
            if (x->far[i] || j == UINT32_MAX || (unlike[i] && (unlike[i] > 1u || !in_edge(x, predicted, i, &was, deep) || !in_edge(y, sure, j, &is, deep) || astray(x, i, y, j) > within))) return false;
        }
        for (uint32_t j = 0; j < y->count; j++) {
            if (!y->far[j] && place_in(x, purr_packet_entity(y->match.bytes, y->match.size, j, NULL)) == UINT32_MAX) return false;
        }
        uint32_t from = 0; // Nothing else: near_same said no for those rows alone
        for (purr_packet_part a, b; purr_packet_next(x->match.bytes, x->match.size, &from, &a);) {
            if (a.kind != PURR_PACKET_SINGLETON || !a.count || !of_match[a.type] || !section_of(&y->match, PURR_PACKET_SINGLETON, a.type, &b)) continue;
            if (predicts(predicted, a.type) && !same_fields(x, &x->match, &y->match, a.type, a.values, b.values, (purr_entity){0}, "", NULL)) return false;
        }
        for (uint32_t i = 0; purr_game_api.world_input && i < PLAYERS; i++) {
            Controls one, other;
            purr_game_api.world_input(predicted, i, &one);
            purr_game_api.world_input(sure, i, &other);
            if (near && purr_players_has(near, i) && !same_input(&one, &other)) return false;
        }
        return true;
    }
    if (room < x->count + 1u) {
        room = x->count * 2u + 1u;
        how = realloc(how, room);
        MUST(how);
    }
    all.said++;
    struct waiting waits[WAITING];
    uint32_t count = 0;
    for (uint32_t j = 0; KEPT_RANGE && !KEPT_SHARDS && is.placed && j < y->count; j++) { // The box is where predict_far has it
        double at[3];
        bool in = true;
        if (!root_is(y, j, at) || says_of(y, j, sure, me, NULL) >= 0) continue;
#if KEPT_KIND_HUNTS
        if (purr_has_Part(sure, purr_packet_entity(y->match.bytes, y->match.size, j, NULL))) continue; // No position of its own: never out of range
#endif
        for (int k = 0; k < 3; k++) in &= at[k] >= is.lo[k] && at[k] <= is.hi[k];
        MUST(in == !y->far[j]);
    }
    for (uint32_t i = 0; i < x->count; i++) {
        const purr_entity e = purr_packet_entity(x->match.bytes, x->match.size, i, NULL);
        const uint32_t j = place_in(y, e);
        how[i] = !x->far[i];
        if (j == UINT32_MAX) {
            if (!x->far[i]) wrong("kept", tick, "an entity only predicted", "");
        } else if (x->far[i] && !y->far[j] && purr_player_equal(whose(y, j, sure), me)) {
            wrong("kept", tick, "the player's own, and left out", "");
        } else if (!x->far[i] && unlike && unlike[i] == 1u && in_edge(x, predicted, i, &was, EDGE) && in_edge(y, sure, j, &is, EDGE)
                   && astray(x, i, y, j) <= WITHIN * (1.0 + 1e-6)) {
            how[i] = 0;
            MUST(count < WAITING);
            waits[count] = (struct waiting){e, tick};
            for (uint32_t n = 0; n < of->wait_count; n++) if (purr_entity_equal(of->waits[n].entity, e)) waits[count].since = of->waits[n].since;
            if (tick - waits[count].since > all.waited_most) all.waited_most = tick - waits[count].since;
            count++;
        }
    }
    all.waited += count;
    all.waited_ticks += count > 0;
    if (count && tick - of->again_at > (uint32_t)(STALE_SECONDS / tick_seconds + 1e-6)) wrong("kept", tick, "waits at the edge for longer than a quarter of a second", "");
    memcpy(of->waits, waits, count * sizeof *waits);
    of->wait_count = count;
    for (uint32_t j = 0; j < y->count; j++) { // What is far may come and go
        if (!y->far[j] && place_in(x, purr_packet_entity(y->match.bytes, y->match.size, j, NULL)) == UINT32_MAX) wrong("kept", tick, "an entity only confirmed", "");
    }
    same_rows(x, &x->match, y, &y->match, how, false, "kept");
    for (uint32_t i = 0; i < count; i++) how[place_in(x, waits[i].entity)] = 1; // Only values wait, and none of an object's
    same_objects(x, predicted, sure, how, true, "kept");
    uint32_t at = 0;
    for (purr_packet_part a, b; purr_packet_next(x->match.bytes, x->match.size, &at, &a);) {
        if (a.kind != PURR_PACKET_SINGLETON || !a.count || !of_match[a.type] || !section_of(&y->match, PURR_PACKET_SINGLETON, a.type, &b)) continue;
        if (!strcmp(packets->types[a.type].name, "purr_command_state") || !predicts(predicted, a.type)) continue;
        same_fields(x, &x->match, &y->match, a.type, a.values, b.values, (purr_entity){0}, "kept", wrong);
    }
    return true;
}

// Whether a world is the one its player plays in: a client of a sharded world has one of each shard near too
static bool of_home(const void *world)
{
#if KEPT_SHARDS
    const purr_client *const of = purr_shard_client_home(updating);
    const purr_world *const sure = of ? purr_client_verified_world(of) : NULL;
    return sure && sure->purr_shard_state.shard == ((const purr_world *)world)->purr_shard_state.shard;
#else
    (void)world;
    return true;
#endif
}

#if KEPT_LOOKS
// How often a camera has changed: where it is, how it's turned and its lens, each by itself (look)
static void changes_of(const purr_world *w, const uint32_t player, int32_t out[3])
{
    const PurrCameraSent *const c = &w->inputs[player].purrCamera;
    out[0] = c->position.x / 10000;
    out[1] = c->angles.y >> 14;
    out[2] = c->lens.fieldOfView;
}

// The others' cameras a predicted world has, or a frame drawn from it (`drawn`), are the ones the last confirmed one has,
// or later ones that came early. Of who has something near: nobody gives it those of who is far away
static void check_cameras(const seen *s, const void *world, const void *sure, const int32_t *drawn, const purr_player_id me, const char *what)
{
    bool near[PLAYERS] = {0};
    for (uint32_t i = 0; i < s->count; i++) {
        const int32_t who = purr_player_index(whose(s, i, world));
        if (!s->far[i] && who >= 0 && who < (int32_t)PLAYERS) near[who] = true;
    }
    for (uint32_t i = 0; i < PLAYERS; i++) {
        if (!near[i] || (int32_t)i == purr_player_index(me)) continue;
        int32_t has[3], said[3];
        changes_of(world, i, has);
        changes_of(sure, i, said);
        if (drawn) has[0] = drawn[i];
        for (int part = 0; part < (drawn ? 1 : 3); part++) {
            all.cameras++;
            all.cameras_early += has[part] > said[part];
            if (has[part] >= said[part]) continue;
            char more[96];
            snprintf(more, sizeof more, "player %u: %d changes, and %d confirmed", i, has[part], said[part]);
            wrong(what, s->tick, part ? part > 1 ? "an old lens" : "an old turn" : "an old camera", more);
        }
    }
}
#endif

// --broken-camera read: whether near_same would have said yes had the others' turns been the same
static bool same_but_turned(const void *predicted, const void *confirmed_world, const purr_player_set *near, const purr_player_id player)
{
#if KEPT_LOOKS
    purr_world *const w = copied(predicted);
    const purr_world *const q = confirmed_world;
    for (uint32_t i = 0; i < PLAYERS; i++) {
        w->inputs[i].purrCamera.angles = q->inputs[i].purrCamera.angles;
        w->previous_inputs[i].purrCamera.angles = q->previous_inputs[i].purrCamera.angles;
    }
    const bool same = purr_game_api.near_same(w, confirmed_world, near, player);
    let_go(w);
    return same;
#else
    (void)predicted; (void)confirmed_world; (void)near; (void)player;
    return false;
#endif
}

#if KEPT_LOOKS
static void gives_none(void *world, const uint32_t slot, const void *input) // --broken-camera given
{
    (void)world;
    (void)slot;
    (void)input;
}
#endif

// Where a predicted tick isn't as confirmed though the tick before was and the inputs are, something far did it, which marks what
// it may have changed. All else that is near in both is as the match has it
static void check_guess(const struct run *of, const void *predicted, const void *sure, const purr_player_set *near, const purr_player_id me)
{
#if KEPT_KIND_BALLS
    static seen worlds[2];
    static uint8_t *how;
    static uint32_t room;
    seen *const x = &worlds[0], *const y = &worlds[1];
    const uint32_t tick = (uint32_t)((const purr_world *)sure)->Time.tick;
    if (of->right + 1u != tick || of->wait_count) return;
    for (uint32_t i = 0; i < PLAYERS; i++) {
        Controls was, is;
        purr_game_api.world_input(predicted, i, &was);
        purr_game_api.world_input(sure, i, &is);
        if (((near && purr_players_has(near, i)) || purr_player_equal(purr_player_from_index(i), me)) && !same_input(&was, &is)) return;
    }
    see(x, predicted, tick, 0);
    void *tagged = tagged_copy(sure, me);
    see(y, tagged, tick, 0);
    let_go(tagged);
    for (uint32_t j = 0; j < y->count; j++) { // Who came or left in it has moved others
        if (place_in(x, purr_packet_entity(y->match.bytes, y->match.size, j, NULL)) == UINT32_MAX) return;
    }
    if (room < x->count + 1u) {
        room = x->count * 2u + 1u;
        how = realloc(how, room);
        MUST(how);
    }
    for (uint32_t i = 0; i < x->count; i++) {
        const uint32_t j = place_in(y, purr_packet_entity(x->match.bytes, x->match.size, i, NULL));
        if (j == UINT32_MAX) return;
        how[i] = !x->far[i] && !y->far[j] && !x->marked[i] && !y->marked[j];
    }
    all.guessed++;
    same_rows(x, &x->match, y, &y->match, how, false, "guessed with the right inputs");
#else
    (void)of; (void)predicted; (void)sure; (void)near; (void)me;
#endif
}

// The one place that goes by the arguments of purr_game.near_same. All it says is looked at where things may wait at the
// edge, as what the predicted ticks do from there on goes by that, and each third time where none may
static bool said_same(const void *predicted, const void *confirmed_world, const purr_player_set *near, const purr_player_id player)
{
    static uint32_t times;
    struct run *const run = updating ? run_of(started, predicted) : NULL;
    if (!broken && !purr_game_api.near_same(predicted, confirmed_world, near, player)
        && !(edges == EDGE_INSIDE && run && check_said(run, predicted, confirmed_world, near, player, 2.0 * EDGE, WITHIN, true))
        && !(edges == EDGE_ASTRAY && run && check_said(run, predicted, confirmed_world, near, player, EDGE, RANGE, true))
        && !(cameras == CAMERA_READ && same_but_turned(predicted, confirmed_world, near, player))) {
        if (run && of_home(confirmed_world)) check_guess(run, predicted, confirmed_world, near, player);
        return false;
    }
    if (!run || !of_home(confirmed_world)) return true;
    run->right = (uint32_t)((const purr_world *)confirmed_world)->Time.tick;
    started->last = run;
    for (uint32_t i = 0; near && purr_game_api.world_input && i < PLAYERS; i++) {
        Controls was, is;
        purr_game_api.world_input(predicted, i, &was);
        purr_game_api.world_input(confirmed_world, i, &is);
        if (purr_players_has(near, i) && !same_input(&was, &is)) wrong("kept", (uint32_t)((const purr_world *)confirmed_world)->Time.tick, "the input of a player near", "");
    }
    if (!KEPT_OWNED || ++times % 3u == 0u) check_said(run, predicted, confirmed_world, near, player, EDGE, WITHIN, false);
    if (edges == EDGE_LONG) {
        if (run->held) let_go(run->held);
        run->held = run->wait_count ? copied(predicted) : NULL;
    }
    return true;
}

// The one place that goes by purr_game.near_whole, which the client asks for as its predicted ticks are to run again for
// their age: where it says yes they don't, so all there is must be as confirmed, and left out in both or neither
static bool said_whole(const void *predicted, const void *confirmed_world, const purr_player_set *near, const purr_player_id player)
{
    static seen x, y;
    static uint8_t *how;
    static uint32_t room;
    if (!purr_game_api.near_whole || !purr_game_api.near_whole(predicted, confirmed_world, near, player)) return false;
    struct run *const run = updating ? run_of(started, predicted) : NULL;
    const uint32_t tick = (uint32_t)((const purr_world *)confirmed_world)->Time.tick;
    all.whole++;
    if (!run || !of_home(confirmed_world)) return true;
    see(&x, predicted, tick, 0);
    void *const tagged = tagged_copy(confirmed_world, player);
    see(&y, tagged, tick, 0);
    let_go(tagged);
    if (room < x.count + 1u) {
        room = x.count * 2u + 1u;
        how = realloc(how, room);
        MUST(how);
    }
    for (uint32_t i = 0; i < x.count; i++) {
        const uint32_t j = place_in(&y, purr_packet_entity(x.match.bytes, x.match.size, i, NULL));
        how[i] = 1;
        if (j == UINT32_MAX) wrong("as new", tick, "an entity only predicted", "");
        else if (x.far[i] != y.far[j]) wrong("as new", tick, "left out in one alone", "");
    }
    if (x.count != y.count) wrong("as new", tick, "not as many entities", "");
    same_rows(&x, &x.match, &y, &y.match, how, false, "as new");
    run->again_at = tick;
    if (started->count < RING && (!started->count || started->ticks[started->count - 1u] != tick)) { // As if one started there
        started->worlds[started->count] = copied(confirmed_world);
        started->ticks[started->count++] = tick;
    }
    return true;
}

// The predicted ticks a confirmed one keeps: what waits is marked in each, and what is by it then. What was run already
// went by it, and what runs from here on goes by the marks
static bool carries(void *later, const void *predicted, const void *confirmed_world)
{
    static seen s;
    static purr_entity *by;
    static uint32_t count, room;
    if (purr_game_api.near_carry && !purr_game_api.near_carry(later, predicted, confirmed_world)) return false;
    const uint32_t tick = (uint32_t)((const purr_world *)later)->Time.tick, from = (uint32_t)((const purr_world *)confirmed_world)->Time.tick;
    const struct run *const run = updating ? run_of(started, predicted) : NULL;
    if (!run || !run->wait_count) return true;
    if (tick == from + 1u) count = 0;
    see(&s, later, tick, tick - from);
    if (room < s.count + count + WAITING) {
        room = (s.count + count + WAITING) * 2u;
        by = realloc(by, room * sizeof *by);
        MUST(by);
    }
    if (!count) for (uint32_t n = 0; n < run->wait_count; n++) by[count++] = run->waits[n].entity;
    const uint32_t had = count;
    for (uint32_t i = 0; i < s.count; i++) {
        const purr_entity e = purr_packet_entity(s.match.bytes, s.match.size, i, NULL);
        double at[3], there[3];
        bool is = false, near = false;
        for (uint32_t n = 0; n < had; n++) is |= purr_entity_equal(by[n], e);
        for (uint32_t n = 0; !is && !near && !s.far[i] && root_is(&s, i, at) && n < had; n++) {
            const uint32_t o = place_in(&s, by[n]);
            near = o != UINT32_MAX && root_is(&s, o, there) && hypot(at[0] - there[0], at[1] - there[1]) < 5.0; // (As far_close)
        }
        if (near) by[count++] = e;
        if (is || near) mark_place(later, &s, i, (int64_t)tick);
    }
    return true;
}

// --broken-edge long: what waits goes on with its old values from a confirmed world, where it is still at the edge
static void stay(void *world, const struct run *of, const uint32_t tick, const purr_player_id me)
{
    static seen s;
    see(&s, world, tick, 0);
    const box is = box_of(&s, world, me);
    for (uint32_t i = 0; i < of->wait_count; i++) {
        const purr_entity e = of->waits[i].entity;
        const uint32_t place = place_in(&s, e);
        if (place == UINT32_MAX || !in_edge(&s, world, place, &is, EDGE)) continue; // It would be found for being far, or near
#if KEPT_KIND_LINKS // A list stays in its world
        if (!purr_has_Follower(world, e) || !purr_has_Follower(of->held, e)) continue;
        Follower now = purr_get_Follower(world, e);
        const Follower was = purr_get_Follower(of->held, e);
        now.at = was.at;
        now.last = was.last;
        now.looked = was.looked;
        purr_set_Follower(world, e, now);
#else
#define X(T) if (purr_has_##T(world, e) && purr_has_##T(of->held, e)) purr_set_##T(world, e, purr_get_##T(of->held, e));
        EACH_MARKED(X)
#undef X
#endif
    }
}

static bool starts_from(void *world, const purr_player_id player, purr_player_set *near)
{
    if (updating && started->count < RING && of_home(world)) {
#if KEPT_SHARDS
        const purr_client *const of = purr_shard_client_home(updating);
#else
        const purr_client *const of = updating;
#endif
        const uint32_t tick = purr_client_status_of(of).verified_tick;
        const bool again = (uint32_t)((const purr_world *)world)->Time.tick == tick;
        struct run *const last = started->last;
#if KEPT_SHARDS
        if (purr_game_api.hash_world(purr_client_verified_world(of)) == purr_game_api.hash_world(world)) // (But for what came from another)
#endif
        if ((uint32_t)((const purr_world *)world)->Time.tick == tick && (!started->count || started->ticks[started->count - 1u] != tick)) {
            started->worlds[started->count] = copied(world);
            started->ticks[started->count++] = tick;
        }
        if (again && edges == EDGE_LONG && last && last->held) stay(world, last, tick, player);
        if (!tags_from(world, player, near)) return false;
        // Only a run with something far has a number: a tick without is confirmed by its hash, which the number is in
        if (again || !run_in(world, 0)) run_starts(started, world, tick);
        return true;
    }
    return tags_from(world, player, near);
}

// The client that runs all again: what waits in `kept` is marked as it starts
static bool marks_from(void *world, const purr_player_id player, purr_player_set *near)
{
    const bool any = tags_from(world, player, near);
    if (any && seeding && seeding->wait_count) mark_waiting(world, seeding, (uint32_t)((const purr_world *)world)->Time.tick); // (Marks are hashed)
    return any;
}

static void note_sure(watched *w, void *world, const uint32_t tick, const purr_player_id me)
{
    sure_tick *const at = &w->ring[tick % RING];
    if (at->there && at->has.tick == tick) return;
    if (!KEPT_ALL) purr_game_api.predict_far(world, me, NULL);
    see(&at->has, world, tick, 0);
    at->there = true;
    if (!KEPT_FILTERS) return;
    free(at->says);
    free(at->by);
    MUST((at->says = malloc(at->has.count + 1u)) && (at->by = malloc((at->has.count + 1u) * sizeof *at->by)));
    for (uint32_t i = 0; i < at->has.count; i++) at->says[i] = (int8_t)says_of(&at->has, i, world, me, &at->by[i]);
}

// Whether something had a no in each of the `most` confirmed ticks before `verified`
static bool no_for(const watched *w, const purr_entity e, const uint32_t verified, const uint32_t most)
{
    for (uint32_t back = 1; back <= most && back <= verified; back++) {
        const sure_tick *const then = &w->ring[(verified - back) % RING];
        if (!then->there || then->has.tick != verified - back) return false; // (Nobody looked)
        const uint32_t at = place_in(&then->has, e);
        if (at == UINT32_MAX || then->says[at] != 0) return false;
    }
    return true;
}

// A yes of the last confirmed tick counts at once, in the ticks `kept` has and in those `again` ran. A no does once it was
// one for a quarter of a second, or ever since the thing was there, and ticks that are kept go on without it for as long again.
// Where nothing was far until then all ticks stand by their hash, and it's left out of those predicted from then on. What
// comes from a neighbour's predicted ticks goes by theirs, which are of another confirmed tick and may be kept
// What's under something goes with it, which may have said yes until now while the other was under something else. Where a
// neighbour's predicted ticks put it under another, it goes with that one
static void check_says(const watched *w, const seen *s, const void *world, const uint32_t verified, const purr_player_id me, const bool keeps)
{
    const sure_tick *const now = &w->ring[verified % RING];
    const uint32_t hold = (uint32_t)(0.25 / tick_seconds + 1e-6), ahead = KEPT_OWNED || s->tick < verified ? 0u : s->tick - verified,
                   stale = (uint32_t)(STALE_SECONDS / tick_seconds + 1e-6), most = hold + (KEPT_SHARDS ? stale + ahead : keeps ? stale : ahead);
    for (uint32_t j = 0; KEPT_FILTERS && j < now->has.count; j++) {
        const purr_entity e = purr_packet_entity(now->has.match.bytes, now->has.match.size, j, NULL);
        const uint32_t i = place_in(s, e);
        if (now->says[j] < 0 || i == UINT32_MAX) continue;
        const purr_entity by = purr_packet_entity(now->has.match.bytes, now->has.match.size, now->by[j], NULL);
        uint32_t there = i;
        if (KEPT_SHARDS && (says_of(s, i, world, me, &there) < 0 || !purr_entity_equal(purr_packet_entity(s->match.bytes, s->match.size, there, NULL), by))) continue;
        if (now->says[j]) {
            all.yes++;
            if (s->far[i]) wrong("filters", s->tick, keeps ? "a yes, and left out of the ticks kept" : "a yes, and left out of the ticks run again", "");
            continue;
        }
        all.no++;
        if (!s->far[i] && no_for(w, e, verified, most) && no_for(w, by, verified, most) && !((s->marked[i] & MARK_GHOST) && near_beside(e, !keeps))) wrong("filters", s->tick, keeps ? "a no for long, and in the ticks kept" : "a no for long, and in the ticks run again", "");
        all.no_near += !s->far[i];
    }
}

// Whether nothing was far from the player in a confirmed tick its predicted ones may go by. The first predicted tick where
// something is, then, has what's far as it was predicted
static bool none_far(const watched *w, uint32_t from, const uint32_t verified)
{
#if !KEPT_OWNED
    // (Of ticks that all came in one frame, only the last was looked at: from the one before them)
    for (uint32_t back = 0; KEPT_FILTERS && back < RING && from && !(w->ring[from % RING].there && w->ring[from % RING].has.tick == from); back++) from--;
    for (uint32_t tick = from; tick <= verified; tick++) {
        const seen *s = &w->ring[tick % RING].has;
        bool any = !w->ring[tick % RING].there || s->tick != tick;
        for (uint32_t i = 0; !any && i < s->count; i++) any = s->far[i] != 0;
        if (!any) return true;
    }
#else
    (void)w, (void)from, (void)verified;
#endif
    return false;
}

// The rows of a packet's part that views tell of, and where they are, added up as the views do (base.purr)
static int32_t looked_rows(const purr_packet_part *part, int64_t *sum)
{
    if (part->kind != PURR_PACKET_COMPONENT || looked_at[part->type] < 0) return 0;
    for (uint32_t i = 0; i < part->count; i++) {
        float place[2];
        memcpy(place, part->values + (size_t)i * part->stride + looked_at[part->type], sizeof place);
        *sum += (int64_t)floorf(place[0] * 256.0f) * 4099 + (int64_t)floorf(place[1] * 256.0f);
    }
    return (int32_t)part->count;
}

// Whether two such sums are the same. (A place or two right at a step of Told can be on either side of it by a blend's last
// bit: only_rounded)
static bool same_looked(const int64_t x, const int64_t y)
{
    const int64_t off = x - y, steps = (off + (off < 0 ? -2049 : 2049)) / 4099;
    return llabs(steps) + llabs(off - steps * 4099) <= 2;
}

// One frame of a client's, as an engine has it: its views, then its packet. What the views saw has to be what the packet has
static void draw(side *s, const uint32_t c, const purr_view_worlds *v, const purr_player_id me, const int wrongly)
{
    static purr_views views;
    static purr_devices devices;
    purr_local *const local = &s->locals[c];
    purr_local_set_session(local, PURR_SESSION_CONNECTED, me, 0, false, false, "");
    const bool guess = wrongly == DRAWS_GUESS, late = wrongly == DRAWS_LATE && v->previous;
    const void *const current = late ? v->previous : v->current, *const previous = late ? NULL : v->previous;
    local->Looked = (Looked){0};
#if KEPT_KIND_BAGS
    local->Held = (Held){0};
#endif
#if KEPT_KIND_CARRIED
    local->Seen = (Seen){0};
#endif
    purr_views_begin(&views, &devices);
    purr_frame(current, previous, v->alpha, guess || wrongly == DRAWS_FRAME ? NULL : v->verified, v->verified_previous, v->verified_alpha, local, &views);
    seen *const d = &s->drawn[c];
    purr_packet *const p = &d->match;
    p->unheard = true;
    p->far_world = guess ? NULL : v->verified;
    p->far_previous = v->verified_previous;
    p->far_alpha = v->verified_alpha;
    purr_game_embed.view(current, previous, v->alpha, local, v->verified_tick, p);
    d->there = true;
    d->tick = v->verified_tick;
    d->ahead = 0;
    see_entities(d, NULL);
    int32_t rows = 0;
    int64_t sum = 0;
    uint32_t at = 0;
    for (purr_packet_part part; purr_packet_next(p->bytes, p->size, &at, &part);) rows += looked_rows(&part, &sum);
    char more[120];
#if KEPT_KIND_BAGS
    // What views saw of the objects: of the world each thing is drawn from
    const purr_world *const now = v->current, *const sure = guess || !v->verified ? now : v->verified;
    const bool from_sure = !guess && v->verified;
    int64_t held = 0;
    double hue = 0;
    int32_t pairs = 0, carriers = 0;
    static struct { Bag_object had; bool far, in[2]; Bag_object is[2]; } has[256];
    for (uint32_t i = 0; i < d->count; i++) {
        const purr_entity e = purr_packet_entity(p->bytes, p->size, i, NULL);
        const purr_world *const of = d->far[i] ? sure : now;
        held += worth_in(of, e);
        hue += d->far[i] && from_sure ? hue_in(of, v->verified_previous, v->verified_alpha, e) : hue_in(of, v->previous, v->alpha, e);
        if (!purr_has_Carrier(of, e)) continue;
        MUST(carriers < 256);
        has[carriers].had = purr_get_Carrier(of, e).bag;
        has[carriers].far = d->far[i];
        for (int n = 0; n < 2; n++) if ((has[carriers].in[n] = purr_has_Carrier(n ? sure : now, e))) has[carriers].is[n] = purr_get_Carrier(n ? sure : now, e).bag;
        carriers++;
    }
    for (int32_t i = 0; i < carriers; i++) {
        for (int32_t j = 0; j < carriers; j++) {
            const bool same = has[i].had.id == has[j].had.id;
            pairs += same;
            if (i >= j || has[i].far == has[j].far) continue;
            bool right = false; // One of each world: as either of the two has it
            for (int n = 0; n < 2; n++) right |= has[i].in[n] && has[j].in[n] && (has[i].is[n].id == has[j].is[n].id) == same;
            all.pairs++;
            all.pairs_off += !right;
        }
    }
    if (fabs(hue - (double)local->Held.hue) > 0.05) {
        snprintf(more, sizeof more, "%g and %g", (double)local->Held.hue, hue);
        wrong("drawn", v->verified_tick, "views saw an object's decimals elsewhere than between the last two ticks", more);
    }
    const int64_t vault = worth_of_vault(predicts_named(now, "Vault") ? now : sure);
    const int32_t stock = stock_of(predicts_named(now, "Stock") ? now : sure);
    if (stock != local->Held.stock) {
        snprintf(more, sizeof more, "%d and %d", local->Held.stock, stock);
        wrong("drawn", v->verified_tick, "views saw another stock than the worlds have", more);
    }
    if (held != local->Held.sum || vault != local->Held.vault || pairs != local->Held.pairs || carriers != local->Held.seen) {
        snprintf(more, sizeof more, "%lld %lld, %d pairs of %d and %lld %lld, %d of %d", (long long)local->Held.sum, (long long)local->Held.vault, local->Held.pairs,
                 local->Held.seen, (long long)held, (long long)vault, pairs, carriers);
        wrong("drawn", v->verified_tick, "views saw other objects than the worlds have", more);
    }
#endif
#if KEPT_KIND_CARRIED
    if (local->Seen.under != local->Seen.listed || local->Seen.wrong) {
        snprintf(more, sizeof more, "%d under others, %d found under them, %d under another", local->Seen.under, local->Seen.listed, local->Seen.wrong);
        wrong("drawn", v->verified_tick, "views saw things under others otherwise than by their children", more);
    }
#endif
    if (rows == local->Looked.rows && same_looked(local->Looked.sum, sum)) return;
    snprintf(more, sizeof more, "%d rows, %lld and %d rows, %lld", local->Looked.rows, (long long)local->Looked.sum, rows, (long long)sum);
    wrong("drawn", v->verified_tick, "views saw otherwise than the packet has it", more);
}

// What lay on something that has ended since is drawn as the predicted ticks left it, far or not, and not at all where it
// ended with it
static bool lay_on_ended(const seen *d, const seen *sure, const purr_entity e)
{
    const uint32_t at = place_in(sure, e);
    const purr_entity up = at == UINT32_MAX ? (purr_entity){0} : parent_in(sure, at);
    return !purr_entity_is_null(up) && place_in(d, up) == UINT32_MAX;
}

// Only the birth position decides admission in Range. On later ticks the tag records it.
static bool made_far(const seen *guess, const seen *sure, const void *now, const void *ahead, const purr_player_id me, const purr_entity e)
{
    if (e.birth < sure->clock || (!KEPT_OWNED && e.birth + 1u != guess->clock)) return false;
#if KEPT_ALL || KEPT_FILTERS // (By the tags of its own ticks)
    const int with = goes_far(now, e, me);
#else
    const int with = goes_far(((const purr_world *)now)->purr_predicting ? now : ahead, e, me);
#endif
    return with < 0 ? purr_has_purr_far(ahead, e) : with;
}

// Whether something far is drawn as the predicted ticks have it, as what it was under, as confirmed, has ended in them
static bool left_by(const seen *d, const seen *sure, const seen *guess, const purr_entity e)
{
    uint32_t at = place_in(sure, e);
    purr_entity up = at == UINT32_MAX ? (purr_entity){0} : parent_in(sure, at);
    while (place_in(d, up) != UINT32_MAX && place_in(guess, up) == UINT32_MAX && (at = place_in(sure, up)) != UINT32_MAX) up = parent_in(sure, at);
    return !purr_entity_is_null(up) && place_in(d, up) == UINT32_MAX;
}

// ...or as something drawn so is under it, which has to be under something
static bool holds_near(const seen *d, const uint32_t place)
{
    const purr_entity e = purr_packet_entity(d->match.bytes, d->match.size, place, NULL);
    for (uint32_t i = 0; i < d->count; i++) if (!d->far[i] && purr_entity_equal(parent_in(d, i), e)) return true;
    return false;
}

// What a client draws, held against where each thing of it has to come from, and by what each thing is, as the packet's places
// are its own: what is near, just as the predicted worlds alone have it, and what is far, just as the confirmed ones alone.
// Nothing twice, nothing more, and nothing less but
// - what a predicted tick made out there: nobody has it until it is confirmed, and is drawn from then on
// - what is near, as confirmed, and gone in the predicted world
static void check_drawn(const seen *d, const purr_view_worlds *v, const purr_player_id me, const char *what)
{
    static seen sure, guess;
    static uint8_t *how[2];
    static uint32_t room;
    if (!v->verified) return;
    void *tags = tagged_copy(v->verified, me), *ahead = tagged_copy(v->current, me);
    purr_local_set_session(&quiet, PURR_SESSION_CONNECTED, me, 0, false, false, "");
    rounding = true;
    see_blended(&sure, v->verified, v->verified_previous, v->verified_alpha, tags, v->verified_tick, 0);
    see_blended(&guess, v->current, v->previous, v->alpha, v->current, d->tick, 0);
    if (room < d->count + 1u) {
        room = d->count * 2u + 1u;
        for (int n = 0; n < 2; n++) MUST(how[n] = realloc(how[n], room));
    }
    for (uint32_t i = 0; i < d->count; i++) {
        if (i && !by_entity(&d->sorted[i - 1u], &d->sorted[i])) wrong(what, d->tick, "an entity twice", "");
        uint32_t flags, had;
        const purr_entity e = purr_packet_entity(d->match.bytes, d->match.size, i, &flags);
        const seen *const from = d->far[i] ? &sure : &guess;
        const uint32_t at = place_in(from, e), ahead_at = place_in(&guess, e);
        how[0][i] = how[1][i] = 0;
        char name[64];
        snprintf(name, sizeof name, "entity %llu/%llu", (unsigned long long)e.birth, (unsigned long long)e.lineage);
        if (at == UINT32_MAX) {
            wrong(what, d->tick, d->far[i] ? "a far entity not confirmed" : "a near entity not predicted", name);
            continue;
        }
        if (!d->far[i] && guess.far[at] && !left_by(d, &sure, &guess, e) && !holds_near(d, i)) wrong(what, d->tick, "a far entity as near", name);
        if (!d->far[i] && made_far(&guess, &sure, v->current, ahead, me, e)) wrong(what, d->tick, "made far away, and not confirmed", name);
        if (d->far[i] && ahead_at != UINT32_MAX && !guess.far[ahead_at]) wrong(what, d->tick, "a near entity as far", name);
        if (d->far[i] && ahead_at == UINT32_MAX && !sure.far[at]) wrong(what, d->tick, "a near entity gone in the predicted world", name);
        how[d->far[i]][i] = 1;
        (void)purr_packet_entity(from->match.bytes, from->match.size, at, &had);
        if (flags != had) wrong(what, d->tick, "an entity's flags", name);
    }
    same_rows(d, &d->match, &guess, &guess.match, how[0], false, what);
    same_rows(d, &d->match, &sure, &sure.match, how[1], false, what);
    for (int n = 0; n < 2; n++) {
        const seen *const from = n ? &sure : &guess;
        for (uint32_t i = 0; i < from->count; i++) {
            const purr_entity e = purr_packet_entity(from->match.bytes, from->match.size, i, NULL);
            if (place_in(d, e) != UINT32_MAX) continue;
            const uint32_t there = n ? place_in(&guess, e) : i;
            const bool made_out = !n && e.birth >= sure.clock && (guess.far[i] || made_far(&guess, &sure, v->current, ahead, me, e));
            const bool wanted = there == UINT32_MAX ? sure.far[i] != 0 && !lay_on_ended(d, &sure, e) : n ? guess.far[there] != 0 : !guess.far[i] && !made_out;
            char name[64];
            snprintf(name, sizeof name, "entity %llu/%llu", (unsigned long long)e.birth, (unsigned long long)e.lineage);
            if (wanted) wrong(what, d->tick, n ? "a far entity isn't there" : "a near entity isn't there", name);
            else if (made_out) all.newer++;
        }
    }
    // A singleton is as confirmed, or as predicted where predicted code may write it
    uint32_t at = 0;
    for (purr_packet_part x, y; purr_packet_next(d->match.bytes, d->match.size, &at, &x);) {
        if (x.kind != PURR_PACKET_SINGLETON || !x.count || !of_match[x.type] || is_links(x.type)) continue;
        if (!section_of(predicts(v->current, x.type) ? &guess.match : &sure.match, PURR_PACKET_SINGLETON, x.type, &y)) continue;
        same_fields(d, &d->match, predicts(v->current, x.type) ? &guess.match : &sure.match, x.type, x.values, y.values, (purr_entity){0}, what, wrong);
    }
    rounding = false;
    let_go(tags);
    let_go(ahead);
}

// What the last predicted tick made is tagged as far where it is too far away to be predicted, and only there
// (purr_game.predict_born). While nothing is far the next tick tags it (run_predicted_in), and check_drawn has it not drawn yet
static void check_born(const void *world, const uint32_t tick, const purr_player_id me)
{
    const purr_world *w = world;
    const uint64_t born = w->purr_identity_clock - 1u;
    void *asked = NULL;
    bool any = false;
    for (uint32_t i = 0; i < purr_entity_slots_used(&w->entities); i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        any |= purr_entity_alive(&w->entities, e) && purr_has_purr_far(w, e);
    }
    for (uint32_t i = 0; i < purr_entity_slots_used(&w->entities); i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (e.birth != born || !purr_entity_alive(&w->entities, e)) continue;
        if (!asked) {
            asked = copied(world);
            purr_game_api.predict_far(asked, me, NULL);
        }
        all.births++;
        const int with = goes_far(world, e, me);
        const bool far = with < 0 ? purr_has_purr_far(asked, e) : with; // (By the tags of its own ticks)
        all.births_out += far;
        if (far == purr_has_purr_far(w, e) || (far && !any)) continue;
        char name[64];
        snprintf(name, sizeof name, "entity %llu/%llu", (unsigned long long)e.birth, (unsigned long long)e.lineage);
        wrong("predicted", tick, far ? "made far away, and not tagged" : "made near, and tagged as far", name);
    }
    if (asked) {
        purr_game_api.free_world(asked);
        free(asked);
    }
}

// Who owns what, and what holds it, is looked at again after each predicted tick with Prediction.Owned: the last one had the
// tags that the one before it would be given now
static void check_followed(const purr_view_worlds *v, const uint32_t tick, const purr_player_id me)
{
#if KEPT_KIND_TIES && KEPT_OWNED && !KEPT_FILTERS
    const purr_world *const before = v->previous, *const now = v->current;
    if (!before || !now || !before->purr_predicting || before->Time.tick + 1 != now->Time.tick) return;
    void *asked = tagged_copy(before, me);
    check_goes("predicted", asked, tick, me);
    for (uint32_t i = 0; i < purr_entity_slots_used(&now->entities); i++) {
        const purr_entity e = purr_entity_in_slot(&now->entities, i);
        if (!purr_entity_alive(&now->entities, e) || !purr_has_Tie(now, e) || !purr_entity_alive(&before->entities, e)) continue;
        all.followed++;
        if (purr_has_purr_far(now, e) != purr_has_purr_far(asked, e)) wrong("predicted", tick, purr_has_purr_far(now, e) ? "not predicted with what it holds from then on" : "predicted with nothing it holds any more", "");
    }
    let_go(asked);
#else
    (void)v, (void)tick, (void)me;
#endif
}

// What was left out, and as confirmed names something predicted now, is predicted at once: ticks without it aren't kept. And
// nothing in the predicted ticks is left out while something it holds is predicted. In a sharded world, what came from a
// neighbour with the last tick goes by that as it comes
static void check_named(const void *before, const void *ahead, const void *sure, const uint32_t tick, const uint32_t ticks, const purr_player_id me)
{
#if KEPT_KIND_TIES
    const purr_world *const w = ahead;
#if KEPT_SHARDS
    const purr_world *const p = before;
    for (uint32_t i = 0; p && w->purr_predicting && i < purr_entity_slots_used(&w->entities); i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e) || !purr_has_Tie(w, e) || purr_has_purr_ghost(w, e)) continue;
        if (e.birth + 1u >= w->purr_identity_clock || (purr_entity_alive(&p->entities, e) && !purr_has_purr_ghost(p, e))) continue;
        all.came++;
        if (goes_far(ahead, e, me) != purr_has_purr_far(w, e)) wrong("predicted", tick + ticks, "came from a neighbour, and not as what it holds", "");
    }
#else
    (void)before;
#endif
    void *tags = tagged_copy(sure, me);
    for (uint32_t i = 0; i < purr_entity_slots_used(&w->entities); i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e) || !purr_has_Tie(w, e) || !purr_has_purr_far(w, e)) continue;
        const Tie was = purr_get_Tie(ahead, e);
#if !KEPT_OWNED && !KEPT_SHARDS
        if (w->purr_predicting && !goes_far(ahead, e, me) && !(was.touched && mark_counts(was.touched, tick + ticks, ticks))) {
            wrong("predicted", tick + ticks, "left out, and holds what's predicted", "");
        }
#endif
        if (!purr_entity_alive(&((const purr_world *)tags)->entities, e) || purr_has_purr_far(tags, e)) continue;
        const Tie is = purr_get_Tie(tags, e);
        if (was.touched && mark_counts(was.touched, tick + ticks, ticks)) continue; // (It holds another in the predicted ticks)
#if KEPT_SHARDS
        // (Its own shard's ticks say that, or a neighbour's, with a later tick confirmed than this one has, brought it as it is there)
        if (purr_has_purr_ghost(w, e) || was.ticks > is.ticks) continue;
#endif
        const purr_entity third = purr_has_Knot(ahead, e) ? purr_get_Knot(ahead, e).of : (purr_entity){0}, now = purr_has_Knot(tags, e) ? purr_get_Knot(tags, e).of : (purr_entity){0};
        if (!purr_entity_equal(was.a, is.a) || !purr_entity_equal(was.b, is.b) || !purr_entity_equal(third, now)) wrong("kept", tick, "holds what's predicted, as confirmed, and left out", "");
    }
    let_go(tags);
#else
    (void)before, (void)ahead, (void)sure, (void)tick, (void)ticks, (void)me;
#endif
}

#if KEPT_SHARDS
static void heard_through(void *user, const uint32_t shard, const uint32_t number)
{
    uint32_t *const of = user;
    if (shard == of[0]) of[1] = number;
}

// Through which of shard `from`'s messages a world has
static uint32_t has_through(const void *world, const uint32_t from)
{
    uint32_t of[2] = {from, 0u};
    if (world) purr_game_api.shards->taken(world, heard_through, of);
    return of[1];
}

// Whether what went from `from`, at the tick it's at, is otherwise in `to` at that tick than `from` kept a copy of
static bool came_otherwise(const purr_world *from, const purr_world *to, const purr_shard_outgoing *m)
{
    purr_reader r = {m->data, m->size, PURR_SHARD_ARRIVE_TICK, false};
    if (!from || !to || from->Time.tick != to->Time.tick || (int32_t)purr_read_u32(&r) != from->Time.tick) return false;
    for (uint32_t left = purr_read_u32(&r); left && !r.failed; left--) { // It and all under it
        const uint32_t size = purr_read_u32(&r), at = r.at;
        purr_entity e;
        e.birth = purr_read_u64(&r);
        e.lineage = purr_read_u64(&r);
        if (!r.failed && purr_game_api.shards->pull(NULL, from, to, e, m->target) > 0) return true;
        r.at = at + size;
    }
    return false;
}

// Whether what one of a machine's clients predicted to go to another shard isn't in the predicted world of that one's client,
// which is as far, or is there as it was before it changed, or though the first no longer has it go: an update looks only so
// many times for what its ticks hand over (HAND_OVERS_MOST in session_arriving.h), and the next one finds the rest
static bool hands_over_yet(const purr_shard_client *p)
{
    const purr_shard_game *const api = purr_game_api.shards;
    bool yet = false;
    for (uint32_t from = 0; !yet && from < purr_shard_client_room(p); from++) {
        const purr_client *const c = purr_shard_client_session(p, from);
        const purr_view_worlds v = c ? purr_client_view(c) : (purr_view_worlds){0};
        for (int last = 0; !yet && last < 2; last++) {
            const purr_world *const w = last ? v.previous : v.current;
            uint32_t size = 0;
            uint8_t *const bytes = w ? api->outbox(w, &size) : NULL;
            purr_reader r = {bytes, size, 0, false};
            for (purr_shard_outgoing m; !yet && bytes && purr_shard_next_outgoing(&r, &m);) {
                if (m.route != PURR_SHARD_TO_SHARD || m.target == from || m.target >= purr_shard_client_room(p) || !m.size || m.data[0] != PURR_SHARD_ARRIVE) continue;
                const purr_client *const to = purr_shard_client_session(p, m.target);
                const purr_client_status status = to ? purr_client_status_of(to) : (purr_client_status){0};
                const purr_view_worlds its = to ? purr_client_view(to) : (purr_view_worlds){0};
                const purr_world *const there = its.current;
                if (!there || status.predicted_tick == status.verified_tick || there->Time.tick < w->Time.tick) continue;
                yet = has_through(there, from) < m.number || came_otherwise(w, there, &m) || came_otherwise(w, its.previous, &m);
            }
            free(bytes);
        }
        for (uint32_t i = 0; !yet && v.current && i < purr_shard_client_room(p); i++) {
            const purr_client *const to = i == from ? NULL : purr_shard_client_session(p, i);
            const void *const there = to ? purr_client_view(to).current : NULL;
            const uint32_t has = there ? has_through(there, from) : 0u;
            yet = has > api->sent(v.current) && has > has_through(purr_client_verified_world(to), from);
        }
    }
    return yet;
}
#endif

static void watch(watched *w, const starts *began, side *kept, side *again, const uint32_t c, const bool early, const bool brief)
{
    purr_client *const ck = kept->clients[c], *const ca = again->clients[c];
    const purr_client_status k = purr_client_status_of(ck), a = purr_client_status_of(ca);
    // Also where the two are apart now: what is far may be of that tick once they no longer are
    for (uint32_t i = 0; k.state == PURR_SESSION_CONNECTED && i < began->count; i++) {
#if KEPT_SHARDS
        // Home can change during the update. The old shard also had a world at this tick.
        const purr_world *home = purr_client_verified_world(ck), *start = began->worlds[i];
        if (!home || start->purr_shard_state.shard != home->purr_shard_state.shard) continue;
#endif
        note_sure(w, began->worlds[i], began->ticks[i], k.player);
    }
    if (k.state == a.state && k.player.id == a.player.id && (k.verified_tick != a.verified_tick || k.predicted_tick != a.predicted_tick)
        && (w->apart += now_time - w->seen_at) < 3.0) {
        w->seen_at = now_time;
        been_apart = true;
        all.apart++;
        // ...and with that heard at another tick which of its inputs came too late: a press among them is made again, at another
        // tick in each (press_again), and from there they are two matches
        if (k.late_ticks != a.late_ticks) two_matches = true;
        if (early) w->unlike = k.predicted_tick > a.predicted_tick ? k.predicted_tick : a.predicted_tick;
        return;
    }
    if (k.state != a.state || k.verified_tick != a.verified_tick || k.predicted_tick != a.predicted_tick || k.player.id != a.player.id) {
        char more[160];
        snprintf(more, sizeof more, "%d/%d confirmed %u/%u predicted %u/%u", (int)k.state, (int)a.state, k.verified_tick, a.verified_tick,
                 k.predicted_tick, a.predicted_tick);
        wrong("the clients", k.verified_tick, "are at other ticks", more);
        return;
    }
    w->seen_at = now_time;
    static const struct run none;
    const struct run *const run = began->used ? began->used : &none;
    any_waits = run->wait_count != 0;
    const bool waiting = brief || k.verified_tick < w->unlike;
    const void *const sure = purr_client_verified_world(ck), *const sure2 = purr_client_verified_world(ca);
    if (k.state != PURR_SESSION_CONNECTED || !sure || !sure2) return;
    if (purr_game_api.hash_world(sure) != purr_game_api.hash_world(sure2)) {
        // An input may have come too late to one of the two servers. Each client's are its own server's (`resyncs`)
        if (been_apart) {
            two_matches = true;
            return;
        }
        wrong("confirmed", k.verified_tick, "worlds differ", "");
    }
    all.frames++;
    MUST((uint32_t)((const purr_world *)sure)->Time.tick == k.verified_tick);
    void *tagged = copied(sure);
    note_sure(w, tagged, k.verified_tick, k.player);
    confirmed = &w->ring[k.verified_tick % RING].has;
    MUST(confirmed->tick == k.verified_tick);
    purr_game_api.free_world(tagged);
    free(tagged);
    const purr_view_worlds vk = purr_client_view(ck), va = purr_client_view(ca);
    check_trees("confirmed", sure, k.verified_tick);
    check_trees("predicted", vk.current, k.predicted_tick);
    check_trees("run again", va.current, k.predicted_tick);
    seen *const nk = &w->now[0], *const na = &w->now[1], *const bk = &w->before[0], *const ba = &w->before[1];
    const uint32_t ahead = k.predicted_tick - k.verified_tick;
    if (ahead) {
        if (!KEPT_ALL) check_born(vk.current, k.predicted_tick, k.player);
        if (!KEPT_ALL) check_born(va.current, k.predicted_tick, k.player);
        check_followed(&vk, k.predicted_tick, k.player);
        check_followed(&va, k.predicted_tick, k.player);
        check_named(vk.previous, vk.current, sure, k.verified_tick, ahead, k.player);
    }
    note_odd(w);
    see(nk, vk.current, k.predicted_tick, ahead);
    see(na, va.current, k.predicted_tick, ahead);
    see(bk, vk.previous, k.predicted_tick - 1u, ahead ? ahead - 1u : 0u);
    see(ba, va.previous, k.predicted_tick - 1u, ahead ? ahead - 1u : 0u);
    hear(w, kept, c, nk, na, waiting);
    hear(w, again, c, na, nk, waiting);
    if (!vk.current || !va.current || !vk.previous != !va.previous) return;

#if KEPT_LOOKS
    for (int n = 0; n < 2 && ahead; n++) {
        const purr_view_worlds *const v = n ? &va : &vk;
        check_cameras(n ? na : nk, v->current, sure, NULL, k.player, n ? "run again" : "predicted");
        if (v->previous && ahead > 1u) check_cameras(n ? ba : bk, v->previous, sure, NULL, k.player, n ? "run again, the tick before" : "the tick before");
    }
#endif

    // The predicted worlds
    if (k.predicted_tick > k.verified_tick) {
        const seen *const of_a = far_of(w, na, k.verified_tick, k.verified_tick);
        const uint32_t most = (uint32_t)(STALE_SECONDS / tick_seconds + 1e-6);
        // Where nothing was left out, ticks stand by their hash in both, and a filter's no counts from the next one that's run
        const uint32_t past = most + (KEPT_FILTERS ? k.predicted_tick - k.verified_tick : 0u), from = k.verified_tick > past ? k.verified_tick - past : 0u;
        const seen *const of_k = far_of(w, nk, k.verified_tick, UINT32_MAX);
        // Where all ran again too: what came from another shard is put in the first predicted tick (session_arriving.h)
        bool arrived = KEPT_SHARDS && !of_a;
#if KEPT_SHARDS
        // ...nor is one its predictions once started from in the ring then
        for (uint32_t back = 0; !of_k && back <= most && back <= k.verified_tick; back++) {
            const sure_tick *sure_at = &w->ring[(k.verified_tick - back) % RING];
            arrived |= !sure_at->there || sure_at->has.tick != k.verified_tick - back;
        }
#endif
        const uint32_t since = of_k ? k.verified_tick - of_k->tick : 0u;
        if (arrived || (!of_k && none_far(w, from, k.verified_tick))) all.later++;
        else if (!of_k) {
            wrong("far", nk->tick, "of no confirmed tick", "");
            for (uint32_t back = 0; verbose && back <= most && back <= k.verified_tick; back++) { // Why it isn't each it may be of
                char than[32];
                snprintf(than, sizeof than, "%u", k.verified_tick - back);
                wrong("far", nk->tick, "...held against tick", than);
                explaining = true;
                far_of(w, nk, k.verified_tick, k.verified_tick - back);
                explaining = false;
            }
        }
        else if (since <= most && since > all.oldest) all.oldest = since;
        const bool any_far = !arrived && !none_far(w, from, k.verified_tick);
        if (any_far && since > most) { // (With nothing far in one of those, what is far came to be so in a predicted tick)
            char more[64];
            snprintf(more, sizeof more, "%u ticks", since);
            wrong("far", nk->tick, "older than a quarter of a second", more);
        }
        if (!of_a && !arrived && !none_far(w, KEPT_FILTERS ? from : k.verified_tick, k.verified_tick)) {
            wrong("far", na->tick, "not as confirmed where all ran again", "");
            explaining = true;
            far_of(w, na, k.verified_tick, k.verified_tick);
            explaining = false;
        }
        check_says(w, nk, vk.current, k.verified_tick, k.player, true);
        check_says(w, na, va.current, k.verified_tick, k.player, false);
        if (waiting) {
            all.waiting++;
            return;
        }
#if KEPT_SHARDS
        if (hands_over_yet(beside[0]) || hands_over_yet(beside[1])) {
            all.handing++;
            return;
        }
#endif
#if KEPT_SHARDS && KEPT_KIND_TIES
        looked[0] = vk;
        looked[1] = va;
#endif
        const uint8_t *how = kinds_of(nk, na, NULL, NULL, NULL, sure, vk.current, va.current, k.player, "predicted");
        same_rows(nk, &nk->match, na, &na->match, how, false, "predicted");
        same_objects(nk, vk.current, va.current, how, singletons_hold(nk, na), "predicted");
        same_stock(vk.current, sure, nk->tick, "predicted");
        same_stock(va.current, sure, na->tick, "run again");
        compare_singletons(nk, na, confirmed, vk.current, va.current, any_crossed(nk, na), "predicted");
        if (bk->there && k.predicted_tick - 1u > k.verified_tick) {
            how = kinds_of(bk, ba, NULL, NULL, NULL, sure, vk.previous, va.previous, k.player, "the tick before");
            same_rows(bk, &bk->match, ba, &ba->match, how, false, "the tick before");
            same_objects(bk, vk.previous, va.previous, how, singletons_hold(bk, ba), "the tick before");
            compare_singletons(bk, ba, confirmed, vk.previous, va.previous, any_crossed(bk, ba), "the tick before");
        }
        // The inputs of who has something near in both
        if (purr_game_api.world_input) {
            purr_player_set near[2] = {{0}, {0}};
            bool marked = false;
            for (uint32_t i = 0; i < nk->count; i++) marked |= nk->marked[i] != 0;
            for (uint32_t i = 0; i < na->count; i++) marked |= na->marked[i] != 0;
            bool given[PLAYERS] = {0}; // Something by a predicted tick: it guesses nothing of theirs before that is confirmed
            for (int n = 0; n < 2; n++) {
                const seen *s = n ? na : nk;
                for (uint32_t i = 0; i < s->count; i++) {
                    const purr_entity e = purr_packet_entity(s->match.bytes, s->match.size, i, NULL);
                    const void *world = n ? va.current : vk.current;
                    if (s->far[i] || !purr_has_Owner(world, e)) continue;
                    const int32_t who = purr_player_index(purr_get_Owner(world, e).player);
                    if (who >= 0) purr_players_add(&near[n], (uint32_t)who);
                    if (who >= 0 && (uint32_t)who < PLAYERS && s->touched[i]) given[who] = true;
                }
            }
            for (uint32_t i = 0; i < PLAYERS; i++) {
                if (!purr_players_has(&near[0], i) || !purr_players_has(&near[1], i)) continue;
                Controls x, y;
                purr_game_api.world_input(vk.current, i, &x);
                purr_game_api.world_input(va.current, i, &y);
                all.inputs++;
                if (given[i]) continue;
                const bool own = (int32_t)i == purr_player_index(k.player);
#if KEPT_LOOKS
                if (!own) { // Kept ticks are given what came of a camera at once: those run again may have it later, and not sooner
                    int32_t u[3], v[3];
                    changes_of(vk.current, i, u);
                    changes_of(va.current, i, v);
                    for (int part = 0; part < 3; part++) {
                        all.cameras_apart += u[part] > v[part];
                        if (u[part] < v[part]) wrong("predicted", nk->tick, "an older camera than run again", "");
                    }
                }
#endif
                if (own ? memcmp(&x, &y, sizeof x) != 0 : !same_input(&x, &y)) {
                    char name[32];
                    snprintf(name, sizeof name, "player %u", i);
                    // Who came near since has been guessed at since then alone
                    (marked || near[0].bits[0] != near[1].bits[0] ? marked_off : wrong)("predicted", nk->tick, "the input of a player near", name);
                }
            }
        }
    }

    // What a view shows
    const bool another = vk.alpha != va.alpha || vk.verified_alpha != va.verified_alpha || vk.verified_tick != va.verified_tick;
    if (!another || !w->same_moment) w->same_moment = k.verified_tick;
    // What stands ready of the confirmed ticks is made up by the least of three seconds, less where one of the two ran fewer in
    // a frame of those, and the rest after three more (advance_verified_view in session.c)
    else if ((double)(k.verified_tick - w->same_moment) * tick_seconds > 8.0) wrong("drawn", nk->tick, "at another moment", "");
    w->apart = 0.0;
    seen *const dk = &kept->drawn[c], *const da = &again->drawn[c];
    draw(kept, c, &vk, k.player, draws);
    draw(again, c, &va, k.player, DRAWS_RIGHT);
#if KEPT_LOOKS
    for (int n = 0; n < 2 && ahead; n++) {
        const Looked *const saw = &(n ? again : kept)->locals[c].Looked;
        const int32_t moved[PLAYERS] = {saw->camera0, saw->camera1, saw->camera2, saw->camera3};
        check_cameras(n ? na : nk, n ? va.current : vk.current, sure, moved, k.player, n ? "drawn, run again" : "drawn, kept");
    }
#endif
    check_drawn(dk, &vk, k.player, "drawn, kept");
    check_drawn(da, &va, k.player, "drawn, run again");
    if (another) { // Each is right by itself, and they aren't of one moment
        all.apart++;
        return;
    }
    // ...and the two against each other: a row is marked where any of the worlds it was drawn from has it marked, and where
    // it's far and drawn as its predicted ticks have it (left_by, holds_near), which are of another age in each
    for (int n = 0; n < 2; n++) {
        const seen *of = n ? na : nk;
        seen *d = n ? da : dk;
        for (uint32_t i = 0; i < d->count; i++) {
            const uint32_t p = place_in(of, purr_packet_entity(d->match.bytes, d->match.size, i, NULL));
            if (p == UINT32_MAX) continue;
            d->marked[i] |= of->marked[p] | (uint8_t)(of->far[p] && !d->far[i]);
            d->touched[i] |= of->touched[p];
        }
    }
    // How far off what waits is drawn, and the player's own meanwhile
    uint32_t offs = 0;
    const box own = any_waits ? box_of(nk, vk.current, k.player) : (box){0};
    static struct off off[WAITING];
    for (uint32_t i = 0; any_waits && i < dk->count; i++) {
        const purr_entity e = purr_packet_entity(dk->match.bytes, dk->match.size, i, NULL);
        const uint32_t j = place_in(da, e);
        double at[3], there[3];
        if (j == UINT32_MAX || dk->far[i] || da->far[j] || !root_is(dk, i, at) || !root_is(da, j, there)) continue;
        const double by = sqrt((at[0] - there[0]) * (at[0] - there[0]) + (at[1] - there[1]) * (at[1] - there[1]) + (at[2] - there[2]) * (at[2] - there[2]));
        bool waits = false;
        for (uint32_t n = 0; n < run->wait_count; n++) waits |= purr_entity_equal(run->waits[n].entity, e);
        if (purr_player_equal(whose(nk, place_in(nk, e), vk.current), k.player) && by > all.waited_own) all.waited_own = by;
        if (!waits || by < 0.001) continue;
        all.waited_drawn++;
        if (by > all.waited_off) all.waited_off = by, all.waited_seed = now_seed;
        struct off *const o = &off[offs++];
        *o = (struct off){e, run->number, k.verified_tick, now_time, now_time, 0.0};
        for (uint32_t n = 0; n < w->offs; n++) if (purr_entity_equal(w->off[n].entity, e) && w->off[n].run == run->number) *o = w->off[n];
        if (o->sure != k.verified_tick) {
            o->dark += fmax(0.0, now_time - o->stood - (double)(k.verified_tick - o->sure) * tick_seconds);
            o->sure = k.verified_tick;
            o->stood = now_time;
        }
        const double dark = o->dark + fmax(0.0, now_time - o->stood - tick_seconds);
        all.waited_long = fmax(all.waited_long, now_time - o->from);
        all.waited_lit = fmax(all.waited_lit, now_time - o->from - dark);
        if (by > 0.1) {
            double apart = 0.0; // As predictionRange goes: along the axis it is farthest on
            for (int a2 = 0; a2 < 3; a2++) apart = fmax(apart, fmax(own.lo[a2] + RANGE - at[a2], at[a2] - own.hi[a2] + RANGE));
            if (!all.waited_tenth++ || apart < all.waited_near) all.waited_near = apart;
            all.waited_half += by > 0.5;
            all.waited_unit += by > 1.0;
        }
    }
    memcpy(w->off, off, offs * sizeof *off);
    w->offs = offs;
    uint8_t *how = kinds_of(dk, da, bk->there ? bk : NULL, ba->there ? ba : NULL, (const seen *const[2]){nk, na}, sure, vk.current, va.current, k.player, "drawn");
    for (uint32_t i = 0; i < dk->count; i++) {
        if (how[i] == 3) how[i] = 1; // From the confirmed worlds, which are the same for both
        const uint32_t at = place_in(nk, purr_packet_entity(dk->match.bytes, dk->match.size, i, NULL));
        if (!dk->far[i] && at != UINT32_MAX && nk->far[at]) how[i] = 0; // (left_by: each as old as its predicted ticks have what's far)
    }
    same_rows(dk, &dk->match, da, &da->match, how, false, "drawn");
#if KEPT_SHARDS && KEPT_KIND_TIES
    memset(looked, 0, sizeof looked);
#endif
    compare_singletons(dk, da, NULL, vk.current, va.current, any_crossed(nk, na), "drawn"); // (The rest check_drawn held against the confirmed, in both)
    all.views++;
}

#if KEPT_SHARDS
static void shard_transports(void *user, const uint32_t shard, purr_transport out[2])
{
    out[0] = purr_loopback_endpoint(((side *)user)->net, 1u + shard);
}

static bool shard_reach(void *user, const uint32_t shard, const uint64_t match, purr_transport *transport, purr_address *server)
{
    (void)match;
    const struct reaching *r = user;
    *transport = purr_loopback_endpoint(r->net, 100u + r->player * 100u + shard);
    *server = purr_loopback_address(1u + shard);
    return true;
}
#endif

#if KEPT_SHARDS
// Whether a world drawn owns an entity, as it's drawn from it: what's far is there as the confirmed one has it
static bool draws_own(const purr_view_worlds *v, const purr_entity e)
{
    const purr_world *w = v->current;
    if (purr_entity_alive(&w->entities, e) && purr_has_purr_far(w, e) && v->verified) w = v->verified;
    return purr_entity_alive(&w->entities, e) && !purr_has_purr_ghost(w, e);
}

// Whether a predicted tick made it too far away to be predicted: nothing draws it until it's confirmed (check_drawn)
static bool made_out_there(const purr_view_worlds *v, const purr_player_id me, const purr_entity e)
{
    if (!v->verified) return false;
    const seen guess = {.clock = ((const purr_world *)v->current)->purr_identity_clock}, sure = {.clock = ((const purr_world *)v->verified)->purr_identity_clock};
    void *const ahead = tagged_copy(v->current, me);
    const bool out = made_far(&guess, &sure, v->current, ahead, me, e);
    let_go(ahead);
    return out;
}

// A frame and a packet of every world a machine draws
static void check_shards_drawn(const side *s, const uint32_t c)
{
    static purr_local local;
    static purr_views views;
    static purr_devices devices;
    static seen all_of;
    purr_client *const home = purr_shard_client_home(s->players[c]);
    const purr_client_status status = home ? purr_client_status_of(home) : (purr_client_status){0};
    purr_view_worlds drawn[PURR_SESSION_VIEWS + 1u];
    uint32_t shards[PURR_SESSION_VIEWS];
    const uint32_t n = purr_shard_client_views(s->players[c], drawn + 1, shards, PURR_SESSION_VIEWS);
    if (!home || status.state != PURR_SESSION_CONNECTED || !n) return;
    const purr_view_worlds *const v = &drawn[0];
    drawn[0] = purr_client_view(home);
    if (!local.purr_io) purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, status.player, 0, false, false, "");
    local.Looked = (Looked){0};
    purr_views_begin(&views, &devices);
    purr_frame_shards(drawn + 1, n);
    purr_frame(v->current, v->previous, v->alpha, v->verified, v->verified_previous, v->verified_alpha, &local, &views);
    purr_packet *const p = &all_of.match;
    p->unheard = true;
    p->far_world = v->verified;
    p->far_previous = v->verified_previous;
    p->far_alpha = v->verified_alpha;
    purr_frame_shards(drawn + 1, n);
    purr_game_embed.view(v->current, v->previous, v->alpha, &local, v->verified_tick, p);
    see_entities(&all_of, NULL);
    uint64_t twos = 0;
    for (uint32_t i = 0; i < all_of.count; i++) {
        const purr_entity e = all_of.sorted[i].entity;
        if (i && purr_entity_equal(e, all_of.sorted[i - 1u].entity)) wrong("drawn", v->verified_tick, "a thing twice, from two shards' worlds", "");
        uint32_t owns = 0;
        for (uint32_t k = 0; k <= n; k++) owns += draws_own(&drawn[k], e);
        twos += owns > 1u;
    }
    all.twos += twos;
    all.two_frames += twos != 0;
    for (uint32_t k = 0; k <= n; k++) {
        const purr_world *const w = drawn[k].current;
        for (uint32_t i = 0; i < purr_entity_slots_used(&w->entities); i++) {
            const purr_entity e = purr_entity_in_slot(&w->entities, i);
            if (!purr_entity_alive(&w->entities, e) || purr_has_purr_ghost(w, e) || purr_has_purr_far(w, e)) continue;
            if (place_in(&all_of, e) != UINT32_MAX || made_out_there(&drawn[k], status.player, e)) continue;
            wrong("drawn", v->verified_tick, "a thing near that a shard's world owns is missing", "");
        }
    }
    int32_t rows = 0;
    int64_t sum = 0;
    uint32_t at = 0;
    for (purr_packet_part part; purr_packet_next(p->bytes, p->size, &at, &part);) rows += looked_rows(&part, &sum);
    if (rows != local.Looked.rows || !same_looked(local.Looked.sum, sum)) wrong("drawn", v->verified_tick, "views of several shards saw otherwise than the packet has it", "");
}
#endif

#if KEPT_COMMANDS
static uint32_t command_of(const void *world, const int32_t amount, uint8_t *out)
{
    static purr_views views;
    static purr_devices devices;
    purr_local_set_session(&quiet, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
    quiet.Desk.send = true;
    quiet.Desk.amount = amount;
    purr_views_begin(&views, &devices);
    purr_frame(world, NULL, 1.0f, world, NULL, 1.0f, &quiet, &views);
    uint32_t size = 0;
    const uint8_t *data = purr_local_command(&quiet, 0, &size);
    MUST(data && size <= PURR_COMMAND_BYTES);
    memcpy(out, data, size);
    purr_local_command_sent(&quiet, 0);
    return size;
}
#endif

static void play(const uint64_t seed)
{
    now_seed = seed;
    told = seed_wrong = 0;
    two_matches = been_apart = false;
    rolls = seed * UINT64_C(0x5851f42d4c957f2d);
    all.seeds++;
    const uint32_t players = 2u + roll(PLAYERS - 1u), style = roll(5);
    const bool early = roll(4) != 0, threads = KEPT_THREADS && roll(3) == 0;
    const double latency = 0.01 + roll(120) * 0.001, jitter = roll(3) ? roll(40) * 0.001 : 0.0, loss = roll(2) ? roll(25) * 0.01 : 0.0;
    const uint32_t lead = 1u + roll(3);
    const purr_jobs *const jobs = threads ? KEPT_POOL : NULL;
    bot bots[PLAYERS];
    uint32_t joins[PLAYERS] = {0}, leaves[PLAYERS] = {0}, back[PLAYERS] = {0};
    for (uint32_t i = 0; i < PLAYERS; i++) {
        bots[i] = (bot){mix(seed * 91u + i), 1u + (roll(3) ? roll(50) : 0u), roll(3) * 15u, roll(2) * 8u, roll(5) == 0};
        joins[i] = i ? roll(4) ? roll(40) : roll((uint32_t)frames_each / 2u) : 0u;
        leaves[i] = i && roll(3) == 0 ? joins[i] + 60u + roll((uint32_t)frames_each) : UINT32_MAX;
        back[i] = leaves[i] != UINT32_MAX && roll(2) ? leaves[i] + 10u + roll(100) : UINT32_MAX;
    }
    if (verbose) {
        printf("  seed %llu: %u players, latency %.3f jitter %.3f loss %.2f, lead %u, frames %u, early %d, threads %d\n", (unsigned long long)seed,
               players, latency, jitter, loss, lead, style, early, threads);
    }
    double now = 0.0;
    side sides[2] = {0};
    static watched watching[PLAYERS];
    static starts began[PLAYERS];
    for (int n = 0; n < 2; n++) {
        side *s = &sides[n];
        s->game = purr_game_api;
        s->game.early_inputs = purr_game_api.early_inputs && early;
#if KEPT_SHARDS
        s->api = *s->game.shards;
        if (KEPT_ALL && n) s->api.predicted_hash = NULL;
#if KEPT_KIND_TIES
        s->api.sent = marks_after;
        s->api.pull = pulls_marks;
        if (s->api.pull_border) s->api.pull_border = border_marks;
        MUST(!s->game.tick_events);
        s->game.tick = copies_tick;
#endif
        s->game.shards = &s->api;
#endif
        if (!KEPT_ALL) {
            s->game.predict_far = n ? marks_from : starts_from;
            s->game.near_same = n ? NULL : said_same;
            if (!n) s->game.near_carry = carries;
            if (!n) s->game.near_whole = said_whole;
#if KEPT_LOOKS
            if (!n && cameras == CAMERA_GIVEN) s->game.give_unread = gives_none;
#endif
        }
        s->net = purr_loopback_create(seed);
        purr_loopback_set_conditions(s->net, (purr_net_conditions){latency, jitter, loss});
#if KEPT_SHARDS
        s->shards = purr_shards_create(&(purr_shards_desc){.game = &s->game, .tick_rate = 60, .world = {{-40, -40, 0}, {40, 40, 0}}, .split = {2, 2, 1},
                                                           .transports = shard_transports, .user = s, .jobs = pools ? purr_jobs_by_turns(roll(60), KEPT_POOL) : jobs, .seed = (uint32_t)seed}, now);
        MUST(s->shards);
#else
        saying = seed;
        s->server = purr_server_create(&(purr_server_desc){.game = &s->game, .tick_rate = 60, .transports = {purr_loopback_endpoint(s->net, 1)},
                                                          .entropy = said, .jobs = pools ? purr_jobs_by_turns(roll(60), KEPT_POOL) : jobs}, now);
        MUST(s->server);
#endif
    }
    tick_seconds = 1.0 / 60.0;
#if KEPT_SHARDS
    uint32_t homes[PLAYERS] = {0};
    (void)back; // Nobody comes back to a sharded world here
#else
    uint64_t cookies[2][PLAYERS] = {{0}};
#endif
    double dark_until = 0.0;
    for (uint32_t i = 0; i < PLAYERS; i++) watching[i].offs = 0;
#if KEPT_SHARDS && KEPT_KIND_TIES
    for (uint32_t i = 0; i < PLAYERS * MARKED_SHARDS * COPIES; i++) every_copy[i / (MARKED_SHARDS * COPIES)][i / COPIES % MARKED_SHARDS][i % COPIES].ran = false;
    for (uint32_t i = 0; i < 2u * PLAYERS * MARKED_SHARDS * RING; i++) every_mark[i / (PLAYERS * MARKED_SHARDS * RING)][i / (MARKED_SHARDS * RING) % PLAYERS].ticks[i / RING % MARKED_SHARDS][i % RING].count = 0;
#endif
    for (int f = 0; f < frames_each; f++) {
        now_frame = f;
        static const double steps[] = {1.0 / 60.0, 1.0 / 30.0, 1.0 / 144.0, 0.011};
        double step = style < 4u ? steps[style] : 0.004 + roll(30) * 0.001;
        if (style == 3u && f & 1) step = 0.022;
        if (style == 2u && f % 8 == 7) step = 0.017;
        if (roll(200) == 0) step = 0.05 + roll(150) * 0.001; // A hitch
        now_time = now += step;
        // Now and then the network carries nothing for a while: past how long a guess goes on
        if (now > dark_until && roll(240) == 0) dark_until = now + 0.05 + roll(350) * 0.001;
        const purr_net_conditions net = {latency, jitter, now < dark_until ? 1.0 : loss};
#if KEPT_COMMANDS
        const uint32_t orders = roll(40) == 0 ? roll(players) : UINT32_MAX;
        const int32_t amount = (int32_t)roll(100);
#endif
        for (int n = 0; n < 2; n++) {
            side *s = &sides[n];
            purr_loopback_set_time(s->net, now);
            purr_loopback_set_conditions(s->net, net);
#if KEPT_SHARDS
            purr_shards_update(s->shards, now);
            now_client = -1;
            for (uint32_t i = 0; i < purr_shards_count(s->shards); i++) check_trees("a shard's", purr_shards_world(s->shards, i), (uint32_t)f);
            for (uint32_t i = 0; i < players; i++) {
                if (s->players[i] && (uint32_t)f == leaves[i]) {
                    purr_shard_client_destroy(s->players[i]);
                    s->players[i] = NULL;
                }
                if (!s->players[i] && (uint32_t)f == joins[i]) {
                    s->reaches[i].net = s->net;
                    s->reaches[i].player = i;
                    s->players[i] = purr_shard_client_create(&(purr_shard_client_desc){
                        .client = {.game = &s->game, .transport = purr_loopback_endpoint(s->net, 100u + i * 100u), .server = purr_loopback_address(1),
                                   .sample = press, .user = &bots[i], .lead = lead, .jobs = pools ? purr_jobs_by_turns(roll(60), KEPT_POOL) : jobs, .resim_budget = spreads && !n ? -1.0 : 0.0},
                        .reach = shard_reach, .user = &s->reaches[i]}, now);
                    MUST(s->players[i]);
                }
                now_client = (int)i;
                if (!n) updating = s->players[i], started = &began[i];
                else seeding = began[i].used;
#if KEPT_KIND_TIES
                marking = &every_mark[n][i];
                copies = every_copy[i];
                copies_again = n;
#endif
                if (s->players[i]) purr_shard_client_update(s->players[i], now);
#if KEPT_KIND_TIES
                marking = NULL;
                copies = NULL;
#endif
                updating = NULL;
                seeding = NULL;
                s->clients[i] = s->players[i] ? purr_shard_client_home(s->players[i]) : NULL;
                if (!n) began[i].used = s->clients[i] ? run_of(&began[i], purr_client_world(s->clients[i])) : NULL;
                const uint32_t home = s->players[i] ? purr_shard_client_home_shard(s->players[i]) : 0;
                if (n && (!sides[0].clients[i] != !s->clients[i] || (s->players[i] && home != purr_shard_client_home_shard(sides[0].players[i])))) {
                    now_client = (int)i;
                    wrong("the clients", 0, "are in other shards", "");
                }
                if (homes[i] != home) for (uint32_t t = 0; t < RING; t++) watching[i].ring[t].there = false;
                homes[i] = home;
                if (s->players[i]) check_shards_drawn(s, i);
            }
#else
            purr_server_update(s->server, now);
            for (uint32_t i = 0; i < players; i++) {
                if (s->clients[i] && (uint32_t)f == leaves[i]) {
                    cookies[n][i] = purr_client_status_of(s->clients[i]).cookie;
                    purr_client_destroy(s->clients[i]);
                    s->clients[i] = NULL;
                }
                if (!s->clients[i] && ((uint32_t)f == joins[i] || (uint32_t)f == back[i])) {
                    s->logs[i].taken = true;
                    s->clients[i] = purr_client_create(&(purr_client_desc){.game = &s->game, .transport = purr_loopback_endpoint(s->net, 2u + i),
                        .server = purr_loopback_address(1), .sample = press, .user = &bots[i], .lead = lead, .jobs = pools ? purr_jobs_by_turns(roll(60), KEPT_POOL) : jobs,
                        .cookie = cookies[n][i], .events = &s->logs[i], .resim_budget = spreads && !n ? -1.0 : 0.0}, now);
                    MUST(s->clients[i]);
                }
                if (s->clients[i]) {
#if KEPT_COMMANDS
                    if (orders == i && purr_client_status_of(s->clients[i]).state == PURR_SESSION_CONNECTED) {
                        uint8_t bytes[PURR_COMMAND_BYTES];
                        const uint32_t size = command_of(purr_client_world(s->clients[i]), amount, bytes);
                        purr_client_send_command(s->clients[i], bytes, size);
                    }
#endif
                    now_client = (int)i;
                    if (!n) updating = s->clients[i], started = &began[i];
                    else seeding = began[i].used;
                    purr_client_update(s->clients[i], now);
                    if (!n) began[i].used = run_of(&began[i], purr_client_world(s->clients[i]));
                    updating = NULL;
                    seeding = NULL;
                }
            }
#endif
        }
        for (uint32_t i = 0; i < players; i++) {
            now_client = (int)i;
            if ((uint32_t)f == back[i] || (uint32_t)f == joins[i]) {
                watching[i].same_moment = watching[i].unlike = 0;
                watching[i].apart = 0.0;
                watching[i].seen_at = now;
            }
            if ((uint32_t)f == back[i] || (uint32_t)f == joins[i]) for (uint32_t t = 0; t < RING; t++) watching[i].ring[t].there = false;
#if KEPT_SHARDS
            for (int n = 0; n < 2; n++) beside[n] = sides[n].players[i];
#endif
            if (sides[0].clients[i]) watch(&watching[i], &began[i], &sides[0], &sides[1], i, sides[0].game.early_inputs, sides[0].game.early_inputs && step < 1.0 / 60.0 - 1e-9);
            for (uint32_t k = 0; k < began[i].count; k++) {
                purr_game_api.free_world(began[i].worlds[k]);
                free(began[i].worlds[k]);
            }
            began[i].count = 0;
        }
        if (two_matches) {
            all.two++;
            break;
        }
        if (!verbose && seed_wrong > 200) break; // Enough is known
    }
    for (uint32_t i = 0; i < players; i++) {
        now_client = (int)i;
        compare_heard(&sides[0].heard[i], &sides[1].heard[i]);
        if (sides[0].clients[i]) {
            const purr_client_status s = purr_client_status_of(sides[0].clients[i]);
            all.confirmed += s.verified_tick;
            all.kept += s.near_kept;
            if (s.resyncs) wrong("confirmed", s.verified_tick, "worlds were not the server's", "");
        }
        watching[i].apart = watching[i].seen_at = 0.0;
        watching[i].same_moment = watching[i].unlike = 0;
        watching[i].now[0].there = watching[i].now[1].there = false;
        runs_end(&began[i]);
        for (uint32_t t = 0; t < RING; t++) watching[i].ring[t].there = false;
    }
    for (int n = 0; n < 2; n++) {
        side *s = &sides[n];
        for (uint32_t i = 0; i < PLAYERS; i++) {
#if KEPT_SHARDS
            if (s->players[i]) purr_shard_client_destroy(s->players[i]);
#else
            if (s->clients[i]) purr_client_destroy(s->clients[i]);
#endif
            purr_event_log_free(&s->logs[i]);
            free(s->heard[i].items);
            unsee(&s->drawn[i]);
            purr_local_free(&s->locals[i]);
        }
#if KEPT_SHARDS
        purr_shards_destroy(s->shards);
#else
        purr_server_destroy(s->server);
#endif
        purr_loopback_destroy(s->net);
    }
}

int main(const int argc, char **argv)
{
    uint64_t from = 1, seeds = KEPT_SEEDS;
    double seconds = 0.0;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i], *value = i + 1 < argc ? argv[i + 1] : "";
        if (!strcmp(a, "--strict")) strict = true;
        else if (!strcmp(a, "--strict-given")) strict_given = true;
        else if (!strcmp(a, "--spread")) spreads = true;
        else if (!strcmp(a, "--pools")) pools = true;
        else if (!strcmp(a, "--broken")) broken = true;
        else if (!strcmp(a, "--broken-drawn")) {
            draws = !strcmp(value, "guess") ? DRAWS_GUESS : !strcmp(value, "late") ? DRAWS_LATE : !strcmp(value, "frame") ? DRAWS_FRAME : DRAWS_RIGHT;
            MUST(draws != DRAWS_RIGHT);
            i++;
        }
        else if (!strcmp(a, "--broken-edge")) {
            edges = !strcmp(value, "inside") ? EDGE_INSIDE : !strcmp(value, "long") ? EDGE_LONG : !strcmp(value, "astray") ? EDGE_ASTRAY : EDGE_RIGHT;
            MUST(edges != EDGE_RIGHT && KEPT_RANGE);
            i++;
        }
        else if (!strcmp(a, "--broken-camera")) {
            cameras = !strcmp(value, "given") ? CAMERA_GIVEN : !strcmp(value, "read") ? CAMERA_READ : CAMERA_RIGHT;
            MUST(cameras != CAMERA_RIGHT && KEPT_LOOKS && (KEPT_TURNS || cameras != CAMERA_READ));
            i++;
        }
        else if (!strcmp(a, "--seeds")) seeds = strtoull(value, NULL, 10), i++;
        else if (!strcmp(a, "--from")) from = strtoull(value, NULL, 10), i++;
        else if (!strcmp(a, "--seed")) from = strtoull(value, NULL, 10), seeds = 1, verbose = true, i++;
        else if (!strcmp(a, "--frames")) frames_each = atoi(value), i++;
        else if (!strcmp(a, "--seconds")) seconds = atof(value), i++;
        else if (!strcmp(a, "--tell")) tell_most = atoi(value), i++;
        else {
            printf("not an option: %s (see the top of checker.c)\n", a);
            return 2;
        }
    }
    MUST(frames_each > 0 && (KEPT_ALL || (purr_game_api.near_same && purr_game_api.predict_far)));
    purr_game_embed.schema(NULL, 0);
    learn_types();
    learn_predicted();
    const uint64_t began = purr_time_now_ns();
    for (uint64_t s = from;; s++) {
        if (seconds > 0.0 ? (double)(purr_time_now_ns() - began) * 1e-9 >= seconds : s - from >= seeds) break;
        if ((broken || draws || edges || cameras) && all.wrong) break;
        play(s);
    }
    printf("%s: %llu seeds, %llu frames; the same: %llu near rows, %llu inputs, %llu views; far: %llu rows, at most %u ticks old\n", KEPT_GAME,
           (unsigned long long)all.seeds, (unsigned long long)all.frames, (unsigned long long)all.rows, (unsigned long long)all.inputs,
           (unsigned long long)all.views, (unsigned long long)all.far_rows, all.oldest);
    printf("  %llu of %llu confirmed ticks kept the predicted ones, %llu of them checked; %llu events; left out: %llu over the edge, %llu made far off and not confirmed yet, %llu singletons as confirmed, %llu marked, of which %llu fields differ\n",
           (unsigned long long)all.kept, (unsigned long long)all.confirmed, (unsigned long long)all.said, (unsigned long long)all.events, (unsigned long long)all.edge,
           (unsigned long long)all.newer, (unsigned long long)all.plain,
           (unsigned long long)all.marked, (unsigned long long)all.marked_off);
    printf("  %.2f%% of the near rows compared\n", all.rows ? 100.0 * (double)all.rows / (double)(all.rows + all.marked) : 0.0);
    if (all.whole) printf("  %llu times all was as confirmed, and the predicted ticks as new as if run again\n", (unsigned long long)all.whole);
    if (all.guessed) printf("  %llu predicted ticks that weren't as confirmed, with the right inputs, held against the match\n", (unsigned long long)all.guessed);
    if (all.waited) {
        printf("  %llu waited at the edge, in %llu ticks kept, %u ticks at most; %llu drawn elsewhere, %.3f at most (seed %llu), for %.2f s, %.2f of them with ticks coming,\n"
               "  %llu by over 0.1, the nearest %.1f from the player, %llu by over 0.5, %llu by over 1; the player's own by %.3f\n",
               (unsigned long long)all.waited, (unsigned long long)all.waited_ticks, all.waited_most, (unsigned long long)all.waited_drawn, all.waited_off,
               (unsigned long long)all.waited_seed, all.waited_long, all.waited_lit, (unsigned long long)all.waited_tenth, all.waited_near,
               (unsigned long long)all.waited_half, (unsigned long long)all.waited_unit, all.waited_own);
    }
    if (all.objects) printf("  %llu times what one has objects of was the same; %llu pairs of one near and one far in views, %llu of them told apart wrongly\n",
                            (unsigned long long)all.objects, (unsigned long long)all.pairs, (unsigned long long)all.pairs_off);
#if KEPT_MINTS
    printf("  %llu times what something near had made had another number in one of the two\n", (unsigned long long)all.numbered);
#endif
    if (all.cameras) printf("  %llu cameras of others looked at, %llu later than confirmed, %llu later than run again\n", (unsigned long long)all.cameras,
                            (unsigned long long)all.cameras_early, (unsigned long long)all.cameras_apart);
    if (all.yes) printf("  filters: %llu times yes, %llu times no, %llu of them predicted until it lasts\n", (unsigned long long)all.yes, (unsigned long long)all.no,
                        (unsigned long long)all.no_near);
    if (all.went) printf("  %llu times what has no place of its own went with what it holds, %llu of them out, %llu looked at a tick later, %llu from a neighbour\n",
                         (unsigned long long)all.went, (unsigned long long)all.went_far, (unsigned long long)all.followed, (unsigned long long)all.came);
    if (all.elsewhere || all.spun || all.copies) printf("  %llu in another shard's client in one of the two, and the same there, %llu made by what was far in one, %llu times what the kept tick had of a neighbour\n",
                                                          (unsigned long long)all.elsewhere, (unsigned long long)all.spun, (unsigned long long)all.copies);
    if (all.handing) printf("  %llu frames not compared, as an update left things between two shards for the next to hand over\n", (unsigned long long)all.handing);
    if (all.twos) printf("  %llu times a thing two shards' worlds own drawn once, in %llu frames\n", (unsigned long long)all.twos, (unsigned long long)all.two_frames);
    if (all.handed) printf("  %llu of another player whose inputs were guessed otherwise\n", (unsigned long long)all.handed);
    if (all.births) printf("  %llu made by the last predicted tick, %llu of them too far away to be predicted\n",
                           (unsigned long long)all.births, (unsigned long long)all.births_out);
    if (all.given || all.later || all.waiting || all.apart) {
        printf("  %llu given to the player by a predicted tick, %llu where only a predicted tick had something far, %llu frames early inputs may wait in,\n"
               "  %llu frames with one a tick behind the other, %llu seeds ended there as two matches\n",
               (unsigned long long)all.given, (unsigned long long)all.later, (unsigned long long)all.waiting,
               (unsigned long long)all.apart, (unsigned long long)all.two);
    }
    for (int i = 0; i < 32 && all.marks[i].count; i++) {
        printf("  marked: %-50s %8llu, first in seed %llu\n", all.marks[i].name, (unsigned long long)all.marks[i].count, (unsigned long long)all.marks[i].seed);
    }
    for (int i = 0; i < 32 && all.wrongs[i].count; i++) {
        printf("  WRONG %-52s %8llu, first in seed %llu\n", all.wrongs[i].name, (unsigned long long)all.wrongs[i].count, (unsigned long long)all.wrongs[i].seed);
    }
    if (broken || draws || edges || cameras) {
        printf(all.wrong ? "ok: it finds what was made wrong\n" : "WRONG: it found nothing of what was made wrong\n");
        return all.wrong ? 0 : 1;
    }
    if (all.wrong) {
        printf("%llu of %llu seeds wrong. One alone: --seed %llu --frames %d\n", (unsigned long long)all.wrong_seeds, (unsigned long long)all.seeds,
               (unsigned long long)all.first_seed, frames_each);
        return 1;
    }
    if (!all.rows || !all.frames || !all.views || (seeds >= 4u && !all.kept) || (KEPT_MINTS && seeds >= 4u && !all.numbered)) {
        printf("WRONG: nothing was compared, or no tick kept\n");
        return 1;
    }
    return 0;
}
