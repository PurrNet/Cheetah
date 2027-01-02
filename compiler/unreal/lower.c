// Simulated Unreal C++ as Purr: a class is a component, a marked method a system, a handler or a
// command, and what they call a function. Each says what its own lines reach beside its parameters (the World, the Transform,
// other classes' components) and purrc finds what its calls do. Everything is written
// again until nothing new is reached: a method, a class, a field some line writes to.

#include "../src/unreal_api.h"
#include "../src/words.h"
#include "unreal.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpp.h"
#include "sums.h"

typedef struct local {
    str name;
    char *out; // Its name in the Purr
    const type *type;
    int slot;  // In method.changed
    bool constant;
    bool fresh; // Spawned in this method: in the match from the tick's end on...
    int made_at; // ...which is so until the method waits (lowering.waited)
    bool chosen; // ...by a TSubclassOf, which may name none
    const struct value *is; // Another name of this, which is read and written where it is
    const struct value *among; // ...and the list this is an item of, a loop's T&
    bool asked; // Made of a value.asked
    bool bare; // Declared with no value, or an FTimerHandle with its own entity's
    const expr *lambda; // What it keeps is a lambda, made when there were `there` locals (lambdas.inc)
    int there;
    bool hidden; // Declared since the lambda being written was made, which doesn't know it
    const struct wanted *state; // value.state of what it was made of
    const char *row; // The row of a FindAll loop it's the entity of, through every `every`
    decl *every;
} local;

struct found;
struct entry;

// An item of a container on the way to a place: where its key and its ] are in value.path, or in value.s where that has none
typedef struct part {
    size_t key, end;
    const type *key_type, *type;
    const struct part *outer;
} part;

typedef struct value {
    char *s;
    const type *type;
    const method *gave; // The function that gives a T&, whose copy this is (functions.inc)
    bool either; // ?: chose it of two places, which this is a copy of (handed.inc)
    bool simple;  // A name or a member of one: written twice, it is the same
    bool compound; // Needs brackets beside an operator
    // Something that can be written to: what of another entity's component, or of a local or this entity's
    bool place;
    char *entity, *path; // Another entity's: `entity`'s component `of`, and the rest
    const decl *of;      // This entity's, or the other's: the class whose field it is; NULL for a local's
    const local *local;
    bool is_constant;
    bool exact; // A number written with no f, as 0.1, which C++ has in 64 bits: where a float goes it's the float nearest it (single)
    bool no_sign; // ...with no sign in C++, as 0xFF000000, a uint32: a mask, and a number to store (signed_only)
    bool fresh; // An Actor the tick's end makes
    bool chosen; // ...of the class a TSubclassOf names, if it names one
    bool asked;  // What a Cast gives: none where it isn't there, so only that is to be asked of it
    bool own;    // This entity, as one of its classes: `this`, or a component of the Actor's
    const struct found *found; // A K_FOUND's
    const struct entry *entry; // A K_PAIR's
    const part *in; // The item it is, or is in
    char *turn; // An FRotator's quaternion, where it was made of one
    const field *handle; // The field it is, where that's an FTimerHandle
    const decl *every; // Match::FindAll's, a list no line has made (lambdas.inc)
    const struct walked *over; // An iterator's (maps.inc)
    char *table; // A constant array with text in it, by its name: a function gives one item of it (put_constant)
    int through; // The slot of the local it was reached by, and one: writing it is writing that. 0 for none
    const struct value *row; // A whole row of a table's, read where it is: the pointer to it (tables.inc)
    const char *asset; // What a data asset has, which nothing changes: which asset (assets.inc). NULL for anything else
    const struct wanted *state; // An FAnimatorStateInfo's: the class whose animator was asked, and in which layer (animator.inc)
    const struct value *mask; // An FNavAvoidanceMask's bGroup3: the mask it's a bit of, and which (avoidance.inc). NULL for anything else
    int group;
    const struct cut_member *cut; // A component's bDynamicObstacle, which of its settings that is (obstacles.inc). NULL for anything else
} value;

// What a K_FOUND points at: the value of `key` in `map`
typedef struct found {
    value map;
    char *key;
} found;

// What a loop through `map` gives each round: `row`'s key and value
typedef struct entry {
    char *row;
    value map;
    int slot;
    bool refers; // By auto&, so a write to its value is one to the map's
} entry;

// An Enhanced Input action the code reads. This machine works it out, and the player's input sends it
typedef struct action {
    const decl *of;     // The class whose property holds it, NULL for an asset by its path
    str name;           // The property, or the path
    char *field;
    bool value, held;   // Which of it is read
} action;

// A state machine: `static inline const TStateMachine<AGuard, EMode> Machine =
// TStateMachine(&AGuard::Mode).State(EMode::Patrol, nullptr, &AGuard::Patrol)...`. Its state is in the class's component,
// `purrMachine_<Name>`; its Run is a function of the class's, `<Class>_<Name>_Run`, whose needs are gathered as a method's
typedef struct state_entry {
    str member;
    loc at;
    method *enter, *simulate, *exit;
} state_entry;

typedef struct state_machine {
    decl *owner;
    str name, field; // The static's, and the enum UPROPERTY whose value is the state
    decl *of;        // The enum
    loc at;
    VEC(state_entry) states;
    method run;      // <Class>_<Name>_Run, as a method the match calls nothing else of
    bool used;       // Run somewhere: its Run is written
} state_machine;

// lowering.screens: what cameras.inc asks of the player's input, then its functions the code calls
enum {
    SCREEN_CAMERA = 1, SCREEN_MOUSE = 2, SCREEN_SIZE = 4, SCREEN_CONTROL = 8, SCREEN_TOUCHES = 1024, SCREEN_FIELDS = SCREEN_MOUSE | SCREEN_SIZE | SCREEN_CONTROL | SCREEN_TOUCHES,
    SCREEN_FACING = 16, SCREEN_RAY = 32, SCREEN_PROJECT = 64, SCREEN_UNDER = 128, SCREEN_ACROSS = 256, SCREEN_PAST = 512, // What this machine shows of the others' (Match::Rewind)
};

typedef struct asked asked;
typedef struct handed handed; // handed.inc

typedef VEC(const char *) level_names;

typedef VEC(method *) methods;

typedef struct lowering lowering;

// The call whose function's lines are to be written where it is, and what is done with what it names (handed.inc)
typedef struct naming {
    const expr *call;
    void (*then)(lowering *l, value place, const void *of);
    const void *of;
    bool done; // They were
    bool ends; // After which the code never goes on: it leaves by itself
} naming;

struct lowering {
    program prog;
    sb held;          // The fields the match holds (unreal_lower)
    sb asks;          // What it asks of the project's Animation Blueprints, with where: not the game's data, as `held` is
    VEC(struct worked_out {
        char *line;
        loc at;
    }) defaults;      // Constants of its fields' defaults a function works out, to put after what has them
    sb out, map, *to; // `to`: where code goes, `out` or the pieces of a line
    sb names;         // ...and what C++ calls each function of it, the lines after the map's (say_name)
    bool mapped;      // The map's last line names a place of the C++
    source *sources;
    int source_count;
    bool said;        // This pass says its errors: the last one
    bool again;       // ...and they were, for another class's version of the method being written
    bool grew;        // This pass found something new to reach
    method *m;        // Whose code is written
    const decl *view; // ...and for the Actors of which class: its own, or one under that (version_of)
    VEC(struct any_method *) any_methods; // The functions that call what an Actor's own class has (put_any_methods)
    const decl *in;   // Whose fields' defaults are, outside a method
    const decl *constant; // The D_CONST whose value is written, NULL for none
    VEC(local) locals;
    methods none_of;  // Those a call may be of, where none takes what it's handed
    VEC(struct fresh_name {
        str name;
        int at;
    }) fresh; // Names set to an Actor spawned earlier in the code being written, and when, by `waited`
    int waited; // How often that code has waited for the next tick by here, where nothing says it may not have
    VEC(struct linked {
        const char *who;
        bool world;
    }) linked; // Actors attached or let go of earlier in it, which keep their place in the level, or on what they're on (places.inc)
    VEC(str) chosen;  // ...those of them a TSubclassOf chose
    VEC(action) actions;
    decl *input;      // The first of the game's own inputs simulated code takes, NULL for none
    int takes_inputs; // How many it takes
    decl *result;     // What the match came to, NULL for none (result.inc)
    bool result_set;  // Simulated code sets it
    int slots;
    int depth;
    int made;         // Names of the lowering's own in this method
    bool lost;        // Something had no value
    loc lost_at;      // ...the first of it
    int writing;      // Which writing of a method's lines, or a lambda's, is on: each is held to account by itself (stmt.settled)
    int writings;     // ...and how many there were
    size_t nested;    // How much of what the statement being written wrote is that of statements in it
    bool because;     // It gives no line of its own, and why was said (because)
    const stmt *statement; // ...it, NULL outside a body
    sb reasons;       // Those of the map: "nothing", its place and why
    int puts;         // Lines put so far, those that were taken back too
    int effects;      // ...how many of them those in the expression being read put (effects.inc)
    VEC(struct came {
        loc at;
        int writing;
    }) came; // The effects of which something is written
    VEC(char *) game_names; // The names of the game's methods and functions, in order (of_the_game)
    VEC(struct owed {
        struct came is;
        loc from; // Where its line has it start
    }) owed;          // ...and those that are to be
    loc reading;      // The expression being read
    bool captures;    // What is written is a place that will be used later: what it's reached by is worked out now, once
    struct asked *asked; // The lambda whose lines are written, NULL for none (lambdas.inc)
    naming *naming;         // The call whose function's lines are to be written there (handed.inc)
    const handed *handing;  // ...and the one whose lines are
    bool straight;          // ...which are to have no loop of their own around them
    int arms;               // How many choices of a place the code is written in, once for each it may be
    int looks;              // What is written is only looked at (looked_at)
    const expr *wanted;     // The copy that a call would change, whose place it's to be written with
    bool part;              // Only a part of a line is looked at, which by itself may be this machine's (part_of)
    const expr *asked_in;   // The call of which that is asked (changed_in),
    bool asking;            // ...and whether it's the one being read
    const decl *within; // What a function that is no Actor's is of, whose names it writes bare (functions.inc)
    const decl *written; // ...and where that is a USTRUCT's that derives from another, the one whose code it is, NULL for its own
    int inlined;      // How many calls the lines being written are read through
    int sets;         // The call written next is set whole (2) or changed (1)
    const expr *line; // The call that is a statement: nothing takes what it returns
    bool taps_joined, taps_left; // Purr's own events, heard outside it
    VEC(const char *) taps; // ...and each field one of this machine's methods watches (changed.inc)
    unreal_sums sums; // Unreal's own math it calls (sums.h)
    bool uses_rotation, uses_owner, uses_capsule, uses_wheel;
    bool uses_rides, asks_floor; // The character movement's Purr::FloorMotion, and Match::FloorMotion
    int uses_square; // A bit a kind of number
    bool finds_rows, table_names; // tables.inc
    bool runs_own; // What's written is a system, a handler or a command, whose `this` the Actor is, and no function
    bool attaches, uses_jump, uses_on, uses_under, uses_attached, uses_off, keeps_scale, relinks, carries; // places.inc
    bool level_parents, asks_on, moves_on;
    bool uses_answer, uses_become; // filters.inc
    bool uses_push_at, uses_push_away, uses_speed_at, uses_center, uses_shoves, uses_simulate, uses_gravity; // forces.inc
    const stmt *block; // The lines the one being written is among
    const expr *snapped; // The line after a Spawn that snaps what it spawned to another, which spawned it so
    unsigned traces[2], overlaps[2]; // Of traces.inc, the forms and shapes asked for, of the match as it is and of the past
    unsigned traces_by[2];           // ...those that pass by several Actors
    unsigned sweeps;           // Match::ActorSweep, and ActorSweepMulti (2)
    long long objects;         // The channels that are kinds of object, a bit each
    bool asks_objects;         // A trace is for kinds of object
    bool asks_kinds;           // ...or is on a channel that is one
    bool keeps_past;           // The game's Max Rewind isn't 0
    bool asks_past, sets_rewind; // Match::Rewind, and SetEnableRewind, are in its code
    decl *wheel;  // UPurrWheelComponent
    decl *constraint; // UPhysicsConstraintComponent
    decl *collider;   // UPrimitiveComponent
    decl *scene;      // USceneComponent
    bool places;      // The code asks where a component is (scenes.inc)
    bool shifts;      // ...or says it
    bool switches;    // ...and whether a collision component meets anything, or how big it is
    bool sets_overlaps; // ...and whether one generates overlap events
    bool physics; // The match has bodies
    bool scales; // ...and a class is spawned at a scale code gives it (put_wheels_rescale)
    bool resizes; // ...or one in the match is given one: SetActorScale3D, or what it's attached to
    bool plains; // Its code reads a UPROPERTY that may hold an Actor of a class that isn't simulated (plain.inc)
    bool sizes; // ...and one's collision components are asked for their size, or given one (colliders.inc)
    float gravity, top_spin;
    level_names levels; // What OpenLevel names, the 1st level is 1: the level Play opened, `level`, is 0
    const char *level;
    bool levels_open;             // Its code opens one
    bool names_level;             // ...and asks which the match is in
    bool keeps;                   // It keeps an Actor when one opens (Match::Keep)
    level_names streams; // What LoadStreamLevel, UnloadStreamLevel and GetStreamingLevel name, the 1st is 1
    VEC(state_machine *) machines;
    VEC(behavior_tree *) trees; // trees.inc
    bool hides;       // ...and that it hides anything at all
    bool taps_shown, taps_hidden;
    bool host_migration;
    unsigned screens; // What the code asks of the player's camera and screen (cameras.inc)
    unsigned touches, touched_at; // ...a bit each finger it asks for, and whose place
    unsigned long long own; // Which of geometry.inc's functions it calls
    bool animator; // It uses packages/animator
    bool navigates; // It asks the NavMeshes baked in the editor (navigation.inc)
    bool avoids; // Characters may go around each other (avoidance.inc)
    decl *modifier; // UNavModifierComponent
    decl *area;     // What a TSubclassOf<UNavArea> is of
    bool obstacles; // Something may cut the NavMeshes as the match goes (obstacles.inc),
    bool cuts;      // ...its code asks or says what one of its components cuts by,
    bool sets_obstacle, sets_ground; // ...and it has FMatchNavigation::SetObstacle, and SetGround beside one or beside a link
    decl *smart;     // UNavLinkCustomComponent
    bool links;      // Some go from one part of them to another (links.inc),
    bool sets_links; // ...and it has FMatchNavigation::SetLinks
    bool uses_null, masks_area;      // It names UNavArea_Null as a value, and asks MaskOf of one
    unsigned chunks;  // What of chunks.inc it uses
    int timer_roots, timer_classes; // How many classes have a list of timers, and how many have methods timers call (timers.inc)
    bool any_timer; // A handle may name another Actor's timer, which the World is asked for
    bool keeps_timer; // The handle being written names its own entity's timer still
    bool holds_timers; // It has an FTimerHandle
    decl *life_span; // UnrealLifeSpan, as a class whose fields a method reaches (lifespans.inc)
    bool lives, sets_lives; // An Actor may have one, and simulated code sets it
    VEC(struct actor_tag {
        char *literal; // "\"Enemy\"", as the code first has it
        char *field;   // Tag_Enemy
    }) tags;
    bool tags_whole, tags_given; // finds.inc: every Actor has the whole list, and a line that spawns one adds to it
};

#define PLAIN(k, n) {.kind = k, .name = {n, sizeof n - 1}}
static const type bad = {.kind = K_BAD}, t_void = PLAIN(K_VOID, "void"), t_bool = PLAIN(K_BOOL, "bool"), t_int = PLAIN(K_INT, "int32"),
    t_long = PLAIN(K_LONG, "int64"), t_float = PLAIN(K_FLOAT, "float"), t_double = PLAIN(K_DOUBLE, "double"), t_string = PLAIN(K_STRING, "FString"), t_name = PLAIN(K_STRING, "FName"), t_char = PLAIN(K_CHAR, "TCHAR"), t_vec2 = PLAIN(K_VEC2, "FVector2D"),
    t_vec3 = PLAIN(K_VEC3, "FVector"), t_quat = PLAIN(K_QUAT, "FQuat"), t_turn = PLAIN(K_TURN, "FRotator"), t_player = PLAIN(K_PLAYER, "FPlayerID"),
    t_vec4 = PLAIN(K_VEC4, "FVector4"), t_int2 = PLAIN(K_INT2, "FIntPoint"), t_int3 = PLAIN(K_INT3, "FIntVector"), t_body = PLAIN(K_BODY, "UPurrBodyComponent"),
    t_animator = PLAIN(K_ANIMATOR, "UPurrAnimatorComponent"), t_null = PLAIN(K_NULL, "nullptr"),
    t_timer = PLAIN(K_TIMER, "FTimerHandle"), t_timers = PLAIN(K_TIMERS, "FTimerManager");
#undef PLAIN

static char *text(const char *fmt, ...)
{
    va_list args, again;
    va_start(args, fmt);
    va_copy(again, args);
    const int n = vsnprintf(NULL, 0, fmt, args);
    char *s = arena_alloc((size_t)n + 1);
    vsnprintf(s, (size_t)n + 1, fmt, again);
    va_end(again);
    va_end(args);
    return s;
}

#define SAY(l, at, ...)                                                        \
    do {                                                                       \
        if ((l)->said && !(l)->again) diag_error_rule(at, __VA_ARGS__);                            \
    } while (0)
#define NOTE(l, ...)                                                           \
    do {                                                                       \
        if ((l)->said && !(l)->again) diag_note(__VA_ARGS__);                                 \
    } while (0)

// What has no value, after its error. One with no error would compile to something else than the C++ says, so the
// statement it's in is marked (end_stmt), or the place it's at (unreal_lower)
static void lose(lowering *l, const loc at)
{
    if (!l->lost) l->lost_at = at;
    l->lost = true;
}
static value lost(lowering *l)
{
    lose(l, l->reading.line || !l->m ? l->reading : l->m->at);
    return (value){.s = "default", .type = &bad};
}

// A member's type that is a TStateMachine<...>, which find_state_machines reads (cpp_parse_decl keeps its text)
static bool is_machine_type(const type *t)
{
    return t && t->kind == K_BAD && str_starts_with_c(t->name, "TStateMachine");
}

// ...or a TBehaviorTree<...>, which find_trees reads (trees.inc)
static bool is_tree_type(const type *t)
{
    return t && t->kind == K_BAD && str_starts_with_c(t->name, "TBehaviorTree");
}

// ---------------------------------------------------------------------------
// What code reaches

static bool has_body(method *m); // versions.inc

static bool has(decl *const *items, const int count, const decl *d)
{
    for (int i = 0; i < count; i++)
        if (items[i] == d) return true;
    return false;
}

// A method was found to do one more thing: what's written of the others may be otherwise by it, and what calls it does it too
static void gains(lowering *l)
{
    l->grew = true;
    l->prog.gained++;
}

// The line being written does what one of a method marked SHOULD_PREDICT can't (predicts.inc)
static void acts(lowering *l, const char *what)
{
    method *const m = l->m;
    if (!m || m->acts) return;
    m->acts = what;
    m->acts_at = l->reading.line ? l->reading : l->statement ? l->statement->at : m->at;
}

static void reach(lowering *l, const unsigned bits)
{
    enum {
        SETS = N_PLACE_SET | N_WORLD_SET | N_BODY_SET | N_SCALE_SET | N_CHUNKS_SET | N_ANIMATOR_SET | N_RESULT_SET | N_JUMP,
        PLAYER = N_DEVICES | N_ACTIONS | N_INPUT
    };
    if (bits & SETS) acts(l, "changes the match");
    if (l->m && bits & PLAYER && !l->m->acts) {
        acts(l, "reads a player's input");
        l->m->reads_player = true;
    }
    if (!l->m || (l->m->needs.bits & bits) == bits) return;
    l->m->needs.bits |= bits;
    gains(l);
}

static void reach_class(lowering *l, const decl *d, const bool writes)
{
    if (!l->m) return;
    if (writes) acts(l, "changes the match");
    needs *n = &l->m->needs;
    if (writes ? !has(n->sets.items, n->sets.count, d) : !has(n->reads.items, n->reads.count, d)) {
        if (writes) vec_push(n->sets, (decl *)(uintptr_t)d);
        else vec_push(n->reads, (decl *)(uintptr_t)d);
        gains(l);
    }
}

static const char *me(lowering *l)
{
    reach(l, N_ENTITY);
    return "purrMe";
}

static const char *world(lowering *l, const bool writes)
{
    reach(l, N_WORLD | (writes ? N_WORLD_SET : 0));
    return "purrWorld";
}

static const char *place(lowering *l, const bool writes)
{
    reach(l, N_PLACE | (writes ? N_PLACE_SET : 0));
    return "purrPlace";
}

static const char *body(lowering *l, const bool writes)
{
    reach(l, N_BODY | (writes ? N_BODY_SET : 0));
    return "purrBody";
}

// A simulated class as the match's component: one of the project's .purr files has its own name there, Duel.Player
static const char *part_name(const decl *d)
{
    return d->purr ? d->purr : str_to_cstr(d->name);
}

// The name this entity's component of `d` has in the code being written
static char *self_of(const lowering *l, const decl *d)
{
    return l->m && l->m->owner == d ? "self" : text("self_" STR_FMT, STR_ARG(d->name));
}

// Whether a map's key or a set's item can be a `t`: what has the same bytes on every machine
static bool keys(const type *t)
{
    return t->kind == K_BYTE || t->kind == K_CHAR || t->kind == K_INT || t->kind == K_LONG || t->kind == K_STRING || t->kind == K_PLAYER || t->kind == K_ENUM || t->kind == K_OBJECT
        || t->kind == K_ASSET || t->kind == K_INT2 || t->kind == K_INT3;
}

static bool is_a(const decl *d, const decl *base)
{
    for (; d; d = d->parent) {
        if (d == base) return true;
        for (int i = 0; i < d->faces.count; i++)
            if (is_a(d->faces.items[i], base)) return true;
    }
    return false;
}

// Whether simulated code reaches Actors, components or parts by a pointer to a `d`
static bool points_at(const decl *d)
{
    return d->simulated || d->apart || d->face;
}

// The classes whose fields a method reaches of its entity: its own, what that derives from, then the components it reaches
typedef VEC(const decl *) parts;
static parts parts_of(const method *m)
{
    parts all = {0};
    for (const decl *d = m->owner; d; d = d->parent) vec_push(all, d);
    for (int i = 0; i < m->needs.reads.count; i++)
        if (!is_a(m->owner, m->needs.reads.items[i])) vec_push(all, m->needs.reads.items[i]);
    for (int i = 0; i < m->needs.sets.count; i++)
        if (!is_a(m->owner, m->needs.sets.items[i]) && !has(m->needs.reads.items, m->needs.reads.count, m->needs.sets.items[i])) vec_push(all, m->needs.sets.items[i]);
    return all;
}

// UPROPERTY() TObjectPtr<UHealth> Health: the Actor's own component, which is its entity's
static bool is_part(const field *f)
{
    return f->type->kind == K_OBJECT && f->type->of && f->type->of->component;
}

// A pointer to a wheel: an entity of its own, which none of what an Actor has is said of
static bool is_wheel(const type *t)
{
    return t->kind == K_OBJECT && t->of && t->of->wheel;
}

// ...or to a Physics Constraint, one too
static bool is_apart(const type *t)
{
    return t->kind == K_OBJECT && t->of && t->of->apart;
}

static bool holds_constraint(const type *t); // constraints.inc
static void use_constraints(lowering *l);
static bool is_collider(const type *t); // colliders.inc
static bool derives(const program *prog, const decl *d, const char *root);
static bool holds_collider(const type *t);
static void use_colliders(lowering *l);
static void asks_collider(lowering *l, const field *f);
static bool is_scene(const type *t); // scenes.inc
static bool holds_placed(const type *t);
static void use_scenes(lowering *l);
static bool only_shown(lowering *l, const expr *on, loc at, str n);
static const char *placed_kind(const type *t);
static decl *every_actor(const lowering *l); // finds.inc
static bool holds_plain(const type *t); // plain.inc
static void asks(lowering *l, const field *f);
static bool unasked(const field *f);
static void say_plain(lowering *l, loc at, const type *t, str n);
enum { OF_SHAPE = 1, OF_MODIFIER = 2, OF_MESH = 4 }; // obstacles.inc
static bool is_area(const type *t);
static bool holds_area(const type *t);
static const char *cut_instead(str n);
static void suggest_cuts(suggestion *near, int of);
static bool is_modifier(const type *t);
static bool holds_modifier(const type *t);
static void use_modifiers(lowering *l);
static void asks_area(lowering *l, const field *f);
static bool cut_member_of(lowering *l, loc at, value on, str n, value *v);
static bool cut_call(lowering *l, const expr *call, str n, value on, value *gives);
static void say_no_cut(lowering *l, loc at, const type *t, str n);
static bool says_volume(lowering *l, loc at, const type *t, str n);
static bool is_smart(const type *t); // links.inc
static bool holds_smart(const type *t);
static void use_smart(lowering *l);
static void asks_smart(lowering *l, const field *f);
static value smart_call_of(lowering *l, const expr *call, str n, value on);
static void say_no_smart(lowering *l, loc at, str n);
static bool says_proxy(lowering *l, loc at, const type *t, str n);
static bool note_proxy(lowering *l, const type *t, str n);
static const char *links_instead(str n);
static const char *link_field_instead(str n);
static const char *who_asks(const lowering *l); // navigation.inc
static bool of_avoidance(const lowering *l, const field *f); // avoidance.inc
static bool is_mask(const type *t);
static char *mask_first(const type *t);
static const char *mask_note(const type *t);
static value mask_member(lowering *l, value mask, loc at, str n);
static value mask_made(lowering *l, const expr *e);
static void calls_avoids(lowering *l, const expr *call, const method *m);
static void sets_avoids(lowering *l, const expr *e, const value to, const char *is);
static const char *avoids_instead(str n);

static const field *field_of(const decl *const in, const str name, const decl **of)
{
    for (const decl *d = in; d; d = d->parent)
        for (int i = 0; i < d->fields.count; i++)
            if (str_eq(d->fields.items[i].name, name)) {
                if (of) *of = d;
                return &d->fields.items[i];
            }
    for (const decl *d = in; d; d = d->parent) // An interface's static constexpr, which is its implementers' too
        for (int i = 0; i < d->faces.count; i++) {
            const field *f = field_of(d->faces.items[i], name, of);
            if (f && f->constant) return f;
        }
    return NULL;
}

static method *method_of(const decl *d, const str name)
{
    for (; d; d = d->parent) {
        method *m = cpp_method(d, name);
        if (m) return m;
    }
    return NULL;
}

// What the match runs of `d` whether or not its code calls it
static void run_marked(const decl *d)
{
    for (int k = 0; k < d->methods.count; k++) {
        method *m = d->methods.items[k];
        if (m->mark != M_NONE && m->mark != M_VIEW_CALL && !m->local) m->reached = !m->pure;
    }
}

static void use(lowering *l, decl *d);

// ...the structs in a value of a type, which the plugin finds by the name each has in its .purr file
static void use_held(lowering *l, const type *t)
{
    if (!t) return; // (An enum's member has none)
    if (t->kind == K_STRUCT && t->of) use(l, t->of);
    use_held(l, t->item);
    use_held(l, t->key);
}

static void use(lowering *l, decl *d)
{
    cpp_parse_decl(&l->prog, d);
    if (d->used) return;
    d->used = true;
    l->grew = true;
    for (int i = 0; d->shared && i < d->fields.count; i++) use_held(l, d->fields.items[i].type);
    l->physics |= str_eq_c(d->name, "UPurrCarComponent"); // Which is over the package's Car (cars.inc)
    if (!d->library) return;
    if (d->parent) use(l, d->parent);
    for (int i = 0; i < d->fields.count; i++) // UPurrPathFollowing walks the UPurrCharacterMovement beside it
        if (is_part(&d->fields.items[i])) use(l, d->fields.items[i].type->of);
    run_marked(d);
}

// The prefab of a class: its components as its constructor leaves them, which the editor writes (unreal_lower's `fields`)
static char *prefab_of(lowering *l, decl *d)
{
    use(l, d);
    d->made = true;
    return text("Class_" STR_FMT, STR_ARG(d->name));
}

// ---------------------------------------------------------------------------
// Types

// The game's own input, a USTRUCT that derives from FMatchInput
static bool is_input(const type *t)
{
    return t->kind == K_STRUCT && t->of && t->of->is_input;
}

// The input the actions' fields and the camera's are in, as its type is in the Purr: the game's own where it takes one, and
// else one of theirs alone
static const char *input_name(const lowering *l)
{
    return l->takes_inputs == 1 ? str_to_cstr(l->input->name) : "UnrealInput";
}

// What a system or a handler calls the game's own input `d` it takes
static char *input_param(const lowering *l, const decl *d)
{
    return l->takes_inputs > 1 ? text("purrInput_" STR_FMT, STR_ARG(d->name)) : text("purrInput");
}

// The match's own types whose names C++ gives an F, and what one is when nothing is given
static const struct native {
    const char *name, *purr, *empty;
    const char *passes, *instead; // Of one there's only this tick, so nothing keeps it: what it is, and what to write
    const char *sent;             // What a command does instead of taking it
} natives[] = {
    {"FAudience", "Audience", "Audience.None", NULL, NULL, "send the players it's made of, a TArray<FPlayerID> or one FPlayerID, and check who sends it"},
    {"FVisibilityGroup", "VisibilityGroup", "default", NULL, NULL, "send the players it's made of, a TArray<FPlayerID> or one FPlayerID, and check who sends it"},
    {"FPlayerCamera", "PurrPlayerCamera", "default", "what a player sees this tick",
        "keep what you need of it, as UPROPERTY() FVector Eye; and Eye = FPlayerCamera::Of(Player).Location;, or read FPlayerCamera::Of again where you need it",
        "the match has every player's: read FPlayerCamera::Of(Sender) in it"},
    {"FMatchRewind", "Box3D.Query", "default", "the past as this tick has it", "ask Match::Rewind(Past) again where you shoot, and keep what it met",
        "ask Match::Rewind(Past) in SIMULATE(WithOwner), where the shot is fired"},
    {"FBox", "Geometry.Bounds", "default", "what a mesh measures when it's asked", "keep its corners, as UPROPERTY() FVector Least; and Least = Ground.GetBounds().Min;",
        "send its Min and its Max"},
};

static const struct native *native_of(const type *t)
{
    size_t i = 0;
    while (i + 1 < sizeof natives / sizeof *natives && !str_eq_c(t->name, natives[i].name)) i++;
    return &natives[i];
}

// A type of the match's own (natives) in `t`, or NULL; `passes`: one there's only this tick, and not in a struct, which says it itself
static const type *native_in(const type *t, const bool passes)
{
    if (t->kind == K_LIST || t->kind == K_SET || t->kind == K_MAP) return native_in(t->item, passes);
    if (t->kind == K_NATIVE) return !passes || native_of(t)->passes ? t : NULL;
    for (int i = 0; !passes && t->kind == K_STRUCT && i < t->of->fields.count; i++) {
        const type *in = t->of->fields.items[i].constant ? NULL : native_in(t->of->fields.items[i].type, passes);
        if (in) return in;
    }
    return NULL;
}

static void take_input(lowering *l, decl *d)
{
    cpp_parse_decl(&l->prog, d);
    if (d->taken) return;
    d->taken = l->grew = true;
    if (!l->takes_inputs++) l->input = d;
}

static void own_need(lowering *l, const char *purr);

// A header `purr unreal` wrote of the project's .purr files, whose meta says what of theirs each type is
static bool is_shared_header(const source *s)
{
    static const char mark[] = UNREAL_API_MARK;
    return s->len >= sizeof mark - 1 && memcmp(s->text, mark, sizeof mark - 1) == 0;
}

// Why C++ can't have a type of theirs, or a component's field (UDuelPlayer::rows), which its header says in a comment: NULL for
// any other name
static const char *not_shared(const lowering *l, const str name)
{
    const char *const line = text("// " STR_FMT ": ", STR_ARG(name));
    for (int i = 0; i < l->source_count; i++) {
        const char *at = is_shared_header(&l->sources[i]) ? strstr(l->sources[i].text, line) : NULL;
        if (at && at[-1] != '\n' && at[-1] != '\t') at = NULL;
        if (at) return str_to_cstr((str){at + strlen(line), (int)strcspn(at + strlen(line), "\r\n")});
    }
    return NULL;
}

// Whether a mark names an event of a .purr file's that C++ can't have, said
static bool says_no_event(lowering *l, const method *m)
{
    const char *why = not_shared(l, m->event);
    if (!why) why = not_shared(l, str_from(text("F" STR_FMT, STR_ARG(m->event))));
    if (why) SAY(l, m->mark_at, "PUE0004: %s", why);
    return why;
}

// A struct's or an enum's name in the Purr: a package's own, or as the project has it
static char *decl_name(lowering *l, const decl *d)
{
    if (d->plain_purr) return (char *)(uintptr_t)d->plain_purr;
    if (!d->purr) return str_to_cstr(d->name);
    if (!d->shared) own_need(l, d->purr);
    return (char *)(uintptr_t)d->purr;
}

static decl *name_assets(lowering *l, const decl *d, loc at);

// A type's name in the Purr, and for what isn't one an error at `at`
static char *type_name(lowering *l, const type *t, const loc at)
{
    switch (t->kind) {
    case K_VOID: return "void";
    case K_BOOL: return "bool";
    case K_BYTE: return "byte";
    case K_CHAR: return "char";
    case K_INT: return "int";
    case K_LONG: return "long";
    case K_FLOAT: return "float";
    case K_DOUBLE: return "double";
    case K_STRING: return "string";
    case K_VEC2: return "float2";
    case K_VEC4: return "float4";
    case K_INT2: return "int2";
    case K_INT3: return "int3";
    case K_VEC3:
    case K_TURN: return "float3";
    case K_QUAT: return "quaternion";
    case K_PLAYER: return "PlayerID";
    case K_TASK: return "Task";
    case K_TIMER:
        l->holds_timers = true;
        return "UnrealTimerHandle";
    case K_NATIVE:
        l->physics |= str_eq_c(t->name, "FMatchRewind");
        own_need(l, native_of(t)->purr);
        return (char *)(uintptr_t)native_of(t)->purr;
    case K_OBJECT:
        l->physics |= is_wheel(t);
        return "Entity";
    case K_CLASS:
        prefab_of(l, t->of); // One there has to be
        return text("Prefab<" STR_FMT ">", STR_ARG(t->of->name));
    case K_ASSET: return str_to_cstr(name_assets(l, t->of, at)->name);
    case K_STRUCT:
        if (is_input(t)) {
            SAY(l, at, "PUE0011: simulated code can't keep or make " STR_FMT ", which is what a player sends each tick", STR_ARG(t->of->name));
            NOTE(l, "take it where you need it, SIMULATE(WithOwner) void Move(const " STR_FMT "& In), and keep the fields you want: Yaw = In.Yaw;", STR_ARG(t->of->name));
            return "int";
        }
        use(l, t->of);
        return decl_name(l, t->of);
    case K_ENUM:
        if (is_area(t)) return "int";
        use(l, t->of);
        return decl_name(l, t->of);
    case K_LIST: return text("List<%s>", type_name(l, t->item, at));
    case K_MAP:
    case K_SET: {
        const type *key = t->kind == K_SET ? t->item : t->key;
        if (!keys(key) && key->kind != K_BAD) {
            SAY(l, at, "PUE0004: " STR_FMT " can't be %s in simulated code", STR_ARG(key->name), t->kind == K_SET ? "a TSet's item" : "a TMap's key");
            NOTE(l, "%s", key->kind == K_FLOAT || key->kind == K_DOUBLE || key->kind == K_VEC2 || key->kind == K_VEC3 || key->kind == K_VEC4 || key->kind == K_TURN ? "numbers with a fraction that look equal can differ. Use an int32, or an FIntPoint or FIntVector of whole ones"
                : "use an int32, int64, uint8, FString, FIntPoint, FIntVector, enum, FPlayerID or a pointer to a simulated Actor");
            return "int";
        }
        if (t->kind == K_SET) return text("Set<%s>", type_name(l, key, at));
        const char *of = type_name(l, key, at);
        return text("Map<%s, %s>", of, type_name(l, t->item, at));
    }
    case K_PAIR:
        SAY(l, at, "PUE0004: a TPair is what a loop through a TMap gives: for (auto& Pair : Scores). Keep its Key and its Value");
        return "int";
    case K_FOUND:
        SAY(l, at, "PUE0004: what TMap::Find gives is used in the method that asked for it. Keep the key, or the value: *Found");
        return "int";
    case K_BODY:
        SAY(l, at, "PUE0004: an Actor's body is used where it is, as Body->AddImpulse(...): the match holds no pointer to it");
        return "int";
    case K_ANIMATOR:
        SAY(l, at, "PUE0004: an Actor's animator is used where it is, as Animator->SetFloat(TEXT(\"Speed\"), Speed): the match holds no pointer to it");
        return "int";
    case K_BAD: case K_NULL: case K_AUTO: case K_NAME: case K_TIMERS: break;
    }
    if (!t->name.len) return "int"; // What made it has said so
    const char *const why = not_shared(l, t->name);
    if (why) {
        SAY(l, at, "PUE0004: %s", why);
        return "int";
    }
    if (t->kind == K_AUTO) {
        SAY(l, at, "PUE0004: a function of the match's says what it returns, and this one's is auto");
        NOTE(l, "write the type: float Third(float Of), or auto Third(float Of) -> float");
        return "bool";
    }
    SAY(l, at, "PUE0004: simulated code can't hold " STR_FMT, STR_ARG(t->name));
    if (t->of && t->of->is_face) NOTE(l, "no simulated class implements it: derive one that does from ASimulatedActor or USimulatedComponent");
    else if (t->name.ptr[t->name.len - 1] == '*' && t->item) NOTE(l, "a pointer is only to what TMap::Find gives, in the method that asked for it. Keep the key or the index, or the value itself");
    else if (str_starts_with_c(t->name, "uint") || str_eq_c(t->name, "int8") || str_eq_c(t->name, "int16")) NOTE(l, "write int32, int64 or uint8");
    else if (str_starts_with_c(t->name, "TFunction") || str_starts_with_c(t->name, "TUniqueFunction"))
        NOTE(l, "simulated C++ hands no code to a method or a field. Give back what happened, as a bool or an enum, and let the caller act on it: if (Dash.Step()) Land();");
    else if (str_starts_with_c(t->name, "TOptional")) NOTE(l, "keep a bool next to the value, bool bHasGoal = false; int32 Goal = 0;, or a value it never has, as INDEX_NONE for an index");
    else if (str_eq_c(t->name, "FText")) NOTE(l, "write FString, or an enum class for a fixed set of names");
    else if (str_eq_c(t->name, "FRandomStream")) NOTE(l, "write Match::RandRange(0, 9), Match::FRandRange(0, 1) or Match::FRand(), which every machine rolls the same");
    else if (str_eq_c(t->name, "FTimerDelegate")) NOTE(l, "give the timer its method where it's set: GetWorldTimerManager().SetTimer(Handle, this, &AGun::Reloaded, 1.5f)");
    else if (t->kind == K_TIMERS) NOTE(l, "call it where you need it, GetWorldTimerManager().SetTimer(...), or name it in the method: FTimerManager& Timers = GetWorldTimerManager();");
    else if (str_starts_with_c(t->name, "TSoftObjectPtr<U")) NOTE(l, "the match has what your data assets hold built in, so there's nothing to load: write TObjectPtr%.*s", t->name.len - 14, t->name.ptr + 14);
    else if (str_starts_with_c(t->name, "TSubclassOf")) NOTE(l, "the match spawns simulated Actors: write TSubclassOf of a class that derives from ASimulatedActor");
    else if (avoids_instead(t->name)) NOTE(l, "%s", avoids_instead(t->name));
    else if (str_eq_c(t->name, "AActor")) NOTE(l, "write ASimulatedActor*, the class of every Actor of the match");
    else if (str_starts_with_c(t->name, "U") && strstr(str_to_cstr(t->name), "Component"))
        NOTE(l, "a component is this machine's own. What the Actor meets and how it moves is its Purr Body's: Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore), Body->AddImpulse(...). "
                "What it shows is changed in Tick or in an ON(..., Local) method");
    else if (t->of && t->of->kind == D_CLASS) NOTE(l, "simulated code holds pointers to simulated Actors: make " STR_FMT " derive from ASimulatedActor", STR_ARG(t->name));
    else NOTE(l, "it holds numbers, bool, FString, FVector, FVector2D, FVector4, FIntPoint, FIntVector, FQuat, FRotator, FLinearColor, FColor, FPlayerID, enums, USTRUCTs, TArrays, TMaps and TSets of them "
                 "and pointers to simulated Actors. A member this machine alone needs takes no UPROPERTY");
    return "int";
}

static bool number(const type *t)
{
    return t->kind >= K_BYTE && t->kind <= K_DOUBLE;
}

static bool whole(const type *t)
{
    return t->kind == K_BYTE || t->kind == K_CHAR || t->kind == K_INT || t->kind == K_LONG;
}

static bool vector(const type *t)
{
    return t->kind >= K_VEC2 && t->kind <= K_INT3;
}

// What one of a vector's numbers is
static const type *axis_of(const type *t)
{
    return t->kind == K_INT2 || t->kind == K_INT3 ? &t_int : &t_float;
}

// An FName, which the match has as text: "" is None (texts.inc)
static bool is_fname(const type *t)
{
    return t && t->kind == K_STRING && str_eq_c(t->name, "FName");
}

static bool same(const type *a, const type *b)
{
    if (a->kind != b->kind) return false;
    if (a->kind == K_LIST || a->kind == K_SET) return same(a->item, b->item);
    if (a->kind == K_MAP) return same(a->key, b->key) && same(a->item, b->item);
    if (a->kind == K_NATIVE) return str_eq(a->name, b->name);
    return (a->kind != K_ENUM && a->kind != K_STRUCT && a->kind != K_CLASS && a->kind != K_ASSET) || a->of == b->of;
}

static char *wrap(const value v)
{
    return v.compound ? text("(%s)", v.s) : v.s;
}

static const type *matrix_in(const type *t);
static void matrix_note(lowering *l);

// What C++ calls it: a table's row is of the USTRUCT it was made with
static str type_shown(const decl *d)
{
    return d->row_of ? d->row_of->name : d->name;
}

static str said_name(const type *t)
{
    return (t->kind == K_OBJECT || (t->kind == K_ASSET && (t->of->name.ptr[0] != 'F' || t->of->row_of))) && t->of ? str_from(text(STR_FMT "*", STR_ARG(type_shown(t->of)))) : t->name;
}

static char *implements(lowering *l, decl *face, const char *e, int who, bool gives); // interfaces.inc

static void put(lowering *l, loc at, const char *fmt, ...);

static char *exists(lowering *l, const value v)
{
    if (v.asked) return text("%s != default", wrap(v));
    if (v.type->of && v.type->of->face && !v.fresh) return implements(l, v.type->of, v.s, 0, false);
    if (v.type->kind == K_BODY || v.type->kind == K_ANIMATOR) // This Actor's own: its method runs for those that have one
        return v.entity ? text("%s.Has<%s>(%s)", world(l, false), v.type->kind == K_BODY ? "Box3D.Body" : "Animator.Animated", v.entity) : "true";
    if (v.fresh && !v.chosen) {
        if (!v.simple) put(l, l->reading, "%s;", v.s); // if (Match::Spawn<ACoin>(At) != nullptr): it's there, once it's spawned
        return "true";
    }
    if (v.fresh || v.type->kind == K_CLASS || v.type->kind == K_ASSET) return text("%s != default", wrap(v));
    if (v.type->of) use(l, v.type->of);
    if (holds_constraint(v.type)) use_constraints(l);
    if (is_scene(v.type)) use_scenes(l);
    if (is_modifier(v.type)) use_modifiers(l);
    if (is_smart(v.type)) use_smart(l);
    l->physics |= is_wheel(v.type);
    return v.type->of ? text("%s.Has<%s>(%s)", world(l, false), part_name(v.type->of), v.s) : text("%s != default", wrap(v));
}

// float3(10, 90, 0), the angles of a default's or a constant's rotator, as a quaternion that calls no function of the
// game's, which neither may: its yaw, then its pitch, then its roll, and none that is 0. NULL where it's something else
static char *known_turn(const char *angles)
{
    static const char *const ways[] = {"float3(0, 1, 0)", "float3(0, 0, 1)", "float3(1, 0, 0)"};
    if (strncmp(angles, "float3(", 7) != 0) return NULL;
    char *of[3];
    int count = 0, depth = 0;
    const char *from = angles + 7, *p = from;
    for (; *p && depth >= 0; p++) {
        depth += (*p == '(') - (*p == ')');
        if (depth > 0 || (*p != ',' && depth == 0)) continue;
        if (count == 3) return NULL;
        while (*from == ' ') from++;
        of[count++] = text("%.*s", (int)(p - from), from);
        from = p + 1;
    }
    if (depth >= 0 || *p || (count != 1 && count != 3)) return NULL;
    char *all = NULL;
    for (int i = 0; i < 3; i++) {
        const int way = i == 0 ? 1 : i == 1 ? 0 : 2; // Unreal turns up and to the left where the match's hand turns down and to the right
        char *const by = of[count == 1 ? 0 : way], *past;
        if (strtod(by, &past) == 0 && past != by && !*past) continue;
        char *const one = text(way == 1 ? "quaternion.AxisAngle(%s, Math.Radians(%s))" : "quaternion.AxisAngle(%s, Math.Radians(-(%s)))", ways[way], by);
        all = all ? text("Math.Mul(%s, %s)", all, one) : one;
    }
    return all ? all : (char *)(uintptr_t)"quaternion.identity";
}

// `v` as C++ makes it a `to`
// An FRotator's quaternion
static char *quat_of(lowering *l, const value v)
{
    if (v.turn) return v.turn;
    char *const known = l->m ? NULL : known_turn(v.s);
    if (known) return known;
    unreal_sum_need("UnrealRotator(", &l->sums);
    return text("UnrealRotator(%s)", v.s);
}

// A quaternion as an FRotator
static value turn_made(lowering *l, char *quat)
{
    unreal_sum_need("UnrealDegrees(", &l->sums);
    return (value){.s = text("UnrealDegrees(%s)", quat), .type = &t_turn, .turn = quat};
}

static bool converted(lowering *l, value v, const type *to, loc at, char **s);
static char *name_of(lowering *l, value v, const type *to);
static value face_cast(lowering *l, loc at, value v, decl *to); // interfaces.inc

static bool is_literal(value v); // texts.inc

// 0.1d, or -0.1d, as the float it is
static char *single(const char *s)
{
    char *const is = text("%s", s), *const letter = strrchr(is, 'd');
    if (letter) memmove(letter, letter + 1, strlen(letter));
    return is;
}

static char *as(lowering *l, const value v, const type *to, const loc at)
{
    const type *from = v.type;
    if (is_fname(to) && from->kind == K_STRING) return name_of(l, v, to);
    if (from->kind == K_BAD || to->kind == K_BAD || to->kind == K_AUTO || same(from, to)) {
        if (from->kind == K_OBJECT && to->kind == K_OBJECT && from->of && to->of && !is_a(from->of, to->of)) {
            if (to->of->face && !from->of->apart) return face_cast(l, at, v, to->of).s; // Target = Other, a TScriptInterface's: none where Other isn't one
            SAY(l, at, "PUE0005: a " STR_FMT "* isn't a " STR_FMT "*", STR_ARG(from->of->name), STR_ARG(to->of->name));
            if (from->of->wheel) NOTE(l, "a wheel is no Actor: Wheel->GetOwner() is the Actor it's on, and GetOwner<" STR_FMT ">() that as one, or nullptr", STR_ARG(to->of->name));
            else if (from->of->constraint) NOTE(l, "a constraint is no Actor: Hinge->GetOwner() is the Actor it's on, and GetOwner<" STR_FMT ">() that as one, or nullptr", STR_ARG(to->of->name));
            else if (from->of->modifier) NOTE(l, "a Nav Modifier is no Actor: Modifier->GetOwner() is the Actor it's on, and GetOwner<" STR_FMT ">() that as one, or nullptr", STR_ARG(to->of->name));
            else if (to->of->modifier) NOTE(l, "name the Actor's Nav Modifier, as Door->Modifier, or take its first: Door->FindComponentByClass<UNavModifierComponent>()");
            else if (from->of->smart) NOTE(l, "a smart link is no Actor: Link->GetOwner() is the Actor it's on, and GetOwner<" STR_FMT ">() that as one, or nullptr", STR_ARG(to->of->name));
            else if (to->of->smart) NOTE(l, "a Nav Link Proxy's is Gate->GetSmartLinkComp(), and another Actor's first is Ledge->FindComponentByClass<UNavLinkCustomComponent>()");
            else if (from->of->scene && to->of->collider) NOTE(l, "give the UPROPERTY that names the component its own class: UPROPERTY() UBoxComponent* Shield;");
            else if (from->of->collider || from->of->scene) NOTE(l, "a component is no Actor: Shield->GetOwner() is the Actor it's on, and GetOwner<" STR_FMT ">() that as one, or nullptr", STR_ARG(to->of->name));
            else if (to->of->collider || to->of->scene) NOTE(l, "name the Actor's component, as Door->Shield");
            else if (to->of->wheel) NOTE(l, "name the Actor's wheel, as Car->FrontLeft, or take its first: Car->FindComponentByClass<UPurrWheelComponent>()");
            else if (to->of->constraint) NOTE(l, "name the Actor's constraint, as Door->Hinge");
            else if (from->of->face && !to->of->component) NOTE(l, "write Cast<" STR_FMT ">(...), which is nullptr where it's another class", STR_ARG(to->of->name));
            else NOTE(l, "write Cast<" STR_FMT ">(...), which is nullptr for another class", STR_ARG(to->of->name));
        }
        return v.s;
    }
    if (from->kind == K_ASSET && to->kind == K_ASSET) {
        if (is_a(from->of, to->of)) return v.s;
        SAY(l, at, "PUE0005: a " STR_FMT "* isn't a " STR_FMT "*", STR_ARG(type_shown(from->of)), STR_ARG(type_shown(to->of)));
        if (is_a(to->of, from->of)) NOTE(l, to->of->row_of ? "ask the table for one: FindRow<" STR_FMT ">(...), which is nullptr where its rows aren't" : "write Cast<" STR_FMT ">(...), which is nullptr for another class", STR_ARG(type_shown(to->of)));
        return v.s;
    }
    if (from->kind == K_CLASS && to->kind == K_CLASS) {
        if (v.is_constant && is_a(from->of, to->of)) return v.s; // A class by its name
        SAY(l, at, "PUE0005: this is " STR_FMT ", and " STR_FMT " goes here", STR_ARG(from->name), STR_ARG(to->name));
        NOTE(l, "%s", is_a(from->of, to->of) ? text("declare it " STR_FMT " too", STR_ARG(to->name)) : text(STR_FMT " doesn't derive from " STR_FMT, STR_ARG(from->of->name), STR_ARG(to->of->name)));
        return v.s;
    }
    if (from->kind == K_NULL && (to->kind == K_OBJECT || to->kind == K_CLASS || to->kind == K_ASSET || to->kind == K_PLAYER)) return "default";
    if (from->kind == K_NULL && is_area(to)) return "0";
    if (to->kind == K_BOOL) {
        if (is_area(from)) return text("%s != 0", wrap(v));
        if (from->kind == K_FOUND) return v.s;
        if (from->kind == K_STRING && is_literal(v)) return "true"; // TEXT("Red"), a pointer in C++
        if (number(from)) return text("%s != 0", wrap(v));
        if (from->kind == K_OBJECT || from->kind == K_CLASS || from->kind == K_ASSET || from->kind == K_BODY || from->kind == K_ANIMATOR) return exists(l, v);
    }
    if (from->kind == K_CHAR && to->kind == K_BYTE) return text("byte(int(%s))", v.s);
    if (from->kind == K_BYTE && to->kind == K_CHAR) return text("char(%s)", v.s);
    if (from->kind == K_CHAR && to->kind == K_INT && !v.compound) return text("int(%s)", v.s); // Else what writes it writes the character
    if (number(from) && number(to)) {
        if (to->kind == K_FLOAT && v.exact) return single(v.s);
        if (to->kind > from->kind && !(from->kind == K_LONG && to->kind == K_FLOAT)) return v.s;
        return text("%s(%s)", type_name(l, to, at), v.s);
    }
    if (from->kind == K_BOOL && number(to)) return text("%s(%s ? 1 : 0)", to->kind == K_BYTE ? "byte" : "", wrap(v)); // Purr puts no int in a byte
    if (from->kind == K_TURN && to->kind == K_QUAT) return quat_of(l, v);
    char *own;
    if ((from->kind == K_STRUCT || to->kind == K_STRUCT) && converted(l, v, to, at, &own)) return own;
    SAY(l, at, "PUE0005: this is " STR_FMT ", and " STR_FMT " goes here", STR_ARG(said_name(from)), STR_ARG(said_name(to)));
    if (is_fname(to) && number(from)) NOTE(l, "write FName(*FString::Printf(TEXT(\"Team%%d\"), ...))");
    else if (to->kind == K_STRUCT && str_eq_c(to->name, "FColor") && str_eq_c(from->name, "FLinearColor")) NOTE(l, "write Color.ToFColor(true), or QuantizeRound() for one that isn't shown");
    else if (to->kind == K_STRING && from->kind == K_CHAR) NOTE(l, "write FString::Chr(...)");
    else if (is_mask(to) && number(from)) NOTE(l, "%s", mask_note(to));
    else if (to->kind == K_STRING && number(from)) NOTE(l, "%s", from->kind >= K_FLOAT ? "write FString::Printf(TEXT(\"%.2f\"), ...) or FString::SanitizeFloat(...)" : "write FString::Printf(TEXT(\"%d\"), ...) or FString::FromInt(...)");
    if (to->kind == K_CHAR && from->kind == K_STRING) NOTE(l, "write one character as TEXT('a'), or a text's first as Text[0]");
    if (is_area(from) && number(to)) NOTE(l, "its bit of an AreaMask is FMatchNavigation::MaskOf(...)");
    else if (is_area(to)) NOTE(l, "write the area's class: UNavArea_Null::StaticClass() for a hole");
    else if (from->kind == K_ENUM && number(to)) NOTE(l, "write static_cast<int32>(...)");
    return v.s;
}

// ---------------------------------------------------------------------------
// Code

// Whether simulated code can't hold a `t`. A class's UPROPERTY of one, as a component Unreal keeps, is this machine's.
static bool unheld(const type *t)
{
    if (is_input(t)) return true; // This machine's, which fills and sends it
    if (t->kind == K_OBJECT && t->of && (t->of->constraint || t->of->collider || t->of->scene || t->of->modifier || t->of->smart)) return !t->of->used; // Which a game whose code uses none has no need of
    if (t->kind == K_MAP) return !keys(t->key) || unheld(t->item);
    if (t->kind == K_SET) return !keys(t->item);
    return t->kind == K_LIST ? unheld(t->item) : t->kind == K_PAIR || t->kind == K_BAD || t->kind == K_BODY || t->kind == K_ANIMATOR || t->kind == K_TIMERS || t->kind == K_AUTO || t->kind == K_VOID;
}

// ...as it's an object of Unreal's: a light, a sound's component, a widget
static bool unreals(const type *t)
{
    return t->kind == K_BAD && t->name.len > 1 && t->name.ptr[0] == 'U' && isupper((unsigned char)t->name.ptr[1]);
}

// Whether a `t` has an FTimerHandle in it
static bool holds_timer(const type *t)
{
    if (t->kind == K_LIST || t->kind == K_MAP) return holds_timer(t->item);
    for (int i = 0; t->kind == K_STRUCT && i < t->of->fields.count; i++)
        if (!t->of->fields.items[i].constant && holds_timer(t->of->fields.items[i].type)) return true;
    return t->kind == K_TIMER;
}

static void reads_row(lowering *l, needs *n, const row_read one)
{
    for (int i = 0; i < n->rows.count; i++) {
        row_read *had = &n->rows.items[i];
        if (had->every != one.every || had->of != one.of) continue;
        if (!had->only_has || one.only_has) return;
        had->only_has = false;
        l->grew = true;
        return;
    }
    vec_push(n->rows, one);
    l->grew = true;
}

static bool is_changed(const lowering *l, int slot);

// The query of each loop a line is in binds what it reads at the loop's row (other)
static void binds(lowering *l, const char *s)
{
    needs *n = &l->m->needs;
    for (int i = 0; i < l->locals.count; i++) {
        const local *v = &l->locals.items[i];
        if (!v->row || is_changed(l, v->slot)) continue;
        for (const char *at = s; (at = strstr(at, v->row)) != NULL;) {
            at += strlen(v->row);
            if (strncmp(at, ".purr", 5) != 0) continue;
            at += 5;
            decl *of = v->every;
            while (of && !str_eq(of->name, (str){at, (int)strcspn(at, " .,;)}\x01")})) of = of->parent;
            reads_row(l, n, (row_read){.every = v->every, .of = of}); // No class of its: "Where", its place
        }
    }
}

static void put(lowering *l, const loc at, const char *fmt, ...)
{
    va_list args, again;
    va_start(args, fmt);
    va_copy(again, args);
    const int n = vsnprintf(NULL, 0, fmt, args);
    char *s = arena_alloc((size_t)n + 1);
    vsnprintf(s, (size_t)n + 1, fmt, again);
    va_end(again);
    va_end(args);
    l->puts++;
    if (l->m) binds(l, s);
    // What purr adds between the C++'s own says so, or it would go with the C++ before it
    const bool adds = !at.line && l->mapped && !l->depth && *s && !strchr("{}", *s);
    if (at.line) sb_printf(&l->map, "%d\t%s\t%d\t%d\n", l->out.line, diag_source(at.file)->path, at.line, at.col);
    else if (adds) sb_printf(&l->map, "%d\t\t0\t0\n", l->out.line);
    l->mapped = at.line || (l->mapped && !adds);
    for (int i = 0; i < l->depth; i++) sb_put(&l->out, "    ");
    sb_put(&l->out, s);
    sb_put(&l->out, "\n");
}

// A class as its author calls it: a Blueprint's, whose C++ the editor writes and says so in its first line, by its asset
static const char *said_class(const decl *d)
{
    static const char from[] = "Generated from the Blueprint ";
    const char *text_of = diag_source(d->at.file)->text;
    const char *end = text_of + strcspn(text_of, "\n"), *asset = strstr(text_of, from);
    if (!asset || asset > end) return str_to_cstr(d->name);
    asset += sizeof from - 1;
    const char *past = strstr(asset, " by the ");
    if (!past || past > end) return str_to_cstr(d->name);
    const char *name = asset; // /Game/Heroes/BP_Hero.BP_Hero
    for (const char *p = asset; p < past; p++)
        if (*p == '/') name = p + 1;
    const char *dot = memchr(name, '.', (size_t)(past - name));
    return text("%.*s", (int)((dot ? dot : past) - name), name);
}

// What C++ calls the match's `purr`, a function of `d`'s, for what purr says of it
static void say_name(lowering *l, const loc at, const char *purr, const decl *d, const char *name)
{
    if (at.line) sb_printf(&l->names, "name\t%s\t%s::%s\t%s\t%d\t%d\n", purr, said_class(d), name, diag_source(at.file)->path, at.line, at.col);
}

// ...`m`'s. A behavior tree's Brain_Run is Brain.Run in the C++
static void say_method(lowering *l, const method *m, const char *purr)
{
    char *name = str_to_cstr(m->name);
    if (m->tree) *strrchr(name, '_') = '.';
    say_name(l, m->at, purr, m->owner, name);
}

// Where lines were put up to now: what's put after it can be taken back, and put elsewhere
typedef struct since {
    size_t out, map, nested;
    int line;
} since;

typedef struct taken {
    char *out, *map;
    size_t nested;
    int line;
} taken;

static since put_so_far(const lowering *l)
{
    return (since){l->out.len, l->map.len, l->nested, l->out.line};
}

static bool put_any(const lowering *l, const since had)
{
    return l->out.len != had.out;
}

static taken take_back(lowering *l, const since had)
{
    const taken its = {text("%s", put_any(l, had) ? l->out.data + had.out : ""), text("%s", l->map.len != had.map ? l->map.data + had.map : ""), l->nested - had.nested, had.line};
    l->out.len = had.out;
    l->map.len = had.map;
    l->nested = had.nested;
    l->out.line = had.line;
    if (l->out.data) l->out.data[l->out.len] = '\0';
    if (l->map.data) l->map.data[l->map.len] = '\0';
    return its;
}

static void put_back(lowering *l, const taken its)
{
    const int more = l->out.line - its.line;
    for (const char *at = its.map; *at;) { // Each begins with its line there
        char *rest;
        const long line = strtol(at, &rest, 10);
        const char *end = strchr(rest, '\n') + 1;
        sb_printf(&l->map, "%ld%.*s", line + more, (int)(end - rest), rest);
        at = end;
    }
    sb_put(&l->out, its.out);
    l->nested += its.nested;
}

// ---------------------------------------------------------------------------
// No line is lost: each statement of a body that is written ends as Purr, as an error, or as nothing for a reason said
// here. One that ends as none of them is marked DIAG_LOST, which purrc makes an error of at its line, for every front end

static bool op(const expr *e, const char *what);
#include "effects.inc"

// Why the statement being written gives no line of its own
static void because(lowering *l, const char *why)
{
    l->because = true;
    if (l->statement && l->statement->kind == S_EXPR) came(l, l->statement->e);
    if (l->said && !l->again && l->statement) {
        const loc at = l->statement->at;
        sb_printf(&l->reasons, "nothing\t%s\t%d\t%d\t%s\n", diag_source(at.file)->path, at.line, at.col, why);
    }
}

static void settle(const lowering *l, const stmt *s)
{
    ((stmt *)(uintptr_t)s)->settled = l->writing;
}

// ...why `s` isn't written at all, which is said where it's left out. `whole`: nor is anything in it
static void left_out(lowering *l, const stmt *s, const char *why, const bool whole)
{
    const stmt *const was = l->statement;
    const bool had = l->because;
    l->statement = s;
    because(l, why);
    l->statement = was;
    l->because = had;
    settle(l, s);
    if (whole) ((stmt *)(uintptr_t)s)->left = l->writing;
}

typedef struct outcome {
    const stmt *around;
    size_t out, nested;
    bool because, lost;
} outcome;

static outcome begin_stmt(lowering *l, const stmt *s)
{
    const outcome had = {l->statement, l->out.len, l->nested, l->because, l->lost};
    l->statement = s;
    l->nested = 0;
    l->because = l->lost = false;
    settle(l, s);
    return had;
}

static void end_stmt(lowering *l, const stmt *s, const outcome had)
{
    const bool wrote = l->out.len > had.out + l->nested;
    if (l->said && (l->lost || !(wrote || l->because))) {
        put(l, s->at, DIAG_LOST);
        ((stmt *)(uintptr_t)s)->excused = l->writing;
    }
    l->nested = had.nested + (l->out.len - had.out);
    l->statement = had.around;
    l->because = had.because;
    l->lost = had.lost || (l->lost && !l->said);
}

static void mark_lost_in(lowering *l, const expr *e);

// Marks the statements of `s`, one of a body just written, that nothing wrote or left out, and holds what is in the others to
// account
static void mark_lost(lowering *l, const stmt *s)
{
    if (!s || s->left == l->writing) return;
    const bool part = s->kind == S_BLOCK || s->kind == S_CASE || s->kind == S_DEFAULT || s->kind == S_EMPTY;
    if (!part && s->settled != l->writing) {
        put(l, s->at, DIAG_LOST);
        return;
    }
    for (int i = 0; i < s->list.count; i++) mark_lost(l, s->list.items[i]);
    if (s->excused != l->writing) { // What is in a line that is lost isn't said again
        const expr *const lines[] = {s->e, s->step, s->init ? s->init->e : NULL};
        for (size_t i = 0; i < sizeof lines / sizeof *lines; i++) {
            owe_in(l, lines[i]);
            if (s->kind != S_LOCAL || !lines[i] || lines[i]->kind != E_LAMBDA) mark_lost_in(l, lines[i]); // One a local keeps runs where it's called
        }
    }
    mark_lost(l, s->body);
    mark_lost(l, s->other);
}

static void lower_list(lowering *l, const stmt *block);

// Writes the lines of `code`, a lambda's, held to account by themselves: all of them are to be there each time they're written
static void lower_lambda(lowering *l, const method *code)
{
    const int around = l->writing;
    l->writing = ++l->writings;
    lower_list(l, code->body);
    if (l->said) mark_lost(l, code->body);
    l->writing = around;
    if (l->said) settle(l, code->body);
}

// ...and those of the lambdas in `e` that nothing wrote
static void mark_lost_in(lowering *l, const expr *e)
{
    if (!e) return;
    if (e->kind == E_LAMBDA && e->code && e->code->body->settled != l->writing) mark_lost(l, e->code->body);
    mark_lost_in(l, e->a);
    mark_lost_in(l, e->b);
    mark_lost_in(l, e->c);
    for (int i = 0; i < e->args.count; i++) mark_lost_in(l, e->args.items[i]);
}

static const char another_name[] = "it's another name of what is there, which is written where it's read";
static const char keeps_room[] = "the match keeps room for what it holds by itself";
static void room_asked(lowering *l, const expr *call);

// What a Blueprint's graph is written as where a node of it gave no C++ and no error (PurrGraphWriter.cpp): a line that is lost
#define LEFT_OUT "PURR_LEFT_OUT"
static const char in_the_spawn[] = "it's part of the Spawn before it";
static const char in_the_line[] = "it's written in the line its lambda is given to";
static const char ends_there[] = "its lambda ends there anyway";

// `v` as an interpolation holds it, where a : would start a format
static const char *hole_of(const value v)
{
    return v.compound || strchr(v.s, ':') ? text("(%s)", v.s) : v.s;
}

static const char *placed(const lowering *l, const char *line); // places.inc

// `&` first: a line only of a match where something is attached, `|`: only of one where nothing is. `+` and `-` the same
// of one whose capsules push, `^` of one whose code turns collision components off and on, `%` of one whose code
// sizes one, `~` of one with animators, `@` of one that gives an Actor or a component another scale, `!` of one that doesn't,
// `#` of one with bodies, `*` of one where something cuts the NavMeshes, and `$` of one whose code changes what an Actor is
// attached to and keeps its place on it, `?` of one whose code doesn't
static void put_lines(lowering *l, const char *const *lines, const size_t count)
{
    for (size_t i = 0; i < count; i++) {
        const char *line = lines[i];
        bool has = true;
        for (; *line && strchr("&|+-^~%@!#*$?", *line); line++) {
            switch (*line) {
            case '&': has &= l->attaches; break;
            case '$': has &= l->relinks; break;
            case '?': has &= !l->relinks; break;
            case '|': has &= !l->attaches; break;
            case '+': has &= l->uses_shoves; break;
            case '-': has &= !l->uses_shoves; break;
            case '^': has &= l->collider->used; break;
            case '%': has &= l->sizes; break;
            case '@': has &= l->resizes; break;
            case '!': has &= !l->resizes; break;
            case '#': has &= l->physics; break;
            case '*': has &= l->obstacles; break;
            default: has &= l->animator; break;
            }
        }
        if (has) put(l, (loc){0}, "%s", placed(l, line));
    }
}

#define PUT_LINES(l, lines) put_lines(l, lines, sizeof lines / sizeof *(lines))

static value lower_expr(lowering *l, const expr *e);
static state_machine *machine_named(const lowering *l, const decl *d, str name);
static behavior_tree *tree_named(const lowering *l, const decl *d, str name);
static bool any_tree(const lowering *l, str name);
static behavior_tree *tree_of(const lowering *l, const expr *e);
static value tree_held(lowering *l, loc at, str name);
static value tree_call(lowering *l, const expr *call, const behavior_tree *tree, str n);
static const tok *past_argument(const tok *t);
static void put_tree_body(lowering *l, const method *m);

typedef struct wanted wanted; // animator.inc
static char *name_value(lowering *l, const expr *e, const wanted *w);
static const field *word_of(const lowering *l, const expr *e);
static value word_value(lowering *l, const expr *e, const field *f);
static bool is_word(const type *t);

static value made(char *s, const type *t)
{
    return (value){.s = s, .type = t};
}

// `v` made a `to`, which is still of several parts where it was: float(A + B)
static value turned(lowering *l, const value v, const type *to, const loc at)
{
    char *const s = as(l, v, to, at);
    int depth = 0;
    bool compound = s == v.s && v.compound;
    for (const char *c = s == v.s ? "" : s; *c && !compound; c++) {
        if (*c == '"') break;
        depth += (*c == '(' || *c == '[' || *c == '{') - (*c == ')' || *c == ']' || *c == '}');
        compound = *c == ' ' && !depth; // Count != 0
    }
    return (value){.s = s, .type = to, .compound = compound};
}

// ...and one to Purr as well, which widens a number only as it's kept: float(Hp) / MaxHp is no division of ints
static value widened(lowering *l, const value v, const type *to, const loc at)
{
    const value is = turned(l, v, to, at);
    if (!number(to) || (is.s != v.s && v.type->kind != K_BOOL) || to->kind == (v.type->kind == K_BOOL ? K_INT : v.type->kind)) return is;
    value one = made(text("%s(%s)", type_name(l, to, at), is.s), to);
    one.is_constant = v.is_constant;
    return one;
}

// `e` where a `to` goes: {1, 2} is one of those
static value lower_for(lowering *l, const expr *e, const type *to)
{
    if (e->kind != E_MAKE || e->type) return lower_expr(l, e);
    expr typed = *e;
    typed.type = to;
    typed.placed = true;
    return lower_expr(l, &typed);
}

static value lower_as(lowering *l, const expr *e, const type *to)
{
    if (to->kind == K_NAME) return made(name_value(l, e, NULL), to);
    return turned(l, lower_for(l, e, to), to, e->at);
}

static char *arg(lowering *l, const expr *call, const int i, const type *to)
{
    return lower_as(l, call->args.items[i], to).s;
}

static bool takes(lowering *l, const expr *call, const int least, const int most)
{
    if (call->args.count >= least && call->args.count <= most) return true;
    if (least == most) SAY(l, call->at, "PUE0005: it takes %d value%s, not %d", least, least == 1 ? "" : "s", call->args.count);
    else SAY(l, call->at, "PUE0005: it takes %d to %d values, not %d", least, most, call->args.count);
    return false;
}

static void changes(lowering *l, const int slot)
{
    if (!l->m) return;
    while (l->m->changed.count <= slot) vec_push(l->m->changed, false);
    if (l->m->changed.items[slot]) return;
    l->m->changed.items[slot] = true;
    gains(l);
    // A loop's variable that is another from here on is read by its entity: what's bound at a loop's row is found again
    for (int i = 0; i < l->locals.count; i++) {
        if (l->locals.items[i].slot != slot || !l->locals.items[i].row) continue;
        for (int k = 0; k < l->prog.decls.count; k++)
            for (int j = 0; j < l->prog.decls.items[k]->methods.count; j++) l->prog.decls.items[k]->methods.items[j]->needs.rows.count = 0;
    }
}

static bool is_changed(const lowering *l, const int slot)
{
    return l->m && slot < l->m->changed.count && l->m->changed.items[slot];
}

// The FindAll loop whose own entity `e` is, NULL for any other
static const local *loop_at(const lowering *l, const char *e)
{
    for (int i = l->locals.count - 1; e && i >= 0; i--) {
        const local *v = &l->locals.items[i];
        if (strcmp(v->out, e) == 0) return v->row && !is_changed(l, v->slot) ? v : NULL;
    }
    return NULL;
}

// Another entity's component of `d`, or its Transform (NULL), to read. A loop through its class has it at its row, where
// World.Get finds the entity again. Only what every entity of the class has: a component's class may be missing
static char *other(lowering *l, const decl *d, const char *e)
{
    const local *at = loop_at(l, e);
    if (at && (!d || is_a(at->every, d))) return d ? text("%s.purr" STR_FMT, at->row, STR_ARG(d->name)) : text("%s.purrWhere", at->row);
    return d ? text("%s.Get<%s>(%s)", world(l, false), part_name(d), e) : text("%s.Get<Transform>(%s)", world(l, false), e);
}

// The query a loop through every `d` goes through, with what's read at its rows
static char *query_of(const needs *n, const decl *d)
{
    sb out = {0};
    bool own = false;
    for (int i = 0; i < n->rows.count; i++) {
        const row_read r = n->rows.items[i];
        if (r.every != d) continue;
        if (r.only_has && r.of == d) continue;
        sb_put(&out, out.len ? ", " : "");
        if (r.only_has) sb_printf(&out, "with %s", r.of ? part_name(r.of) : "Transform");
        else if (r.of) sb_printf(&out, "%s purr" STR_FMT, part_name(r.of), STR_ARG(r.of->name));
        else sb_put(&out, "Transform purrWhere");
        own = own || (r.of == d && !r.only_has);
    }
    if (own) return text("query (%s) every" STR_FMT, out.data, STR_ARG(d->name));
    return text("query (with %s%s%s) every" STR_FMT, part_name(d), out.len ? ", " : "", out.len ? out.data : "", STR_ARG(d->name));
}

// A name of the project's where Purr declares it, or a member's in { }: one of Purr's words is '@system'.
// After a '.', and to whoever asks the match's schema, it's the name as it is.
static char *safe(const str name)
{
    return lex_is_keyword(name) ? text("@" STR_FMT, STR_ARG(name)) : str_to_cstr(name);
}

// ...and a local's, which stands beside what Purr has built in (a local 'float3' would hide it) and the Actor itself
static char *safe_local(const str name)
{
    const bool ours = str_starts_with_c(name, "purr") && !str_starts_with_c(name, CPP_UNUSED) && !str_eq_c(name, "purrBase"); // purrMe, purrWorld: what the lowering names
    return ours || str_eq_c(name, "self") || is_language_name(name) ? text(STR_FMT "_", STR_ARG(name)) : safe(name);
}

// A member's name there: a package's own (geometry.inc), or as the project has it
static const char *purr_of(const field *f)
{
    return f->purr ? f->purr : str_to_cstr(f->name);
}

static const local *find_local(const lowering *l, const str name)
{
    for (int i = l->locals.count - 1; i >= 0; i--)
        if (!l->locals.items[i].hidden && str_eq(l->locals.items[i].name, name)) return &l->locals.items[i];
    return NULL;
}

static local *add_local(lowering *l, const str name, const type *t)
{
    char *out = safe_local(name);
    for (int i = 0; i < l->locals.count; i++)
        if (strcmp(l->locals.items[i].out, out) == 0) out = text("%s_%d", out, ++l->made); // Purr has one of a name at a time
    const local v = {.name = name, .out = out, .type = t, .slot = l->slots++};
    vec_push(l->locals, v);
    return &l->locals.items[l->locals.count - 1];
}

static bool shows(lowering *l, loc at, str name, bool bare);
static bool says_shows(lowering *l, loc at, method *m);
static const field *plain_of(const decl *d, str name);

static bool says_unshared(lowering *l, const decl *d, str n, loc at);

// What one of the plugin's own components has to call, where a line names what it hasn't
static void note_calls(const decl *d)
{
    sb all = {0};
    int left = 0;
    for (int i = 0; i < d->methods.count; i++) left += d->methods.items[i]->is_function;
    for (int i = 0; i < d->methods.count; i++) {
        const method *m = d->methods.items[i];
        if (m->is_function) sb_printf(&all, "%s" STR_FMT, !all.len ? "" : left == 1 ? " and " : ", ", STR_ARG(m->name)), left--;
    }
    if (all.len) diag_note("a " STR_FMT " has %s", STR_ARG(d->name), all.data);
}

static const char *unreal_only(const str name)
{
    static const char walks_by_path[] = "the match walks an Actor by its UPurrPathFollowing, which has an AI Controller's names, beside its UPurrCharacterMovement: Path->MoveToActor(Target, 150)";
    static const struct {
        const char *name, *instead;
    } known[] = {
        {"GetWorld", "spawn with Match::Spawn<AClass>(Location), and read time from Match::DeltaTime(), Match::Time() and Match::Tick()"},
        {"SpawnActor", "write Match::Spawn<AClass>(Location)"},
        {"GEngine", "UE_LOG(LogTemp, Log, TEXT(\"...\")) logs from the match. A message on this machine's screen is written from Tick, or from a VIEW_CALL the match calls"},
        {"sizeof", "how many bytes something takes isn't the match's to ask: a TArray's Num() says how many it has"},
        {"GWorld", "spawn with Match::Spawn<AClass>(Location), and read time from Match::DeltaTime(), Match::Time() and Match::Tick()"},
        {"SetGlobalTimeDilation", "write Match::SetTimeScale(0.5f), the match's own scale, the same on every machine: 0 pauses it and 1 is its normal speed"},
        {"SetGamePaused", "write Match::SetTimeScale(0), which pauses the match on every machine, and Match::SetTimeScale(1) to go on"},
        {"GetWorldDeltaSeconds", "write Match::DeltaTime()"},
        {"AttachToComponent", "the match attaches Actors to Actors: AttachToActor(Hero, FAttachmentTransformRules::KeepRelativeTransform). A mesh shown in a hand is attached there in Tick, on this machine alone"},
        {"DetachRootComponentFromParent", "write DetachFromActor(FDetachmentTransformRules::KeepWorldTransform)"},
        {"GetDeltaSeconds", "write Match::DeltaTime()"},
        {"GetTimeSeconds", "write Match::Time()"},
        {"EndGame", "write Match::Finish(), which ends the match for everyone"},
        {"EndMatch", "write Match::Finish(), which ends the match for everyone"},
        {"KickPlayer", "the machine that runs the match sends players out, in its own code: send an event, and call UPurrMatch's KickPlayer in the ON(AVote, Local) method that hears it, where IsServer() says so"},
        {"BanPlayer", "the machine that runs the match sends players out, in its own code: send an event, and call UPurrMatch's BanPlayer in the ON(AVote, Local) method that hears it, where IsServer() says so"},
        {"SendPacket", "every machine runs this code, so each would send one. Match::Send says an event on every machine, and none gets lost. A packet is this machine's own: send it from Tick, BeginPlay or an ON(AShot, Local) method"},
        {"HasAuthority", "every machine runs this code, and the server's is what counts: write what happens, with no branch for the server"},
        {"GetLocalRole", "every machine runs this code, and the server's is what counts: write what happens, with no branch for the server"},
        {"GetNetMode", "every machine runs this code, and the server's is what counts: write what happens, with no branch for the server"},
        {"IsLocallyControlled", "SIMULATE(WithOwner) runs a method for Actors a player owns. IsOwner() says whether it's this machine's player's, which Tick may ask"},
        {"SetReplicates", "take it off: every machine has the match by itself"},
        {"ForceNetUpdate", "take it off: what changes is sent by itself, that tick"},
        {"GetWorldTimerManager", "call what you want of it here: GetWorldTimerManager().SetTimer(Handle, this, &AGun::Reloaded, 1.5f)"},
        {"GetTimerManager", "call what you want of it here: GetWorldTimerManager().SetTimer(Handle, this, &AGun::Reloaded, 1.5f)"},
        {"IsOwner", "SIMULATE(WithOwner) runs a method for Actors a player owns. IsOwner() says who this machine is, which Tick may ask"},
        {"GetOwner", "write OwnerId, the player this Actor is owned by"},
        {"View", "C++ can't run a lambda of a method the match runs. Give the lines a method, VIEW_CALL() UFUNCTION() void PlayHit(int32 Amount), and call it here"},
        {"GetAnimInstance", "the match plays the Actor's Animation Blueprint by its UPurrAnimatorComponent: Animator->SetFloat(TEXT(\"Speed\"), Speed) sets a variable of it"},
        {"PlayAnimMontage", "the match plays the Animation Blueprint's states, by the Actor's UPurrAnimatorComponent: Animator->Play(TEXT(\"Attack\")) or Animator->SetTrigger(TEXT(\"Attack\"))"},
        {"PlaySound", "play it in a method of this class marked VIEW_CALL() UFUNCTION(), and call that here: it runs on each machine, after the tick"},
        {"SetInput", "this machine sets its player's input, in Tick or where a device is read: Session::SetInput(Aim). Simulated code takes it: void Move(const FAim& In)"},
        {"AddMovementInput", "move the Actor with AddActorWorldOffset, by what Input says"},
        {"MoveToActor", walks_by_path}, {"MoveToLocation", walks_by_path}, {"SimpleMoveToActor", walks_by_path}, {"SimpleMoveToLocation", walks_by_path}, {"GetAIController", walks_by_path},
        {"IsValid", "write IsValid(Pointer)"},
        {"AsNumber", "FText writes in the machine's own language. Write FString::FormatAsNumber(Points), or FString::Printf(TEXT(\"%.2f\"), Speed)"},
        {"AsPercent", "FText writes in the machine's own language. Write FString::Printf(TEXT(\"%.0f%%\"), Share * 100)"},
        {"Now", "each machine's clock is its own. The match's is Match::Time(), in seconds, and Match::Tick()"},
        {"UtcNow", "each machine's clock is its own. The match's is Match::Time(), in seconds, and Match::Tick()"},
        {"LoadGameFromSlot", "what this machine saved is its own: load it in BeginPlay, into a field with no UPROPERTY, and send what the match should have as a COMMAND"},
        {"DoesSaveGameExist", "what this machine saved is its own: load it in BeginPlay, into a field with no UPROPERTY, and send what the match should have as a COMMAND"},
        {"SaveGameToSlot", "this machine saves in its own code: in Tick, or in an ON(..., Local) method, which reads the match's fields"},
        {"AsyncSaveGameToSlot", "this machine saves in its own code: in Tick, or in an ON(..., Local) method, which reads the match's fields"},
        {"Rand", "write Match::RandRange(0, 9), which every machine rolls the same"},
        {"RandRange", "write Match::RandRange(0, 9), or Match::FRandRange(0, 1) for a number between, which every machine rolls the same"},
        {"FRandRange", "write Match::FRandRange(0, 1), which every machine rolls the same"},
        {"FRand", "write Match::FRand(), which every machine rolls the same"},
        {"VRand", "write Match::VRand(), which every machine rolls the same"},
        {"MakeRandomColor", "write FLinearColor::MakeFromHSV8(Match::RandRange(0, 255), 255, 255), whose hue every machine rolls the same"},
        {"MakeRandomSeededColor", "write FLinearColor::IntToDistinctColor(Seed), or FLinearColor::MakeFromHSV8(Match::RandRange(0, 255), 255, 255), whose hue every machine rolls the same"},
        {"LinearColor_SetRandomHue", "write FLinearColor::MakeFromHSV8(Match::RandRange(0, 255), 255, 255), whose hue every machine rolls the same"},
    };
    for (size_t i = 0; i < sizeof known / sizeof *known; i++)
        if (str_eq_c(name, known[i].name)) return known[i].instead;
    return links_instead(name) ? links_instead(name) : avoids_instead(name);
}

// ...of the method being written. One marked SHOULD_PREDICT is told whose machine asks
static const char *instead_here(const lowering *l, const str name)
{
    static const char *const mine[] = {"IsOwner", "IsLocallyControlled", "HasAuthority", "GetLocalRole", "GetNetMode", "GetController", "GetPlayerController", "GetFirstPlayerController"};
    for (size_t i = 0; l->m && l->m->mark == M_PREDICT && l->m->params.count && i < sizeof mine / sizeof *mine; i++)
        if (str_eq_c(name, mine[i])) return text(STR_FMT " is the player whose machine asks: OwnerId == " STR_FMT " is true on the owner's", STR_ARG(l->m->params.items[0].name), STR_ARG(l->m->params.items[0].name));
    return unreal_only(name);
}

static bool plain(const type *t);

static value lower_constant(lowering *l, decl *d, const field *f, const char *name)
{
    use(l, d);
    if (!f->named) ((field *)(uintptr_t)f)->named = l->grew = true;
    value v = made((char *)(uintptr_t)name, f->type);
    v.simple = true;
    if (f->type->kind == K_LIST && !plain(f->type->item)) {
        v = made(text("%s_All()", name), f->type);
        v.table = (char *)(uintptr_t)name;
    }
    return v;
}

// The constant of no class that `e` names: TopSpeed, or Combat::TopSpeed, a namespace's. Its own file's and its own
// namespace's before another's, and never another .cpp's where there's one it can see. NULL for none
static decl *lone_constant(const lowering *l, const expr *e)
{
    decl *best = NULL;
    int most = -1;
    const namesakes *const has = cpp_named(&l->prog, e->name);
    for (int i = 0; i < has->decls.count; i++) {
        decl *d = has->decls.items[i];
        if (d->kind != D_CONST || d->kept) continue;
        const int more = d->within.len - e->scope.len; // Swords::Reach is Combat::Swords::Reach
        if (e->kind == E_SCOPE && (more < 0 || !str_eq((str){d->within.ptr + more, e->scope.len}, e->scope) || (more && d->within.ptr[more - 1] != ':'))) continue;
        const bool here = d->at.file == e->at.file, header = cpp_in_header(d->at);
        const decl *const from = !l->constant ? l->within : l->constant->kept ? l->constant->of : l->constant;
        const str in = from ? from->within : (str){0};
        const int near = str_eq(d->within, in) ? 3 : !d->within.len ? 2 : in.len > d->within.len && strncmp(in.ptr, d->within.ptr, (size_t)d->within.len) == 0 ? 2 : 1;
        const int score = (here || header ? 10 : 0) + near * 2 + here;
        if (score <= most) continue;
        most = score;
        best = d;
    }
    if (best) cpp_parse_decl((program *)(uintptr_t)&l->prog, best);
    return best;
}

// Its name in the Purr, which has no namespaces of its own: with it where another has the name, and by which it is of
// several that .cpp files each have, or functions
static char *lone_name(const lowering *l, const decl *d)
{
    int again = 1;
    bool alone = !cpp_find(&l->prog, d->name);
    const namesakes *const has = cpp_named(&l->prog, d->name);
    for (int i = 0; i < has->decls.count && has->decls.items[i] != d; i++) {
        const decl *had = has->decls.items[i];
        if (had->kind != D_CONST) continue;
        alone &= had->free;
        again += str_eq(had->within, d->within);
    }
    sb out = {0};
    for (int i = 0; !alone && i < d->within.len; i++)
        if (d->within.ptr[i] != ':') sb_putn(&out, d->within.ptr + i, 1);
        else if (d->within.ptr[i - 1] != ':') sb_put(&out, "_");
    return text("%s%s%s" STR_FMT "%s", d->kept ? "purrKept_" : "", out.data ? out.data : "", out.data ? "_" : "", STR_ARG(d->name), again > 1 ? text("__%d", again) : "");
}

static value lone_value(lowering *l, const expr *e, decl *d)
{
    if (d->global) {
        SAY(l, e->at, "PUE0002: " STR_FMT " is a variable of no Actor's, which the match hasn't: it isn't rolled back, so machines would differ", STR_ARG(e->name));
        NOTE(l, "make it a UPROPERTY of the Actor that keeps it, or constexpr where nothing changes it");
        return lost(l);
    }
    if (is_word(d->fields.items[0].type)) return word_value(l, e, &d->fields.items[0]);
    return lower_constant(l, d, &d->fields.items[0], lone_name(l, d));
}

// Whether `name`, or a local, is an Actor this tick's end makes: one spawned in this code, which hasn't waited since
static bool is_fresh(const lowering *l, const str name)
{
    for (int i = l->fresh.count - 1; i >= 0; i--)
        if (str_eq(l->fresh.items[i].name, name)) return l->fresh.items[i].at == l->waited;
    return false;
}

static bool made_now(const lowering *l, const local *v)
{
    return v && v->fresh && v->made_at == l->waited;
}

static bool is_chosen(const lowering *l, const str name)
{
    for (int i = 0; i < l->chosen.count; i++)
        if (str_eq(l->chosen.items[i], name)) return true;
    return false;
}

static void name_fresh(lowering *l, const str name, const bool chosen)
{
    vec_push(l->fresh, ((struct fresh_name){name, l->waited}));
    if (chosen) vec_push(l->chosen, name);
}

// FHitResult::BoneName, where the match has no animator: no trace of it meets a bone, and a hit keeps no name
static bool names_bone(const lowering *l, const decl *d, const field *f)
{
    return !(l->animator && l->physics) && str_eq_c(f->name, "BoneName") && str_eq_c(d->name, "FHitResult");
}

static const field *handle_in(lowering *l, const field *f);
static bool says_life_span(lowering *l, loc at, str n);
static bool whole_tags(lowering *l, const decl *d);
static value asset_member(lowering *l, value a, const expr *e);
static void say_asset(lowering *l, loc at);
static value asset_call(lowering *l, const expr *call, str n, const value *on);
static value asset_cast(lowering *l, loc at, value v, decl *d);
static value asset_name(lowering *l, value v, bool safely, loc at);
static bool makes_asset(lowering *l, const expr *call, str n);

static value lower_member(lowering *l, const expr *e);
static const str this_name = {" this", 5}; // No name of C++'s: what a method being written is called on, where that's no Actor of its own

// A member of this entity's, of its class or of a component's. No type where there's none of the name
static value own_field(lowering *l, const decl *d, const expr *e)
{
    const decl *of = NULL;
    const field *f = field_of(d, e->name, &of);
    if (!f || f->constant) return (value){0};
    if (f->type->kind == K_BODY || f->type->kind == K_ANIMATOR) return (value){.s = "", .type = f->type->kind == K_BODY ? &t_body : &t_animator, .simple = true};
    if (holds_constraint(f->type)) use_constraints(l);
    asks(l, f);
    if (unheld(f->type)) {
        if (unreals(f->type) && shows(l, e->at, e->name, false)) return lost(l);
        type_name(l, f->type, e->at);
        return lost(l);
    }
    if (is_part(f)) {
        use(l, f->type->of);
        return (value){.s = (char *)(uintptr_t)me(l), .type = f->type, .simple = true, .own = true};
    }
    reach_class(l, of, false);
    const bool mine = d == l->m->owner;
    return (value){.s = text("%s." STR_FMT, self_of(l, of), STR_ARG(f->name)), .type = f->type, .simple = true, .place = true, .of = of,
        .fresh = mine && is_fresh(l, f->name), .chosen = mine && is_chosen(l, f->name), .handle = handle_in(l, f)};
}

static bool *hide(lowering *l, int there); // lambdas.inc
static void unhide(lowering *l, int there, int had, const bool *was);

static value lower_name(lowering *l, const expr *e)
{
    const local *v = find_local(l, e->name);
    if (v && v->lambda) {
        SAY(l, e->at, "PUE0002: " STR_FMT " is a lambda, which is called, or handed to what asks one of each item", STR_ARG(e->name));
        return lost(l);
    }
    if (v && v->is) {
        value is = *v->is;
        if (!is.through) is.through = v->slot + 1;
        return is;
    }
    if (v) return (value){.s = v->out, .type = v->type, .simple = true, .place = !v->constant, .local = v, .fresh = made_now(l, v) || is_fresh(l, e->name), .chosen = v->chosen || is_chosen(l, e->name),
        .state = is_changed(l, v->slot) ? NULL : v->state};
    const decl *of_it = NULL;
    const field *const its = l->within ? field_of(l->within, e->name, &of_it) : NULL;
    if (its && its->constant && is_word(its->type)) return word_value(l, e, its);
    if (its && its->constant) return lower_constant(l, (decl *)(uintptr_t)of_it, its, text(STR_FMT "_" STR_FMT, STR_ARG(of_it->name), STR_ARG(its->name)));
    bool mine = its != NULL; // An asset's member with no UPROPERTY too, which asset_member says
    for (const decl *c = l->within && l->within->asset ? l->within : NULL; c; c = c->parent)
        for (int i = 0; i < c->plain.count; i++) mine |= str_eq(c->plain.items[i].name, e->name);
    if (find_local(l, this_name) && (mine || (l->within->simulated && str_eq_c(e->name, "OwnerId")))) {
        expr own = {.kind = E_NAME, .at = e->at, .name = this_name}, member = *e;
        member.kind = E_MEMBER;
        member.a = &own;
        return lower_member(l, &member);
    }
    if (l->m && !l->within && machine_named(l, l->m->owner, e->name)) {
        SAY(l, e->at, "PUE0012: " STR_FMT " is a state machine, which is called, not held: " STR_FMT ".Run(this), " STR_FMT ".Restart(this) or " STR_FMT ".TicksIn(this)",
            STR_ARG(e->name), STR_ARG(e->name), STR_ARG(e->name), STR_ARG(e->name));
        return lost(l);
    }
    if (l->m && !l->within && tree_named(l, l->m->owner, e->name)) return tree_held(l, e->at, e->name);
    for (const decl *k = l->constant ? l->constant->before : NULL; k; k = k->before)
        if (str_eq(k->name, e->name)) {
            cpp_parse_decl(&l->prog, (decl *)(uintptr_t)k);
            return lone_value(l, e, (decl *)(uintptr_t)k);
        }
    for (const decl *c = l->m ? NULL : l->in; c; c = c->parent)
        for (int i = 0; i < c->fields.count; i++)
            if (c->fields.items[i].constant && str_eq(c->fields.items[i].name, e->name))
                return lower_constant(l, (decl *)(uintptr_t)c, &c->fields.items[i], text(STR_FMT "_" STR_FMT, STR_ARG(c->name), STR_ARG(e->name)));
    const decl *of_class = NULL;
    if (!l->m && l->in && field_of(l->in, e->name, &of_class)) {
        SAY(l, e->at, "PUE0007: " STR_FMT " is each " STR_FMT "'s own, and what's written here is the same for all of them", STR_ARG(e->name), STR_ARG(of_class->name));
        NOTE(l, "write the value itself, or a constant of the class's: static constexpr int32 " STR_FMT " = ...", STR_ARG(e->name));
        return lost(l);
    }
    if (l->m && !l->within) {
        if (str_eq_c(e->name, "Tags") && !l->m->owner->component) whole_tags(l, l->m->owner);
        const value own = own_field(l, l->m->owner, e);
        if (own.type) return own;
        const decl *of = NULL;
        const field *f = field_of(l->m->owner, e->name, &of);
        if (f && f->constant && is_word(f->type)) return word_value(l, e, f);
        if (f && f->constant) return lower_constant(l, (decl *)(uintptr_t)of, f, text(STR_FMT "_" STR_FMT, STR_ARG(of->name), STR_ARG(f->name)));
        for (const decl *d = l->m->owner; d; d = d->parent)
            for (int i = 0; i < d->plain.count; i++)
                if (str_eq(d->plain.items[i].name, e->name)) {
                    if (plain_of(d, e->name) && shows(l, e->at, e->name, true)) return lost(l);
                    if (says_unshared(l, d, e->name, e->at)) return lost(l);
                    SAY(l, e->at, "PUE0006: simulated code can't reach " STR_FMT ", which has no UPROPERTY: it's this machine's alone", STR_ARG(e->name));
                    NOTE(l, "for a field of the match's, the same on every machine, put UPROPERTY() before it");
                    return lost(l);
                }
        if (str_eq_c(e->name, "OwnerId")) {
            l->uses_owner = true;
            return (value){.s = text("UnrealOwnerOf(%s, %s)", world(l, false), me(l)), .type = &t_player, .simple = true};
        }
    }
    if (l->m && !l->within && says_life_span(l, e->at, e->name)) return lost(l);
    if (str_eq_c(e->name, "NAME_None")) return (value){.s = "\"\"", .type = &t_name, .simple = true, .is_constant = true};
    if (str_eq_c(e->name, "INDEX_NONE")) return (value){.s = "-1", .type = &t_int, .simple = true, .compound = true, .is_constant = true};
    const unreal_sum *number = unreal_sum_of(str_from("#"), str_starts_with_c(e->name, "UE_") ? (str){e->name.ptr + 3, e->name.len - 3} : e->name);
    if (number) {
        const type *is = number->gives == 'd' ? &t_double : number->gives == 'l' ? &t_long : number->gives == 'i' ? &t_int : &t_float;
        return (value){.s = (char *)(uintptr_t)number->form, .type = is, .simple = true, .compound = number->form[0] == '-', .is_constant = true};
    }
    decl *d = lone_constant(l, e);
    if (d) return lone_value(l, e, d);
    if (l->m && !l->within && says_unshared(l, l->m->owner, e->name, e->at)) return lost(l);
    SAY(l, e->at, "PUE0007: there's no '" STR_FMT "' simulated code can read here", STR_ARG(e->name));
    const char *instead = unreal_only(e->name);
    if (instead) NOTE(l, "%s", instead);
    suggestion near = suggest_start(e->name);
    for (int i = 0; i < l->locals.count; i++) suggest_consider(&near, l->locals.items[i].name);
    for (const decl *c = l->m ? l->m->owner : NULL; c; c = c->parent)
        for (int i = 0; i < c->fields.count; i++) suggest_consider(&near, c->fields.items[i].name);
    if (l->said) suggest_note(&near);
    return lost(l);
}

// A number as C++ has it: 0.1 is a double and 0.1f a float, 1LL an int64, 017 is 15, and 5u has no sign
static value lower_number(lowering *l, const expr *e)
{
    const str s = e->name;
    char *out = arena_alloc((size_t)s.len + 8);
    int n = 0;
    const char kind = s.len > 1 && s.ptr[0] == '0' ? (char)(s.ptr[1] | 32) : '\0';
    const int base = kind == 'x' ? 16 : kind == 'b' ? 2 : 10;
    bool f = false, no_sign = false, real = false;
    int end = s.len;
    for (; end > 1 && strchr(base == 10 ? "uUlLfF" : "uUlL", s.ptr[end - 1]); end--) {
        f |= (s.ptr[end - 1] | 32) == 'f';
        no_sign |= (s.ptr[end - 1] | 32) == 'u';
    }
    const bool big = end < s.len && !f && memchr(s.ptr + end, 'l', (size_t)(s.len - end)) != NULL;
    const bool bigger = end < s.len && !f && memchr(s.ptr + end, 'L', (size_t)(s.len - end)) != NULL;
    bool right = true;
    for (int i = 0; i < end; i++) {
        const char c = s.ptr[i];
        if (c == '\'') continue;
        const bool part = base == 10 && (c == '.' || c == 'e' || c == 'E' || c == '+' || c == '-');
        real |= part;
        if (i > 1 || base == 10) right &= part || (base == 16 ? isxdigit((unsigned char)c) : base == 2 ? c == '0' || c == '1' : isdigit((unsigned char)c));
        if (c == '.' && n == 0) out[n++] = '0';
        out[n++] = c;
        if (c == '.' && (i + 1 == end || !isdigit((unsigned char)s.ptr[i + 1]))) out[n++] = '0'; // 1.f, 1.e-4f
    }
    out[n] = '\0';
    if (real || f) {
        if (!strpbrk(out, ".eE")) strcpy(out + n, ".0");
        if (!f) strcat(out, "d");
        value v = made(out, f ? &t_float : &t_double);
        v.simple = v.is_constant = true;
        v.exact = !f;
        if (right) return v;
    }
    const bool eights = base == 10 && n > 1 && out[0] == '0'; // 017
    for (int i = 0; eights && i < n; i++) right &= out[i] < '8';
    errno = 0;
    const unsigned long long is = right && !real ? strtoull(base == 2 ? out + 2 : out, NULL, eights ? 8 : base) : 0;
    if (!right || errno || is > INT64_MAX) {
        SAY(l, e->at, right ? "PUE0004: " STR_FMT " is past what an int64 holds, and simulated code has no uint64" : "PUE0001: " STR_FMT " isn't a number of C++'s", STR_ARG(s));
        if (right) NOTE(l, "write it as the int64 with the same bits, or keep it as two int32");
        return lost(l);
    }
    if (no_sign && (big || bigger)) {
        SAY(l, e->at, "PUE0004: " STR_FMT " is a uint64, and simulated code has none: in C++ what is worked out with one never goes below 0", STR_ARG(s));
        NOTE(l, "write it as an int64: %lluLL", is);
        return lost(l);
    }
    const bool wide = big || bigger || no_sign || is > INT32_MAX;
    if (eights) out = text("%llu", is);
    value v = made(wide ? text("%sL", out) : out, wide ? &t_long : &t_int);
    v.simple = v.is_constant = true;
    v.no_sign = no_sign || (wide && !big && !bigger && (base != 10 || eights) && is <= UINT32_MAX);
    return v;
}

// Whether `v` is a number of the match's. One that C++ has as a uint32, 5u and 0x80000000, is right where it's kept, and as
// the mask of an &. What else is worked out with one wraps at 32 bits and never goes below 0, which nothing here does
static bool signed_only(lowering *l, const value v, const loc at)
{
    if (!v.no_sign) return true;
    SAY(l, at, "PUE0004: this is a uint32 in C++, as 5u and 0x80000000 are, and what is worked out with one never goes below 0: simulated code has no such type");
    NOTE(l, "write a number with no u: 5. Past 0x7FFFFFFF, write (int32)0x80000000 for the int32 with those bits, and 0x80000000LL for the number itself, an int64");
    return false;
}

static void names_any(lowering *l, value v);
static void lower_stmt(lowering *l, const stmt *s);
static bool plain(const type *t);
static bool moves_on(const lowering *l, const expr *e);
static bool expr_changes(const lowering *l, const expr *e);
static bool given_changes(const lowering *l, const expr *call);
static bool found_by_more(const expr *e);
static value lower_place(lowering *l, const expr *e, const type *t);
static value looked_at(lowering *l, const expr *e, const type *to);
static void end_timers(lowering *l, loc at);
static void in_world(lowering *l, const expr *e);

// `v`, worked out here, where what is written is used after it may have changed
static char *once(lowering *l, const value v, const type *t, const loc at)
{
    if (!l->captures || v.is_constant || v.own) return v.s;
    if (v.simple && !strncmp(v.s, "purr", 4) && !strpbrk(v.s, ".[")) return v.s; // One of the lowering's own, which nothing changes
    char *name = text("purrAt%d", ++l->made);
    put(l, at, "%s %s = %s;", type_name(l, t, at), name, v.s);
    return name;
}

// The Actor `v` is, as a name where it isn't one: what's asked of it is asked more than once
static const char *named_once(lowering *l, const value v, const loc at)
{
    if (v.simple) return v.s;
    const char *name = text("purrAt%d", ++l->made);
    put(l, at, "Entity %s = %s;", name, v.s);
    return name;
}

// `s`, a `t` that what's written has more than once: a call in it that does something is made here, and once
static const char *asked_again(lowering *l, const char *s, const type *t, const loc at)
{
    if (!strchr(s, *MARK)) return s;
    const char *const name = text("purrAt%d", ++l->made);
    put(l, at, "%s %s = %s;", type_name(l, t, at), name, s);
    return name;
}

// The value of `key` in the map `v`, or a TArray's item. `key_in`: as another entity's path writes it
static value item_at(const value v, const char *key, const char *key_in)
{
    value at = v;
    at.s = text("%s[%s]", wrap(v), key);
    if (v.path) at.path = text("%s[%s]", v.path, key_in);
    at.type = v.type->item;
    at.simple = at.compound = at.is_constant = false;
    part *in = NEW(part);
    *in = (part){.key = strlen(v.path ? v.path : wrap(v)) + 1, .end = strlen(v.path ? at.path : at.s),
        .key_type = v.type->kind == K_MAP ? v.type->key : &t_int, .type = at.type, .outer = v.in};
    at.in = in;
    return at;
}

static value map_at(const value v, const char *key)
{
    return item_at(v, key, key);
}

static value found_at(const value v)
{
    return map_at(v.found->map, v.found->key);
}

// What a loop's pair has: its key, which is never written, and its value, where the map has it once something writes it
static value entry_key(const entry *of)
{
    return (value){.s = text("%s.key", of->row), .type = of->map.type->key, .simple = true};
}

static value entry_value(const lowering *l, const entry *of)
{
    value v = {.s = text("%s.value", of->row), .type = of->map.type->item, .simple = true, .place = of->refers};
    if (of->refers && is_changed(l, of->slot)) v = map_at(of->map, text("%s.key", of->row));
    v.through = of->slot + 1;
    return v;
}

static void say_wheel_member(lowering *l, loc at, str n);
static void say_no_constraint(lowering *l, loc at, str n);
static void say_no_collider(lowering *l, loc at, str n);
static void say_no_scene(lowering *l, loc at, const type *t, str n);

// cameras.inc
static int touch_of(lowering *l, const expr *e, bool at);
static const type t_camera = {.kind = K_NATIVE, .name = {"FPlayerCamera", 13}}, t_rewind = {.kind = K_NATIVE, .name = {"FMatchRewind", 12}},
    t_box = {.kind = K_NATIVE, .name = {"FBox", 4}};
static value camera_member(lowering *l, value cam, loc at, str n);
static value box_member(lowering *l, value box, loc at, str n); // geometry.inc
static bool screen_call(lowering *l, const expr *call, str n, value *v);
static void put_screen_fields(lowering *l, bool sent);
static void put_screen_sample(lowering *l);

// Whether `n` is what simulated C++ has none of a component's of the project's .purr files, said
static bool says_unshared(lowering *l, const decl *d, const str n, const loc at)
{
    for (; d; d = d->parent) {
        if (!d->shared || !d->component) continue;
        const char *const why = not_shared(l, str_from(text(STR_FMT "::" STR_FMT, STR_ARG(d->name), STR_ARG(n))));
        if (why) SAY(l, at, "PUE0004: %s", why);
        for (int i = 0; i < d->plain.count && !why; i++) {
            if (!str_eq(d->plain.items[i].name, n)) continue;
            SAY(l, at, "PUE0006: " STR_FMT " is this machine's alone, a local field of %s: simulated code can't use it", STR_ARG(n), d->purr);
            NOTE(l, "read it where this machine shows it, in Tick or an ON(..., Local) method, or take `local` off it in the .purr file, for every machine to have it");
            return true;
        }
        if (why) return true;
    }
    return false;
}

// Whether it's Hero->SendCommand<&AHero::Restart>(5), which is how this machine's own code calls a command, said
static bool says_sent(lowering *l, const expr *e)
{
    const expr *to = e;
    while (to->kind == E_BINARY && to->a) to = to->a;
    if ((to->kind != E_MEMBER && to->kind != E_NAME) || !str_eq_c(to->name, "SendCommand")) return false;
    SAY(l, to->at, "PUE0002: simulated code can't call SendCommand, which every machine would send");
    NOTE(l, "call the command's method itself, like Hero->Restart(5). To send it from this machine alone, do it in Tick or an ON(..., Local) method");
    return true;
}

// Whether `n` is what the match has none of a `loose` struct, said
static bool says_left(lowering *l, const decl *d, const str n, const loc at)
{
    for (; d; d = d->parent)
        for (int i = 0; i < d->left.count; i++) {
            if (!str_eq(d->left.items[i].name, n)) continue;
            const type *t = d->left.items[i].type;
            while (t->item && (t->kind == K_LIST || t->kind == K_SET || t->kind == K_MAP)) t = t->item; // What a container is of
            SAY(l, at, "PUE0021: simulated code can't use " STR_FMT "'s " STR_FMT ": the match has no " STR_FMT, STR_ARG(d->name), STR_ARG(n), STR_ARG(said_name(t)));
            if (str_eq_c(t->name, "FText")) NOTE(l, "write FString, or an enum class for a fixed set of names");
            else NOTE(l, "what only Unreal has is read where this machine shows it, in Tick or an ON(..., Local) method, from the table's row or the asset it's in");
            return true;
        }
    return false;
}

// The fields of a value: a vector's, a struct's, another simulated Actor's
static value lower_member(lowering *l, const expr *e)
{
    value a = lower_expr(l, e->a);
    if (a.type->kind == K_FOUND) a = found_at(a); // Found->Wins
    if (a.row) a = *a.row; // (*Row).Damage
    const type *t = a.type;
    const str n = e->name;
    if (t->kind == K_OBJECT && t->of && tree_named(l, t->of, n)) return tree_held(l, e->at, n); // One called is tree_of's
    if (t->kind == K_PAIR && a.entry && str_eq_c(n, "Key")) return entry_key(a.entry);
    if (t->kind == K_PAIR && a.entry && str_eq_c(n, "Value")) return entry_value(l, a.entry);
    if (vector(t) || t->kind == K_QUAT) {
        const char *axes = t->kind == K_VEC2 || t->kind == K_INT2 ? "XY" : t->kind == K_VEC3 || t->kind == K_INT3 ? "XYZ" : "XYZW";
        if (n.len == 1 && strchr(axes, n.ptr[0])) {
            value v = a;
            const char axis = n.ptr[0] == 'W' ? 'w' : (char)(n.ptr[0] - 'A' + 'a');
            const char *way = t->kind == K_QUAT ? ".value" : "";
            v.s = text("%s%s.%c", wrap(a), way, axis);
            if (a.path) v.path = text("%s%s.%c", a.path, way, axis);
            v.type = axis_of(t);
            v.compound = false;
            return v;
        }
        if (t->kind == K_QUAT && (str_eq_c(n, "Yaw") || str_eq_c(n, "Pitch") || str_eq_c(n, "Roll"))) {
            SAY(l, e->at, "PUE0008: an FQuat has no " STR_FMT, STR_ARG(n));
            NOTE(l, "write .Rotator()." STR_FMT ", which is its angle in degrees", STR_ARG(n));
            return lost(l);
        }
    }
    if (t->kind == K_TURN) {
        const char *axis = str_eq_c(n, "Pitch") ? "x" : str_eq_c(n, "Yaw") ? "y" : str_eq_c(n, "Roll") ? "z" : NULL;
        if (axis) {
            value v = a;
            v.s = text("%s.%s", wrap(a), axis);
            if (a.path) v.path = text("%s.%s", a.path, axis);
            v.type = &t_float;
            v.compound = false;
            v.turn = NULL;
            return v;
        }
    }
    if (is_mask(t)) return mask_member(l, a, e->at, n);
    if (t->kind == K_STRUCT) {
        use(l, t->of);
        const field *f = field_of(t->of, n, NULL);
        if (f && names_bone(l, t->of, f)) return (value){.s = "\"\"", .type = f->type, .simple = true};
        if (f) {
            value v = a;
            v.fresh = false;
            v.s = text("%s.%s", wrap(a), purr_of(f));
            if (a.path) v.path = text("%s.%s", a.path, purr_of(f));
            v.type = f->type;
            v.compound = false;
            return v;
        }
        if (says_left(l, t->of, n, e->at)) return lost(l);
        if (str_eq_c(t->of->name, "FNavigationLink") && link_field_instead(n)) {
            SAY(l, e->at, "PUE0007: simulated code's FNavigationLink has no " STR_FMT, STR_ARG(n));
            NOTE(l, "%s", link_field_instead(n));
            return lost(l);
        }
        for (int i = 0; is_input(t) && i < t->of->plain.count; i++)
            if (str_eq(t->of->plain.items[i].name, n)) {
                SAY(l, e->at, "PUE0006: simulated code can't reach " STR_FMT "'s " STR_FMT ", which has no UPROPERTY: it stays on the player's machine", STR_ARG(t->of->name), STR_ARG(n));
                NOTE(l, "to send it with the rest, put UPROPERTY() before it");
                return lost(l);
            }
    }
    if (t->kind == K_ASSET) return asset_member(l, a, e);
    if (same(t, &t_camera)) return camera_member(l, a, e->at, n);
    if (same(t, &t_box)) return box_member(l, a, e->at, n);
    if (t->kind == K_OBJECT && e->a->kind == E_THIS) { // The field, whatever local has its name
        expr own = *e;
        own.kind = E_NAME;
        const int had = l->locals.count;
        const bool *was = hide(l, 0);
        const value v = lower_name(l, &own);
        unhide(l, 0, had, was);
        return v;
    }
    if (t->kind == K_OBJECT && a.own) {
        use(l, t->of);
        const value v = own_field(l, t->of, e);
        if (v.type) return v;
    }
    if (is_wheel(t)) {
        say_wheel_member(l, e->at, n);
        return lost(l);
    }
    if (is_apart(t)) {
        value cut;
        if ((is_collider(t) || is_modifier(t)) && cut_member_of(l, e->at, a, n, &cut)) return cut;
        if (is_modifier(t)) say_no_cut(l, e->at, t, n);
        else if (is_smart(t)) say_no_smart(l, e->at, n);
        else if (is_collider(t)) say_no_collider(l, e->at, n);
        else if (is_scene(t)) say_no_scene(l, e->at, t, n);
        else say_no_constraint(l, e->at, n);
        return lost(l);
    }
    if (t->kind == K_OBJECT) {
        const decl *of = NULL;
        use(l, t->of);
        if (str_eq_c(n, "Tags") && !t->of->component) whole_tags(l, t->of);
        const field *f = field_of(t->of, n, &of);
        if (f && f->type->kind == K_BODY) return (value){.s = a.s, .entity = a.s, .type = &t_body, .of = t->of, .simple = a.simple};
        if (f && f->type->kind == K_ANIMATOR) {
            const char *const who = named_once(l, a, e->at);
            return (value){.s = (char *)(uintptr_t)who, .entity = (char *)(uintptr_t)who, .type = &t_animator, .of = t->of, .simple = true};
        }
        if (f && is_part(f)) return (value){.s = a.s, .type = f->type, .simple = a.simple, .fresh = a.fresh, .chosen = a.chosen};
        if (f && holds_constraint(f->type)) use_constraints(l);
        if (f) asks(l, f);
        if (f && !f->constant && unheld(f->type)) {
            if (unreals(f->type) && shows(l, e->at, n, false)) return lost(l);
            type_name(l, f->type, e->at);
            return lost(l);
        }
        if (f && !f->constant) {
            a.s = once(l, a, t, e->at);
            return (value){.s = text("%s." STR_FMT, other(l, of, a.s), STR_ARG(n)), .type = f->type, .simple = a.simple,
                .place = true, .entity = a.s, .path = str_to_cstr(n), .of = of, .handle = handle_in(l, f)};
        }
        if (str_eq_c(n, "OwnerId")) {
            l->uses_owner = true;
            return (value){.s = text("UnrealOwnerOf(%s, %s)", world(l, false), a.s), .type = &t_player, .simple = a.simple};
        }
    }
    if (t->kind == K_BAD || (t->kind == K_OBJECT && says_life_span(l, e->at, n))) return lost(l);
    const str owner = t->of ? t->of->name : t->name;
    for (const decl *d = t->kind == K_OBJECT ? t->of : NULL; d; d = d->parent)
        for (int i = 0; d->simulated && i < d->plain.count; i++)
            if (str_eq(d->plain.items[i].name, n) && plain_of(d, n) && shows(l, e->at, n, true)) return lost(l);
    if (says_volume(l, e->at, t, n) || says_proxy(l, e->at, t, n)) return lost(l);
    if (t->plain) return say_plain(l, e->at, t, n), lost(l);
    if (t->kind == K_OBJECT && says_unshared(l, t->of, n, e->at)) return lost(l);
    SAY(l, e->at, "PUE0007: " STR_FMT " has no '" STR_FMT "' simulated code can read", STR_ARG(owner), STR_ARG(n));
    if (matrix_in(t)) {
        matrix_note(l);
    } else if (t->of && avoids_instead(n)) {
        NOTE(l, "%s", avoids_instead(n));
    } else if (t->of) {
        suggestion near = suggest_start(n);
        for (const decl *c = t->of; c; c = c->parent)
            for (int i = 0; i < c->fields.count; i++) suggest_consider(&near, c->fields.items[i].name);
        if (l->said) suggest_note(&near);
    }
    return lost(l);
}

static char *typed(const decl *d, const char *e); // visibility.inc
static const char *passed_by(lowering *l, const expr *call, int at, const char *usage, bool *several);
static char *settled(lowering *l, value to, char *s, const type *t, bool sets, loc at);
static void put_change(lowering *l, loc at, value to, const char *before, const char *after);
#include "texts.inc"
#include "transforms.inc"
#include "curves.inc"
#include "timelines.inc"
#include "math_library.inc"
#include "places.inc"

// Body->AddImpulse(...): Unreal's own names for a primitive's physics, on the Actor's Box3D.Body. `e`: another's, NULL
// for this one's
static bool has_past(lowering *l, loc at, const char *what);
static value mesh_call(lowering *l, const expr *call, str n, const char *e, decl *of); // geometry.inc
static bool filter_call(lowering *l, const expr *call, str n, const char *e, decl *of, value *v); // filters.inc
static bool says_filter(lowering *l, str n);
#include "forces.inc"
static value body_call(lowering *l, const expr *call, const str n, const char *e, const bool simple, const decl *of)
{
    static const struct {
        const char *name, *field, *after;
        const type *type;
    } reads[] = {
        {"GetPhysicsLinearVelocity", "velocity", "", &t_vec3}, {"GetPhysicsAngularVelocityInRadians", "angularVelocity", "", &t_vec3},
        {"GetPhysicsAngularVelocityInDegrees", "angularVelocity", " * Math.Degrees(1.0)", &t_vec3}, {"IsGravityEnabled", "gravityScale", " != 0", &t_bool},
        {"GetLinearDamping", "linearDamping", "", &t_float}, {"GetAngularDamping", "angularDamping", "", &t_float},
        {"IsRewindEnabled", "rewind", "", &t_bool}, {"IsAnyRigidBodyAwake", "asleep", " == false", &t_bool}, {"IsSimulatingPhysics", "type", " == Box3D.BodyType.Dynamic", &t_bool},
    };
    static const struct {
        const char *name, *field, *value;
        const type *takes;
        bool adds;
    } writes[] = {
        {"SetPhysicsLinearVelocity", "velocity", "%s", &t_vec3, false}, {"SetPhysicsAngularVelocityInRadians", "angularVelocity", "%s", &t_vec3, false},
        {"SetPhysicsAngularVelocityInDegrees", "angularVelocity", "(%s) * Math.Radians(1.0)", &t_vec3, false}, {"AddImpulse", "impulse", "(%s)", &t_vec3, true},
        {"AddForce", "impulse", "(%s) * purrTime.delta", &t_vec3, true}, {"AddAngularImpulseInRadians", "angularImpulse", "(%s)", &t_vec3, true},
        {"AddTorqueInRadians", "angularImpulse", "(%s) * purrTime.delta", &t_vec3, true},
        {"AddAngularImpulseInDegrees", "angularImpulse", "(%s) * Math.Radians(1.0)", &t_vec3, true},
        {"AddTorqueInDegrees", "angularImpulse", "(%s) * (Math.Radians(1.0) * purrTime.delta)", &t_vec3, true}, {"SetUseCCD", "bullet", "%s", &t_bool, false}, {"SetEnableGravity", "gravityScale", "%s", &t_bool, false},
        {"SetLinearDamping", "linearDamping", "%s", &t_float, false}, {"SetAngularDamping", "angularDamping", "%s", &t_float, false},
        {"SetSimulatePhysics", "type", "%s", &t_bool, false},
        {"SetEnableRewind", "rewind", "%s", &t_bool, false}, {"WakeAllRigidBodies", "asleep", "false", NULL, false}, {"PutAllRigidBodiesToSleep", "asleep", "true", NULL, false},
    };
    // How fast it spins at most, its own or else the project's
    static const char *const spins[] = {"GetMaxAngularVelocityInRadians", "SetPhysicsMaxAngularVelocityInRadians", "SetPhysicsMaxAngularVelocityInDegrees"};
    l->physics = true;
    decl *const whose = (decl *)(uintptr_t)(e ? of : l->m->owner);
    // Whose body it is, asked once where what follows needs it again: Next()->Body->SetEnableGravity(true)
    if (e && (str_eq_c(n, "SetMesh") || str_eq_c(n, "SetEnableGravity") || (l->attaches && str_eq_c(n, "SetSimulatePhysics"))))
        e = named_once(l, (value){.s = (char *)(uintptr_t)e, .simple = simple}, call->at);
    if (str_eq_c(n, "SetMesh") || str_eq_c(n, "ClearMesh")) return mesh_call(l, call, n, e, whose);
    value filtered;
    if (filter_call(l, call, n, e, whose, &filtered) || force_call(l, call, n, e, whose, &filtered)) return filtered;
    if (str_eq_c(n, "GetMass") && takes(l, call, 0, 0)) {
        reach(l, N_PHYSICS);
        return made(text("purrPhysics.MassOf(%s, true)", e ? text("%s.Get<Box3D.Body>(%s)", world(l, false), e) : body(l, false)), &t_float);
    }
    if (str_eq_c(n, spins[0]) && takes(l, call, 0, 0)) {
        reach(l, N_PHYSICS);
        return made(text("purrPhysics.SpinLimitOf(%s)", e ? text("%s.Get<Box3D.Body>(%s)", world(l, false), e) : body(l, false)), &t_float);
    }
    if (str_eq_c(n, spins[1]) || str_eq_c(n, spins[2])) {
        if (!takes(l, call, 1, 2)) return lost(l);
        const char *v = arg(l, call, 0, &t_float), *const also = flag_of(l, call, 1), *const b = e ? "purrOther" : body(l, true);
        const bool sets = strcmp(also, "false") == 0, adds = strcmp(also, "true") == 0; // bAddToCurrent
        if (!sets && !adds) v = asked_again(l, v, &t_float, call->at); // It's written either way
        if (str_eq_c(n, spins[2])) v = text("(%s) * Math.Radians(1.0)", v);
        const char *const more = text("purrPhysics.SpinLimitOf(%s) + %s", b, str_eq_c(n, spins[2]) ? v : text("(%s)", v));
        if (!sets) reach(l, N_PHYSICS);
        const char *const does = text("%s.maxAngularVelocity = Math.Abs(%s);", b, sets ? v : adds ? more : text("%s ? %s : %s", also, more, v));
        if (e) put_edit(l, call->at, "Box3D.Body", e, does);
        else put(l, call->at, "%s", does);
        return made("", &t_void);
    }
    for (size_t i = 0; i < sizeof reads / sizeof *reads; i++) {
        if (!str_eq_c(n, reads[i].name)) continue;
        if (!takes(l, call, 0, 0)) return lost(l);
        const char *from = e ? text("%s.Get<Box3D.Body>(%s)", world(l, false), e) : body(l, false);
        return (value){.s = text("%s.%s%s", from, reads[i].field, reads[i].after), .type = reads[i].type, .compound = reads[i].after[0] != '\0'};
    }
    for (size_t i = 0; i < sizeof writes / sizeof *writes; i++) {
        if (!str_eq_c(n, writes[i].name)) continue;
        const bool vector = writes[i].takes == &t_vec3;
        if (!takes(l, call, writes[i].takes ? 1 : 0, writes[i].takes ? 1 + vector : 0)) return lost(l);
        if (str_eq_c(n, "SetEnableRewind") && !has_past(l, call->at, "SetEnableRewind keeps no past")) return lost(l);
        l->sets_rewind |= str_eq_c(n, "SetEnableRewind");
        // What Unreal calls bVelChange or bAccelChange of a push, and bAddToCurrent of a speed
        const char *const also = vector ? flag_of(l, call, 1) : "false", *const field = writes[i].field, *given = writes[i].takes ? arg(l, call, 0, writes[i].takes) : "";
        if (strcmp(also, "false") != 0 && strcmp(also, "true") != 0) given = asked_again(l, given, writes[i].takes, call->at); // It's written either way
        const char *v = writes[i].takes ? text(writes[i].value, given) : text("%s", writes[i].value);
        if (strstr(v, "purrTime")) reach(l, N_TIME);
        const char *const b = e ? "purrOther" : body(l, true);
        const bool simulates = str_eq_c(n, "SetSimulatePhysics");
        l->uses_simulate |= simulates;
        if (str_eq_c(n, "SetEnableGravity")) v = pulls_again(l, v, e, whose);
        const char *const plain = simulates ? text("UnrealSimulate(%s, %s);", b, v) : writes[i].adds ? text("%s.%s = %s.%s + %s;", b, field, b, field, v) : text("%s.%s = %s;", b, field, v);
        // Whatever it weighs. As Unreal's: a body that isn't simulating is pushed by nothing
        const char *const speed = field[0] == 'i' ? "velocity" : "angularVelocity";
        const char *const other = writes[i].adds ? text("if (%s.type == Box3D.BodyType.Dynamic) %s.%s = %s.%s + %s;", b, b, speed, b, speed, v)
            : text("%s.%s = %s.%s + (%s);", b, field, b, field, v);
        const char *const does = strcmp(also, "false") == 0 ? plain : strcmp(also, "true") == 0 ? other : text("if (%s) { %s } else %s", also, other, plain);
        if (e) put_edit(l, call->at, "Box3D.Body", e, does);
        else put(l, call->at, "%s", does);
        if (l->attaches && simulates) { // It goes by itself from now on, as Unreal lets go of it
            const char *type = e ? text("%s.Get<Box3D.Body>(%s)", world(l, false), e) : body(l, false), *who = e ? e : me(l);
            put(l, call->at, "if (%s.type == Box3D.BodyType.Dynamic && %s.Parent(%s) != default) %s.SetParent(default);", type, world(l, false), who, who);
        }
        return made("", &t_void);
    }
    SAY(l, call->at, "PUE0007: a UPurrBodyComponent has no " STR_FMT, STR_ARG(n));
    if (says_filter(l, n)) return lost(l);
    suggestion near = suggest_start(n);
    for (size_t i = 0; i < sizeof reads / sizeof *reads; i++) suggest_consider(&near, str_from(reads[i].name));
    for (size_t i = 0; i < sizeof writes / sizeof *writes; i++) suggest_consider(&near, str_from(writes[i].name));
    for (size_t i = 0; i < sizeof spins / sizeof *spins; i++) suggest_consider(&near, str_from(spins[i]));
    suggest_consider(&near, str_from("SetMesh"));
    suggest_consider(&near, str_from("ClearMesh"));
    suggest_consider(&near, str_from("SetCollisionResponseToChannel"));
    suggest_consider(&near, str_from("SetCollisionResponseToAllChannels"));
    suggest_consider(&near, str_from("SetCollisionObjectType"));
    for (size_t i = 0; i < sizeof force_names / sizeof *force_names; i++) suggest_consider(&near, str_from(force_names[i]));
    if (l->said) suggest_note(&near);
    return lost(l);
}

typedef struct named {
    const char *cpp, *purr;
} named;

// Whether `e` is a value of an enum written by its name, with its enum's or without: `ECC_Pawn`, `ECollisionChannel::ECC_Pawn`
static bool says(const expr *e, const char *of)
{
    return e->kind == E_NAME || (e->kind == E_SCOPE && str_eq_c(e->scope, of));
}

// Unreal's own eight, six it keeps for itself, and the project's first 16 (PurrBodies.cpp's Channels)
#define TRACE_CHANNELS 30

// The bit of a channel written by its name, ECC_Visibility or ECC_GameTraceChannel1: -1 for what is none
static int channel_of(const expr *c)
{
    static const named channels[] = {
        {"ECC_WorldStatic", "0"}, {"ECC_WorldDynamic", "1"}, {"ECC_Pawn", "2"}, {"ECC_Visibility", "3"}, {"ECC_Camera", "4"}, {"ECC_PhysicsBody", "5"},
        {"ECC_Vehicle", "6"}, {"ECC_Destructible", "7"},
    };
    int bit = -1;
    if (c->kind == E_PAREN) return channel_of(c->a);
    if (!says(c, "ECollisionChannel")) return -1;
    for (size_t i = 0; i < sizeof channels / sizeof *channels; i++)
        if (str_eq_c(c->name, channels[i].cpp)) bit = atoi(channels[i].purr);
    if (str_starts_with_c(c->name, "ECC_EngineTraceChannel")) bit = 7 + atoi(str_to_cstr(c->name) + 22);
    if (str_starts_with_c(c->name, "ECC_GameTraceChannel")) bit = 13 + atoi(str_to_cstr(c->name) + 20);
    return bit < TRACE_CHANNELS ? bit : -1;
}

#include "filters.inc"

// ---------------------------------------------------------------------------
// Wheels

// What a UPurrWheelComponent is in the match: an entity of its own, a Box3D.Part of its Actor's body with a Box3D.Wheel
// and a component of its own name, which says which of its Actor's it is (put_physics). Its lengths are Unreal's times
// the size its component has in the level, which that keeps; its torques Unreal's newton meters as Box3D has them where a
// meter is 100: kilogram square centimeters a square second. A spring's newtons a meter are kilograms a square second in both
enum { WHEEL_AS_IT_IS, WHEEL_SIZED, WHEEL_TRAVEL };

static const struct wheel_read {
    const char *name, *field, *after;
    const type *type;
    int how;
} wheel_reads[] = {
    {"GetSteerAngle", "steerAngle", "", &t_float, 0}, {"GetDriveTorque", "motorTorque", " / 10000.0", &t_float, 0},
    {"GetBrakeTorque", "brakeTorque", " / 10000.0", &t_float, 0}, {"IsGrounded", "grounded", "", &t_bool, 0},
    {"GetForwardSlip", "forwardSlip", "", &t_float, 0}, {"GetSidewaysSlip", "sidewaysSlip", "", &t_float, 0},
    {"GetGroundForce", "force", " / 100.0", &t_float, 0}, {"GetGroundPoint", "point", "", &t_vec3, 0},
    {"GetGroundNormal", "normal", "", &t_vec3, 0}, {"GetGroundForwardVector", "forward", "", &t_vec3, 0},
    {"GetRPM", "spin", " * 9.549296", &t_float, 0}, {"GetWheelAngularVelocity", "spin", "", &t_float, 0},
    {"GetSuspensionOffset", "compression", "", &t_float, 0}, {"GetSprungMass", "sprungMass", "", &t_float, 0},
    {"GetWheelMass", "mass", "", &t_float, 0}, {"GetSpringRate", "spring", "", &t_float, 0},
    {"GetSuspensionDamping", "damper", "", &t_float, 0}, {"GetWheelDampingRate", "dampingRate", " / 10000.0", &t_float, 0},
    {"IsSuspensionExpansionLimited", "expansionLimited", "", &t_bool, 0}, {"IsWheelEnabled", "enabled", "", &t_bool, 0},
    {"GetWheelRadius", "radius", "", &t_float, WHEEL_SIZED}, {"GetSuspensionForceHeight", "forceAppPointDistance", "", &t_float, WHEEL_SIZED},
    {"GetSuspensionMaxRaise", "UnrealWheelRaise", "", &t_float, WHEEL_TRAVEL}, {"GetSuspensionMaxDrop", "UnrealWheelDrop", "", &t_float, WHEEL_TRAVEL},
    // ...and those worked out of more than its Wheel, each a function of the output's
    {"GetGroundRightVector", "UnrealWheelAside", "", &t_vec3, WHEEL_TRAVEL}, {"GetComponentLocation", "UnrealWheelLocation", "", &t_vec3, WHEEL_TRAVEL},
    {"GetComponentQuat", "UnrealWheelTurn", "", &t_quat, WHEEL_TRAVEL}, {"GetComponentRotation", "UnrealWheelTurn", "", &t_turn, WHEEL_TRAVEL},
    {"GetRestLocation", "UnrealWheelRest", "", &t_vec3, WHEEL_TRAVEL},
};

// `value`: what the Wheel gets of what it's given, held to what a wheel can be as Unity holds it
static const struct wheel_write {
    const char *name, *value;
    const type *takes;
    int how;
} wheel_writes[] = {
    {"SetSteerAngle", "purrOther.steerAngle = Math.Clamp(%s, -360.0, 360.0);", &t_float, 0}, {"SetDriveTorque", "purrOther.motorTorque = (%s) * 10000.0;", &t_float, 0},
    {"SetBrakeTorque", "purrOther.brakeTorque = (%s) * 10000.0;", &t_float, 0}, {"SetWheelAngularVelocity", "purrOther.spin = %s;", &t_float, 0},
    {"SetSprungMass", "Box3D.SetSprungMass(purrOther, %s);", &t_float, 0}, {"SetWheelMass", "purrOther.mass = Math.Max(%s, 0.00001);", &t_float, 0},
    {"SetSpringRate", "purrOther.spring = Math.Max(%s, 0.0);", &t_float, 0}, {"SetSuspensionDamping", "purrOther.damper = Math.Max(%s, 0.0);", &t_float, 0},
    {"SetWheelDampingRate", "purrOther.dampingRate = Math.Max(%s, 0.001) * 10000.0;", &t_float, 0},
    {"SetSuspensionExpansionLimited", "purrOther.expansionLimited = %s;", &t_bool, 0}, {"SetWheelEnabled", "purrOther.enabled = %s;", &t_bool, 0},
    {"SetWheelRadius", "purrOther.radius = Math.Max(%s, 0.0) * %s;", &t_float, WHEEL_SIZED}, {"SetSuspensionForceHeight", "purrOther.forceAppPointDistance = (%s) * %s;", &t_float, WHEEL_SIZED},
    {"SetSuspensionMaxRaise", "UnrealSetWheelRaise(purrOther, (%s) * %s);", &t_float, WHEEL_SIZED}, {"SetSuspensionMaxDrop", "UnrealSetWheelDrop(purrOther, (%s) * %s);", &t_float, WHEEL_SIZED},
    {"ResetSprungMasses", "Box3D.ShareWeight(purrOther);", NULL, 0},
};

// The rest: what a wheel is given or gives otherwise (wheel_call), for what a name nearly is
static const char *const wheel_more[] = {"GetForwardFriction", "GetSidewaysFriction", "SetForwardFriction", "SetSidewaysFriction", "SetRestLocation", "ConfigureVehicleSubsteps",
    "SetCollisionResponseToChannel", "SetCollisionResponseToAllChannels", "BlocksChannel", "GetGroundActor", "GetOwner"};

// ...and its UPROPERTYs in Details, which are what the match makes one with. `reads`: what says it since
static const struct {
    const char *name, *reads;
} wheel_details[] = {
    {"WheelRadius", "GetWheelRadius"}, {"WheelMass", "GetWheelMass"}, {"WheelDampingRate", "GetWheelDampingRate"}, {"SuspensionMaxRaise", "GetSuspensionMaxRaise"},
    {"SuspensionMaxDrop", "GetSuspensionMaxDrop"}, {"SpringRate", "GetSpringRate"}, {"SuspensionDamping", "GetSuspensionDamping"},
    {"SuspensionForceHeight", "GetSuspensionForceHeight"}, {"bSuspensionExpansionLimited", "IsSuspensionExpansionLimited"}, {"ForwardFriction", "GetForwardFriction"},
    {"SidewaysFriction", "GetSidewaysFriction"}, {"WheelTraceCollisionResponses", "BlocksChannel"}, {"bWheelEnabled", "IsWheelEnabled"},
};

// How simulated code changes the setting `name` of a wheel's: NULL for what is none
static const char *wheel_setter(const str name)
{
    for (size_t i = 0; i < sizeof wheel_details / sizeof *wheel_details; i++) {
        if (!str_eq_c(name, wheel_details[i].name)) continue;
        const char *reads = wheel_details[i].reads;
        return str_eq_c(name, "WheelTraceCollisionResponses") ? "SetCollisionResponseToChannel" : text("Set%s", reads + (reads[0] == 'I' ? 2 : 3));
    }
    return NULL;
}

static void say_no_wheel(lowering *l, const loc at, const str n)
{
    SAY(l, at, "PUE0007: a UPurrWheelComponent has no " STR_FMT " in simulated code", STR_ARG(n));
    static const named instead[] = {
        {"SetRelativeLocation", "write SetRestLocation(FVector(...)): where it rests, from its Actor's own place"}, {"SetWorldLocation", "write SetRestLocation(FVector(...)): where it rests, from its Actor's own place"},
        {"GetRelativeLocation", "write GetRestLocation(): where it rests, from its Actor's own place"}, {"GetComponentTransform", "write GetComponentLocation() and GetComponentRotation()"},
        {"SetActive", "write SetWheelEnabled(false): it finds no ground and holds nothing up"}, {"Activate", "write SetWheelEnabled(true)"}, {"Deactivate", "write SetWheelEnabled(false)"},
        {"Destroy", "a car keeps its wheels: write SetWheelEnabled(false), and it finds no ground and holds nothing up"},
        {"DestroyComponent", "a car keeps its wheels: write SetWheelEnabled(false), and it finds no ground and holds nothing up"},
        {"OwnerId", "its Actor has it: Wheel->GetOwner()->OwnerId"}, {"GetCollisionResponseToChannel", "write BlocksChannel(ECC_WorldDynamic), which is true where it stands on what is of that channel"},
        {"AddForce", "its Actor's body is what's pushed: Body->AddForce(...)"}, {"AddImpulse", "its Actor's body is what's pushed: Body->AddImpulse(...)"},
        {"SetThrottleInput", "a wheel is given its torque: SetDriveTorque(NewtonMeters)"}, {"SetSteeringInput", "a wheel is given its angle: SetSteerAngle(Degrees)"},
        {"SetBrakeInput", "a wheel is given its torque: SetBrakeTorque(NewtonMeters)"}, {"SetTorqueCombineMethod", "SetDriveTorque and SetBrakeTorque are the whole of what turns it"},
    };
    for (size_t i = 0; i < sizeof instead / sizeof *instead; i++)
        if (str_eq_c(n, instead[i].cpp)) {
            NOTE(l, "%s", instead[i].purr);
            return;
        }
    suggestion near = suggest_start(n);
    for (size_t i = 0; i < sizeof wheel_reads / sizeof *wheel_reads; i++) suggest_consider(&near, str_from(wheel_reads[i].name));
    for (size_t i = 0; i < sizeof wheel_writes / sizeof *wheel_writes; i++) suggest_consider(&near, str_from(wheel_writes[i].name));
    for (size_t i = 0; i < sizeof wheel_more / sizeof *wheel_more; i++) suggest_consider(&near, str_from(wheel_more[i]));
    if (l->said) suggest_note(&near);
}

// FrontLeft->WheelRadius, which C++ has and the match is made with
static void say_wheel_member(lowering *l, const loc at, const str n)
{
    for (size_t i = 0; i < sizeof wheel_details / sizeof *wheel_details; i++) {
        if (!str_eq_c(n, wheel_details[i].name)) continue;
        SAY(l, at, "PUE0006: " STR_FMT " is what Details gives a wheel, which the match made it with: simulated code can't use it", STR_ARG(n));
        NOTE(l, "write %s to read what it is now, and %s(...) to change it", str_eq_c(n, "WheelTraceCollisionResponses") ? "BlocksChannel(ECC_WorldStatic)"
            : text("%s()", wheel_details[i].reads), wheel_setter(n));
        return;
    }
    say_no_wheel(l, at, n);
}

static const char collider_named[] = "name the component itself in a UPROPERTY of the class that has it, UPROPERTY() UBoxComponent* Shield;, and write Shield->SetCollisionEnabled(ECollisionEnabled::NoCollision);";
static const type *pointer_to(decl *of);
static value seen_as(lowering *l, const char *e, decl *d, loc at);

// Whether wheels are looked for as what the match knows them as, which no class of the project's own is
static bool apart_own(lowering *l, const loc at, const str name, const decl *d)
{
    if (d->collider) {
        SAY(l, at, "PUE0002: the match knows a collision component, a " STR_FMT ", by the UPROPERTY that names it, and can't look for one", STR_ARG(name));
        NOTE(l, "%s", collider_named);
        return false;
    }
    if (d->scene) {
        SAY(l, at, "PUE0002: the match knows a component, a " STR_FMT ", by the UPROPERTY that names it, and can't look for one", STR_ARG(name));
        NOTE(l, "name the component itself in a UPROPERTY of the class that has it, UPROPERTY() USceneComponent* Muzzle;, and write Muzzle->GetComponentLocation()");
        return false;
    }
    const char *const is = d->wheel ? "UPurrWheelComponent" : d->modifier ? "UNavModifierComponent" : d->smart ? "UNavLinkCustomComponent" : "UPhysicsConstraintComponent";
    if (str_eq_c(name, is)) return true;
    SAY(l, at, "PUE0002: a " STR_FMT " is a %s in the match, which can't tell it from the others", STR_ARG(name), is);
    NOTE(l, "look for %s, or keep the ones meant in a UPROPERTY() TArray<%s*>", is, is);
    return false;
}

// `on`, the wheel a call is on, written more than once: as a name, where it isn't one
static const char *wheel_once(lowering *l, const expr *call, const value on)
{
    if (on.simple) return on.s;
    const char *name = text("purrWheel%d", ++l->made);
    put(l, call->at, "Entity %s = %s;", name, on.s);
    return name;
}

// The FPurrWheelFriction a wheel's curve is, and is set by
static const type *friction_type(lowering *l)
{
    decl *d = cpp_find(&l->prog, str_from("FPurrWheelFriction"));
    use(l, d);
    type *t = NEW(type);
    *t = (type){.kind = K_STRUCT, .of = d, .name = d->name};
    return t;
}

// What changes the wheel `e`, on a line of its own
static value wheel_put(lowering *l, const expr *call, const char *e, const char *change)
{
    put_edit(l, call->at, "Box3D.Wheel", e, change);
    return made("", &t_void);
}

// FrontLeft->SetSteerAngle(...): a wheel's calls in simulated code
static value wheel_call(lowering *l, const expr *call, const str n, const value on)
{
    l->physics = l->uses_wheel = true;
    for (size_t i = 0; i < sizeof wheel_reads / sizeof *wheel_reads; i++) {
        const struct wheel_read *r = &wheel_reads[i];
        if (!str_eq_c(n, r->name)) continue;
        if (!takes(l, call, 0, 0)) return lost(l);
        if (r->how == WHEEL_TRAVEL) {
            char *s = text("%s(%s, %s)", r->field, world(l, false), on.s);
            if (r->type->kind != K_TURN) return made(s, r->type);
            return turn_made(l, s);
        }
        const char *e = r->how == WHEEL_SIZED ? wheel_once(l, call, on) : on.s;
        const char *of = text("%s.Get<Box3D.Wheel>(%s).%s", world(l, false), e, r->field);
        if (r->how == WHEEL_SIZED) return (value){.s = text("%s / UnrealWheelSize(%s, %s)", of, world(l, false), e), .type = r->type, .compound = true};
        return (value){.s = text("%s%s", of, r->after), .type = r->type, .compound = r->after[0] != '\0'};
    }
    for (size_t i = 0; i < sizeof wheel_writes / sizeof *wheel_writes; i++) {
        const struct wheel_write *w = &wheel_writes[i];
        if (!str_eq_c(n, w->name)) continue;
        if (!takes(l, call, w->takes ? 1 : 0, w->takes ? 1 : 0)) return lost(l);
        if (!w->takes) return wheel_put(l, call, on.s, w->value);
        const char *e = w->how == WHEEL_SIZED ? wheel_once(l, call, on) : on.s;
        const char *to = arg(l, call, 0, w->takes);
        return wheel_put(l, call, e, w->how == WHEEL_SIZED ? text(w->value, to, text("UnrealWheelSize(%s, %s)", world(l, false), e)) : text(w->value, to));
    }
    const bool forward = str_eq_c(n, "GetForwardFriction") || str_eq_c(n, "SetForwardFriction");
    if (forward || str_eq_c(n, "GetSidewaysFriction") || str_eq_c(n, "SetSidewaysFriction")) {
        const bool sets = n.ptr[0] == 'S';
        const char *curve = forward ? "forwardFriction" : "sidewaysFriction";
        if (!takes(l, call, sets, sets)) return lost(l);
        const type *t = friction_type(l);
        if (!sets) return made(text("UnrealFriction(%s.Get<Box3D.Wheel>(%s).%s)", world(l, false), on.s, curve), t);
        const char *to = arg(l, call, 0, t);
        return wheel_put(l, call, on.s, text("purrOther.%s = UnrealFrictionOf(%s);", curve, to));
    }
    if (str_eq_c(n, "SetRestLocation") && takes(l, call, 1, 1)) {
        const char *e = wheel_once(l, call, on), *to = arg(l, call, 0, &t_vec3);
        return wheel_put(l, call, e, text("UnrealSetWheelRest(purrOther, (%s) * %s.Get<UPurrWheelComponent>(%s).Size);", to, world(l, true), e));
    }
    if (str_eq_c(n, "ConfigureVehicleSubsteps") && takes(l, call, 3, 3)) {
        const char *speed = arg(l, call, 0, &t_float), *below = arg(l, call, 1, &t_int), *above = arg(l, call, 2, &t_int);
        return wheel_put(l, call, on.s, text("Box3D.ConfigureWheels(purrOther, %s, %s, %s);", speed, below, above));
    }
    if (str_eq_c(n, "GetGroundActor") && takes(l, call, 0, 0)) {
        reach(l, N_PHYSICS);
        return made(text("UnrealWheelGround(purrPhysics, %s, %s)", world(l, false), on.s), pointer_to(cpp_find(&l->prog, str_from("ASimulatedActor"))));
    }
    if (str_eq_c(n, "GetOwner") && takes(l, call, 0, 0)) {
        const value owner = {.s = text("%s.Get<Box3D.Part>(%s).of", world(l, false), on.s), .type = pointer_to(cpp_find(&l->prog, str_from("ASimulatedActor"))), .simple = on.simple};
        if (!call->type || !call->type->of || !call->type->of->simulated) return owner;
        return seen_as(l, wheel_once(l, call, owner), call->type->of, call->at);
    }
    const bool one = str_eq_c(n, "SetCollisionResponseToChannel"), blocks = str_eq_c(n, "BlocksChannel");
    if (one || blocks || str_eq_c(n, "SetCollisionResponseToAllChannels")) {
        if (!takes(l, call, one ? 2 : 1, one ? 2 : 1)) return lost(l);
        const int bit = one || blocks ? channel_of(call->args.items[0]) : 0;
        if (bit < 0) {
            SAY(l, call->args.items[0]->at, "PUE0005: write the channel here, like ECC_WorldDynamic or ECC_GameTraceChannel1");
            return lost(l);
        }
        if (blocks) return (value){.s = text("(%s.Get<Box3D.Wheel>(%s).mask & %lldL) != 0", world(l, false), on.s, 1LL << bit), .type = &t_bool, .compound = true};
        const expr *response = call->args.items[one];
        const bool known = says(response, "ECollisionResponse"), stands = known && str_eq_c(response->name, "ECR_Block");
        if (!stands && !(known && str_eq_c(response->name, "ECR_Ignore"))) {
            SAY(l, response->at, "PUE0005: write ECR_Block or ECR_Ignore here: a wheel stands on what is of a channel, or goes through it");
            return lost(l);
        }
        if (!one) return wheel_put(l, call, on.s, stands ? "purrOther.mask = 0xFFFFFFFFL;" : "purrOther.mask = 0L;");
        return wheel_put(l, call, on.s, text(stands ? "purrOther.mask |= %lldL;" : "purrOther.mask &= ~%lldL;", 1LL << bit));
    }
    for (size_t i = 0; i < sizeof wheel_more / sizeof *wheel_more; i++)
        if (str_eq_c(n, wheel_more[i])) return lost(l); // Given another count of values, which `takes` said
    say_no_wheel(l, call->at, n);
    return lost(l);
}

#include "constraints.inc"
#include "scenes.inc"
#include "colliders.inc"
#include "plain.inc"
#include "obstacles.inc"
#include "links.inc"

// ---------------------------------------------------------------------------
// Calls

static const char *key_of(const str n)
{
    static const named keys[] = {
        // <embed_api unrealLower>
        {"A", "keyboard.a"}, {"B", "keyboard.b"}, {"C", "keyboard.c"}, {"D", "keyboard.d"}, {"E", "keyboard.e"},
        {"F", "keyboard.f"}, {"G", "keyboard.g"}, {"H", "keyboard.h"}, {"I", "keyboard.i"}, {"J", "keyboard.j"},
        {"K", "keyboard.k"}, {"L", "keyboard.l"}, {"M", "keyboard.m"}, {"N", "keyboard.n"}, {"O", "keyboard.o"},
        {"P", "keyboard.p"}, {"Q", "keyboard.q"}, {"R", "keyboard.r"}, {"S", "keyboard.s"}, {"T", "keyboard.t"},
        {"U", "keyboard.u"}, {"V", "keyboard.v"}, {"W", "keyboard.w"}, {"X", "keyboard.x"}, {"Y", "keyboard.y"},
        {"Z", "keyboard.z"}, {"Zero", "keyboard.digit0"}, {"One", "keyboard.digit1"}, {"Two", "keyboard.digit2"},
        {"Three", "keyboard.digit3"}, {"Four", "keyboard.digit4"}, {"Five", "keyboard.digit5"},
        {"Six", "keyboard.digit6"}, {"Seven", "keyboard.digit7"}, {"Eight", "keyboard.digit8"},
        {"Nine", "keyboard.digit9"}, {"SpaceBar", "keyboard.space"}, {"Enter", "keyboard.enter"},
        {"Escape", "keyboard.escape"}, {"Tab", "keyboard.tab"}, {"BackSpace", "keyboard.backspace"},
        {"Insert", "keyboard.insert"}, {"Delete", "keyboard.delete"}, {"Home", "keyboard.home"},
        {"End", "keyboard.end"}, {"PageUp", "keyboard.pageUp"}, {"PageDown", "keyboard.pageDown"},
        {"Up", "keyboard.upArrow"}, {"Down", "keyboard.downArrow"}, {"Left", "keyboard.leftArrow"},
        {"Right", "keyboard.rightArrow"}, {"LeftShift", "keyboard.leftShift"},
        {"RightShift", "keyboard.rightShift"}, {"LeftControl", "keyboard.leftCtrl"},
        {"RightControl", "keyboard.rightCtrl"}, {"LeftAlt", "keyboard.leftAlt"}, {"RightAlt", "keyboard.rightAlt"},
        {"CapsLock", "keyboard.capsLock"}, {"F1", "keyboard.f1"}, {"F2", "keyboard.f2"}, {"F3", "keyboard.f3"},
        {"F4", "keyboard.f4"}, {"F5", "keyboard.f5"}, {"F6", "keyboard.f6"}, {"F7", "keyboard.f7"},
        {"F8", "keyboard.f8"}, {"F9", "keyboard.f9"}, {"F10", "keyboard.f10"}, {"F11", "keyboard.f11"},
        {"F12", "keyboard.f12"}, {"Hyphen", "keyboard.minus"}, {"Equals", "keyboard.equals"},
        {"LeftBracket", "keyboard.leftBracket"}, {"RightBracket", "keyboard.rightBracket"},
        {"Backslash", "keyboard.backslash"}, {"Semicolon", "keyboard.semicolon"}, {"Apostrophe", "keyboard.quote"},
        {"Comma", "keyboard.comma"}, {"Period", "keyboard.period"}, {"Slash", "keyboard.slash"},
        {"Tilde", "keyboard.backquote"}, {"NumPadZero", "keyboard.numpad0"}, {"NumPadOne", "keyboard.numpad1"},
        {"NumPadTwo", "keyboard.numpad2"}, {"NumPadThree", "keyboard.numpad3"}, {"NumPadFour", "keyboard.numpad4"},
        {"NumPadFive", "keyboard.numpad5"}, {"NumPadSix", "keyboard.numpad6"}, {"NumPadSeven", "keyboard.numpad7"},
        {"NumPadEight", "keyboard.numpad8"}, {"NumPadNine", "keyboard.numpad9"}, {"Add", "keyboard.numpadPlus"},
        {"Subtract", "keyboard.numpadMinus"}, {"Multiply", "keyboard.numpadMultiply"},
        {"Divide", "keyboard.numpadDivide"}, {"Decimal", "keyboard.numpadPeriod"},
        {"LeftMouseButton", "mouse.left"}, {"RightMouseButton", "mouse.right"},
        {"MiddleMouseButton", "mouse.middle"}, {"ThumbMouseButton", "mouse.back"},
        {"ThumbMouseButton2", "mouse.forward"}, {"Gamepad_FaceButton_Bottom", "gamepad.buttonSouth"},
        {"Gamepad_FaceButton_Right", "gamepad.buttonEast"}, {"Gamepad_FaceButton_Left", "gamepad.buttonWest"},
        {"Gamepad_FaceButton_Top", "gamepad.buttonNorth"}, {"Gamepad_LeftShoulder", "gamepad.leftShoulder"},
        {"Gamepad_RightShoulder", "gamepad.rightShoulder"}, {"Gamepad_LeftThumbstick", "gamepad.leftStickButton"},
        {"Gamepad_RightThumbstick", "gamepad.rightStickButton"}, {"Gamepad_Special_Right", "gamepad.start"},
        {"Gamepad_Special_Left", "gamepad.select"}, {"Gamepad_DPad_Up", "gamepad.dpad.up"},
        {"Gamepad_DPad_Down", "gamepad.dpad.down"}, {"Gamepad_DPad_Left", "gamepad.dpad.left"},
        {"Gamepad_DPad_Right", "gamepad.dpad.right"},
        // </embed_api>
    };
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++)
        if (str_eq_c(n, keys[i].cpp)) return keys[i].purr;
    return NULL;
}

// Whether the method here may ask for `what` of the player's input, which one that waits can't
static bool waits(const method *m);
static bool of_this_tick(lowering *l, const loc at, const char *what)
{
    if (!l->m || !waits(l->m)) return true;
    SAY(l, at, "PUE0011: %s is one tick's, and a method that waits goes on in later ticks", what);
    NOTE(l, "ask in a SIMULATE method, and start this with what it needs, like Charge(Yaw), or keep that in a UPROPERTY");
    return false;
}

// Input::Axis2D(MoveAction): a UPROPERTY that holds a UInputAction, or TEXT("/Game/Input/IA_Move.IA_Move")
static value action_call(lowering *l, const expr *call, const str n, const char *how)
{
    if (!takes(l, call, 1, 1)) return lost(l);
    const expr *e = call->args.items[0];
    const bool mine = e->kind == E_NAME || (e->kind == E_MEMBER && e->a->kind == E_THIS);
    const decl *of = NULL;
    const field *f = mine && l->m ? field_of(l->m->owner, e->name, &of) : NULL;
    if (e->kind != E_STRING && (!f || f->constant || !strstr(str_to_cstr(f->type->name), "UInputAction"))) {
        SAY(l, e->at, "PUE0005: Input::" STR_FMT " takes %s of this Actor's that holds a UInputAction", STR_ARG(n), how ? "a UPROPERTY()" : "an EKeys, or a UPROPERTY()");
        NOTE(l, "write UPROPERTY(EditAnywhere) TObjectPtr<UInputAction> MoveAction; and choose its asset in Details");
        return lost(l);
    }
    if (!of_this_tick(l, call->at, text("Input::" STR_FMT, STR_ARG(n)))) return lost(l);
    reach(l, N_ACTIONS);
    action *a = NULL;
    for (int i = 0; i < l->actions.count; i++)
        if (l->actions.items[i].of == of && str_eq(l->actions.items[i].name, e->name)) a = &l->actions.items[i];
    if (!a) {
        action made = {.of = of, .name = e->name};
        if (of) made.field = text(STR_FMT "_" STR_FMT, STR_ARG(of->name), STR_ARG(e->name));
        else { // Its name, and its path's hash, since two folders may each have an IA_Move
            uint32_t hash = 2166136261u;
            int from = 0;
            for (int i = 0; i < e->name.len; i++) {
                hash = (hash ^ (uint8_t)e->name.ptr[i]) * 16777619u;
                if (e->name.ptr[i] == '/') from = i + 1;
            }
            sb plain = {0};
            for (int i = from; i < e->name.len && e->name.ptr[i] != '.'; i++) {
                const char c = e->name.ptr[i];
                sb_printf(&plain, "%c", (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? c : '_');
            }
            made.field = text("Asset_%s_%08x", plain.data ? plain.data : "", hash);
        }
        vec_push(l->actions, made);
        a = &l->actions.items[l->actions.count - 1];
        l->grew = true;
    }
    if (how ? !a->held : !a->value) {
        *(how ? &a->held : &a->value) = true;
        l->grew = true; // Its field is written before this
    }
    const bool one = str_eq_c(n, "Axis"), two = str_eq_c(n, "Axis2D");
    // Where it is and what it moved, together within what its keys can say
    value v = made(how ? text("purrInput.%s_held%s", a->field, how)
                       : text("Math.Clamp(purrInput.%s + purrInput.%s_moved, -UnrealActionLimits.%s, UnrealActionLimits.%s)%s", a->field, a->field, a->field, a->field, one ? ".x" : two ? ".xy" : ""),
        how ? &t_bool : one ? &t_float : two ? &t_vec2 : &t_vec3);
    v.simple = true;
    return v;
}

// What is sent is held to what the action's keys can say, as a changed client may say anything. That's in the project's
// assets, which the editor reads: the level's Purr has the constants (FPurrActionLimits). A mouse's movement is apart from
// where a stick is, which goes on: added up between ticks, and in one of them
static void put_action(lowering *l, const action *a, const bool sent)
{
    if (a->value && sent) {
        put(l, (loc){0}, "[Clamp(-UnrealActionLimits.%s, UnrealActionLimits.%s)] float3 %s;", a->field, a->field, a->field);
        put(l, (loc){0}, "[Clamp(-UnrealActionLimits.%s, UnrealActionLimits.%s)] [Accumulate] float3 %s_moved;", a->field, a->field, a->field);
    } else if (a->value) {
        put(l, (loc){0}, "float3 %s;", a->field);
        put(l, (loc){0}, "[Gather] float3 %s_moved;", a->field);
    }
    if (a->held) put(l, (loc){0}, "bool %s_held;", a->field);
}

static void put_members(lowering *l, const decl *d);
static bool holds_more(const type *t);

// The game's own fields in its input `d`: what every tick of every player can send
static void put_input_fields(lowering *l, decl *d)
{
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        const type *t = f->type;
        if (f->constant || t->kind == K_BAD) continue; // put_members says what a K_BAD is
        if (!holds_more(t) && t->kind != K_CLASS && t->kind != K_TASK && t->kind != K_TIMER && t->kind != K_NATIVE && t->kind != K_BODY && t->kind != K_ANIMATOR && !is_input(t)) continue;
        SAY(l, f->at, "PUE0011: " STR_FMT " can't hold " STR_FMT ", a " STR_FMT ": each tick's is sent", STR_ARG(d->name), STR_ARG(f->name), STR_ARG(t->name));
        NOTE(l, "it holds numbers, bool, enums, vectors, rotators, FLinearColor, FColor, FPlayerID, pointers to simulated Actors and USTRUCTs of them. "
                "For the rest send a COMMAND when it changes");
        lose(l, f->at);
        return;
    }
    put_members(l, d);
}

// What this machine makes of its actions, and the player's input: the game's own fields, and the actions'. Of several of
// the game's own, each is an input, and so are the actions'. A button's is held since the last tick, so none is lost
static void put_input(lowering *l)
{
    const int count = l->actions.count;
    const bool screen = l->screens & SCREEN_FIELDS;
    if (screen) {
        put(l, (loc){0}, "local singleton UnrealScreen");
        put(l, (loc){0}, "{");
        l->depth++;
        put_screen_fields(l, false);
        l->depth--;
        put(l, (loc){0}, "}");
        put(l, (loc){0}, "");
    }
    if (count) {
        put(l, (loc){0}, "local singleton UnrealActions");
        put(l, (loc){0}, "{");
        l->depth++;
        for (int i = 0; i < count; i++) {
            const action *a = &l->actions.items[i];
            put_action(l, a, false);
            if (!l->said) continue;
            if (a->of) sb_printf(&l->held, "action\t" STR_FMT "\t" STR_FMT "\t%s\n", STR_ARG(a->of->name), STR_ARG(a->name), a->field);
            else sb_printf(&l->held, "asset\t" STR_FMT "\t%s\n", STR_ARG(a->name), a->field);
        }
        l->depth--;
        put(l, (loc){0}, "}");
        put(l, (loc){0}, "");
    }
    const bool one = l->takes_inputs == 1;
    for (int i = 0; !one && i < l->prog.decls.count; i++) {
        decl *d = l->prog.decls.items[i];
        if (!d->taken) continue;
        put(l, d->at, "input " STR_FMT, STR_ARG(d->name));
        put(l, (loc){0}, "{");
        l->depth++;
        put_input_fields(l, d);
        l->depth--;
        put(l, (loc){0}, "}");
        put(l, (loc){0}, "");
    }
    if (!count && !one && !(l->screens & (SCREEN_CAMERA | SCREEN_PAST | SCREEN_TOUCHES))) return;
    put(l, one ? l->input->at : (loc){0}, "input %s", input_name(l));
    put(l, (loc){0}, "{");
    l->depth++;
    if (one) put_input_fields(l, l->input);
    for (int i = 0; i < count; i++) put_action(l, &l->actions.items[i], true);
    put_screen_fields(l, true);
    if (count || screen) {
        l->depth--;
        put(l, (loc){0}, "");
        l->depth++;
        put(l, (loc){0}, "Sample(%s%s%s)", count ? "UnrealActions actions" : "", count && screen ? ", " : "", screen ? "UnrealScreen screen" : "");
        put(l, (loc){0}, "{");
        for (int i = 0; i < count; i++) {
            const action *a = &l->actions.items[i];
            if (a->value) put(l, (loc){0}, "    %s = actions.%s;", a->field, a->field);
            if (a->value) put(l, (loc){0}, "    %s_moved = actions.%s_moved;", a->field, a->field);
            if (a->held) put(l, (loc){0}, "    %s_held = actions.%s_held;", a->field, a->field);
        }
        put_screen_sample(l);
        put(l, (loc){0}, "}");
    }
    l->depth--;
    put(l, (loc){0}, "}");
    put(l, (loc){0}, "");
}

static value input_call(lowering *l, const expr *call, const str n)
{
    value asked;
    if (screen_call(l, call, n, &asked)) return asked;
    if (str_eq_c(n, "Triggered")) return action_call(l, call, n, "");
    if (str_eq_c(n, "Started")) return action_call(l, call, n, ".down");
    if (str_eq_c(n, "Completed")) return action_call(l, call, n, ".up");
    if (str_eq_c(n, "Axis3D")) return action_call(l, call, n, NULL);
    static const named axes[] = {{"Gamepad_LeftX", "gamepad.leftStick.x"}, {"Gamepad_LeftY", "gamepad.leftStick.y"},
        {"Gamepad_RightX", "gamepad.rightStick.x"}, {"Gamepad_RightY", "gamepad.rightStick.y"}, {"Gamepad_LeftTriggerAxis", "gamepad.leftTrigger"},
        {"Gamepad_RightTriggerAxis", "gamepad.rightTrigger"}, {"MouseX", "mouse.delta.x"}, {"MouseY", "mouse.delta.y"},
        {"MouseWheelAxis", "mouse.scroll.y"}};
    static const named pairs[] = {{"Gamepad_Left2D", "gamepad.leftStick"}, {"Gamepad_Right2D", "gamepad.rightStick"}, {"Mouse2D", "mouse.delta"}};
    const char *how = str_eq_c(n, "IsKeyDown") ? "pressed" : str_eq_c(n, "WasKeyJustPressed") ? "down" : str_eq_c(n, "WasKeyJustReleased") ? "up" : NULL;
    const bool one = str_eq_c(n, "Axis"), two = str_eq_c(n, "Axis2D");
    if (!how && !one && !two) {
        SAY(l, call->at, "PUE0007: Input has no " STR_FMT, STR_ARG(n));
        NOTE(l, "it has IsKeyDown, WasKeyJustPressed and WasKeyJustReleased, which take an EKeys, Triggered, Started and "
                "Completed, which take a UInputAction, and Axis, Axis2D and Axis3D. Of the player's screen: DeprojectMousePositionToWorld, "
                "GetHitResultUnderCursor, GetPlayerViewPoint, GetControlRotation, ProjectWorldLocationToScreen, GetMousePosition, GetInputTouchState, GetHitResultUnderFinger and GetViewportSize");
        return lost(l);
    }
    if (!takes(l, call, 1, 1)) return lost(l);
    const expr *key = call->args.items[0];
    if (!how && key->kind != E_SCOPE) return action_call(l, call, n, NULL);
    if (!of_this_tick(l, call->at, text("Input::" STR_FMT, STR_ARG(n)))) return lost(l);
    if (how && key->kind == E_INDEX && key->a->kind == E_SCOPE && str_eq_c(key->a->scope, "EKeys") && str_eq_c(key->a->name, "TouchKeys")) {
        const int finger = touch_of(l, key->b, false);
        return finger < 0 ? lost(l) : (value){.s = text("purrInput.purrTouch%d%s", finger, str_eq_c(n, "IsKeyDown") ? "" : text(".%s", how)), .type = &t_bool, .simple = true};
    }
    reach(l, N_DEVICES);
    if (key->kind != E_SCOPE || !str_eq_c(key->scope, "EKeys")) {
        SAY(l, key->at, "PUE0005: Input::" STR_FMT " takes a key, like EKeys::SpaceBar", STR_ARG(n));
        if (how) NOTE(l, "for a UInputAction there is Input::%s", str_eq_c(n, "IsKeyDown") ? "Triggered" : str_eq_c(n, "WasKeyJustPressed") ? "Started" : "Completed");
        return lost(l);
    }
    const char *found = how ? key_of(key->name) : NULL;
    for (size_t i = 0; one && i < sizeof axes / sizeof *axes; i++)
        if (str_eq_c(key->name, axes[i].cpp)) found = axes[i].purr;
    for (size_t i = 0; two && i < sizeof pairs / sizeof *pairs; i++)
        if (str_eq_c(key->name, pairs[i].cpp)) found = pairs[i].purr;
    if (!found) {
        SAY(l, key->at, "PUE0007: Input::" STR_FMT " has no EKeys::" STR_FMT, STR_ARG(n), STR_ARG(key->name));
        NOTE(l, one ? "it has the gamepad's sticks and triggers (Gamepad_LeftX, Gamepad_RightTriggerAxis), MouseX, MouseY and MouseWheelAxis"
                : two ? "it has Gamepad_Left2D, Gamepad_Right2D and Mouse2D" : "it has the keyboard's keys, the mouse's buttons, the gamepad's and the screen's fingers, EKeys::TouchKeys[ETouchIndex::Touch1]");
        return lost(l);
    }
    value v = made(how ? text("purrDevices.%s.%s", found, how) : text("purrDevices.%s", found), how ? &t_bool : two ? &t_vec2 : &t_float);
    v.simple = true;
    return v;
}

// `form` for doubles: its own functions are others then, and the whole number it gives, where that's an int32 of a float
static char *form_of_double(const unreal_sum *sum)
{
    sb out = {0};
    const char *at = sum->form;
    if (sum->gives == 'j') {
        sb_put(&out, "long");
        at += strlen("int");
    }
    while (*at) {
        const size_t name = strncmp(at, "Unreal", 6) == 0 ? strcspn(at, "(") : 0;
        if (!name) sb_putn(&out, at++, 1);
        else sb_printf(&out, "%.*sOfDouble", (int)name, at);
        at += name;
    }
    return out.data;
}

static const type *sum_type(const char letter)
{
    return letter == 'v' ? &t_vec3 : letter == 'w' ? &t_vec2 : letter == 'q' ? &t_quat : letter == 'r' ? &t_turn : letter == 'b' ? &t_bool : letter == 'i' ? &t_int
        : letter == 'p' ? &t_int2 : letter == 'k' ? &t_int3 : letter == 'x' ? &t_vec4 : letter == 's' ? &t_string : &t_float;
}

// Whether `form` has its part `which` more than once
static bool again(const char *form, const char which)
{
    int times = 0;
    for (const char *at = form; (at = strchr(at, '$')) != NULL; at++) times += at[1] == which;
    return times > 1;
}

// Unreal's own math (sums.h), called on `on` or on nothing
static value sum_call(lowering *l, const expr *call, const unreal_sum *sum, const char *on)
{
    const size_t needed = strcspn(sum->takes, ","), all = strlen(sum->takes) - (sum->takes[needed] ? 1 : 0);
    if (!takes(l, call, (int)needed, (int)all)) return lost(l);
    value given[5];
    const type *widest = &t_int, *first = NULL;
    bool wide = false; // FMath::RoundToInt(double), which isn't the float's
    for (int i = 0; i < call->args.count; i++) {
        given[i] = lower_expr(l, call->args.items[i]);
        const char letter = sum->takes[i + ((size_t)i >= needed)];
        if (letter == 'n' && number(given[i].type) && given[i].type->kind > widest->kind) widest = given[i].type;
        wide |= letter == 'e' && given[i].type->kind == K_DOUBLE;
        if (letter == 't' && !first) first = given[i].type->kind == K_VEC3 ? &t_vec3 : given[i].type->kind == K_VEC2 ? &t_vec2 : &t_float;
    }
    const bool told = call->type && number(call->type); // FMath::Max3<float>(1, 2, 3)
    if (told) widest = call->type;
    const char *const form = wide ? form_of_double(sum) : sum->form;
    const char *said[5];
    for (int i = 0; i < call->args.count; i++) {
        const char letter = sum->takes[i + ((size_t)i >= needed)];
        const type *const t = letter == 'n' ? widest : letter == 't' ? first : wide && letter == 'e' ? &t_double : sum_type(letter);
        said[i] = told && letter == 'n' ? widened(l, given[i], widest, call->args.items[i]->at).s : as(l, given[i], t, call->args.items[i]->at);
        if (again(form, (char)('0' + i))) said[i] = asked_again(l, said[i], t, call->args.items[i]->at);
    }
    sb out = {0};
    for (const char *at = form; *at; at++) {
        if (*at != '$') sb_printf(&out, "%c", *at);
        else sb_put(&out, *++at == 's' ? on : *at - '0' < call->args.count ? said[*at - '0'] : sum->unsaid);
    }
    unreal_sum_need(form, &l->sums);
    const char gives = sum->gives == 'j' && !wide ? 'i' : sum->gives;
    return made(out.data, gives == 'j' ? &t_long : wide && gives == 'e' ? &t_double : gives == 'n' ? widest : gives == 't' ? first : sum_type(gives));
}

static const type *color_type(lowering *l); // colors.inc
static bool color_sum(lowering *l, const expr *call, const char *name, value first, value *gives);

// GetTypeHash: Math.Hash, a number from 0 to 2147483647 and the same on every machine. Unreal's own is a uint32, which the
// match has no type for, of a double's bytes, which the match keeps as a float. Equal values have one number, so a
// fraction's -0 is made 0 first (-0 + 0 is 0).
static value type_hash(lowering *l, const expr *call)
{
    const value v = lower_expr(l, call->args.items[0]);
    const char *on = wrap(v);
    switch (v.type->kind) {
    case K_BOOL: return made(text("Math.Hash(%s ? 1 : 0)", on), &t_int);
    case K_BYTE: case K_CHAR: case K_ENUM: return made(text("Math.Hash(int(%s))", v.s), &t_int);
    case K_INT: case K_LONG: case K_INT2: case K_INT3: return made(text("Math.Hash(%s)", v.s), &t_int);
    case K_FLOAT: return made(text("Math.Hash(%s + 0.0)", on), &t_int);
    case K_DOUBLE: return made(text("Math.Hash(%s + 0.0d)", on), &t_int);
    case K_VEC2: return made(text("Math.Hash(%s + float2(0, 0))", on), &t_int);
    case K_VEC3: return made(text("Math.Hash(%s + float3(0, 0, 0))", on), &t_int);
    case K_VEC4: return made(text("Math.Hash(%s + float4(0, 0, 0, 0))", on), &t_int);
    case K_QUAT: return made(text("Math.Hash(%s.value + float4(0, 0, 0, 0))", on), &t_int);
    case K_BAD: return lost(l);
    default: break;
    }
    SAY(l, call->at, "PUE0002: simulated code can't call GetTypeHash of " STR_FMT, STR_ARG(v.type->name));
    NOTE(l, "it takes a number, a bool, an enum, an FVector, FVector2D, FVector4, FIntPoint, FIntVector or FQuat. Hash a struct's parts, and put them together with HashCombine");
    return lost(l);
}

static value math_call(lowering *l, const expr *call, const str n)
{
    const unreal_sum *sum = unreal_sum_of(str_from("FMath"), n);
    if (sum) return sum_call(l, call, sum, NULL);
    static const named floats[] = {{"Sin", "Sin"}, {"Cos", "Cos"}, {"Tan", "Tan"}, {"Atan", "Atan"},
        {"Atan2", "Atan2"}, {"Sqrt", "Sqrt"}, {"Pow", "Pow"}, {"Exp", "Exp"}, {"Loge", "Log"}, {"DegreesToRadians", "Radians"},
        {"RadiansToDegrees", "Degrees"}, {"FloorToFloat", "Floor"}, {"CeilToFloat", "Ceil"}};

    static const named any[] = {{"Max", "Max"}, {"Min", "Min"}, {"Clamp", "Clamp"}, {"Abs", "Abs"}};
    const int args = call->args.count;
    for (size_t i = 0; i < sizeof floats / sizeof *floats; i++)
        if (str_eq_c(n, floats[i].cpp) && takes(l, call, i == 4 || i == 6 ? 2 : 1, i == 4 || i == 6 ? 2 : 1)) {
            const value a = lower_expr(l, call->args.items[0]), b = args == 2 ? lower_expr(l, call->args.items[1]) : a;
            const type *t = a.type->kind == K_DOUBLE || b.type->kind == K_DOUBLE ? &t_double : &t_float; // Unreal has both of each
            const char *const x = as(l, a, t, call->args.items[0]->at);
            return made(args == 2 ? text("Math.%s(%s, %s)", floats[i].purr, x, as(l, b, t, call->args.items[1]->at)) : text("Math.%s(%s)", floats[i].purr, x), t);
        }
    for (size_t i = 0; i < sizeof any / sizeof *any; i++) {
        if (!str_eq_c(n, any[i].cpp) || !takes(l, call, i == 2 ? 3 : i == 3 ? 1 : 2, i == 2 ? 3 : i == 3 ? 1 : 2)) continue;
        const type *widest = &t_int;
        value v[3];
        for (int k = 0; k < args; k++) {
            v[k] = lower_expr(l, call->args.items[k]);
            if (v[k].type->kind > widest->kind && number(v[k].type)) widest = v[k].type;
        }
        if (call->type && number(call->type)) widest = call->type; // FMath::Max<float>(Hp, 1)
        sb out = {0};
        sb_printf(&out, "Math.%s(", any[i].purr);
        for (int k = 0; k < args; k++) sb_printf(&out, "%s%s", k ? ", " : "", (call->type && !v[k].is_constant ? widened : turned)(l, v[k], widest, call->args.items[k]->at).s);
        sb_put(&out, ")");
        return made(out.data, widest);
    }
    if (str_eq_c(n, "Square") && takes(l, call, 1, 1)) {
        const value v = lower_expr(l, call->args.items[0]);
        const type *t = call->type && number(call->type) ? call->type : number(v.type) ? v.type : &t_float; // An int's is one
        const int which = t->kind == K_LONG ? 2 : whole(t) ? 1 : t->kind == K_DOUBLE ? 3 : 0;
        l->uses_square |= 1 << which;
        return made(text("UnrealSquare%s(%s)", which == 1 ? "OfInt" : which == 2 ? "OfLong" : which ? "OfDouble" : "", as(l, v, t, call->args.items[0]->at)), which == 1 ? &t_int : t);
    }
    if (str_eq_c(n, "Lerp") && takes(l, call, 3, 3)) {
        const value a = lower_expr(l, call->args.items[0]);
        const type *t = a.type->kind == K_VEC3 ? &t_vec3 : a.type->kind == K_VEC2 ? &t_vec2 : &t_float;
        value color;
        if (color_sum(l, call, "PurrLerp", a, &color)) return color;
        if (a.type->kind == K_TURN) {
            unreal_sum_need("UnrealRLerp(", &l->sums);
            return made(text("UnrealRLerp(%s, %s, %s)", a.s, arg(l, call, 1, &t_turn), arg(l, call, 2, &t_float)), &t_turn);
        }
        const value b = lower_expr(l, call->args.items[1]), by = lower_expr(l, call->args.items[2]);
        const bool wide = t == &t_float && (a.type->kind == K_DOUBLE || b.type->kind == K_DOUBLE || by.type->kind == K_DOUBLE);
        const type *in = wide ? &t_double : t;
        char *const between = text("Math.Lerp(%s, %s, %s)", as(l, a, in, call->at), as(l, b, in, call->args.items[1]->at), as(l, by, wide ? &t_double : &t_float, call->args.items[2]->at));
        if (wide && a.type->kind != K_DOUBLE && b.type->kind != K_DOUBLE && !(whole(a.type) && whole(b.type))) return made(text("float(%s)", between), t); // Of two floats it's one
        if (!whole(a.type) || !whole(b.type)) return made(between, in);
        const type *one = a.type->kind == K_LONG || b.type->kind == K_LONG ? &t_long : &t_int; // Of two ints it's one, as Unreal's is
        return made(text("%s(%s)", one == &t_long ? "long" : "int", between), one);
    }
    value toward;
    if (str_eq_c(n, "CInterpTo") && takes(l, call, 4, 4) && color_sum(l, call, "PurrInterpTo", lower_for(l, call->args.items[0], color_type(l)), &toward)) return toward;
    if (str_eq_c(n, "IsNearlyZero") && takes(l, call, 1, 2)) {
        const value v = lower_expr(l, call->args.items[0]);
        const type *t = v.type->kind == K_DOUBLE ? &t_double : &t_float;
        return made(text("(Math.Abs(%s) <= %s)", as(l, v, t, call->args.items[0]->at), args == 2 ? arg(l, call, 1, t) : t == &t_double ? "0.00000001d" : "0.00000001"), &t_bool);
    }
    const char *instead = unreal_only(n);
    SAY(l, call->at, "PUE0002: simulated code can't call FMath::" STR_FMT, STR_ARG(n));
    NOTE(l, "%s", instead ? instead : "it has Abs, Min, Max, Clamp, Lerp, Square, Sqrt, Pow, Exp, Loge, Sin, Cos, Tan, Asin, Acos, Atan, Atan2, "
        "FloorToInt, CeilToInt, RoundToInt, TruncToInt and their ToFloat, Frac, Fmod, Sign, Wrap, GridSnap, SmoothStep, IsNearlyZero, IsNearlyEqual, DegreesToRadians, "
        "RadiansToDegrees, UnwindDegrees, FindDeltaAngleDegrees, ClampAngle, GetRangePct, GetMappedRangeValueClamped, FInterpTo, VInterpTo, RInterpTo, their ConstantTo, and InterpEaseInOut");
    return lost(l);
}

// What an Actor is spawned with: what Match::Spawn is given, and what the lines right after it set
typedef struct spawn {
    decl *of;     // The class that is spawned, or the one it derives from
    char *chosen; // ...where a TSubclassOf says which
    char *whole, *at, *turn, *scale, *owner; // `whole`: an FTransform's
    bool keeps_scale; // ...in the level, on what it's attached to as it's spawned (put_attached)
    VEC(struct set {
        const decl *of;
        str name;
        char *value;
    }) sets;
} spawn;

// What is set of each class of an Actor's, its own last. The rest its prefab has
static void put_parts_of(sb *out, const decl *d, const spawn *s)
{
    bool any = false;
    for (int i = 0; i < s->sets.count; i++) {
        const struct set *one = &s->sets.items[i];
        bool again = one->of != d; // The last to set a field is the one that does
        for (int k = i + 1; k < s->sets.count; k++) again |= s->sets.items[k].of == d && str_eq(s->sets.items[k].name, one->name);
        if (again) continue;
        if (any) sb_put(out, ", ");
        else sb_printf(out, ", %s { ", part_name(d));
        sb_printf(out, "%s = %s", safe(one->name), one->value);
        any = true;
    }
    if (any) sb_put(out, " }");
}

static void put_parts(sb *out, const decl *d, const spawn *s)
{
    if (d->parent) put_parts(out, d->parent, s);
    put_parts_of(out, d, s);
}

static void tell_spawns(lowering *l, const decl *d);

static char *spawn_text(lowering *l, const spawn *s)
{
    sb out = {0};
    acts(l, "spawns an Actor");
    if (!s->chosen) tell_spawns(l, s->of); // One that's chosen is named where it's set
    sb_printf(&out, "Spawn(%s", s->chosen ? s->chosen : prefab_of(l, s->of));
    put_parts(&out, s->of, s);
    for (int i = 0; i < s->sets.count; i++) { // Its components'
        const decl *d = s->sets.items[i].of;
        bool said = is_a(s->of, d);
        for (int k = 0; k < i; k++) said |= s->sets.items[k].of == d;
        if (!said) put_parts_of(&out, d, s);
    }
    l->scales = l->scales || s->whole || s->scale; // A scale it's spawned at, maybe not its class's (put_wheels_rescale)
    if (l->scales && l->sizes) resizes(l); // Sized again by the scale it has
    if (s->whole) sb_printf(&out, ", %s", s->whole);
    else {
        sb_printf(&out, ", Transform { localPosition = %s", s->at);
        if (s->turn) sb_printf(&out, ", localRotation = %s", s->turn);
        if (s->scale) sb_printf(&out, ", localScale = %s", s->scale);
        sb_put(&out, " }");
    }
    if (s->owner) sb_printf(&out, ", Owner { player = %s }", s->owner);
    if (s->keeps_scale) sb_put(&out, ", UnrealKeepsScale");
    sb_put(&out, ")");
    return out.data;
}

// What Match::Spawn<AClass>(...), or Match::Spawn(Class, ...), is given. False after an error.
static bool spawn_given(lowering *l, const expr *call, spawn *s)
{
    value first = call->args.count ? lower_for(l, call->args.items[0], &t_vec3) : made("", &t_void);
    const int by = first.type->kind == K_CLASS;
    s->of = call->type ? call->type->of : by ? first.type->of : NULL;
    if (!call->type && first.type->kind == K_BAD) return false; // Said already
    if (!s->of || !s->of->simulated || s->of->component) {
        SAY(l, call->at, "PUE0005: Match::Spawn takes the simulated class to put in the match: Match::Spawn<ABullet>(Location), or a TSubclassOf: Match::Spawn(Class, Location)");
        if (s->of && (s->of->component || s->of->apart)) NOTE(l, STR_FMT " is a part of an Actor: spawn the Actor that has it", STR_ARG(s->of->name));
        else if (call->type && call->type->of) NOTE(l, STR_FMT " doesn't derive from ASimulatedActor", STR_ARG(call->type->of->name));
        return false;
    }
    if (!takes(l, call, 1 + by, 2 + by)) return false;
    if (by) {
        if (!is_a(first.type->of, s->of)) {
            SAY(l, call->at, "PUE0005: " STR_FMT " isn't of a class that derives from " STR_FMT, STR_ARG(first.type->name), STR_ARG(s->of->name));
            return false;
        }
        s->of = first.type->of;
        s->chosen = first.s;
        first = lower_for(l, call->args.items[1], &t_vec3);
    }
    if (is_transform(first.type) && call->args.count == 1 + by) s->whole = spawned_place(l, first, call->at);
    else s->at = as(l, first, &t_vec3, call->at);
    if (call->args.count == 2 + by) s->turn = arg(l, call, 1 + by, &t_quat);
    return true;
}

static const type *pointer_to(decl *of)
{
    type *t = NEW(type);
    t->kind = of->asset ? K_ASSET : K_OBJECT;
    t->of = of;
    t->name = of->name;
    return t;
}


// The Actor a trace or an overlap passes by, where its argument `at` says one: `default` for none, NULL after an error
// `several`: whether it's a list of them, NULL where only one goes
static const char *passed_by(lowering *l, const expr *call, const int at, const char *usage, bool *several)
{
    if (several) *several = false;
    if (call->args.count <= at) return "default";
    const expr *i = call->args.items[at];
    if (several && i->kind == E_MAKE && !i->type) { // {this, Mate}
        if (i->args.count == 0) return "default";
        if (i->args.count == 1) return passed_by(l, i, 0, usage, NULL);
        *several = true;
        const type each = {.kind = K_LIST, .item = pointer_to(cpp_find(&l->prog, str_from("ASimulatedActor"))), .name = {"TArray", 6}};
        const value all = lower_for(l, i, &each);
        return all.type->kind == K_BAD ? NULL : once(l, made(all.s, &each), &each, i->at);
    }
    const value v = i->kind == E_THIS ? made((char *)(uintptr_t)me(l), pointer_to(l->m->owner)) : lower_expr(l, i);
    if (v.type->kind == K_OBJECT && !is_wheel(v.type)) return v.s;
    if (several && v.type->kind == K_LIST && v.type->item->kind == K_OBJECT && !is_wheel(v.type->item)) {
        *several = true;
        return v.every ? every_one(l, i).s : v.s;
    }
    if (v.type->kind == K_NULL) return "default";
    if (v.type->kind != K_BAD) SAY(l, i->at, "PUE0005: %s: Match::%s", several ? "the Actor to pass by goes here, a TArray of them, or nullptr" : "an Actor goes here", usage);
    if (is_wheel(v.type)) NOTE(l, "a wheel is no Actor: write Wheel->GetOwner(), the Actor it's on");
    return NULL;
}

// Match::Keep(this): the Actor stays in the match when a level opens, as Unity's DontDestroyOnLoad keeps an object
// (Scene.Keep), and what's attached to it. One that's attached itself goes with what it's on
static value keep_call(lowering *l, const expr *call)
{
    const char *who = passed_by(l, call, 0, "Keep(this)", NULL);
    if (!who) return lost(l);
    if (!strcmp(who, "default")) {
        SAY(l, call->args.items[0]->at, "PUE0005: Match::Keep keeps an Actor: Match::Keep(this)");
        return lost(l);
    }
    acts(l, "changes the match");
    if (l->attaches) put(l, call->at, "Scene.Keep(%s, \"Match::Keep was given an Actor that's attached to another, and goes with it: keep the one it's attached to, or DetachFromActor first\");", who);
    else put(l, call->at, "Scene.Keep(%s);", who);
    put(l, call->at, "UnrealKeepShapes();");
    l->keeps = true;
    return made("", &t_void);
}

static char *default_of(lowering *l, const type *t, loc at);
static bool op(const expr *e, const char *what);
static void write_to(lowering *l, value to);
static char *settled(lowering *l, value to, char *s, const type *t, bool sets, loc at);
static void put_code(lowering *l, const char *all);
static void put_rides(lowering *l);

static bool can_change(lowering *l, const expr *e, value v);
static void screens(lowering *l, unsigned bits);
static void resizes(lowering *l); // places.inc
static void put_change(lowering *l, loc at, value to, const char *before, const char *after);
#include "clock.inc"
#include "result.inc"
#include "traces.inc"
#include "visibility.inc"
#include "cameras.inc"
#include "geometry.inc"
#include "chunks.inc"
#include "cars.inc"
#include "avoidance.inc"
#include "animator.inc"
#include "timers.inc"
#include "lifespans.inc"
#include "killz.inc"

// Match::MoveCapsule(Motion, MaxStepHeight, WalkableFloorAngle, PlaneNormal): this Actor's, through the collision as the last step left it
static value capsule_call(lowering *l, const expr *call)
{
    if (!takes(l, call, 1, 4)) return lost(l);
    decl *d = cpp_find(&l->prog, str_from("FCapsuleMove"));
    use(l, d);
    l->physics = l->uses_capsule = true;
    reach(l, N_PHYSICS | N_TIME);
    const char *motion = arg(l, call, 0, &t_vec3);
    const char *step = call->args.count > 1 ? arg(l, call, 1, &t_float) : "45.0", *angle = call->args.count > 2 ? arg(l, call, 2, &t_float) : "45.0";
    const char *across = call->args.count > 3 ? text(", %s", arg(l, call, 3, &t_vec3)) : "";
    const bool kept = l->line != call; // What it met isn't asked for on a line of its own
    char *moved = kept ? text("purrMoved%d", ++l->made) : "";
    put(l, call->at, "%sUnrealMoveCapsule(purrPhysics, %s, %s, %s, %s, %s, %s, purrTime.delta%s);", kept ? text("FCapsuleMove %s = ", moved) : "", world(l, false), me(l), place(l, true), motion, step, angle, across);
    if (!kept) return made("", &t_void);
    type *t = NEW(type);
    *t = (type){.kind = K_STRUCT, .of = d, .name = d->name};
    return (value){.s = moved, .type = t, .simple = true};
}

// Match::CapsuleHalfHeight(), and Match::SetCapsuleHalfHeight(HalfHeight): its feet stay where they are, and it's false
// where what's over it leaves no room
static value capsule_size_call(lowering *l, const expr *call, const bool sets)
{
    if (!takes(l, call, sets, sets)) return lost(l);
    l->physics = l->uses_capsule = true;
    use(l, cpp_find(&l->prog, str_from("FCapsuleMove"))); // What's written beside these two has it
    if (!sets) return made(text("UnrealCapsuleHalfHeight(%s, %s)", world(l, false), me(l)), &t_float);
    reach(l, N_PHYSICS);
    const char *half = arg(l, call, 0, &t_float);
    return made(text("UnrealSizeCapsule(purrPhysics, %s, %s, %s, %s)", world(l, true), me(l), place(l, false), half), &t_bool);
}

// Match::FloorMotion(): how far what this Actor's capsule stands on goes this tick, and the character movement's
// Purr::FloorMotion(Weight, Across, bLands), which also presses down on it, and is carried on by what moves it later in the tick
static value floor_call(lowering *l, const expr *call, const bool rides)
{
    if (!takes(l, call, rides ? 3 : 0, rides ? 3 : 0)) return lost(l);
    if (rides) l->uses_shoves = l->uses_push_at = l->uses_rides = true;
    else l->asks_floor = true;
    l->physics = l->uses_capsule = true;
    use(l, cpp_find(&l->prog, str_from("FCapsuleMove")));
    reach(l, N_PHYSICS | N_TIME);
    // Under a time scale a floor goes its whole way in the ticks that have the physics step (clock.inc)
    if (!rides) return made(text("UnrealFloorGoes(purrPhysics, %s, %s, %s, purrTime)", world(l, false), me(l), place(l, false)), &t_vec3);
    const char *weight = arg(l, call, 0, &t_float), *across = arg(l, call, 1, &t_vec3), *lands = arg(l, call, 2, &t_bool);
    return made(text("UnrealRides(purrPhysics, %s, %s, %s, purrTime, %s, %s, %s)", world(l, true), me(l), place(l, false), weight, across, lands), &t_vec3);
}

// The character movement's Purr::PushBeside(Way, bGoes, First, On, bByMass, bAtHeight, Height): what its capsule stands beside, that way
static value push_call(lowering *l, const expr *call)
{
    if (!takes(l, call, 7, 7)) return lost(l);
    l->physics = l->uses_capsule = l->uses_shoves = l->uses_push_at = true;
    use(l, cpp_find(&l->prog, str_from("FCapsuleMove")));
    reach(l, N_PHYSICS | N_TIME);
    const char *way = arg(l, call, 0, &t_vec3), *goes = arg(l, call, 1, &t_bool), *first = arg(l, call, 2, &t_float), *on = arg(l, call, 3, &t_float);
    const char *mass = arg(l, call, 4, &t_bool), *offset = arg(l, call, 5, &t_bool), *height = arg(l, call, 6, &t_float);
    put(l, call->at, "UnrealPushBeside(purrPhysics, %s, %s, %s, %s, %s, %s, %s, %s, %s, %s, purrTime.delta);", world(l, false), me(l), place(l, false), way, goes, first, on, mass, offset, height);
    return made("", &t_void);
}

// The path following's Purr::CapsuleOf(Actor), and its Purr::SayNoWay(Agent, AreaMask, Feet, To)
static value walker_call(lowering *l, const expr *call, const bool says)
{
    if (!takes(l, call, says ? 4 : 1, says ? 4 : 1)) return lost(l);
    l->physics = true;
    if (!says) {
        const value who = lower_expr(l, call->args.items[0]);
        if (who.type->kind == K_BAD) return lost(l);
        own_need(l, "UnrealCapsuleOf(");
        return made(text("UnrealCapsuleOf(%s, %s)", world(l, false), who.s), &t_vec3);
    }
    own_need(l, "UnrealSayNoWay(");
    const char *const agent = arg(l, call, 0, &t_name), *const mask = arg(l, call, 1, &t_int), *const feet = arg(l, call, 2, &t_vec3);
    put(l, call->at, "UnrealSayNoWay(%s, Navigation.AgentType { name = %s }, %s, %s, %s);", me(l), agent, mask, feet, arg(l, call, 3, &t_vec3));
    return made("", &t_void);
}

// Sent as an event is, and it's a packet
static void packet_note(lowering *l, const type *t)
{
    if (t->kind == K_STRUCT && derives(&l->prog, t->of, "FMatchPacket"))
        NOTE(l, STR_FMT " is a packet, which one machine sends others beside the match: SendPacket(Packet) of UPurrMatch, from Tick, BeginPlay or an ON(AShot, Local) method. "
            "For what the match does on every machine, derive it from FMatchEvent", STR_ARG(t->of->name));
}

static value level_time(lowering *l, const expr *call);
static value match_call(lowering *l, const expr *call, const str n)
{
    value clock;
    if (str_eq_c(n, "WaitUntil") || str_eq_c(n, "WaitWhile") || str_eq_c(n, "Wait") || str_eq_c(n, "NextTick")) {
        const char *given = str_eq_c(n, "Wait") ? "1.5f" : str_eq_c(n, "NextTick") ? "" : "[this] { return bReady; }";
        SAY(l, call->at, "PUE0002: Match::" STR_FMT " waits by co_await, on a line of its own: co_await Match::" STR_FMT "(%s);", STR_ARG(n), STR_ARG(n), given);
        return lost(l);
    }
    if (str_eq_c(n, "MoveCapsule")) return capsule_call(l, call);
    if (str_eq_c(n, "FloorMotion")) return floor_call(l, call, false);
    if (str_eq_c(n, "CapsuleHalfHeight") || str_eq_c(n, "SetCapsuleHalfHeight")) return capsule_size_call(l, call, str_eq_c(n, "SetCapsuleHalfHeight"));
    if (str_eq_c(n, "GravityZ") && takes(l, call, 0, 0)) {
        l->physics = true;
        reach(l, N_PHYSICS);
        return (value){.s = "purrPhysics.gravity.z", .type = &t_float, .simple = true};
    }
    if (clock_call(l, call, n, &clock)) return clock;
    if (str_eq_c(n, "TimeSinceLevelLoad")) return level_time(l, call);
    if (str_eq_c(n, "Result")) return result_call(l, call);
    if (str_eq_c(n, "Finish")) {
        if (!takes(l, call, 0, 0)) return lost(l);
        acts(l, "ends the match");
        put(l, call->at, "Scene.Finish();");
        return made("", &t_void);
    }
    if (str_eq_c(n, "RandRange") || str_eq_c(n, "FRandRange") || str_eq_c(n, "FRand") || str_eq_c(n, "VRand")) acts(l, "takes a random number");
    if (str_eq_c(n, "RandRange") && takes(l, call, 2, 2))
        return made(text("Random.NextInt(%s, %s + 1)", arg(l, call, 0, &t_int), wrap((value){.s = arg(l, call, 1, &t_int), .compound = call->args.items[1]->kind != E_NUMBER})), &t_int);
    if (str_eq_c(n, "FRandRange") && takes(l, call, 2, 2))
        return made(text("Random.NextFloat(%s, %s)", arg(l, call, 0, &t_float), arg(l, call, 1, &t_float)), &t_float);
    if (str_eq_c(n, "FRand") && takes(l, call, 0, 0)) return made("Random.NextFloat()", &t_float);
    if (str_eq_c(n, "VRand") && takes(l, call, 0, 0)) return made("Random.NextFloat3Direction()", &t_vec3);
    if (str_eq_c(n, "Send") && takes(l, call, 1, 1)) {
        const value v = lower_expr(l, call->args.items[0]);
        if (v.type->kind != K_STRUCT || !v.type->of->is_event) {
            if (v.type->kind != K_BAD) SAY(l, call->at, "PUE0005: Match::Send sends an event, a USTRUCT that derives from FMatchEvent");
            packet_note(l, v.type);
            return lost(l);
        }
        if (!v.type->of->sent_to_match) l->grew = true;
        v.type->of->sent_to_match = true;
        v.type->of->sent_at = call->at;
        acts(l, "sends an event");
        put(l, call->at, "Send(%s);", v.s);
        return made("", &t_void);
    }
    if (str_eq_c(n, "Keep") && takes(l, call, 1, 1)) return keep_call(l, call);
    bool multi, objects;
    if (trace_of(n, &multi, &objects) >= 0) return trace_call(l, call, n, NULL);
    if (sweep_of(n)) return sweep_call(l, call, n);
    if (overlap_of(n) >= 0) return overlap_call(l, call, n, NULL);
    if (str_eq_c(n, "Rewind")) return rewind_call(l, call);
    if (str_eq_c(n, "Spawn")) {
        spawn s = {0};
        if (!spawn_given(l, call, &s)) return lost(l);
        value v = made(spawn_text(l, &s), pointer_to(call->type ? call->type->of : s.of));
        v.fresh = true;
        v.chosen = s.chosen != NULL;
        return v;
    }
    if (str_eq_c(n, "FindAll")) return listed_now(l, call->at, every_one(l, call));
    SAY(l, call->at, "PUE0007: Match has no " STR_FMT, STR_ARG(n));
    NOTE(l, "it has DeltaTime, Time, Tick, FixedDeltaTime, FixedTime, UnscaledDeltaTime, UnscaledTime, TimeSinceLevelLoad, TimeScale, SetTimeScale, Result, Finish, Spawn, FindAll, Send, Keep, LineTrace, SphereTrace, "
            "BoxTrace and CapsuleTrace (each with Multi, ForObjects or both after it), ActorSweep, ActorSweepMulti, SphereOverlapActors, BoxOverlapActors, CapsuleOverlapActors, Rewind, MoveCapsule, FloorMotion, CapsuleHalfHeight, SetCapsuleHalfHeight, GravityZ, RandRange, FRandRange, FRand and VRand, and co_await waits for Wait and NextTick");
    return lost(l);
}

static int depth_of(const decl *d)
{
    int depth = 0;
    for (; d; d = d->parent) depth++;
    return depth;
}

// The methods that stand in for `m` in the classes of `seen` and what derives from it, the deepest first
static methods overriders(const lowering *l, const method *m, const decl *seen)
{
    methods all = {0};
    int i = 0, k = 0;
    for (method *own; m->is_virtual && (own = cpp_next(&l->prog, m->name, &i, &k));) {
        const decl *d = l->prog.decls.items[i];
        const method *from = own;
        while (!m->owner->face && from && from != m) from = from->over;
        if (m->owner->face ? own->hidden || !cpp_same(own, m) : !from) continue; // An interface's: what the class has of its name and parameters
        k = INT_MAX; // A class has one
        if ((!d->simulated && !d->asset) || d == m->owner || !is_a(d, m->owner) || !is_a(d, seen)) continue;
        if (own->absent || (own->pure && !own->from)) continue; // A pure one again: what's of its class has a deeper one
        vec_push(all, own);
        for (int k = all.count - 1; k > 0 && depth_of(all.items[k]->owner) > depth_of(all.items[k - 1]->owner); k--) {
            method *const up = all.items[k];
            all.items[k] = all.items[k - 1];
            all.items[k - 1] = up;
        }
    }
    return all;
}

// Whether a class has nothing for `m`, a method of its own or of what it derives from, and no class under it that says so
// is all there is of it: what an interface asks for and a Blueprint of a C++ class gives nothing for
static bool gives_none(const lowering *l, const method *m)
{
    return m->absent && !overriders(l, m, m->owner).count;
}

// Whether a function is none of a simulated class's (functions.inc)
static bool loose(const method *m)
{
    return !m->owner->simulated && !m->owner->apart;
}

static type *struct_type(decl *d)
{
    type *t = NEW(type);
    *t = (type){.kind = K_STRUCT, .of = d, .name = d->name};
    return t;
}

// `const AHero& Hero` is the pointer the match has of one
static void settle_params(method *m)
{
    for (int i = 0; i < m->params.count; i++) {
        param *p = &m->params.items[i];
        if (p->type->kind != K_BAD || !p->type->of || (!points_at(p->type->of) && !p->type->of->asset) || !p->refers) continue;
        p->type = pointer_to(p->type->of);
        p->changes = p->refers = false;
    }
}

// Whether a USTRUCT's method changes what it's called on, its first local
static bool sets_self(const method *m)
{
    return loose(m) && !m->is_static && m->changed.count && m->changed.items[0];
}

static const type *self_type(decl *d); // assets.inc
static char *purr_name(const method *m);
static bool read_method(lowering *l, const expr *call, method *m, const value *on, value *gives);
static methods methods_named(lowering *l, decl *d, str n);
static method *pick(lowering *l, const methods *all, const expr *call, const value *self);
static bool takes_all(lowering *l, const expr *call, const method *m, const char *name);
static value function_call(lowering *l, const expr *call, const methods *all, const value *self);
static bool any_to(const lowering *l, const decl *face, int who); // interfaces.inc
static void say_none(lowering *l, loc at, const decl *face, int who);
static bool scoped_call(lowering *l, const expr *call, str of, str n, value *gives);
static bool named_call(lowering *l, const expr *call, str n, value *gives);
static bool hidden_call(lowering *l, const expr *call, str n, value *gives);
static void lower_method(lowering *l, method *m);
static bool own_operator(lowering *l, const expr *e, value a, value b, const char *sign, value *gives);
static method *own_equals(lowering *l, const type *t);
static char *same_items(lowering *l, loc at, value a, const char *b);
static char *said_function(const method *m);
static bool may_refer(const lowering *l, str n);
static bool ask_function(lowering *l, const expr *written, const value *items, int count, value *gives);
static bool takes_all(lowering *l, const expr *call, const method *m, const char *name);
static bool ends_in(str whole, str part);
static bool gives_itself(lowering *l, method *m);

// Whether a method can wait, as a coroutine of C++'s that FMatchTask makes
static bool waits(const method *m)
{
    return m->returns->kind == K_TASK;
}

// The VIEW_CALL a method is or overrides, whose event a call of it sends. NULL for any other method
static method *view_call_of(method *m)
{
    if (m->mark != M_VIEW_CALL) return NULL;
    while (m->over && m->over->mark == M_VIEW_CALL) m = m->over;
    return m;
}

static bool view_call_carries(const type *t)
{
    if (holds_constraint(t) || holds_placed(t)) return false; // Its Actor is, whose UPROPERTY it is
    return number(t) || t->kind == K_BOOL || t->kind == K_STRING || vector(t) || t->kind == K_QUAT || t->kind == K_TURN
        || t->kind == K_PLAYER || t->kind == K_ENUM || t->kind == K_OBJECT || t->kind == K_ASSET || (t->kind == K_STRUCT && !holds_more(t) && !is_input(t));
}

typedef VEC(char *) texts;

// The event of a VIEW_CALL sent, with what it's handed: each machine plays the method for it after the tick (put_view_call)
static void send_shown(lowering *l, const loc at, method *m, const char *on, const texts *given)
{
    if (!m->sent) m->sent = l->grew = true;
    int line = 0;
    for (int i = 0; i < m->owner->methods.count && m->owner->methods.items[i] != m; i++) line += view_call_of(m->owner->methods.items[i]) == m->owner->methods.items[i];
    sb sent = {0};
    sb_printf(&sent, "Send(PurrShown_" STR_FMT "_" STR_FMT " { self = %s, line = %d", STR_ARG(m->owner->name), STR_ARG(m->name), m->is_static ? "default" : on ? on : me(l), line);
    for (int i = 0; i < m->params.count; i++) sb_printf(&sent, ", a%d = %s", i, view_call_carries(m->params.items[i].type) ? given->items[i] : "default");
    acts(l, text("plays " STR_FMT ", a VIEW_CALL", STR_ARG(m->name)));
    put(l, at, "%s });", sent.data);
}

// A VIEW_CALL called by simulated code. `on`: the entity it's called on, NULL for this one
static value view_call(lowering *l, const expr *call, method *m, const char *on)
{
    if (!takes_all(l, call, m, text(STR_FMT, STR_ARG(m->name)))) return lost(l);
    if (l->line != call) {
        SAY(l, call->at, "PUE0002: " STR_FMT " is a VIEW_CALL: it plays after the tick and gives nothing back. Call it on a line of its own: " STR_FMT "(...);",
            STR_ARG(m->name), STR_ARG(m->name));
        return lost(l);
    }
    texts given = {0};
    for (int i = 0; i < m->params.count; i++) { // What the call leaves out is sent as its default
        const param *p = &m->params.items[i];
        vec_push(given, view_call_carries(p->type) ? lower_as(l, i < call->args.count ? call->args.items[i] : cpp_parse_value(&l->prog, p->value), p->type).s : NULL);
    }
    send_shown(l, call->at, m, on, &given);
    return made("", &t_void);
}

// `on`: another entity it's called on, NULL for this one. `seen`: the class it's known as here, NULL where the code
// names whose method it wants (Super::Hurt)
static void say_read_only(lowering *l, loc at, value v);

#include "versions.inc"

// A member with no UPROPERTY, which only this machine has. A timer, and a machine or a tree, are the match's own way
static const field *plain_of(const decl *d, const str name)
{
    for (; d; d = d->parent)
        for (int i = 0; d->simulated && i < d->plain.count; i++) {
            const field *f = &d->plain.items[i];
            if (!str_eq(f->name, name)) continue;
            const bool own = f->constant || !f->type || f->type->kind == K_TIMER || f->type->kind == K_BODY || f->type->kind == K_ANIMATOR || is_machine_type(f->type)
                || str_starts_with_c(f->type->name, "TBehaviorTree");
            return own ? NULL : f;
        }
    return NULL;
}

// ---------------------------------------------------------------------------
// A method with no mark that other code calls does what its caller may: one that has what's this machine's is this machine's,
// and simulated code's call of it is the error, not its line. One that changes the match too is wrong in itself

static bool only_shows(const method *m) { return m->helper && m->shows_at.line && !m->sims; }

static const char *where_of(const loc at)
{
    const char *path = diag_source(at.file)->path, *name = path;
    for (; *path; path++)
        if (*path == '/' || *path == '\\') name = path + 1;
    return text("%s:%d", name, at.line);
}

static void say_mixed(method *m)
{
    m->said_mixed = true;
    const char *const uses = m->shows_by ? "calls" : "uses";
    if (m->changes_at.line && m->changes_what) diag_error_rule(m->shows_at, "PUE0006: " STR_FMT " %s " STR_FMT ", which is this machine's, and changes what is the match's: %s (%s)", STR_ARG(m->name), uses, STR_ARG(m->shows), m->changes_what, where_of(m->changes_at));
    else diag_error_rule(m->shows_at, "PUE0006: " STR_FMT " %s " STR_FMT ", which is this machine's, and changes the match too", STR_ARG(m->name), uses, STR_ARG(m->shows));
    if (m->shows_by) diag_note("mark " STR_FMT " VIEW_CALL() UFUNCTION(), and each machine runs it after the tick, or call it from Tick", STR_ARG(m->shows));
    else diag_note("write this line in a method of its own, marked VIEW_CALL() UFUNCTION(), and call that here%s", m->shows_bare ? text(". If " STR_FMT " is the match's, put UPROPERTY() before it", STR_ARG(m->shows)) : "");
}

// A line of simulated code has what's this machine's. True where it's no error of the line: its method is a helper, and what
// calls it says so
static bool shows(lowering *l, const loc at, const str name, const bool bare)
{
    method *const m = l->m;
    if (!m || m->mark || l->part) return false;
    if (!m->shows_at.line) {
        m->shows_at = at;
        m->shows = name;
        m->shows_bare = bare;
    }
    if (!l->said || l->again || !m->helper) return false;
    if (m->sims && !m->said_mixed) say_mixed(m);
    return true;
}

// ...and here it calls `m`. True where `m` is this machine's
static bool says_shows(lowering *l, const loc at, method *m)
{
    if (m->mark || !l->m) return false;
    if (!l->said) {
        for (int i = 0; i < l->m->helped.count; i++)
            if (l->m->helped.items[i].to == m) return false;
        vec_push(l->m->helped, ((helped){m, at}));
        return false;
    }
    if (!only_shows(m)) return false;
    if (only_shows(l->m)) return true;
    if (l->again) return true;
    const method *root = m;
    for (int depth = 0; root->shows_by && depth < 64; depth++) root = root->shows_by;
    const char *const through = root == m ? "it" : text("it calls " STR_FMT ", which", STR_ARG(root->name));
    diag_error_rule(at, "PUE0006: " STR_FMT " is this machine's, as %s uses " STR_FMT " (%s): simulated code can't call it", STR_ARG(m->name), through, STR_ARG(root->shows), where_of(root->shows_at));
    const char *const bare = root->shows_bare ? text(". If " STR_FMT " is the match's, put UPROPERTY() before it", STR_ARG(root->shows)) : "";
    if (m->returns->kind != K_VOID) diag_note("what one machine has isn't the same on every other: work it out from the match's fields%s", bare);
    else if (!m->owner->simulated || m->is_static) diag_note("call it in a method marked VIEW_CALL() UFUNCTION(), and call that here: each machine runs it after the tick%s", bare);
    else diag_note("mark it VIEW_CALL() UFUNCTION(), and each machine runs it after the tick. To show how the match is every frame, call it from Tick%s", bare);
    return true;
}

static bool changes_here(const lowering *l, method *m);

// Before the errors are said: which methods are helpers, and what each changes and has
static void find_helpers(const lowering *l)
{
    for (int i = 0; i < l->prog.decls.count; i++)
        for (int k = 0; k < l->prog.decls.items[i]->methods.count; k++) {
            const method *m = l->prog.decls.items[i]->methods.items[k];
            for (int c = 0; m->reached && c < m->helped.count; c++)
                if (m->helped.items[c].to != m) m->helped.items[c].to->helper = true;
        }
    for (int i = 0; i < l->prog.decls.count; i++)
        for (int k = 0; k < l->prog.decls.items[i]->methods.count; k++) {
            method *m = l->prog.decls.items[i]->methods.items[k];
            if (m->helper) m->sims = (m->from && changes_here(l, m)) || changes_match(does(l, m));
        }
    for (bool more = true; more;) { // What one calls that shows, it shows
        more = false;
        for (int i = 0; i < l->prog.decls.count; i++)
            for (int k = 0; k < l->prog.decls.items[i]->methods.count; k++) {
                method *m = l->prog.decls.items[i]->methods.items[k];
                for (int c = 0; m->helper && !m->shows_at.line && c < m->helped.count; c++) {
                    method *const to = m->helped.items[c].to;
                    if (to == m || !only_shows(to)) continue;
                    m->shows_at = m->helped.items[c].at;
                    m->shows = to->name;
                    m->shows_by = to;
                    more = true;
                }
            }
    }
}

// Whether `m` is one of the project's .purr files that C++ can't have, whose header says why
static bool says_instead(lowering *l, const loc at, const method *m)
{
    if (m->instead) SAY(l, at, "PUE0007: %s", m->instead);
    return m->instead;
}

static value call_reached(lowering *l, const expr *call, method *m, const value *on, const decl *seen)
{
    method *const shown = view_call_of(m);
    if (shown && !seen && !shown->is_static) {
        SAY(l, call->at, "PUE0002: " STR_FMT " is a VIEW_CALL, which each machine plays as the Actor's own class has it: simulated code can't ask for one class's",
            STR_ARG(m->name));
        NOTE(l, "write " STR_FMT "(...)", STR_ARG(m->name));
        return lost(l);
    }
    if (shown) return view_call(l, call, shown, on ? on->s : NULL);
    const methods over = seen ? overriders(l, m, seen) : (methods){0};
    if (seen && seen->face && !over.count) {
        if (!any_to(l, seen, 0)) say_none(l, call->at, seen, 0);
        else {
            SAY(l, call->at, "PUE0009: no simulated class that implements " STR_FMT " has " STR_FMT ", so this does nothing", STR_ARG(seen->name), STR_ARG(m->name));
            NOTE(l, "give one it: virtual " STR_FMT " " STR_FMT "%s(%s)%s override;", STR_ARG(said_name(m->returns)), STR_ARG(m->name), m->executes ? "_Implementation" : "", m->params.count ? "..." : "", m->constant ? " const" : "");
        }
        return lost(l);
    }
    if (m->absent && !over.count) {
        if (!takes_all(l, call, m, text(STR_FMT, STR_ARG(m->name)))) return lost(l);
        for (int i = 0; i < call->args.count; i++) { // What it's given is worked out all the same
            const char *const given = moves_on(l, call->args.items[i]) ? lower_as(l, call->args.items[i], m->params.items[i].type).s : "";
            if (strchr(given, '(')) put(l, call->at, "_ = %s;", given);
        }
        if (m->returns->kind == K_VOID) because(l, "its class has no body for this method of its interface's");
        return made(m->returns->kind == K_VOID ? "" : default_of(l, m->returns, call->at), m->returns);
    }
    if (says_instead(l, call->at, m)) return lost(l);
    if (m->owner->shared && m->purr) return own_call(l, call, m, &(value){.s = (char *)(uintptr_t)(on && !on->own ? wrap(*on) : me(l)), .type = &t_void, .simple = true}); // A .purr file's command
    if (!m->from && !(m->pure && over.count)) {
        SAY(l, call->at, "PUE0009: " STR_FMT "::" STR_FMT " has no body in the project's sources", STR_ARG(m->owner->name), STR_ARG(m->name));
        return lost(l);
    }
    if (m->local) {
        if (shows(l, call->at, m->name, false)) return lost(l);
        SAY(l, call->at, "PUE0006: " STR_FMT " is this machine's: simulated code can't call it", STR_ARG(m->name));
        return lost(l);
    }
    for (int i = -1; i < over.count; i++) {
        method *one = i < 0 ? m : over.items[i];
        if (i >= 0 && !one->from && !view_call_of(one)) {
            SAY(l, call->at, "PUE0009: " STR_FMT "::" STR_FMT " has no body in the project's sources", STR_ARG(one->owner->name), STR_ARG(one->name));
            return lost(l);
        }
        if (says_shows(l, call->at, one)) return lost(l);
    }
    if (!takes_all(l, call, m, text(STR_FMT, STR_ARG(m->name)))) return lost(l);
    texts args = {0};
    for (int i = 0; i < call->args.count; i++) {
        const param *p = &m->params.items[i];
        const value v = p->changes ? lower_place(l, call->args.items[i], p->type) : lower_for(l, call->args.items[i], p->type);
        if (p->changes && v.type->kind != K_BAD) {
            if (!same(v.type, p->type)) {
                SAY(l, call->args.items[i]->at, "PUE0005: this is " STR_FMT ", and " STR_FMT "& goes here", STR_ARG(said_name(v.type)), STR_ARG(said_name(p->type)));
                return lost(l);
            }
            if (!lend(l, call->args.items[i], v)) return lost(l);
        }
        vec_push(args, p->changes ? v.s : as(l, v, p->type, call->args.items[i]->at));
    }
    for (int i = call->args.count; i < m->params.count; i++) // Its defaults
        vec_push(args, lower_as(l, cpp_parse_value(&l->prog, m->params.items[i].value), m->params.items[i].type).s);
    sb all_args = {0};
    sb_put(&all_args, "");
    for (int i = 0; i < args.count; i++) sb_printf(&all_args, "%s%s", i ? ", " : "", args.items[i]);
    return call_written(l, call, m, on, seen, all_args.data, &args);
}

static bool hand_any(lowering *l, const expr *call, method *m, const value *on, const decl *seen); // handed.inc

static value call_method(lowering *l, const expr *call, method *m, const value *on, const decl *seen)
{
    value gives;
    if (!m->params.count && call->args.count == 1 && str_eq_c(m->name, "FellOutOfWorld")) ((expr *)(uintptr_t)call)->args.count = 0; // killz.inc
    calls_avoids(l, call, m);
    if (hand_any(l, call, m, on, seen)) return made("", &t_void);
    if (m->refers && !(seen && overriders(l, m, seen).count) && read_method(l, call, m, on, &gives)) return gives;
    settle_params(m);
    gives = call_reached(l, call, m, on, seen);
    if (m->refers) gives.gave = m;
    return gives;
}

#define SHORTEST "0.00000001" // How long squared a vector has a way from: Unreal's UE_SMALL_NUMBER

static value vector_call(lowering *l, const expr *call, const value v, const str n)
{
    const unreal_sum *sum = unreal_sum_of(str_from(text(STR_FMT ".", STR_ARG(v.type->name))), n);
    if (sum) return sum_call(l, call, sum, v.s);
    if (v.type->kind != K_VEC2 && v.type->kind != K_VEC3) {
        SAY(l, call->at, "PUE0002: simulated code can't call " STR_FMT "::" STR_FMT, STR_ARG(v.type->name), STR_ARG(n));
        NOTE(l, "%s", v.type->kind == K_VEC4 ? "it has Size, SizeSquared, Size3, Equals, IsNearlyZero3 and ToString" : v.type->kind == K_INT2 ? "it has Size, SizeSquared, ComponentMin, ComponentMax, GetMin, GetMax and ToString"
            : "it has Size, ComponentMin, ComponentMax, GetMin, GetMax and ToString");
        return lost(l);
    }
    const bool flat = str_eq_c(n, "Size2D") || str_eq_c(n, "SizeSquared2D") || str_eq_c(n, "GetSafeNormal2D");
    const char *s = flat && v.type->kind == K_VEC3 ? text("%s.xy", wrap(v)) : v.s;
    if (str_eq_c(n, "Size") || str_eq_c(n, "Length") || str_eq_c(n, "Size2D")) return made(text("Math.Length(%s)", s), &t_float);
    if (str_eq_c(n, "SizeSquared") || str_eq_c(n, "SquaredLength") || str_eq_c(n, "SizeSquared2D")) return made(text("Math.LengthSq(%s)", s), &t_float);
    if (str_eq_c(n, "GetSafeNormal") || flat) {
        if (!takes(l, call, 0, 1)) return lost(l);
        char *const its = text(flat ? "UnrealSafeNormal(float3(%s, 0), %s)" : v.type->kind == K_VEC2 ? "UnrealSafeNormal2D(%s, %s)" : "UnrealSafeNormal(%s, %s)", s,
            call->args.count ? arg(l, call, 0, &t_float) : SHORTEST);
        unreal_sum_need(its, &l->sums);
        return made(its, v.type);
    }
    if (str_eq_c(n, "IsZero")) return made(text("(%s == default)", wrap(v)), &t_bool);
    SAY(l, call->at, "PUE0002: simulated code can't call " STR_FMT "::" STR_FMT, STR_ARG(v.type->name), STR_ARG(n));
    NOTE(l, "it has Size, SizeSquared, Size2D, GetSafeNormal, GetSafeNormal2D, GetClampedToMaxSize, ProjectOnTo, RotateAngleAxis, Rotation, GetAbs, Equals, IsZero, IsNearlyZero and ToString, "
        "and the static Dist, Dist2D, DistSquared, DotProduct, CrossProduct and VectorPlaneProject");
    return lost(l);
}

// An FQuat of length 1. One that's too short to be is no turn
static char *unit_quat(lowering *l, const expr *call, const value on)
{
    char *const its = text("UnrealSafeTurn(%s, %s)", on.s, call->args.count ? arg(l, call, 0, &t_float) : SHORTEST);
    unreal_sum_need(its, &l->sums);
    return its;
}

// Way.Normalize(): a vector's of length 1, a rotation's angles within half a turn. Too short to have a way, an FVector stays as it is and an FVector2D is 0
static value normalize_call(lowering *l, const expr *call, const value on)
{
    const bool turn = on.type->kind == K_TURN, way = !turn && on.type->kind != K_QUAT;
    if (!takes(l, call, 0, turn ? 0 : 1) || !can_change(l, call->a->a, on)) return lost(l);
    char *const to = on.type->kind == K_QUAT ? unit_quat(l, call, on) : text(turn ? "UnrealNormalized(%s)" : "Math.Normalize(%s)", on.s);
    unreal_sum_need(to, &l->sums);
    const char *does = way ? text("Math.LengthSq(%s) > %s", on.s, call->args.count ? arg(l, call, 0, &t_float) : SHORTEST) : NULL;
    if (way && l->line != call) {
        const char *const name = text("purrLong%d", ++l->made);
        put(l, call->at, "bool %s = %s;", name, does);
        does = name;
    }
    write_to(l, on);
    put_change(l, call->at, on, "", way ? text(" = %s ? %s : %s", does, to, on.type->kind == K_VEC2 ? "float2(0)" : on.s) : text(" = %s", to));
    return !way || l->line == call ? made("", &t_void) : (value){.s = (char *)(uintptr_t)does, .type = &t_bool, .simple = true};
}

static void write_to(lowering *l, const value to)
{
    // Set to another, it's no longer the Actor spawned
    const str name = to.local ? to.local->name : (str){NULL, 0};
    if (to.through) changes(l, to.through - 1);
    for (int i = 0; i < l->fresh.count; i++)
        if (to.fresh && (str_eq(l->fresh.items[i].name, name) || (!to.local && to.of && !to.entity && strcmp(to.s, text("self." STR_FMT, STR_ARG(l->fresh.items[i].name))) == 0)))
            l->fresh.items[i].name = (str){NULL, 0};
    for (int i = 0; i < l->locals.count; i++)
        if (to.local == &l->locals.items[i]) l->locals.items[i].fresh = false;
    if (to.local) changes(l, to.local->slot);
    else if (to.of && to.of->is_result) {
        reach(l, N_RESULT | N_RESULT_SET);
        l->result_set = true;
    } else if (to.of && !to.entity) reach_class(l, to.of, true);
    if (to.type->kind == K_TIMER && !l->keeps_timer) names_any(l, to);
}

// Whether a `t` has text or a container in it
static bool holds_more(const type *t)
{
    if (t->kind == K_STRING || t->kind == K_LIST || t->kind == K_MAP || t->kind == K_SET) return true;
    if (t->kind != K_STRUCT) return false;
    for (int i = 0; i < t->of->fields.count; i++)
        if (!t->of->fields.items[i].constant && holds_more(t->of->fields.items[i].type)) return true;
    return false;
}

// Which of the items on the way to `to`, outermost first, Purr can't change in place: a struct's text and containers are
// its item's copy. NULL for none. `sets`: `to` is set whole
static const part *copied(const value to, const bool sets)
{
    const char *p = to.path ? to.path : to.s;
    const part *found = NULL, *inner = NULL;
    for (const part *in = to.in; in; inner = in, in = in->outer)
        if (p[in->end] == '.' ? inner || holds_more(to.type) : !p[in->end] && !sets && (to.type->kind == K_STRING || to.type->kind == K_STRUCT)) found = in;
    return found;
}

// `before`, `to`, `after`: through a copy of each item that needs one
static char *change(lowering *l, const loc at, value to, const char *before, const char *after)
{
    const part *in = copied(to, strncmp(after, " = ", 3) == 0);
    if (!in) return text("%s%s%s;", before, to.s, after);
    // Copied, changed and put back. What gives a key is worked out once
    sb out = {0};
    sb_put(&out, "{ ");
    VEC(const part *) way = {0};
    for (const part *one = to.in; one; one = one->outer) vec_push(way, one);
    char *p = to.s;
    size_t end = 0;
    long long moved = 0;
    int i = way.count;
    do {
        const part *one = way.items[--i];
        const size_t key = (size_t)((long long)one->key + moved);
        end = (size_t)((long long)one->end + moved);
        char *said = text("%.*s", (int)(end - 1 - key), p + key);
        if (strchr(said, '(')) {
            const char *name = text("purrAt%d", ++l->made);
            sb_printf(&out, "%s %s = %s; ", type_name(l, one->key_type, at), name, said);
            p = text("%.*s%s%s", (int)key, p, name, p + end - 1);
            moved += (long long)strlen(name) - (long long)strlen(said);
            end = key + strlen(name) + 1;
        }
    } while (way.items[i] != in);
    const char *copy = text("purrItem%d", ++l->made), *item = text("%.*s", (int)end, p);
    value rest = to;
    rest.s = text("%s%s", copy, p + end);
    rest.in = NULL;
    moved += (long long)strlen(copy) - (long long)end;
    for (int k = i - 1; k >= 0; k--) { // Those inside it
        part *one = NEW(part);
        *one = *way.items[k];
        one->key = (size_t)((long long)one->key + moved);
        one->end = (size_t)((long long)one->end + moved);
        one->outer = rest.in;
        rest.in = one;
    }
    sb_printf(&out, "mut %s %s = %s; ", type_name(l, in->type, at), copy, item);
    sb_printf(&out, "%s %s = %s; }", change(l, at, rest, before, after), item, copy);
    return out.data;
}

// The value `s` that `to` is changed by. What it calls may change the item too, so it's worked out before that is copied
static char *settled(lowering *l, const value to, char *s, const type *t, const bool sets, const loc at)
{
    if (!copied(to, sets) || !strchr(s, '(')) return s;
    char *name = text("purrAt%d", ++l->made);
    put(l, at, "%s %s = %s;", type_name(l, t, at), name, s);
    return name;
}

// What changes `to`, as one statement: `before`, where it is, `after`
static void put_change(lowering *l, const loc at, const value to, const char *before, const char *after)
{
    write_to(l, to);
    value it = to;
    if (!to.entity) {
        put(l, at, "%s", change(l, at, it, before, after));
        return;
    }
    it.s = *to.path ? text("purrOther.%s", to.path) : "purrOther"; // (A whole component, handed to a shared function)
    it.path = NULL;
    it.in = NULL;
    VEC(const part *) way = {0};
    for (const part *one = to.in; one; one = one->outer) vec_push(way, one);
    for (int i = way.count - 1; i >= 0; i--) {
        part *one = NEW(part);
        *one = *way.items[i];
        one->key += strlen("purrOther.");
        one->end += strlen("purrOther.");
        one->outer = it.in;
        it.in = one;
    }
    put_edit(l, at, part_name(to.of), to.entity, change(l, at, it, before, after));
}


// What C++ makes a `t` of nothing
static char *default_of(lowering *l, const type *t, const loc at)
{
    if (t->kind == K_STRUCT && t->of->plain_purr) return text("%s(0, 0, 0, 0)", t->of->plain_purr);
    return is_mask(t) ? mask_first(t) : is_area(t) ? "0" : t->kind == K_STRUCT ? text("%s { }", type_name(l, t, at)) : t->kind == K_CHAR ? "'\\0'" : number(t) ? "0" : t->kind == K_BOOL ? "false" : t->kind == K_STRING ? "\"\"" : "default";
}

static void lower_stmt(lowering *l, const stmt *s);
static void lower_lines(lowering *l, const stmt *body);
static bool stmt_has(const stmt *s, str name, bool reads);
static void lower_body(lowering *l, const stmt *s);
static value lower_operator(lowering *l, const expr *e, value a, value b, const char *sign);
static char *in_small(value v);
static value whole_row(lowering *l, value v, loc at); // tables.inc
static void put_each(lowering *l, loc at, value v, const char *from, const char *test, bool has);
static void lower_expr_stmt(lowering *l, const expr *e);
static void give_place(lowering *l, const expr *e, const handed *h); // handed.inc
static void hand_back(lowering *l, value place, const void *of);
static const expr *copied_in(lowering *l, const expr *e);
static bool may_copy(const expr *e);
static const method *gave_in(const lowering *l, const expr *e);
static value read_expr(lowering *l, const expr *e);
static void lower_local(lowering *l, const stmt *s);
static bool stmt_changes(const lowering *l, const stmt *s, const stmt *all);
static bool hand_over(lowering *l, const expr *call, method *m, const value *on);
static bool can_hand(lowering *l, method *m, bool others);
static bool base_asked(lowering *l, const decl *of, const expr *e);
static bool never_past(const stmt *s);
static char *condition(lowering *l, const expr *e);
static expr *named_value(lowering *l, value v, loc at);
#include "lambdas.inc"
#include "lists.inc"
#include "maps.inc"
#include "algo.inc"
#include "functions.inc"
#include "handed.inc"
#include "colors.inc"
#include "assets.inc"
#include "tables.inc"

#include "levels.inc"
typedef VEC(str) names; // Those an Actor just spawned goes by (lower_list)
static bool one_of(const names *all, str name);
static int gives_at(const expr *call);
static bool names_one(const expr *e, const names *all);
#include "finds.inc"
#include "interfaces.inc"

static value static_call(lowering *l, const expr *call, const expr *f)
{
    const str of = f->scope, n = f->name;
    if (str_eq_c(of, "Match")) return match_call(l, call, n);
    if (str_eq_c(of, "Visibility")) return visibility_call(l, call, n);
    if (str_eq_c(of, "Chunks")) return chunks_call(l, call, n);
    if (str_eq_c(of, "FAudience")) return audience_make(l, call, n);
    if (str_eq_c(of, "FPlayerCamera")) return camera_of(l, call, n);
    if (str_eq_c(of, "Purr") && str_eq_c(n, "StepsNow")) return steps_now(l, call);
    if (str_eq_c(of, "Purr") && str_eq_c(n, "FloorMotion")) return floor_call(l, call, true);
    if (str_eq_c(of, "Purr") && str_eq_c(n, "PushBeside")) return push_call(l, call);
    if (str_eq_c(of, "Purr") && str_eq_c(n, "GoAround")) return avoid_call(l, call);
    if (str_eq_c(of, "Purr") && str_eq_c(n, "Groups")) return groups_call(l, call);
    if (str_eq_c(of, "Purr") && (str_eq_c(n, "CapsuleOf") || str_eq_c(n, "SayNoWay"))) return walker_call(l, call, str_eq_c(n, "SayNoWay"));
    if (str_eq_c(of, "UGameplayStatics") && str_eq_c(n, "OpenLevel")) return open_level(l, call);
    if (str_eq_c(of, "UGameplayStatics") && (str_eq_c(n, "LoadStreamLevel") || str_eq_c(n, "UnloadStreamLevel")))
        return stream_level(l, call, str_eq_c(n, "LoadStreamLevel"));
    if (str_eq_c(of, "UGameplayStatics") && str_eq_c(n, "GetCurrentLevelName")) return level_name(l, call);
    if (str_eq_c(of, "UGameplayStatics") && str_eq_c(n, "SuggestProjectileVelocity_CustomArc")) return arc_call(l, call);
    value finds;
    if (str_eq_c(of, "UGameplayStatics") && finds_call(l, call, n, &finds)) return finds;
    if (table_node(l, call, of, n, &finds)) return finds;
    if (str_eq_c(n, "StaticClass") && takes(l, call, 0, 0)) {
        decl *d = cpp_find(&l->prog, of);
        if (d && d->simulated) {
            type *t = NEW(type);
            *t = (type){.kind = K_CLASS, .of = d, .name = str_from(text("TSubclassOf<" STR_FMT ">", STR_ARG(of)))};
            tell_spawns(l, d);
            return (value){.s = prefab_of(l, d), .type = t, .simple = true, .is_constant = true};
        }
        value area;
        if (area_class(l, call, of, &area)) return area;
    }
    if (str_eq_c(of, "Input")) return input_call(l, call, n);
    if (str_eq_c(of, "Algo")) return algo_call(l, call, n);
    if (str_eq_c(of, "FMath")) return math_call(l, call, n);
    if (str_eq_c(of, "FVector") || str_eq_c(of, "FVector2D") || str_eq_c(of, "FQuat") || str_eq_c(of, "FRotator")) {
        const type *t = str_eq_c(of, "FVector") ? &t_vec3 : &t_vec2;
        const unreal_sum *sum = unreal_sum_of(str_from(text(STR_FMT "::", STR_ARG(of))), n);
        if (sum) return sum_call(l, call, sum, NULL);
        const char *fn = str_eq_c(n, "Dist") || str_eq_c(n, "Distance") ? "Math.Distance(%s, %s)" : str_eq_c(n, "DistSquared") ? "Math.LengthSq(%s - %s)"
            : str_eq_c(n, "DotProduct") ? "Math.Dot(%s, %s)" : str_eq_c(n, "CrossProduct") && t == &t_vec3 ? "Math.Cross(%s, %s)" : NULL;
        if (fn && takes(l, call, 2, 2)) {
            const char *a = arg(l, call, 0, t), *b = arg(l, call, 1, t);
            const bool cross = str_eq_c(n, "CrossProduct"), minus = str_eq_c(n, "DistSquared");
            sb out = {0};
            sb_printf(&out, "Math.%s(", minus ? "LengthSq" : cross ? "Cross" : str_eq_c(n, "DotProduct") ? "Dot" : "Distance");
            sb_printf(&out, minus ? "(%s) - (%s))" : "%s, %s)", a, b);
            return made(out.data, cross ? &t_vec3 : &t_float);
        }
    }
    decl *own = cpp_find(&l->prog, of);
    if (own && own->purr) return own_method(l, call, own, n, NULL);
    value gives;
    if (face_call(l, call, of, n, &gives) || (str_eq_c(of, "UKismetSystemLibrary") && does_implement(l, call, n, &gives))) return gives;
    if (scoped_call(l, call, of, n, &gives)) return gives;
    if (str_eq_c(of, "FString")) {
        return text_static(l, call, n);
    }
    value letters;
    if (plain_text_call(l, call, of, n, &letters)) return letters;
    if (str_eq_c(of, "UEnum") && str_eq_c(n, "GetValueAsString") && takes(l, call, 1, 1)) {
        const value mode = lower_expr(l, call->args.items[0]);
        if (mode.type->kind == K_ENUM) return made(text("$\"" STR_FMT "::{%s}\"", STR_ARG(mode.type->of->name), hole_of(mode)), &t_string);
        if (mode.type->kind != K_BAD) SAY(l, call->at, "PUE0005: UEnum::GetValueAsString names an enum's value, and this is " STR_FMT, STR_ARG(said_name(mode.type)));
        return lost(l);
    }
    const bool others = l->within && l->within->simulated && find_local(l, this_name); // A line of another Actor's method, written here
    const bool super = str_eq_c(of, "Super") && l->m;
    decl *d = super ? (others ? l->within : l->m->owner)->parent : cpp_find(&l->prog, of);
    if (d && d->simulated && !super) { // A static VIEW_CALL is any simulated code's to call
        use(l, d);
        method *m = method_of(d, n);
        if (m && m->is_static && view_call_of(m)) return view_call(l, call, view_call_of(m), NULL);
        if (m && m->is_static) return call_method(l, call, m, NULL, NULL);
    }
    if (d && d->simulated && l->m && is_a(others ? l->within : l->m->owner, d)) {
        method *m = method_of(d, n);
        const value on = others ? lower_name(l, &(expr){.kind = E_NAME, .at = call->at, .name = this_name}) : (value){0};
        if (m) return call_method(l, call, m, others ? &on : NULL, NULL);
    }
    value ends;
    if (super && (life_span_call(l, call, n, NULL, l->m->owner, &ends) || fell_call(l, call, n, &ends))) return ends;
    if (super) {
        SAY(l, call->at, "PUE0007: no simulated class that " STR_FMT " derives from has a " STR_FMT ". Take this line off", STR_ARG(l->m->owner->name), STR_ARG(n));
        return lost(l);
    }
    if (str_eq_c(of, "UKismetMathLibrary")) {
        SAY(l, call->at, "PUE0007: simulated code's UKismetMathLibrary has no " STR_FMT, STR_ARG(n));
        const char *instead = unreal_only(n);
        NOTE(l, "%s", instead ? instead : str_eq_c(n, "Percent_FloatFloat") ? "Unreal's own stops the game where C++ calls it: write FMath::Fmod(A, B)"
            : str_starts_with_c(n, "Random") ? "write Match::RandRange(0, 9), Match::FRandRange(0, 1) or Match::FRand(), which every machine rolls the same"
            : "it has the library's math of numbers, vectors, rotators, transforms and colors. The rest is called from Tick, which runs every frame on this machine");
        return lost(l);
    }
    for (int i = 0; i < l->prog.decls.count; i++) {
        const decl *one = l->prog.decls.items[i];
        if (one->free ? !ends_in(one->within, of) : one->purr || one->kind == D_ENUM || one->kind == D_CONST || !str_eq(one->name, of)) continue;
        SAY(l, call->at, "PUE0007: %s " STR_FMT " has no " STR_FMT " to call", one->unreals ? "simulated code's" : "the project's", STR_ARG(of), STR_ARG(n));
        const char *instead = unreal_only(n);
        if (instead) NOTE(l, "%s", instead);
        else if (one->unreals && l->said) {
            suggestion near = suggest_start(n);
            for (int k = 0; k < one->methods.count; k++) suggest_consider(&near, one->methods.items[k]->name);
            suggest_note(&near);
        }
        return lost(l);
    }
    const char *instead = unreal_only(n);
    if (!instead && of.len > 1 && of.ptr[0] == 'U' && isupper((unsigned char)of.ptr[1]) && shows(l, call->at, str_from(text(STR_FMT "::" STR_FMT, STR_ARG(of), STR_ARG(n))), false)) return lost(l);
    SAY(l, call->at, "PUE0002: simulated code can't call " STR_FMT "::" STR_FMT, STR_ARG(of), STR_ARG(n));
    NOTE(l, "%s", instead ? instead : "what Unreal alone has is reached from Tick, which runs every frame on this machine");
    return lost(l);
}

// An entity as one of a class, or none where it isn't
static value seen_as(lowering *l, const char *e, decl *d, const loc at)
{
    use(l, d);
    e = asked_again(l, e, pointer_to(d), at);
    value v = made(text("(%s.Has<%s>(%s) ? %s : default)", world(l, false), part_name(d), e, e), pointer_to(d));
    v.asked = true;
    return v;
}

// What an Actor says of its components, and a component of its Actor. `e`: another entity, NULL for this one
static bool entity_call(lowering *l, const expr *call, const str n, const decl *d, const char *e, const bool simple, value *v)
{
    if (!d->component && str_eq_c(n, "GetComponents") && call->args.count == 1) { // Car->GetComponents(Wheels)
        const value found = lower_expr(l, call->args.items[0]);
        const bool those = found.type->kind == K_LIST && is_apart(found.type->item);
        if (found.type->kind != K_BAD && !those) {
            SAY(l, call->at, "PUE0002: GetComponents gives simulated code an Actor's wheels, its Physics Constraints, its Nav Modifiers or its smart links: TArray<UPurrWheelComponent*> Wheels; GetComponents(Wheels);");
            NOTE(l, "a UPROPERTY names any other component, and FindComponentByClass finds it");
        }
        if (!those || !apart_own(l, call->at, found.type->item->name, found.type->item->of) || !can_change(l, call->args.items[0], found)) {
            *v = lost(l);
            return true;
        }
        const bool wheels = is_wheel(found.type->item), modifiers = is_modifier(found.type->item), smarts = is_smart(found.type->item);
        needs_apart(l, found.type->item->of);
        put_change(l, call->at, found, "", text(" = %s(%s, %s)", wheels ? "UnrealWheelsOf" : modifiers ? "UnrealModifiersOf" : smarts ? "UnrealSmartsOf" : "UnrealConstraintsOf", world(l, false), e ? e : me(l)));
        *v = made("", &t_void);
        return true;
    }
    if (call->args.count) return false;
    if (d->component && str_eq_c(n, "GetOwner")) {
        *v = (value){.s = e ? str_to_cstr(str_from(e)) : (char *)(uintptr_t)me(l), .type = pointer_to(cpp_find(&l->prog, str_from("ASimulatedActor"))), .simple = simple, .own = !e};
        if (call->type && call->type->of && call->type->of->simulated) *v = seen_as(l, e ? e : me(l), call->type->of, call->at);
        return true;
    }
    if (d->component || !(str_eq_c(n, "FindComponentByClass") || str_eq_c(n, "TryGetComponent")) || !call->type) return false;
    if (str_eq_c(call->type->name, "UPurrBodyComponent")) {
        *v = (value){.s = e ? str_to_cstr(str_from(e)) : "", .entity = e ? str_to_cstr(str_from(e)) : NULL, .type = &t_body, .of = d, .simple = simple};
        return true;
    }
    if (str_eq_c(call->type->name, "UPurrAnimatorComponent")) {
        const char *const who = e ? named_once(l, (value){.s = str_to_cstr(str_from(e)), .simple = simple}, call->at) : NULL;
        *v = (value){.s = who ? (char *)(uintptr_t)who : "", .entity = (char *)(uintptr_t)who, .type = &t_animator, .simple = true};
        return true;
    }
    if (call->type->of && call->type->of->apart) { // The first it has, as Unreal's gives
        const bool wheel = call->type->of->wheel, modifier = call->type->of->modifier, smart = call->type->of->smart;
        if (!apart_own(l, call->at, call->type->of->name, call->type->of)) {
            *v = lost(l);
            return true;
        }
        needs_apart(l, call->type->of);
        *v = made(text("%s(%s, %s)", wheel ? "UnrealWheelOf" : modifier ? "UnrealModifierOf" : smart ? "UnrealFirstSmart" : "UnrealConstraintOf", world(l, false), e ? e : me(l)), pointer_to(wheel ? l->wheel : modifier ? l->modifier : smart ? l->smart : l->constraint));
        return true;
    }
    if (!call->type->of || !call->type->of->component) {
        SAY(l, call->at, "PUE0006: " STR_FMT " is this machine's: the match knows an Actor's USimulatedComponents, its UPurrBodyComponent, its UPurrAnimatorComponent, its UPurrWheelComponents, its UPhysicsConstraintComponents, its UNavModifierComponents and its UNavLinkCustomComponents", STR_ARG(call->type->name));
        *v = lost(l);
        return true;
    }
    *v = seen_as(l, e ? e : me(l), call->type->of, call->at);
    return true;
}

// The state machine `name` of `d` or a class above it, NULL for none: the first class that declares the name has it,
// so a field of a class under the machine's, of that name, hides the machine as C++'s does
static state_machine *machine_named(const lowering *l, const decl *d, const str name)
{
    for (; d; d = d->parent) {
        for (int k = 0; k < d->fields.count; k++)
            if (str_eq(d->fields.items[k].name, name)) {
                if (!is_machine_type(d->fields.items[k].type)) return NULL;
                for (int i = 0; i < l->machines.count; i++)
                    if (l->machines.items[i]->owner == d && str_eq(l->machines.items[i]->name, name)) return l->machines.items[i];
                return NULL;
            }
        for (int k = 0; k < d->plain.count; k++)
            if (str_eq(d->plain.items[k].name, name)) return NULL;
    }
    return NULL;
}

// The class a scope names: `ThisClass`, Unreal's own name for the class a method is of, is it
static const decl *scope_class(const lowering *l, const str scope)
{
    if (str_eq_c(scope, "ThisClass")) return l->m ? l->m->owner : l->in;
    return cpp_find(&l->prog, scope);
}

// `Machine`, `ThisClass::Machine`, `AGuard::Machine` or `this->Machine`, the state machine a call is on: NULL where it
// isn't one
static state_machine *machine_of(const lowering *l, const expr *e)
{
    if (e->kind == E_NAME) return l->m && !find_local(l, e->name) ? machine_named(l, l->m->owner, e->name) : NULL;
    if (e->kind == E_MEMBER && e->a->kind == E_THIS) return l->m ? machine_named(l, l->m->owner, e->name) : NULL;
    if (e->kind != E_SCOPE) return NULL;
    const decl *d = scope_class(l, e->scope);
    return d ? machine_named(l, d, e->name) : NULL;
}

// A state machine of any class named `name`, for what's said of `Other->Machine`
static const state_machine *any_machine(const lowering *l, const str name)
{
    for (int i = 0; i < l->machines.count; i++)
        if (str_eq(l->machines.items[i]->name, name)) return l->machines.items[i];
    return NULL;
}

// The call of a state's method from its machine's Run: it's reached, as a call of it in code is
static char *state_call(lowering *l, method *m)
{
    calls(l, m, true, false);
    return text("%s()", version(l, m, l->view));
}

// Machine.Run(this), Machine.Restart(this), Machine.TicksIn(this): on this Actor's own machine, in its class's code
static value machine_call(lowering *l, const expr *call, state_machine *sm, const str n)
{
    const str owner = sm->owner->name;
    if (!str_eq_c(n, "Run") && !str_eq_c(n, "Restart") && !str_eq_c(n, "TicksIn")) {
        SAY(l, call->at, "PUE0012: a TStateMachine has Run, Restart and TicksIn, not " STR_FMT, STR_ARG(n));
        return lost(l);
    }
    if (!l->m || l->m->owner != sm->owner) {
        SAY(l, call->at, "PUE0012: " STR_FMT " is " STR_FMT "'s: call " STR_FMT "." STR_FMT "(this) in " STR_FMT "'s own methods, which run for the classes under it too",
            STR_ARG(sm->name), STR_ARG(owner), STR_ARG(sm->name), STR_ARG(n), STR_ARG(owner));
        return lost(l);
    }
    if (call->args.count != 1 || call->args.items[0]->kind != E_THIS) {
        SAY(l, call->at, "PUE0012: pass this: " STR_FMT "." STR_FMT "(this)", STR_ARG(sm->name), STR_ARG(n));
        NOTE(l, "to change another Actor's state, set its " STR_FMT, STR_ARG(sm->field));
        return lost(l);
    }
    const char *self = self_of(l, sm->owner);
    if (str_eq_c(n, "Restart")) {
        reach_class(l, sm->owner, true);
        return made(text("%s.purrMachine_" STR_FMT ".Restart()", self, STR_ARG(sm->name)), &t_void);
    }
    if (str_eq_c(n, "TicksIn")) {
        reach_class(l, sm->owner, false);
        reach(l, N_TIME);
        return made(text("%s.purrMachine_" STR_FMT ".TicksIn(purrTime.tick)", self, STR_ARG(sm->name)), &t_int);
    }
    if (!sm->used) {
        sm->used = true;
        l->grew = true;
    }
    calls(l, &sm->run, true, false);
    return made(text("%s()", version(l, &sm->run, l->view)), &t_void);
}

// Curve(3), Other->Curve(3): a field with an operator() of its own. False where `d` has none by the call's name
static bool asks_field(lowering *l, const expr *e, const decl *d, value *gives)
{
    const decl *of;
    const field *f = field_of(d, e->a->name, &of);
    if (!f || f->constant || f->type->kind != K_STRUCT) return false;
    const methods all = methods_named(l, f->type->of, str_from("operator()"));
    if (!all.count) return false;
    const value on = lower_expr(l, e->a);
    *gives = on.type->kind == K_BAD ? lost(l) : function_call(l, e, &all, &on);
    return true;
}

// What only UPurrMatch has, however it's reached: GetGameInstance()->GetSubsystem<UPurrMatch>()->SendPacket(Ping), or by a
// pointer kept to it. A class of the project's may have one by that name, which is called as any other
static bool of_the_machines_match(lowering *l, const expr *e, const str n)
{
    if (!str_eq_c(n, "SendPacket") && !str_eq_c(n, "KickPlayer") && !str_eq_c(n, "BanPlayer")) return false;
    if (cpp_named(&l->prog, n)->methods.count) return false;
    SAY(l, e->at, "PUE0002: simulated code can't call UPurrMatch's " STR_FMT, STR_ARG(n));
    NOTE(l, "%s", unreal_only(n));
    return true;
}

// What a call is asked of, and what was put when that had been worked out
typedef struct receiver {
    value on;
    since had;
} receiver;

// `s` with each `what` in it as `name`, and how many there were
static char *renamed(const char *s, const char *what, const char *name, int *times)
{
    sb out = {0};
    sb_put(&out, "");
    for (const char *hit; (hit = strstr(s, what)) != NULL; s = hit + strlen(what), ++*times) sb_printf(&out, "%.*s%s", (int)(hit - s), s, name);
    sb_put(&out, s);
    return out.data;
}

// C++ works out what a call is asked of once, and before what it's given: Pick(Next())->Raise(Items.Remove(3)). Where that does
// something, or is a value of its own that what it's given may change (GetActorLocation().BoundToCube(Rise(3))), and `v`, the call's
// Purr, has it more than once or past lines what it's given put, it's kept on a line before them
static value asked_first(lowering *l, const expr *e, value v, const receiver *of)
{
    const char *const on = of->on.entity ? of->on.entity : of->on.s;
    const expr *from = e->a->kind == E_MEMBER ? e->a->a : NULL;
    while (from && from->kind == E_PAREN) from = from->a;
    const bool reads = from && (from->kind == E_CALL || from->kind == E_MAKE || from->kind == E_BINARY || from->kind == E_UNARY || from->kind == E_COND) && !of->on.is_constant && !of->on.entity
        && of->on.type && of->on.type->kind >= K_BOOL && of->on.type->kind <= K_TURN && given_changes(l, e);
    if (!on || !(reads || strchr(on, *MARK)) || v.type->kind == K_BAD || v.found || v.in || v.row || v.over) return v;
    const taken after = take_back(l, of->had);
    char *const name = text("purrAsked%d", l->made + 1);
    int lines = 0, times = 0;
    const char *const first = strstr(after.out, on);
    taken its = after;
    its.out = renamed(after.out, on, name, &lines);
    char *const s = v.s ? renamed(v.s, on, name, &times) : NULL;
    if (lines + times > 1 || (times && *after.out) || (lines && memchr(after.out, '\n', (size_t)(first - after.out)))) {
        l->made++;
        put(l, e->at, "%s %s = %s;", of->on.entity ? "Entity" : type_name(l, of->on.type, e->at), name, on);
        put_back(l, its);
        v.s = s;
        if (v.entity) v.entity = renamed(v.entity, on, name, &times);
        if (v.path) v.path = renamed(v.path, on, name, &times);
        if (v.turn) v.turn = renamed(v.turn, on, name, &times);
    } else put_back(l, after);
    return v;
}

static value read_call(lowering *l, const expr *e, receiver *of);

static value lower_call(lowering *l, const expr *e)
{
    receiver of = {0};
    const value v = read_call(l, e, &of);
    if (of.on.type) ((expr *)(uintptr_t)e)->asked_of = of.on.type;
    return asked_first(l, e, v, &of);
}

static value read_call(lowering *l, const expr *e, receiver *of)
{
    const expr *f = e->a;
    if (f->kind == E_MEMBER && (f->a->kind == E_NAME || f->a->kind == E_SCOPE || f->a->kind == E_MEMBER)) {
        const behavior_tree *tree = tree_of(l, f->a);
        if (tree) return tree_call(l, e, tree, f->name);
        const local *timers = f->a->kind == E_NAME ? find_local(l, f->a->name) : NULL;
        if (timers && timers->type->kind == K_TIMERS) {
            of->on.type = &t_timers;
            return timer_call(l, e, f->name);
        }
        if (f->a->kind == E_MEMBER && f->a->a->kind != E_THIS && any_tree(l, f->a->name)) { // Other->Brain.Reset(Other): a static is its class's, whoever it's asked of
            const value on = lower_expr(l, f->a->a);
            tree = on.type->kind == K_OBJECT && on.type->of ? tree_named(l, on.type->of, f->a->name) : NULL;
            if (tree) return tree_call(l, e, tree, f->name);
        }
        state_machine *sm = machine_of(l, f->a);
        if (sm) return machine_call(l, e, sm, f->name);
        const state_machine *other = f->a->kind == E_MEMBER && f->a->a->kind != E_THIS ? any_machine(l, f->a->name) : NULL;
        if (other) { // Other->Machine.Run(Other)
            SAY(l, f->a->at, "PUE0012: a state machine runs on its own Actor only: " STR_FMT "." STR_FMT "(this) in " STR_FMT "'s own methods", STR_ARG(other->name),
                STR_ARG(f->name), STR_ARG(other->owner->name));
            NOTE(l, "to change another Actor's state, set its " STR_FMT, STR_ARG(other->field));
            return lost(l);
        }
    }
    if (f->kind == E_MEMBER && is_timers(f->a)) {
        of->on.type = &t_timers;
        in_world(l, f->a);
        return timer_call(l, e, f->name);
    }
    value implemented;
    if ((f->kind == E_MEMBER || f->kind == E_NAME) && implements_call(l, e, &implemented)) return implemented;
    value streamed;
    if (streaming_call(l, e, &streamed)) return streamed;
    const int sets = l->sets;
    l->sets = 0;
    if (f->kind == E_SCOPE) return static_call(l, e, f);
    if (f->kind == E_LAMBDA && f->code) return call_lambda(l, e); // [&] { return Hp > 3; }()
    if (f->kind == E_NAME) {
        const local *kept = find_local(l, f->name);
        if (kept && kept->lambda) return call_lambda(l, e);
        if (kept && kept->type->kind == K_BAD) return lost(l); // Its type has been refused: a TFunctionRef<void()> parameter
        if (kept && kept->type->kind == K_STRUCT) { // Heavier(A, B), where it has an operator()
            const value on = lower_name(l, f);
            const methods all = methods_named(l, on.type->of, str_from("operator()"));
            if (all.count) return function_call(l, e, &all, &on);
        }
    }
    if (f->kind == E_MEMBER) {
        const str n = f->name;
        value rooted;
        if (tags_call(l, e, &rooted)) return rooted;
        if (root_call(l, e, f, &rooted)) return rooted;
        if (only_shown(l, f->a, e->at, n) || of_the_machines_match(l, e, n)) return lost(l);
        const bool had = l->captures;
        l->captures |= writes_twice(n) || (l->line != e && str_eq_c(n, "Add")) || may_refer(l, n) || (found_by_more(f->a) && moves_on(l, e)); // It writes where its map is more than once
        value on = is_find_all(f->a) ? every_one(l, f->a) : lower_expr(l, f->a);
        l->captures = had;
        *of = (receiver){on, put_so_far(l)};
        if (on.over) return walk_call(l, e, on, n);
        if (on.type->kind == K_FOUND) on = found_at(on);
        if (on.row) on = *on.row;
        const type *t = on.type;
        if (t->kind == K_BAD) return lost(l);
        if (str_eq_c(n, "Get") && !e->args.count && (t->kind == K_CLASS || t->kind == K_ASSET || t->kind == K_BODY || t->kind == K_ANIMATOR || is_area(t) || (t->kind == K_OBJECT && t->of && !method_of(t->of, n))))
            return on; // A TObjectPtr's, or a TSubclassOf's
        if (t->kind == K_ASSET) return asset_call(l, e, n, &on);
        if (t->kind == K_LIST) return list_call(l, e, on, n);
        if (t->kind == K_MAP || t->kind == K_SET) return map_call(l, e, on, n, sets);
        if (str_eq_c(n, "Normalize") && (t->kind == K_VEC2 || t->kind == K_VEC3 || t->kind == K_QUAT || t->kind == K_TURN)) return normalize_call(l, e, on);
        if (vector(t)) return vector_call(l, e, on, n);
        if (t->kind == K_STRING) {
            return text_call(l, e, on, n);
        }
        if (t->kind == K_TURN) {
            const unreal_sum *sum = unreal_sum_of(str_from("FRotator."), n);
            if (sum) return sum_call(l, e, sum, on.s);
            if (str_eq_c(n, "Quaternion") && takes(l, e, 0, 0)) return made(quat_of(l, on), &t_quat);
            if (str_eq_c(n, "Vector") && takes(l, e, 0, 0)) return made(text("Math.Rotate(%s, float3(1, 0, 0))", quat_of(l, on)), &t_vec3);
            if (str_eq_c(n, "RotateVector") && takes(l, e, 1, 1)) return made(text("Math.Rotate(%s, %s)", quat_of(l, on), arg(l, e, 0, &t_vec3)), &t_vec3);
            if (str_eq_c(n, "UnrotateVector") && takes(l, e, 1, 1)) return made(text("Math.Rotate(Math.Inverse(%s), %s)", quat_of(l, on), arg(l, e, 0, &t_vec3)), &t_vec3);
            if (str_eq_c(n, "GetInverse") && takes(l, e, 0, 0)) return turn_made(l, text("Math.Inverse(%s)", quat_of(l, on)));
            SAY(l, e->at, "PUE0002: simulated code can't call FRotator::" STR_FMT, STR_ARG(n));
            NOTE(l, "it has Pitch, Yaw and Roll, Quaternion, Vector, RotateVector, UnrotateVector, GetInverse, GetNormalized, GetDenormalized, Equals, IsZero, IsNearlyZero, "
                "and the static NormalizeAxis and ClampAxis");
            return lost(l);
        }
        if (t->kind == K_QUAT) {
            const unreal_sum *sum = unreal_sum_of(str_from("FQuat."), n);
            if (sum) return sum_call(l, e, sum, on.s);
            if (str_eq_c(n, "Rotator") && takes(l, e, 0, 0)) return turn_made(l, on.s);
            if (str_eq_c(n, "GetNormalized") && takes(l, e, 0, 1)) return made(unit_quat(l, e, on), &t_quat);
            if (str_eq_c(n, "RotateVector") && takes(l, e, 1, 1)) return made(text("Math.Rotate(%s, %s)", on.s, arg(l, e, 0, &t_vec3)), &t_vec3);
            if (str_eq_c(n, "Inverse") || str_eq_c(n, "GetInverse")) return made(text("Math.Inverse(%s)", on.s), &t_quat);
            if (str_eq_c(n, "Vector") || str_eq_c(n, "GetForwardVector")) return made(text("Math.Rotate(%s, float3(1, 0, 0))", on.s), &t_vec3);
            if (str_eq_c(n, "GetRightVector")) return made(text("Math.Rotate(%s, float3(0, 1, 0))", on.s), &t_vec3);
            if (str_eq_c(n, "GetUpVector")) return made(text("Math.Rotate(%s, float3(0, 0, 1))", on.s), &t_vec3);
            SAY(l, e->at, "PUE0002: simulated code can't call FQuat::" STR_FMT, STR_ARG(n));
            NOTE(l, "it has X, Y, Z and W, Rotator, Euler, Inverse, GetNormalized, Normalize, IsNormalized, IsIdentity, Equals, RotateVector, UnrotateVector, GetForwardVector, GetRightVector, "
                "GetUpVector, GetAxisX, GetAxisY, GetAxisZ, GetAngle, GetRotationAxis, AngularDistance, GetShortestArcWith, ToRotationVector, Log, Exp, Size, SizeSquared and ToString, "
                "and the static Slerp, FastLerp, FindBetween, FindBetweenVectors, FindBetweenNormals, MakeFromEuler and MakeFromRotationVector");
            return lost(l);
        }
        if (t->kind == K_BODY) return body_call(l, e, n, on.entity, on.simple, on.of);
        if (t->kind == K_ANIMATOR) return animator_call(l, e, n, on.entity, on.of);
        if (t->kind == K_STRUCT && str_eq_c(t->of->name, "FPurrTimeline") && str_eq_c(n, "Snap")) { // It's shown where it is, and not on its way there
            put(l, e->at, "%s.Snap();", on.s);
            return made("", &t_void);
        }
        if (t->kind == K_STRUCT && (t->of->purr || (t->of->methods.count && t->of->methods.items[0]->purr))) return own_method(l, e, t->of, n, &on);
        if (same(t, &t_box)) return box_call(l, e, on, n);
        if (same(t, &t_audience)) return audience_call(l, e, on, n);
        if (same(t, &t_rewind)) return past_call(l, e, on, n);
        if (t->kind == K_NATIVE) {
            SAY(l, e->at, "PUE0007: " STR_FMT " has nothing to call. %s", STR_ARG(t->name),
                same(t, &t_camera) ? "Read its Location, Rotation, FOV and AspectRatio" : "Give it to Visibility::Set, as Visibility::Set(this, Clues)");
            return lost(l);
        }
        if (t->kind == K_TIMER) return handle_call(l, e, on, n);
        if (t->kind == K_TASK) {
            if (str_eq_c(n, "IsRunning") && takes(l, e, 0, 0)) return (value){.s = text("%s.isRunning", wrap(on)), .type = &t_bool, .simple = on.simple};
            if (str_eq_c(n, "Cancel") && takes(l, e, 0, 0)) {
                put(l, e->at, "%s.Cancel();", wrap(on));
                return made("", &t_void);
            }
            SAY(l, e->at, "PUE0007: FMatchTask has no " STR_FMT, STR_ARG(n));
            NOTE(l, "it has IsRunning and Cancel, and co_await waits for it");
            return lost(l);
        }
        if (t->kind == K_STRUCT && str_eq_c(t->of->name, "FHitResult") && str_eq_c(n, "GetActor") && takes(l, e, 0, 0))
            return (value){.s = text("%s.HitActor", wrap(on)), .type = pointer_to(cpp_find(&l->prog, str_from("ASimulatedActor"))), .simple = on.simple};
        if (t->kind == K_OBJECT) {
            const bool own = f->a->kind == E_THIS || on.own;
            value v;
            if (str_eq_c(n, "AttachToActor") && !is_apart(t) && !t->of->component && !method_of(t->of, n)) {
                on.own = own;
                use(l, t->of);
                return attach_call(l, e, on, t->of);
            }
            if (proxy_call(l, e, n, on, &v)) return v;
            if (says_volume(l, e->at, t, n) || says_proxy(l, e->at, t, n)) return lost(l);
            if (is_smart(t)) return smart_call_of(l, e, n, on);
            if (is_wheel(t)) return wheel_call(l, e, n, on);
            if (is_collider(t)) return collider_call(l, e, n, on);
            if (is_scene(t)) return scene_call(l, e, n, on);
            if (is_modifier(t)) return modifier_call(l, e, n, on);
            if (is_apart(t)) return constraint_call(l, e, n, on);
            decl *const of = own && l->m && t->of->face ? l->m->owner : t->of; // This Actor by an interface it implements
            use(l, of);
            if (script_interface_call(l, e, n, on, &v)) return v;
            const methods all = methods_named(l, of, n);
            if (all.count) {
                method *const m = pick(l, &all, e, NULL);
                if (says_executes(l, e, m)) return lost(l);
                return call_method(l, e, m, own && !l->within ? NULL : &on, of);
            }
            if (find_face(l, e, n, t->of, own ? NULL : on.s, &v)) return v;
            if (of->face) {
                SAY(l, e->at, "PUE0007: " STR_FMT " has no " STR_FMT " to call", STR_ARG(of->name), STR_ARG(n));
                suggestion near = suggest_start(n);
                for (const decl *d = of; d; d = d->parent)
                    for (int i = 0; i < d->methods.count; i++) suggest_consider(&near, d->methods.items[i]->name);
                if (l->said) suggest_note(&near);
                return lost(l);
            }
            if (entity_call(l, e, n, t->of, own ? NULL : on.s, on.simple, &v)) {
                v.fresh = on.fresh && v.type->kind == K_OBJECT;
                return v;
            }
            if (str_eq_c(n, "Send") && takes(l, e, 1, 1)) {
                const value sent = lower_expr(l, e->args.items[0]);
                if (sent.type->kind != K_STRUCT || !sent.type->of->is_event) {
                    if (sent.type->kind != K_BAD) SAY(l, e->at, "PUE0005: Send sends an event, a USTRUCT that derives from FMatchEvent");
                    packet_note(l, sent.type);
                    return lost(l);
                }
                if (!sent.type->of->sent_to_entity) l->grew = true;
                sent.type->of->sent_to_entity = true;
                acts(l, "sends an event");
                put(l, e->at, "%s.Send(%s);", wrap(on), sent.s);
                return made("", &t_void);
            }
            if (actor_call(l, e, n, own ? NULL : on.s, t->of, &v) || life_span_call(l, e, n, own ? NULL : on.s, t->of, &v) || tag_call(l, e, n, own ? NULL : on.s, t->of, &v)) return v;
        }
        if (t->kind == K_STRUCT && t->of) {
            use(l, t->of);
            value asked;
            if (row_handle_call(l, e, n, on, &asked)) return asked;
            const methods all = methods_named(l, t->of, n);
            if (all.count) return function_call(l, e, &all, &on);
            if (asks_field(l, e, t->of, &asked)) return asked;
            SAY(l, e->at, "PUE0007: " STR_FMT " has no " STR_FMT " to call", STR_ARG(t->of->name), STR_ARG(n));
            suggestion near = suggest_start(n);
            for (int i = 0; i < t->of->methods.count; i++) suggest_consider(&near, t->of->methods.items[i]->name);
            if (matrix_in(t)) matrix_note(l);
            else if (l->said) suggest_note(&near);
            return lost(l);
        }
        value asked;
        if (t->kind == K_OBJECT && t->of && asks_field(l, e, t->of, &asked)) return asked;
        if (t->kind == K_OBJECT && t->of && says_unshared(l, t->of, n, e->at)) return lost(l);
        const char *instead = instead_here(l, n);
        if (!instead && shows(l, e->at, n, false)) return lost(l);
        SAY(l, e->at, "PUE0002: simulated code can't call " STR_FMT " here", STR_ARG(n));
        if (!instead && note_proxy(l, t, n)) return lost(l);
        if (instead || t->kind != K_OBJECT || !t->of || !t->of->library) NOTE(l, "%s", instead ? instead : "what Unreal alone has is reached from Tick, which runs every frame on this machine");
        else if (l->said) note_calls(t->of);
        return lost(l);
    }
    if (f->kind != E_NAME) {
        SAY(l, e->at, "PUE0002: simulated code can't call this");
        return lost(l);
    }
    const str n = f->name;
    value letters;
    if (lex_call(l, e, n, &letters)) return letters;
    if (str_eq_c(n, "UE_LOG") && e->args.count >= 3) {
        put(l, e->at, "Debug.Log(%s);", format(l, e, 2));
        return made("", &t_void);
    }
    if (str_eq_c(n, "IsValid") && takes(l, e, 1, 1)) {
        const value v = lower_expr(l, e->args.items[0]);
        return made(exists(l, v), &t_bool);
    }
    if (str_eq_c(n, "Cast") && e->type && takes(l, e, 1, 1)) {
        const value v = lower_expr(l, e->args.items[0]);
        if (v.type->kind == K_BAD) return lost(l);
        if (v.type->kind == K_ASSET || (e->type->of && e->type->of->asset)) return asset_cast(l, e->at, v, e->type->of);
        if (v.type->kind == K_OBJECT && !is_apart(v.type) && cpp_names_proxy(&l->prog, e->type->name)) return proxy_cast(l, e->at, v, e->type);
        if (is_smart(v.type) || (e->type->of && e->type->of->smart)) {
            SAY(l, e->at, "PUE0005: a smart link is only that in simulated code, so there's nothing to Cast");
            NOTE(l, "a Nav Link Proxy's is Gate->GetSmartLinkComp(), and another Actor's first is Ledge->FindComponentByClass<UNavLinkCustomComponent>(). The Actor it's on is Link->GetOwner()");
            return lost(l);
        }
        if (is_wheel(v.type) || (e->type->of && e->type->of->wheel)) {
            SAY(l, e->at, "PUE0005: a wheel is only a wheel in simulated code, so there's nothing to Cast");
            if (is_wheel(v.type)) NOTE(l, "the Actor it's on is Wheel->GetOwner(), and GetOwner<" STR_FMT ">() that as one, or nullptr", STR_ARG(e->type->name));
            else NOTE(l, "name the Actor's wheel, as Car->FrontLeft, or take its first: Car->FindComponentByClass<UPurrWheelComponent>()");
            return lost(l);
        }
        if (is_modifier(v.type) || (e->type->of && e->type->of->modifier)) {
            SAY(l, e->at, "PUE0005: a Nav Modifier is only that in simulated code, so there's nothing to Cast");
            NOTE(l, "name it in a UPROPERTY of its Actor's, UPROPERTY() UNavModifierComponent* Modifier;, or take the Actor's first: Door->FindComponentByClass<UNavModifierComponent>(). The Actor it's on is Modifier->GetOwner()");
            return lost(l);
        }
        value sized;
        if (sized_cast(l, e, v, &sized)) return sized;
        if (is_collider(v.type) || (e->type->of && e->type->of->collider)) {
            SAY(l, e->at, "PUE0005: a collision component is only that in simulated code, whatever class it's of, so there's nothing to Cast");
            if (is_collider(v.type)) NOTE(l, "use it as it is, or Cast it to a UBoxComponent, a USphereComponent or a UCapsuleComponent for its size. The Actor it's on is Shield->GetOwner(), and GetOwner<AShip>() that as one, or nullptr");
            else NOTE(l, "%s", collider_named);
            return lost(l);
        }
        if (is_scene(v.type) || (e->type->of && e->type->of->scene)) {
            SAY(l, e->at, "PUE0005: a component is only where it is in simulated code, whatever class it's of, so there's nothing to Cast");
            NOTE(l, "name it in a UPROPERTY of its own class, UPROPERTY() UBoxComponent* Shield;, or use it as it is. The Actor it's on is Muzzle->GetOwner(), and GetOwner<AShip>() that as one, or nullptr");
            return lost(l);
        }
        if (is_apart(v.type)) {
            SAY(l, e->at, "PUE0005: a Physics Constraint is only that in simulated code, so there's nothing to Cast");
            NOTE(l, "the Actor it's on is Hinge->GetOwner(), and GetOwner<" STR_FMT ">() that as one, or nullptr", STR_ARG(e->type->name));
            return lost(l);
        }
        if (v.type->kind == K_OBJECT && v.type->of && (v.type->of->face || (e->type->of && e->type->of->face))) return face_cast(l, e->at, v, e->type->of);
        if (e->type->of && e->type->of->is_face) {
            say_none(l, e->at, e->type->of, 0);
            return lost(l);
        }
        if (!e->type->of || !e->type->of->simulated) {
            SAY(l, e->at, "PUE0005: Cast here is to a simulated class, or an interface one implements, and " STR_FMT " isn't one", STR_ARG(e->type->name));
            return lost(l);
        }
        value as_one = v.type->plain && e->type->of == every_actor(l) && !e->type->plain ? simulated_one(l, v, e->at) : seen_as(l, v.s, e->type->of, e->at);
        as_one.fresh = v.fresh;
        as_one.chosen = true; // Whether it's one is asked
        return as_one;
    }
    value gives;
    if (named_call(l, e, n, &gives)) return gives;
    if (l->within && l->within->simulated && find_local(l, this_name)) { // A line read through another Actor's method
        expr own = {.kind = E_NAME, .at = f->at, .name = this_name}, member = *f, call = *e;
        member.kind = E_MEMBER;
        member.a = &own;
        call.a = &member;
        return lower_call(l, &call);
    }
    if (l->m && l->m->owner->simulated) {
        const methods all = methods_named(l, l->m->owner, n);
        if (all.count) return call_method(l, e, pick(l, &all, e, NULL), NULL, l->m->owner);
        if (str_eq_c(n, "Send") && takes(l, e, 1, 1)) {
            const value sent = lower_expr(l, e->args.items[0]);
            if (sent.type->kind == K_STRUCT && sent.type->of->is_event) {
                if (!sent.type->of->sent_to_entity) l->grew = true;
                sent.type->of->sent_to_entity = true;
                acts(l, "sends an event");
                put(l, e->at, "%s.Send(%s);", me(l), sent.s);
                return made("", &t_void);
            }
        }
        value v;
        if (!l->m->is_static && !l->m->owner->component && str_eq_c(n, "AttachToActor")) return attach_call(l, e, (value){.s = "", .own = true}, l->m->owner);
        if (!l->m->is_static && entity_call(l, e, n, l->m->owner, NULL, true, &v)) return v;
        if (!l->m->is_static && (actor_call(l, e, n, NULL, l->m->owner, &v) || life_span_call(l, e, n, NULL, l->m->owner, &v) || tag_call(l, e, n, NULL, l->m->owner, &v))) return v;
        if (!l->m->is_static && find_face(l, e, n, l->m->owner, NULL, &v)) return v;
        if (asks_field(l, e, l->within ? l->within : l->m->owner, &v)) return v;
    }
    if ((str_eq_c(n, "UE_ARRAY_COUNT") || str_eq_c(n, "GetNum")) && e->args.count == 1) // UE_ARRAY_COUNT(Costs)
        return lower_call(l, &(expr){.kind = E_CALL, .at = e->at, .a = &(expr){.kind = E_MEMBER, .at = e->at, .name = str_from("Num"), .a = e->args.items[0]}});
    value moved;
    if (moving_call(l, e, n, &moved)) return moved;
    if (hidden_call(l, e, n, &gives)) return gives;
    if (str_eq_c(n, "PurrAsset") && e->type && e->type->of && e->type->of->asset && e->args.count == 1 && e->args.items[0]->kind == E_STRING) {
        // What a Blueprint's pin is set to, or a Timeline's track plays, by the name the editor gives its row (PurrAssetRows.cpp).
        // It writes the ones that are named so, which isn't all there are of the class's
        use(l, e->type->of);
        return (value){.s = text(STR_FMT "." STR_FMT, STR_ARG(use_assets(l, e->type->of)->name), STR_ARG(e->args.items[0]->name)), .type = asset_type(e->type->of), .simple = true};
    }
    if (makes_asset(l, e, n)) return lost(l);
    if (str_eq_c(n, "GetTypeHash") && takes(l, e, 1, 1)) return type_hash(l, e);
    if ((str_eq_c(n, "HashCombine") || str_eq_c(n, "HashCombineFast")) && takes(l, e, 2, 2))
        return made(text("Math.Hash(int2(%s, %s))", arg(l, e, 0, &t_int), arg(l, e, 1, &t_int)), &t_int);
    if (str_eq_c(n, "GetNameSafe") && e->args.count == 1) {
        const value v = lower_expr(l, e->args.items[0]);
        if (v.type->kind == K_ASSET) return asset_name(l, v, true, e->at);
        if (v.type->kind == K_BAD) return lost(l);
    }
    for (int i = 0; i < l->prog.templates.count; i++) {
        if (!str_eq(l->prog.templates.items[i], n)) continue;
        SAY(l, e->at, "PUE0002: " STR_FMT " is a template of the project's, which simulated code can't call", STR_ARG(n));
        NOTE(l, "write a function for each type it's called with");
        return lost(l);
    }
    const char *instead = instead_here(l, n);
    if (!instead && shows(l, e->at, n, false)) return lost(l);
    SAY(l, e->at, "PUE0002: simulated code can't call " STR_FMT, STR_ARG(n));
    if (instead) NOTE(l, "%s", instead);
    else NOTE(l, "it calls methods of simulated classes, the project's own functions, and Match, Input, FMath and the Actor's place. What Unreal alone has is "
                 "reached from Tick, which runs every frame on this machine");
    return lost(l);
}

// ---------------------------------------------------------------------------
// Other expressions

// Item `i` of what `made` makes, as a `to`. A list read where it's made, TArray<float>{1, 2}[0], has in Purr what its
// values are, the widest of them: `said` is whether one was a `to` by itself, and where none is by the `last`, that one
// is made one, [1, float(2)]
static char *item_as(lowering *l, const expr *made, const int i, const type *to, bool *said, const bool last)
{
    const expr *one = made->args.items[i];
    if (made->placed || to->kind < K_INT || to->kind > K_DOUBLE) return arg(l, made, i, to);
    const value v = lower_for(l, one, to);
    char *s = as(l, v, to, one->at);
    if (v.type->kind == to->kind || (to->kind == K_FLOAT && v.type->kind == K_DOUBLE) || (to->kind == K_DOUBLE && v.exact) || !number(v.type)) *said = true;
    return last && !*said ? text("%s(%s)", type_name(l, to, one->at), s) : s;
}

static value cast_to(lowering *l, value v, const type *to, loc at);
static const expr *in_turn(lowering *l, const expr *e);

static value lower_make(lowering *l, const expr *e)
{
    const type *t = e->type;
    if (t && is_input(t)) {
        type_name(l, t, e->at);
        return lost(l);
    }
    if (!t) {
        SAY(l, e->at, "PUE0005: write what these values make, like FVector{1, 2, 3}");
        return lost(l);
    }
    if (e->braces || e->placed) e = in_turn(l, e);
    const int args = e->args.count;
    const char *name;
    switch (t->kind) {
    case K_VEC2:
    case K_VEC3: {
        const int size = t->kind == K_VEC2 ? 2 : 3;
        name = size == 2 ? "float2" : "float3";
        if (args == 0) return made(text("%s(0)", name), t);
        if (args == 1) {
            const value v = lower_expr(l, e->args.items[0]);
            if (v.type->kind == t->kind) return v;
            if (v.type->kind == K_STRUCT) return turned(l, v, t, e->at); // FVector(Color)
            if (v.type->kind == K_VEC2 && size == 3) return made(text("float3(%s, 0)", v.s), t);
            if (v.type->kind == (size == 2 ? K_INT2 : K_INT3)) return made(text("%s(%s)", name, v.s), t); // FVector2D(Cell)
            if (v.type->kind == K_VEC4 || (v.type->kind == K_VEC3 && size == 2)) return made(text("%s.%s", wrap(v), size == 2 ? "xy" : "xyz"), t);
            return made(text("%s(%s)", name, as(l, v, &t_float, e->at)), t);
        }
        if (args == 2 && size == 3) return made(text("float3(%s, %s)", arg(l, e, 0, &t_vec2), arg(l, e, 1, &t_float)), t);
        if (!takes(l, e, size, size)) return lost(l);
        return size == 2 ? made(text("float2(%s, %s)", arg(l, e, 0, &t_float), arg(l, e, 1, &t_float)), t)
            : made(text("float3(%s, %s, %s)", arg(l, e, 0, &t_float), arg(l, e, 1, &t_float), arg(l, e, 2, &t_float)), t);
    }
    case K_VEC4: {
        if (args == 0) return made("float4(0, 0, 0, 1)", t); // As Unreal's own
        const value first = lower_expr(l, e->args.items[0]);
        if (args <= 2 && first.type->kind == K_VEC3) return made(text("float4(%s, %s)", first.s, args == 2 ? arg(l, e, 1, &t_float) : "1"), t);
        if (args == 1 && first.type->kind == K_VEC4) return first;
        if (args == 1 && first.type->kind == K_STRUCT) return turned(l, first, t, e->at);
        if (!takes(l, e, 4, 4)) return lost(l);
        return made(text("float4(%s, %s, %s, %s)", as(l, first, &t_float, e->args.items[0]->at), arg(l, e, 1, &t_float), arg(l, e, 2, &t_float), arg(l, e, 3, &t_float)), t);
    }
    case K_INT2:
    case K_INT3: {
        const int size = t->kind == K_INT2 ? 2 : 3;
        name = size == 2 ? "int2" : "int3";
        if (args == 0) return made(text("%s(0)", name), t);
        if (args == 1) {
            const value v = lower_expr(l, e->args.items[0]);
            if (v.type->kind == t->kind) return v;
            if (size == 3 && v.type->kind == K_VEC3) return made(text("int3(%s)", v.s), t); // Toward zero, as Unreal's
            return made(text("%s(%s)", name, as(l, v, &t_int, e->at)), t);
        }
        if (!takes(l, e, size, size)) return lost(l);
        return size == 2 ? made(text("int2(%s, %s)", arg(l, e, 0, &t_int), arg(l, e, 1, &t_int)), t)
            : made(text("int3(%s, %s, %s)", arg(l, e, 0, &t_int), arg(l, e, 1, &t_int), arg(l, e, 2, &t_int)), t);
    }
    case K_QUAT:
        if (args == 0) return made("quaternion.identity", t);
        if (args == 1) {
            const value v = lower_expr(l, e->args.items[0]);
            if (matrix_in(v.type)) { // FQuat(FRotationMatrix::MakeFromX(Way))
                expr of = {.kind = E_MEMBER, .at = e->at, .name = str_from("ToQuat"), .a = e->args.items[0]};
                return lower_expr(l, &(expr){.kind = E_CALL, .at = e->at, .a = &of});
            }
            return made(as(l, v, &t_quat, e->args.items[0]->at), &t_quat);
        }
        if (args == 2) return made(text("quaternion.AxisAngle(%s, %s)", arg(l, e, 0, &t_vec3), arg(l, e, 1, &t_float)), t);
        if (!takes(l, e, 4, 4)) return lost(l);
        return made(text("quaternion(%s, %s, %s, %s)", arg(l, e, 0, &t_float), arg(l, e, 1, &t_float), arg(l, e, 2, &t_float), arg(l, e, 3, &t_float)), t);
    case K_TURN:
        if (args == 0) return made("float3(0)", t);
        if (args == 1) {
            const value v = lower_expr(l, e->args.items[0]);
            if (v.type->kind == K_TURN) return v;
            if (v.type->kind == K_QUAT) return turn_made(l, v.s);
            return made(text("float3(%s)", as(l, v, &t_float, e->at)), t);
        }
        if (!takes(l, e, 3, 3)) return lost(l);
        return made(text("float3(%s, %s, %s)", arg(l, e, 0, &t_float), arg(l, e, 1, &t_float), arg(l, e, 2, &t_float)), t);
    case K_STRUCT: {
        use(l, t->of);
        if (is_mask(t)) return mask_made(l, e);
        value own;
        if (constructed(l, e, &own)) return own;
        if (args == 1 && !e->names.count && !e->braces) { // FStack(Other): a copy
            const value from = lower_for(l, e->args.items[0], t->of->fields.count ? t->of->fields.items[0].type : t);
            if (same(from.type, t)) return from;
        }
        if (t->of->parent && args && !e->names.count) {
            SAY(l, e->at, "PUE0005: " STR_FMT "'s first value in C++ is all of " STR_FMT ", which it derives from", STR_ARG(t->of->name), STR_ARG(t->of->parent->name));
            NOTE(l, "make it, then set its fields: " STR_FMT " One; One.%s = ...;", STR_ARG(t->of->name), t->of->fields.count ? purr_of(&t->of->fields.items[0]) : "Field");
            return lost(l);
        }
        if (args > t->of->fields.count && !e->names.count) { // Names are each found below
            SAY(l, e->at, "PUE0005: " STR_FMT " has %d field%s, and %d are given", STR_ARG(t->of->name), t->of->fields.count, t->of->fields.count == 1 ? "" : "s", args);
            return lost(l);
        }
        if (t->of->is_event && args && !e->names.count) { // C++ takes the first value for the struct it derives from
            SAY(l, e->at, "PUE0005: name an event's fields: " STR_FMT "{." STR_FMT " = ...}", STR_ARG(t->of->name), STR_ARG(t->of->fields.items[0].name));
            return lost(l);
        }
        sb out = {0};
        const char *channels[4] = {"0", "0", "0", "0"}; // A Color's, which Purr writes in order
        sb_printf(&out, "%s {", decl_name(l, t->of));
        for (int i = 0; i < args; i++) {
            const field *f = e->names.count ? NULL : &t->of->fields.items[i];
            for (int k = 0; !f && k < t->of->fields.count; k++)
                if (str_eq(t->of->fields.items[k].name, e->names.items[i])) f = &t->of->fields.items[k];
            if (!f) {
                if (says_left(l, t->of, e->names.items[i], e->args.items[i]->at)) return lost(l);
                SAY(l, e->args.items[i]->at, "PUE0007: " STR_FMT " has no '" STR_FMT "' simulated code can read", STR_ARG(t->of->name), STR_ARG(e->names.items[i]));
                return lost(l);
            }
            char *const is = arg(l, e, i, f->type);
            if (t->of->plain_purr) channels[strcspn("rgba", purr_of(f))] = is;
            sb_printf(&out, "%s %s = %s", i ? "," : "", purr_of(f), is);
        }
        sb_put(&out, " }");
        if (t->of->plain_purr) return made(text("%s(%s, %s, %s, %s)", t->of->plain_purr, channels[0], channels[1], channels[2], channels[3]), t);
        return made(out.data, t);
    }
    case K_LIST: {
        if (args == 1 && !e->braces) { // TArray<int32>(Others): a copy
            const value from = lower_for(l, e->args.items[0], t);
            return from.type->kind == K_BAD ? lost(l) : made(as(l, from, t, e->args.items[0]->at), t);
        }
        sb out = {0};
        sb_put(&out, "[");
        bool said = false;
        for (int i = 0; i < args; i++) sb_printf(&out, "%s%s", i ? ", " : "", item_as(l, e, i, t->item, &said, i == args - 1));
        sb_put(&out, "]");
        return args ? made(out.data, t) : made("default", t);
    }
    case K_SET:
    case K_MAP: {
        if (args == 1 && !e->braces) { // TSet<int32>(Books): each of them once
            const value from = lower_for(l, e->args.items[0], t);
            if (from.type->kind == K_BAD) return lost(l);
            if (t->kind == K_SET && from.type->kind == K_LIST && same(from.type->item, t->item)) {
                const value all = {.s = text("purrAll%d", ++l->made), .type = t, .simple = true};
                put(l, e->at, "mut %s %s = [];", type_name(l, t, e->at), all.s);
                put_each(l, e->at, all, from.s, NULL, false);
                return all;
            }
            return made(as(l, from, t, e->args.items[0]->at), t);
        }
        sb out = {0};
        bool said = false, key_said = false;
        for (int i = 0; i < args; i++) {
            const expr *one = e->args.items[i];
            const bool last = i == args - 1;
            sb_put(&out, i ? ", " : "[");
            if (t->kind == K_SET) sb_put(&out, item_as(l, e, i, t->item, &said, last));
            else if (one->kind != E_MAKE || one->args.count != 2 || one->names.count) {
                SAY(l, one->at, "PUE0005: a TMap is made of its pairs: { {Key, Value}, {Key, Value} }");
                return lost(l);
            } else {
                expr pair = *one;
                pair.placed = e->placed;
                sb_printf(&out, "%s: ", item_as(l, &pair, 0, t->key, &key_said, last));
                sb_put(&out, item_as(l, &pair, 1, t->item, &said, last));
            }
        }
        sb_put(&out, "]");
        return args ? made(out.data, t) : made("default", t);
    }
    case K_BAD: case K_VOID: case K_AUTO: case K_NULL: case K_BODY: case K_ANIMATOR: case K_NAME: case K_PAIR: case K_FOUND: case K_TIMERS:
        if (!t->of) type_name(l, t, e->at);
        else SAY(l, e->at, "PUE0004: simulated code can't make " STR_FMT " this way", STR_ARG(t->name));
        return lost(l);
    case K_BOOL: case K_BYTE: case K_CHAR: case K_INT: case K_LONG: case K_FLOAT: case K_DOUBLE: case K_STRING: case K_PLAYER: case K_ENUM: case K_OBJECT: case K_CLASS: case K_ASSET: case K_TASK: case K_TIMER: case K_NATIVE: break;
    }
    if (args == 0 && t->kind == K_NATIVE) return made((char *)(uintptr_t)native_of(t)->empty, t);
    if (args == 0) return made(default_of(l, t, e->at), t);
    if (is_fname(t) && args == 2) { // FName(TEXT("Team"), 3) is Team_2, as Unreal numbers names
        own_need(l, "UnrealNumbered(");
        const char *name = arg(l, e, 0, t);
        return made(text("UnrealNumbered(%s, %s)", name, arg(l, e, 1, &t_int)), t);
    }
    if (!takes(l, e, 1, 1)) return lost(l);
    const value one = lower_for(l, e->args.items[0], t);
    return one.type->kind == K_ENUM || t->kind == K_ENUM ? cast_to(l, one, t, e->args.items[0]->at) : widened(l, one, t, e->args.items[0]->at);
}

// `v` made a `to`, as (T)a, static_cast<T>(a) and T(a) are: an enum of a number and a number of an enum too
static value cast_to(lowering *l, const value v, const type *to, const loc at)
{
    if (to->kind == K_ENUM && !is_area(to) && number(v.type)) {
        const bool byte = str_eq_c(to->of->base, "uint8") || str_eq_c(to->of->base, "TEnumAsByte");
        char *end;
        const long is = strtol(v.s, &end, 0);
        const bool holds = v.type->kind == K_BYTE || (v.is_constant && !*end && is >= 0 && is < 256);
        char *const n = as(l, v, &t_int, at);
        return made(text(byte && !holds ? "%s(int(byte(%s)))" : "%s(%s)", type_name(l, to, at), n), to); // What a uint8 has left of 300
    }
    if (v.type->kind == K_ENUM && !is_area(v.type) && number(to)) return made(text("%s(%s)", type_name(l, to, at), v.s), to);
    if (number(v.type) && number(to)) return made(v.exact && to->kind == K_FLOAT ? single(v.s) : text("%s(%s)", type_name(l, to, at), v.s), to);
    return widened(l, v, to, at);
}

static value lower_cast(lowering *l, const expr *e)
{
    const value v = lower_expr(l, e->a);
    if (!e->type) return lost(l);
    if (e->type->kind == K_BAD) { // A type simulated code doesn't have, like uint16
        type_name(l, e->type, e->at);
        return lost(l);
    }
    if (v.type->kind == K_ASSET && e->type->kind == K_ASSET && is_a(e->type->of, v.type->of)) return made(v.s, e->type); // static_cast<UGun*>(Weapon), which C++ takes at its word
    return cast_to(l, v, e->type, e->at);
}

static bool op(const expr *e, const char *what)
{
    return str_eq_c(e->name, what);
}

// `v`, a text, as Unreal's == reads it. purrc compares the two as it reads them, and makes neither
static char *in_small(const value v)
{
    const size_t size = strlen(v.s);
    if (v.s[0] != '"' || strchr(v.s, '\\') || strchr(v.s + 1, '"') != v.s + size - 1) return text("%s.ToLower()", wrap(v));
    char *small = text("%s", v.s);
    for (char *c = small; *c; c++)
        if (*c >= 'A' && *c <= 'Z') *c = (char)(*c + 32);
    return small;
}

// Whether what `v` points at is there, or isn't
static value is_there(lowering *l, const value v, const bool there)
{
    char *is = exists(l, v);
    const size_t end = strlen(is) - strlen(" != default");
    if (end < strlen(is) && strcmp(is + end, " != default") == 0)
        return (value){.s = there ? is : text("%.*s == default", (int)end, is), .type = &t_bool, .compound = true};
    return made(there ? is : text("!%s", is), &t_bool);
}

// An operator's side: what C++ has as one and Purr as several, float(A + B) and Name.IsEmpty(), in ( ). An operator of its own
// binds in Purr as it does in C++
static value closed(const expr *e, value v)
{
    if (e->kind == E_BINARY || !v.compound || !strchr(v.s, ' ')) return v;
    v.s = wrap(v);
    v.compound = false;
    return v;
}

// Whether a `from` is made a `to` by saying so
static bool narrows(const type *from, const type *to)
{
    return from->kind > to->kind || (from->kind == K_LONG && to->kind == K_FLOAT);
}

// `a op b`: what C++ makes of the two, each made what the operator takes
static value lower_operator(lowering *l, const expr *e, value a, value b, const char *sign)
{
    const type *x = a.type, *y = b.type;
    if (x->kind == K_BAD || y->kind == K_BAD) return lost(l);
    value own;
    if (own_operator(l, e, a, b, sign, &own)) return own;
    const char c = sign[0];
    const bool compares = strcmp(sign, "==") == 0 || strcmp(sign, "!=") == 0;
    const bool orders = (c == '<' || c == '>') && (sign[1] == '\0' || sign[1] == '=');
    if (strcmp(sign, "&&") == 0 || strcmp(sign, "||") == 0) {
        const value p = {.s = as(l, a, &t_bool, e->a->at), .type = &t_bool, .compound = true};
        const value q = {.s = as(l, b, &t_bool, e->b->at), .type = &t_bool, .compound = true};
        const bool bare_a = e->a->kind != E_BINARY || op(e->a, sign), bare_b = e->b->kind != E_BINARY;
        return (value){.s = text("%s %s %s", bare_a && x->kind == K_BOOL ? p.s : wrap(p), sign, bare_b && y->kind == K_BOOL ? q.s : wrap(q)), .type = &t_bool, .compound = true};
    }
    if (compares && (x->kind == K_FOUND || y->kind == K_FOUND) && (x->kind == K_NULL || y->kind == K_NULL))
        return made(text("%s%s", c == '!' ? "" : "!", x->kind == K_FOUND ? a.s : b.s), &t_bool);
    if (compares && ((x->kind == K_NULL && (y->kind == K_BODY || y->kind == K_ANIMATOR)) || (y->kind == K_NULL && (x->kind == K_BODY || x->kind == K_ANIMATOR))))
        return made(text("%s%s", c == '!' ? "" : "!", exists(l, y->kind == K_NULL ? a : b)), &t_bool);
    // A pointer beside nullptr: whether its Actor is still in the match
    if (compares && (x->kind == K_NULL) != (y->kind == K_NULL) && (x->kind == K_OBJECT || y->kind == K_OBJECT || x->kind == K_CLASS || y->kind == K_CLASS || x->kind == K_ASSET || y->kind == K_ASSET)) {
        return is_there(l, y->kind == K_NULL ? a : b, sign[0] == '!');
    }
    if (compares && (is_area(x) || is_area(y)) && (x->kind == K_NULL || y->kind == K_NULL)) return (value){.s = text("%s %s 0", wrap(is_area(x) ? a : b), sign), .type = &t_bool, .compound = true};
    if (compares && x->kind == K_LIST && same(x, y)) return same_lists(l, e, a, b, c == '!');
    if (compares && (x->kind == K_MAP || x->kind == K_SET) && same(x, y) && l->m && l->m == l->m->owner->same) return same_maps(l, e, a, b, c == '!');
    if (x->kind == K_STRING && y->kind == K_STRING && (is_fname(x) || is_fname(y))) { // Tag == TEXT("Red")
        a.s = as(l, a, &t_name, e->a->at);
        b.s = as(l, b, &t_name, e->b->at);
    }
    const type *t = NULL;
    const bool numbers = (number(x) || x->kind == K_BOOL) && (number(y) || y->kind == K_BOOL);
    if (numbers && !(compares && x->kind == K_BOOL && y->kind == K_BOOL)) {
        const bool shifts = strcmp(sign, "<<") == 0 || strcmp(sign, ">>") == 0;
        t = shifts || x->kind > y->kind ? x : y; // What is shifted says what it is, and not by how many
        if (t->kind < K_INT) t = &t_int;
        const bool bits = strchr("%&|^", c) || shifts;
        if (bits && !(whole(x) && whole(y))) {
            if (x->kind == K_BOOL && y->kind == K_BOOL) return (value){.s = text("%s %s %s", wrap(a), sign, wrap(b)), .type = &t_bool, .compound = true};
            SAY(l, e->at, "PUE0005: %s is for whole numbers", sign);
            return lost(l);
        }
        // Purr widens as C++ does: only what isn't a number yet is made one
        // ...but an int64 beside a float, which C++ makes one
        a.s = x->kind == K_BOOL || (x->kind == K_LONG && t->kind == K_FLOAT) ? as(l, a, t, e->a->at) : a.s;
        b.s = y->kind == K_BOOL || (y->kind == K_LONG && t->kind == K_FLOAT) || (shifts && y->kind == K_LONG && t->kind == K_INT) ? as(l, b, t, e->b->at) : b.s;
    } else if (compares && x->kind == K_STRING && y->kind == K_STRING) { // As Unreal compares them: "Red" is "red"
        if (strcmp(a.s, "\"\"") == 0 || strcmp(b.s, "\"\"") == 0) return (value){.s = text("%s.length %s 0", wrap(strcmp(a.s, "\"\"") == 0 ? b : a), sign), .type = &t_bool, .compound = true};
        return (value){.s = text("%s %s %s", in_small(a), sign, in_small(b)), .type = &t_bool, .compound = true};
    } else if (orders && x->kind == K_STRING && y->kind == K_STRING) {
        return (value){.s = text("%s.CompareTo(%s) %s 0", in_small(a), in_small(b), sign), .type = &t_bool, .compound = true};
    } else if (compares && x->kind == K_QUAT && y->kind == K_QUAT) { // Purr has no == of quaternions: by their four numbers, as Unreal does
        return (value){.s = text("%s.value %s %s.value", wrap(a), sign, wrap(b)), .type = &t_bool, .compound = true};
    } else if (orders && x->kind == K_ENUM && same(x, y)) t = x;
    else if (compares && x->kind != K_MAP && x->kind != K_SET && (same(x, y) || (x->kind == K_OBJECT && y->kind == K_OBJECT))) t = &t_bool;
    else if (compares && x->kind == K_ASSET && y->kind == K_ASSET && (is_a(x->of, y->of) || is_a(y->of, x->of))) t = &t_bool;
    else if (compares && x->kind == K_CLASS && y->kind == K_CLASS && (a.is_constant ? is_a(x->of, y->of) : b.is_constant && is_a(y->of, x->of))) t = &t_bool;
    else if (((x->kind == K_STRING && y->kind == K_CHAR) || (x->kind == K_CHAR && y->kind == K_STRING)) && c == '+') {
        return (value){.s = text("%s + %s", a.s, wrap(b)), .type = &t_string, .compound = true};
    } else if (x->kind == K_STRING && y->kind == K_STRING && c == '+') {
        return (value){.s = text("%s + %s", a.s, wrap(b)), .type = &t_string, .compound = true};
    } else if (x->kind == K_QUAT && y->kind == K_QUAT && c == '*') return made(text("Math.Mul(%s, %s)", a.s, b.s), &t_quat);
    else if (x->kind == K_QUAT && y->kind == K_VEC3 && c == '*') return made(text("Math.Rotate(%s, %s)", a.s, b.s), &t_vec3);
    else if (x->kind == K_QUAT && y->kind == K_QUAT && c == '|' && !sign[1]) return made(text("Math.Dot(%s.value, %s.value)", wrap(a), wrap(b)), &t_float);
    else if (x->kind == K_QUAT && y->kind == K_QUAT && strchr("+-", c) && !sign[1]) return made(text("quaternion(%s.value %s %s.value)", wrap(a), sign, wrap(b)), &t_quat);
    else if (x->kind == K_QUAT && number(y) && strchr("*/", c) && !sign[1]) return made(text("quaternion(%s.value %s %s)", wrap(a), sign, wrap((value){.s = as(l, b, &t_float, e->b->at), .compound = b.compound})), &t_quat);
    else if ((x->kind == K_VEC3 || x->kind == K_VEC2) && same(x, y) && c == '|' && !sign[1]) return made(text("Math.Dot(%s, %s)", a.s, b.s), &t_float);
    else if (x->kind == K_VEC3 && y->kind == K_VEC3 && c == '^' && !sign[1]) return made(text("Math.Cross(%s, %s)", a.s, b.s), &t_vec3);
    else if (vector(x) && same(x, y) && strchr("+-*/", c) && !sign[1]) t = x;
    else if (vector(x) && number(y) && strchr("*/", c) && !sign[1]) {
        t = x;
        if (narrows(y, axis_of(t))) b = turned(l, b, axis_of(t), e->b->at);
    } else if (vector(y) && axis_of(y) == &t_float && number(x) && c == '*' && !sign[1]) {
        t = y;
        if (narrows(x, &t_float)) a = turned(l, a, &t_float, e->a->at);
    }
    else if (x->kind == K_TURN && y->kind == K_TURN && strchr("+-", c) && !sign[1]) t = x;
    else if (x->kind == K_TURN && number(y) && c == '*' && !sign[1]) {
        t = x;
        if (narrows(y, &t_float)) b = turned(l, b, &t_float, e->b->at);
    } else if (y->kind == K_TURN && number(x) && c == '*' && !sign[1]) {
        t = y;
        if (narrows(x, &t_float)) a = turned(l, a, &t_float, e->a->at);
    }
    if (!t) {
        SAY(l, e->at, "PUE0005: there's no " STR_FMT " %s " STR_FMT " in simulated code", STR_ARG(said_name(x)), sign, STR_ARG(said_name(y)));
        if (c == '+' && (x->kind == K_STRING || y->kind == K_STRING) && (number(x) || number(y)))
            NOTE(l, "%s", (x->kind == K_STRING ? y : x)->kind >= K_FLOAT ? "write the number as text: FString::SanitizeFloat(...), or FString::Printf(TEXT(\"%.2f\"), ...)" : "write the number as text: FString::FromInt(...)");
        if (x->kind == K_TURN && number(y) && c == '/') NOTE(l, "an FRotator is only multiplied by a number: write * (1 / x)");
        if (x->kind == K_TURN && y->kind == K_TURN && c == '*') NOTE(l, "to turn by both, write (B.Quaternion() * A.Quaternion()).Rotator()");
        return lost(l);
    }
    // Beside an int64 or a fraction, a uint32 is made one of those, as in C++
    const bool beside = (a.no_sign || x->kind < K_LONG) && (b.no_sign || y->kind < K_LONG);
    const bool masks = numbers && (a.no_sign || b.no_sign) && (beside || strcmp(sign, "<<") == 0 || strcmp(sign, ">>") == 0);
    if (masks && !(strcmp(sign, "&") == 0 || (strcmp(sign, ">>") == 0 && !b.no_sign) || ((compares || orders) && (a.no_sign || (a.is_constant && a.s[0] != '-')) && (b.no_sign || (b.is_constant && b.s[0] != '-'))))) {
        if (signed_only(l, a, e->a->at)) signed_only(l, b, e->b->at);
        return lost(l);
    }
    if (compares || orders) t = &t_bool;
    return (value){.s = text("%s %s %s", a.s, sign, b.s), .type = t, .compound = true, .no_sign = masks && t != &t_bool};
}

static void lower_change(lowering *l, const expr *e);
// Whether `e`, worked out again, may come to something else: it changes something, or may ask the match's random
static bool moves_on(const lowering *l, const expr *e)
{
    if (!e) return false;
    if (e->kind == E_CALL) {
        const namesakes *const has = cpp_named(&l->prog, e->a->name);
        for (int i = 0; i < has->methods.count; i++)
            if (!has->methods.items[i].m->purr) return true;
        int there;
        const expr *const lambda = lambda_of(l, e->a, &there);
        if (lambda && lambda->code && lambda->code->body->list.count == 1 && moves_on(l, lambda->code->body->list.items[0]->e)) return true;
    }
    for (int i = 0; i < e->args.count; i++)
        if (moves_on(l, e->args.items[i])) return true;
    return moves_on(l, e->a) || moves_on(l, e->b) || moves_on(l, e->c) || expr_changes(l, e);
}

// Whether what `e` names is found by something that other code may change
static bool found_by_more(const expr *e)
{
    for (; e; e = e->a) {
        if (e->kind == E_CALL || e->kind == E_COND || (e->kind == E_INDEX && e->b->kind != E_NUMBER)) return true;
        if (e->kind != E_MEMBER && e->kind != E_PAREN && e->kind != E_INDEX) return false;
    }
    return false;
}

// `e`, as somewhere that is written after other code ran: what it's found by is worked out now, once
static value lower_place(lowering *l, const expr *e, const type *t)
{
    const bool had = l->captures;
    l->captures = true;
    const value v = t ? lower_for(l, e, t) : lower_expr(l, e);
    l->captures = had;
    return v;
}

// A name for `v`, which the code reads again
static expr *named_value(lowering *l, const value v, const loc at)
{
    value *is = NEW(value);
    *is = v;
    expr *name = NEW(expr);
    *name = (expr){.kind = E_NAME, .at = at, .name = str_from(text(" value%d", l->slots))}; // No name of C++'s
    add_local(l, name->name, v.type)->is = is;
    return name;
}

// `e`, with what's right of its = worked out before what's left of it
static const expr *right_first(lowering *l, const expr *e)
{
    if (e->kind != E_ASSIGN) return e;
    l->sets = e->a->kind != E_CALL ? 0 : op(e, "=") ? 2 : 1;
    const value to = looked_at(l, e->a, NULL);
    l->sets = 0;
    if (to.type->kind == K_BAD || looked_at(l, e->b, to.type).type->kind == K_BAD) return e;
    const value v = lower_for(l, e->b, to.type);
    if (v.type->kind == K_VOID || v.type->kind == K_NULL || v.type->kind == K_FOUND || v.is_constant || is_literal(v)) return e;
    char *const name = text("purrRight%d", ++l->made);
    put(l, e->at, "%s %s = %s;", type_name(l, v.type, e->at), name, v.s);
    expr *const is = NEW(expr);
    *is = *e;
    is->b = named_value(l, (value){.s = name, .type = v.type, .simple = true}, e->b->at);
    return is;
}

// The change `e`, its parts in C++'s order and each worked out once: what's right of the = before where it goes
static const expr *in_order(lowering *l, const expr *e)
{
    const bool moves = moves_on(l, e->a);
    const bool adds = e->kind == E_ASSIGN && !op(e, "=") && expr_changes(l, e->b) && !(e->a->kind == E_NAME && find_local(l, e->a->name)); // Count += Next()
    const bool right = adds || (e->kind == E_ASSIGN && found_by_more(e->a) && (moves || moves_on(l, e->b)));
    if (!moves && !right) return e;
    if (right) e = right_first(l, e);
    if (!moves) return e;
    expr *is = NEW(expr);
    *is = *e;
    l->sets = e->a->kind != E_CALL ? 0 : op(e, "=") ? 2 : 1;
    const value place = lower_place(l, e->a, NULL);
    l->sets = 0;
    if (place.type->kind != K_BAD) is->a = named_value(l, place, e->a->at);
    return is;
}

// Count++, ++Count or A = 3 where its value goes: what's changed on a line before, and what it was, or is
static value changed_value(lowering *l, const expr *e)
{
    if (!l->m) {
        SAY(l, e->at, "PUE0002: write " STR_FMT " on a line of its own: a default is a value", STR_ARG(e->name));
        return lost(l);
    }
    const expr *const copy = copy_changed(l, e->a);
    if (copy) return by_places(l, right_first(l, e), copy);
    e = in_order(l, e);
    value was = {0};
    if (e->kind == E_POSTFIX) {
        const value now = lower_expr(l, e->a);
        if (now.type->kind == K_BAD) return lost(l);
        was = made(text("purrWas%d", ++l->made), now.type);
        was.simple = true;
        put(l, e->at, "%s %s = %s;", type_name(l, now.type, e->at), was.s, now.s);
    }
    const expr *line = l->line;
    l->line = NULL;
    lower_change(l, e);
    l->line = line;
    return e->kind == E_POSTFIX ? was : lower_expr(l, e->a);
}

// `v`, read before lines that were put since `had`, which change what it reads: N of { N, N++ }, kept on a line before them
static value kept_before(lowering *l, const value v, const since had, const loc at)
{
    const type_kind k = v.type->kind;
    if (v.is_constant || v.own || is_literal(v) || k == K_BAD || k == K_VOID || k == K_NULL || k == K_FOUND || k == K_PAIR || k == K_BODY || k == K_ANIMATOR || is_apart(v.type)) return v;
    const taken after = take_back(l, had);
    char *const name = text("purrWas%d", ++l->made);
    put(l, at, "%s %s = %s;", type_name(l, v.type, at), name, v.s);
    put_back(l, after);
    return (value){.s = name, .type = v.type, .simple = true};
}

// { A, B }, whose values C++ works out from the first to the last: those before one that changes something are read before it
static const expr *in_turn(lowering *l, const expr *e)
{
    int last = e->args.count - 1;
    while (last > 0 && !expr_changes(l, e->args.items[last])) last--;
    if (last <= 0 || !l->m) return e;
    expr *is = NEW(expr);
    *is = *e;
    is->args.items = arena_alloc(sizeof(expr *) * (size_t)e->args.count);
    for (int i = 0; i < e->args.count; i++) {
        expr *const one = is->args.items[i] = e->args.items[i];
        if (i >= last || (one->kind == E_MAKE && !one->type) || one->kind == E_LAMBDA || looked_at(l, one, NULL).type->kind == K_BAD) continue;
        const value now = lower_expr(l, one); // (Not in the call: which argument C works out first is up to its compiler)
        const value v = kept_before(l, now, put_so_far(l), one->at);
        if (v.simple && !v.is_constant && !is_literal(v)) is->args.items[i] = named_value(l, v, one->at);
    }
    return is;
}

static value lower_unary(lowering *l, const expr *e)
{
    if (op(e, "*") || op(e, "&")) {
        const value v = lower_expr(l, e->a);
        if (op(e, "*") && v.type->kind == K_STRING && v.type->name.ptr[v.type->name.len - 1] == '*') return made(text("%s[0]", wrap(v)), &t_char); // A const TCHAR*
        if (op(e, "*") && v.type->kind == K_STRING) return v; // *Title, as a Printf takes it
        if (op(e, "*") && v.type->kind == K_ASSET && v.type->of->row_of) return whole_row(l, v, e->at);
        if (op(e, "*") && e->a->kind == E_THIS) return v;
        if (op(e, "*") && (v.type->kind == K_OBJECT || v.type->kind == K_ASSET)) return v; // *Other, for a const AHero&
        if (op(e, "*") && v.over) return walked_item(v);
        if (op(e, "*") && v.type->kind == K_FOUND) return found_at(v);
        if (v.type->kind != K_BAD) SAY(l, e->at, "PUE0002: simulated code has no pointers to point with: write a pointer to a simulated Actor as it is");
        return lost(l);
    }
    if (op(e, "co_await")) {
        SAY(l, e->at, "PUE0002: co_await gives nothing in simulated code: write it on a line of its own");
        NOTE(l, "what the method that waited has to say goes in a UPROPERTY, read once it's done");
        return lost(l);
    }
    if (op(e, "++") || op(e, "--")) {
        return changed_value(l, e);
    }
    const value v = lower_expr(l, e->a);
    if (v.type->kind == K_STRUCT && !v.type->of->purr) { // Its own
        methods all = methods_named(l, v.type->of, str_from(text("operator" STR_FMT, STR_ARG(e->name))));
        for (int i = all.count - 1; i >= 0; i--)
            if (all.items[i]->params.count) all.items[i] = all.items[--all.count];
        if (all.count) return function_call(l, &(expr){.kind = E_CALL, .at = e->at}, &all, &v);
    }
    if (op(e, "!") && (v.type->kind == K_CLASS || v.type->kind == K_ASSET || (v.type->kind == K_OBJECT && (v.fresh || v.asked)))) return is_there(l, v, false);
    if (op(e, "!") && is_area(v.type)) return (value){.s = text("%s == 0", wrap(v)), .type = &t_bool, .compound = true};
    if (op(e, "!")) return made(text("!%s", wrap((value){.s = as(l, v, &t_bool, e->at), .compound = v.compound || number(v.type)})), &t_bool);
    if (v.type->kind == K_BAD) return lost(l);
    if (op(e, "+")) return number(v.type) && v.type->kind < K_INT ? made(v.s, &t_int) : v;
    if (!signed_only(l, v, e->at)) return lost(l);
    if (op(e, "~") && number(v.type) && !whole(v.type)) {
        SAY(l, e->at, "PUE0005: ~ is for whole numbers. Cast this to int32 first");
        return lost(l);
    }
    if (!number(v.type) && !vector(v.type)) {
        SAY(l, e->at, "PUE0005: there's no " STR_FMT " of " STR_FMT, STR_ARG(e->name), STR_ARG(said_name(v.type)));
        return lost(l);
    }
    const bool joins = !v.compound && v.s[0] == e->name.ptr[0]; // - -N, which --N isn't
    value n = made(text(STR_FMT "%s", STR_ARG(e->name), joins ? text("(%s)", v.s) : wrap(v)), v.type->kind < K_INT ? &t_int : v.type);
    n.is_constant = v.is_constant;
    n.exact = v.exact;
    return n;
}

static value lower_scope(lowering *l, const expr *e)
{
    if (machine_of(l, e)) {
        SAY(l, e->at, "PUE0012: " STR_FMT " is a state machine, which is called, not held: " STR_FMT ".Run(this), " STR_FMT ".Restart(this) or " STR_FMT ".TicksIn(this)",
            STR_ARG(e->name), STR_ARG(e->name), STR_ARG(e->name), STR_ARG(e->name));
        return lost(l);
    }
    if (tree_of(l, e)) return tree_held(l, e->at, e->name);
    static const struct {
        const char *scope, *name, *purr;
        const type *type;
    } known[] = {
        {"FVector", "ZeroVector", "float3(0)", &t_vec3}, {"FVector", "OneVector", "float3(1)", &t_vec3},
        {"FVector", "ForwardVector", "float3(1, 0, 0)", &t_vec3}, {"FVector", "BackwardVector", "float3(-1, 0, 0)", &t_vec3},
        {"FVector", "RightVector", "float3(0, 1, 0)", &t_vec3}, {"FVector", "LeftVector", "float3(0, -1, 0)", &t_vec3},
        {"FVector", "UpVector", "float3(0, 0, 1)", &t_vec3}, {"FVector", "DownVector", "float3(0, 0, -1)", &t_vec3},
        {"FVector2D", "ZeroVector", "float2(0)", &t_vec2}, {"FVector2D", "UnitVector", "float2(1)", &t_vec2},
        {"FIntPoint", "ZeroValue", "int2(0)", &t_int2}, {"FIntPoint", "NoneValue", "int2(-1)", &t_int2},
        {"FIntVector", "ZeroValue", "int3(0)", &t_int3}, {"FIntVector", "NoneValue", "int3(-1)", &t_int3},
        {"FQuat", "Identity", "quaternion.identity", &t_quat}, {"FRotator", "ZeroRotator", "float3(0)", &t_turn},
    };
    for (size_t i = 0; i < sizeof known / sizeof *known; i++)
        if (str_eq_c(e->scope, known[i].scope) && str_eq_c(e->name, known[i].name)) return made((char *)(uintptr_t)known[i].purr, known[i].type);
    decl *d = cpp_find(&l->prog, e->scope);
    if (d) {
        use(l, d);
        const decl *of = NULL;
        const field *f = field_of(d, e->name, &of);
        if (f && d->kind == D_ENUM) {
            type *t = NEW(type);
            t->kind = K_ENUM;
            t->of = d;
            t->name = d->name;
            return (value){.s = text("%s." STR_FMT, decl_name(l, d), STR_ARG(e->name)), .type = t, .simple = true};
        }
        if (f && f->constant && is_word(f->type)) return word_value(l, e, f);
        if (f && f->constant) return lower_constant(l, (decl *)(uintptr_t)of, f, text(STR_FMT "_" STR_FMT, STR_ARG(of->name), STR_ARG(f->name)));
        SAY(l, e->at, "PUE0007: " STR_FMT " has no '" STR_FMT "' simulated code can read", STR_ARG(d->name), STR_ARG(e->name));
        suggestion near = suggest_start(e->name);
        for (int i = 0; i < d->fields.count; i++) suggest_consider(&near, d->fields.items[i].name);
        if (l->said) suggest_note(&near);
        return lost(l);
    }
    decl *const lone = lone_constant(l, e);
    if (lone) return lone_value(l, e, lone);
    SAY(l, e->at, "PUE0007: simulated code can't read " STR_FMT "::" STR_FMT, STR_ARG(e->scope), STR_ARG(e->name));
    static const struct {
        const char *unreals, *ours;
    } moves[] = {{"EPathFollowingResult", "EMoveResult"}, {"EPathFollowingRequestResult", "EMoveRequestResult"}, {"EPathFollowingStatus", "EMoveStatus"}};
    for (size_t i = 0; i < sizeof moves / sizeof *moves; i++)
        if (str_eq_c(e->scope, moves[i].unreals)) NOTE(l, "a UPurrPathFollowing says it as an %s, whose names are the same: %s::" STR_FMT, moves[i].ours, moves[i].ours, STR_ARG(e->name));
    return lost(l);
}

// `a && b` and `a || b`. What the right side needs lines for is worked out where it runs
static value lower_both(lowering *l, const expr *e)
{
    const bool and = op(e, "&&");
    const value a = lower_expr(l, e->a);
    const since had = put_so_far(l);
    l->depth++;
    const value b = lower_expr(l, e->b);
    if (!put_any(l, had)) {
        l->depth--;
        return lower_operator(l, e, a, b, str_to_cstr(e->name));
    }
    char *right = as(l, b, &t_bool, e->b->at);
    l->depth--;
    const taken its = take_back(l, had);
    char *both = text("purrBoth%d", ++l->made);
    put(l, e->at, "mut bool %s = %s;", both, as(l, a, &t_bool, e->a->at));
    put(l, e->at, "if (%s%s)", and ? "" : "!", both);
    put(l, (loc){0}, "{");
    put_back(l, its);
    l->depth++;
    put(l, e->at, "%s = %s;", both, right);
    l->depth--;
    put(l, (loc){0}, "}");
    return (value){.s = both, .type = &t_bool, .simple = true};
}

// One side of a choice made by an if and an else: its lines, and `into` set to it, where it has a value
static void put_side(lowering *l, const loc at, const taken its, const char *into, const char *s)
{
    put(l, (loc){0}, "{");
    put_back(l, its);
    l->depth++;
    if (into) put(l, at, "%s = %s;", into, s);
    else if (*s) put(l, at, "%s;", s);
    l->depth--;
    put(l, (loc){0}, "}");
}

// Whether `v`, which `e` gives, is a copy of what's kept somewhere, or that itself. Any other is made there
static bool is_kept(const value v, const expr *e)
{
    while (e->kind == E_PAREN) e = e->a;
    return v.place || v.entity || v.of || v.local || v.gave || v.either || v.asset || e->kind == E_NAME;
}

// `c ? a : b`, each side's lines where that side runs
static value lower_choice(lowering *l, const expr *e)
{
    const value c = lower_expr(l, e->a);
    char *test = wrap((value){.s = as(l, c, &t_bool, e->a->at), .compound = c.compound || number(c.type)});
    l->depth++;
    since had = put_so_far(l);
    const value a = lower_expr(l, e->b);
    const taken first = take_back(l, had);
    had = put_so_far(l);
    const value b = lower_expr(l, e->c);
    const taken second = take_back(l, had);
    l->depth--;
    if (a.type->kind == K_BAD || b.type->kind == K_BAD) return lost(l);
    if (!signed_only(l, a, e->b->at) || !signed_only(l, b, e->c->at)) return lost(l);
    const bool wider = (number(a.type) || a.type->kind == K_BOOL) && number(b.type) && b.type->kind > a.type->kind; // bReady ? true : 5 is an int
    const bool derives = a.type->kind == K_OBJECT && b.type->kind == K_OBJECT && a.type->of && b.type->of && a.type->of != b.type->of && is_a(a.type->of, b.type->of);
    const type *t = a.type->kind == K_NULL || wider || derives ? b.type : a.type;
    if (number(t) && !same(a.type, b.type) && t->kind < K_INT) t = &t_int;
    if (t->kind == K_FOUND || t->kind == K_BODY || t->kind == K_ANIMATOR) { // Another name of what is there, which one line can't choose
        SAY(l, e->at, "PUE0002: simulated code can't choose one of two " STR_FMT " by ?:", STR_ARG(said_name(t)));
        NOTE(l, "%s", t->kind == K_FOUND ? "choose the key, and find that: Map.Find(bFirst ? 1 : 2). Or write an if and an else" : "write an if and an else, or choose the Actor: (bFirst ? A : B)->Body");
        return lost(l);
    }
    const bool either = same(a.type, b.type) && is_kept(a, e->b) && is_kept(b, e->c);
    if (!*first.out && !*second.out && t->kind != K_VOID)
        return (value){.s = text("%s ? %s : %s", test, as(l, a, t, e->b->at), as(l, b, t, e->c->at)), .type = t, .compound = true, .either = either};
    char *one = t->kind == K_VOID ? NULL : text("purrOne%d", ++l->made);
    if (one) put(l, e->at, "mut %s %s = %s;", type_name(l, t, e->at), one, default_of(l, t, e->at));
    put(l, e->at, "if (%s)", test);
    put_side(l, e->b->at, first, one, as(l, a, t, e->b->at));
    put(l, (loc){0}, "else");
    put_side(l, e->c->at, second, one, as(l, b, t, e->c->at));
    return one ? (value){.s = one, .type = t, .simple = true, .either = either} : made("", &t_void);
}

static value read_expr(lowering *l, const expr *e)
{
    switch (e->kind) {
    case E_NUMBER: return lower_number(l, e);
    case E_STRING: return text_value(l, e);
    case E_CHAR: return char_value(l, e);
    case E_BOOL: return (value){.s = str_to_cstr(e->name), .type = &t_bool, .simple = true, .is_constant = true};
    case E_NULL: return (value){.s = "default", .type = &t_null, .simple = true};
    case E_THIS: {
        if (!l->m) return lost(l);
        if (l->within) return lower_name(l, &(expr){.kind = E_NAME, .at = e->at, .name = this_name});
        type *t = NEW(type);
        t->kind = K_OBJECT;
        t->of = l->m->owner;
        t->name = l->m->owner->name;
        return (value){.s = (char *)(uintptr_t)me(l), .type = t, .simple = true, .own = true};
    }
    case E_NAME: return lower_name(l, e);
    case E_SCOPE: return lower_scope(l, e);
    case E_MEMBER: return lower_member(l, e);
    case E_CALL: return lower_call(l, e);
    case E_MAKE: return lower_make(l, e);
    case E_CAST: return lower_cast(l, e);
    case E_UNARY: return lower_unary(l, e);
    case E_BINARY: {
        if (says_sent(l, e)) return lost(l);
        if (op(e, "&&") || op(e, "||")) return lower_both(l, e);
        value a = lower_expr(l, e->a);
        const since had = put_so_far(l);
        const value b = lower_expr(l, e->b);
        if (put_any(l, had) && expr_changes(l, e->b)) a = kept_before(l, a, had, e->a->at);
        return lower_operator(l, e, closed(e->a, a), closed(e->b, b), str_to_cstr(e->name));
    }
    case E_PAREN: {
        value v = lower_expr(l, e->a);
        if (v.compound) v.s = text("(%s)", v.s);
        v.compound = false;
        return v;
    }
    case E_INDEX: {
        const value a = lower_expr(l, e->a);
        if (a.type->kind == K_STRUCT) { // Its own operator[]
            use(l, a.type->of);
            const methods all = methods_named(l, a.type->of, str_from("operator[]"));
            expr on = {.kind = E_MEMBER, .at = e->at, .name = str_from("operator[]"), .a = e->a};
            const expr call = {.kind = E_CALL, .at = e->at, .a = &on, .args.items = (expr *[]){e->b}, .args.count = 1};
            if (all.count && l->naming && l->naming->call == e) l->naming->call = &call;
            if (all.count) return function_call(l, &call, &all, &a);
        }
        if (a.type->kind == K_MAP) {
            const value given = lower_for(l, e->b, a.type->key);
            if (given.type->kind == K_BAD) return lost(l);
            return map_at(a, once(l, (value){.s = as(l, given, a.type->key, e->b->at), .is_constant = given.is_constant, .own = given.own, .simple = given.simple}, a.type->key, e->at));
        }
        if (a.type->kind == K_STRING) return char_at(l, a, e);
        if (a.type->kind != K_LIST) {
            if (a.type->kind != K_BAD) SAY(l, e->at, "PUE0005: " STR_FMT " has no [Index] in simulated code", STR_ARG(said_name(a.type)));
            return lost(l);
        }
        const value at = lower_for(l, e->b, &t_int);
        const char *i = once(l, (value){.s = as(l, at, &t_int, e->b->at), .is_constant = at.is_constant, .simple = at.simple}, &t_int, e->at);
        if (a.table) return made(text("%s_At(%s)", a.table, i), a.type->item);
        return item_at(a, i, i);
    }
    case E_COND: return lower_choice(l, e);
    case E_POSTFIX:
    case E_ASSIGN:
        return changed_value(l, e);
    case E_LAMBDA:
        SAY(l, e->at, "PUE0002: a lambda can't go here in simulated code");
        NOTE(l, "keep it in a local and call it (auto IsOld = [&](int32 Age) { return Age > 3; };), hand it to what asks one of each item, or make it a method");
        return lost(l);
    }
    return lost(l);
}

static value lower_expr(lowering *l, const expr *e)
{
    const loc was = l->reading;
    l->reading = e->at;
    const effect had = begin_effect(l);
    const bool asking = l->asking;
    l->asking = l->asked_in == e;
    if (l->asking) l->asked_in = NULL;
    const value v = end_effect(l, e, e->kind == E_CALL || e->kind == E_INDEX ? read_placed(l, e) : read_expr(l, e), had);
    l->asking = asking;
    if (v.type->kind == K_BAD) lose(l, e->at); // An error said why, or the statement it's in is marked (end_stmt)
    l->reading = was;
    return v;
}

// ---------------------------------------------------------------------------
// Statements

static void lower_stmt(lowering *l, const stmt *s);

static char *condition(lowering *l, const expr *e)
{
    const value v = lower_expr(l, e);
    return as(l, v, &t_bool, e->at);
}

static void say_read_only(lowering *l, const loc at, const value v)
{
    SAY(l, at, "PUE0011: " STR_FMT " is what the player sent, which simulated code only reads", STR_ARG(v.local->type->of->name));
    NOTE(l, "change a copy: float Yaw = " STR_FMT ".Yaw;", STR_ARG(v.local->name));
}

static bool can_change(lowering *l, const expr *e, const value v)
{
    if (sets_constraint(l, e->at, v)) return false;
    if (v.place) return true;
    const expr *bare = e;
    while (bare->kind == E_PAREN) bare = bare->a;
    const local *named = v.own && v.type->kind == K_OBJECT && bare->kind == E_NAME ? find_local(l, bare->name) : NULL;
    if (named && named->is) { // ALink* At = this; At = At->Next;, a local of its own from here on (the method is lowered again)
        changes(l, named->slot);
        return true;
    }
    if (v.type->kind == K_BAD) return false;
    if (l->looks && may_copy(e)) { // What it's a copy of is changed instead
        if (l->asking && !l->wanted) l->wanted = copied_in(l, e);
        return true;
    }
    if (v.asset) {
        say_asset(l, e->at);
        return false;
    }
    if (v.local && is_input(v.local->type)) {
        say_read_only(l, e->at, v);
        return false;
    }
    if (v.local) {
        SAY(l, e->at, "PUE0005: " STR_FMT " is const", STR_ARG(v.local->name));
        return false;
    }
    const method *const gave = v.gave ? v.gave : gave_in(l, e);
    if (gave) {
        SAY(l, e->at, "PUE0005: %s gives a copy in the match, so changing it changes nothing", said_function(gave));
        NOTE(l, "have it return the index, and write Items[Index] here");
        return false;
    }
    if (v.type->kind == K_CHAR && e->kind == E_INDEX) {
        SAY(l, e->at, "PUE0005: a text isn't changed one character at a time in simulated code");
        NOTE(l, "write it anew: Text = Text.Left(Index) + TEXT(\"x\") + Text.Mid(Index + 1);");
        return false;
    }
    if (v.type->kind == K_OBJECT && v.type->of && v.type->of->component) {
        SAY(l, e->at, "PUE0005: a pointer to a component names the one the Actor has, and can't be set to another in simulated code");
        NOTE(l, "keep which one in an enum and choose with a switch, or make each an Actor: a TObjectPtr to a simulated Actor can be set");
        return false;
    }
    while (e->kind == E_PAREN) e = e->a;
    if (e->kind == E_COND) {
        SAY(l, e->at, "PUE0005: what ?: gives is a copy in the match, so changing it changes nothing");
        NOTE(l, "write an if and an else, each with its own line");
        return false;
    }
    if (e->kind == E_MEMBER && str_eq_c(e->name, "Key") && lower_expr(l, e->a).type->kind == K_PAIR) {
        SAY(l, e->at, "PUE0005: a map's key stays as it is");
        NOTE(l, "remove it, and add the value by its new key, after the loop");
        return false;
    }
    if (e->kind == E_MEMBER && e->a->kind == E_NAME && lower_expr(l, e->a).type->kind == K_PAIR) {
        SAY(l, e->at, "PUE0005: " STR_FMT " is const, or a copy of what the map has: its value can't be changed by it", STR_ARG(e->a->name));
        NOTE(l, "write for (auto& " STR_FMT " : ...) to change the map's own, or keep the value in a local and change that", STR_ARG(e->a->name));
        return false;
    }
    if (v.type->kind == K_BODY || v.type->kind == K_ANIMATOR) {
        const char *const what = v.type->kind == K_BODY ? "a body" : "an animator";
        SAY(l, e->at, "PUE0005: a pointer to %s names the one its Actor has, and can't be set to another's in simulated code", what);
        NOTE(l, "keep the Actor in a TObjectPtr to its class, and use the one it has from there: %s", v.type->kind == K_BODY ? "Puck->Body->SetPhysicsLinearVelocity(Velocity)" : "Dancer->Animator->SetBool(TEXT(\"Running\"), true)");
        return false;
    }
    SAY(l, e->at, "PUE0005: this can't be changed");
    return false;
}

static void lower_change(lowering *l, const expr *e)
{
    const expr *const copy = copy_changed(l, e->a);
    if (copy) { // (First ? Mine : More)[0] = Turn();, whose right side C++ works out first
        name_place(l, right_first(l, e), copy, as_line, NULL, false);
        return;
    }
    e = in_order(l, e);
    if (op(e, "+=")) { // Books += More: a TArray's Append
        const bool list = looked_at(l, e->a, NULL).type->kind == K_LIST;
        if (list) {
            expr *member = NEW(expr), *call = NEW(expr);
            *member = (expr){.kind = E_MEMBER, .at = e->at, .name = str_from("Append"), .a = e->a};
            *call = (expr){.kind = E_CALL, .at = e->at, .a = member};
            vec_push(call->args, e->b);
            lower_expr_stmt(l, call);
            return;
        }
    }
    l->sets = e->a->kind != E_CALL ? 0 : op(e, "=") ? 2 : 1;
    const value to = lower_expr(l, e->a);
    l->sets = 0;
    if (to.type->kind == K_STRUCT && !to.type->of->purr && !op(e, "=")) { // Its own += or ++
        methods all = methods_named(l, to.type->of, str_from(text("operator" STR_FMT, STR_ARG(e->name))));
        for (int i = all.count - 1; i >= 0; i--)
            if (all.items[i]->params.count != (e->kind == E_ASSIGN)) all.items[i] = all.items[--all.count];
        if (all.count) {
            const expr *line = l->line;
            expr call = {.kind = E_CALL, .at = e->at, .args.items = (expr *[]){e->b}, .args.count = e->kind == E_ASSIGN};
            l->line = &call;
            const value v = function_call(l, &call, &all, &to);
            l->line = line;
            if (v.s[0] && v.type->kind != K_BAD) put(l, e->at, "%s;", v.s);
            return;
        }
    }
    if (to.cut) {
        set_cut(l, e, to);
        return;
    }
    if (to.mask && e->kind != E_ASSIGN) {
        SAY(l, e->at, "PUE0005: a group is in the mask or not: set it to true or false");
        return;
    }
    if (e->kind != E_ASSIGN) { // ++ and --
        if (!can_change(l, e->a, to)) return;
        if (!number(to.type)) SAY(l, e->at, "PUE0005: there's no " STR_FMT " of " STR_FMT, STR_ARG(e->name), STR_ARG(said_name(to.type)));
        else put_change(l, e->at, to, "", str_to_cstr(e->name));
        return;
    }
    value v = lower_for(l, e->b, to.type);
    if (!can_change(l, e->a, to) || v.type->kind == K_BAD) return;
    if (v.type->kind != K_VOID && v.type->kind != K_NULL && v.type->kind != K_FOUND) v.s = settled(l, to, v.s, v.type, op(e, "="), e->at);
    sets_avoids(l, e->a, to, v.s);
    if (op(e, "=")) {
        if (v.type->kind == K_VOID) {
            SAY(l, e->at, "PUE0005: it returns nothing to set");
            return;
        }
        if (to.mask) {
            put_group(l, e->at, to, as(l, v, &t_bool, e->b->at));
            return;
        }
        l->keeps_timer = to.type->kind == K_TIMER && names_own(l, to) && !to.entity && keeps_own(l, v, handle_class(l, to));
        put_change(l, e->at, to, "", text(" = %s", as(l, v, to.type, e->b->at)));
        l->keeps_timer = false;
        if (v.fresh && e->a->kind == E_NAME) name_fresh(l, e->a->name, v.chosen);
        return;
    }
    char *sign = str_to_cstr(e->name);
    sign[strlen(sign) - 1] = '\0';
    value by = v;
    by.s = wrap(v);
    by.compound = false;
    const value whole_thing = lower_operator(l, e, to, by, sign);
    if (whole_thing.type->kind == K_BAD) return;
    if (to.mask) {
        put_group(l, e->at, to, as(l, whole_thing, &t_bool, e->at));
        return;
    }
    // a op= b where b needs nothing made of it, and the whole spelled out where C++ makes it a's again
    if (same(whole_thing.type, to.type) && (number(v.type) || same(v.type, to.type)) && to.type->kind != K_QUAT && to.type->kind != K_BYTE)
        put_change(l, e->at, to, "", text(" %s %s", str_to_cstr(e->name), number(v.type) && narrows(v.type, number(to.type) ? to.type : axis_of(to.type)) ? as(l, v, number(to.type) ? to.type : axis_of(to.type), e->at) : v.s));
    else put_change(l, e->at, to, "", text(" = %s", as(l, whole_thing, to.type, e->at)));
}

// co_await e;
// co_await Match::WaitUntil([this] { return bReady; }): asked at once, and then once a tick. Where it's so already, it goes
// on a tick later without being asked again: every wait takes a tick at least, so a loop around one always ends its tick
static void wait_until(lowering *l, const expr *e, const expr *asks, const bool until)
{
    int there;
    if (!lambda_of(l, asks, &there)) {
        SAY(l, asks->at, "PUE0005: this waits by a lambda, asked again each tick: co_await Match::Wait%s([this] { return %s; });", until ? "Until" : "While", until ? "bReady" : "bBusy");
        return;
    }
    l->depth++;
    const since had = put_so_far(l);
    const value v = ask(l, asks, NULL, 0, &t_bool, true);
    const taken its = take_back(l, had);
    l->depth--;
    if (v.type->kind == K_BAD) return;
    const char *so = until ? v.s : text("!%s", wrap(v));
    if (!*its.out) {
        put(l, e->at, "if (%s) await Wait.Ticks(1);", so);
        put(l, (loc){0}, "else while (true)");
        put(l, (loc){0}, "{");
        put(l, e->at, "    await Wait.Ticks(1);");
        put(l, e->at, "    if (%s) break;", so);
        put(l, (loc){0}, "}");
        return;
    }
    const char *first = text("purrFirst%d", ++l->made);
    put(l, e->at, "for (mut bool %s = true; ; %s = false)", first, first);
    put(l, (loc){0}, "{");
    put_back(l, its);
    put(l, e->at, "    if (%s)", so);
    put(l, (loc){0}, "    {");
    put(l, e->at, "        if (%s) await Wait.Ticks(1);", first);
    put(l, e->at, "        break;");
    put(l, (loc){0}, "    }");
    put(l, e->at, "    await Wait.Ticks(1);");
    put(l, (loc){0}, "}");
}

static void lower_wait(lowering *l, const expr *e)
{
    if (l->asked) {
        SAY(l, e->at, "PUE0003: a lambda can't wait: make it a method that returns an FMatchTask");
        return;
    }
    if (!l->m || !waits(l->m)) {
        if (l->m && l->m->mark == M_PREDICT) {
            SAY(l, e->at, "PUE0023: " STR_FMT " can't wait: a SHOULD_PREDICT method answers at once", STR_ARG(l->m->name));
            NOTE(l, "wait in an FMatchTask method, and have it keep what this reads in a UPROPERTY");
        } else if (l->m && l->m->returns->kind == K_VOID) SAY(l, e->at, "PUE0003: a method that waits returns its task: FMatchTask " STR_FMT "(...)", STR_ARG(l->m->name));
        else SAY(l, e->at, "PUE0003: a method that waits returns its task, an FMatchTask, and nothing else");
        return;
    }
    const expr *on = e->a;
    while (on->kind == E_PAREN) on = on->a;
    if (on->kind == E_CALL && on->a->kind == E_SCOPE && str_eq_c(on->a->scope, "Match")) {
        const str n = on->a->name;
        came(l, on);
        if (str_eq_c(n, "NextTick") && takes(l, on, 0, 0)) {
            put(l, e->at, "await Wait.Ticks(1);");
            l->waited++;
            return;
        }
        if (str_eq_c(n, "WaitUntil") || str_eq_c(n, "WaitWhile")) {
            if (takes(l, on, 1, 1)) wait_until(l, e, on->args.items[0], str_eq_c(n, "WaitUntil"));
            return;
        }
        if (str_eq_c(n, "Wait") && takes(l, on, 1, 1)) {
            // At least a tick, as in Unreal a delay of 0 is the next frame, and by the match's time scale
            const expr *given = on->args.items[0];
            const value v = lower_for(l, given, &t_float);
            const char *seconds = as(l, v, &t_float, given->at);
            if (v.type->kind != K_BAD) put(l, e->at, "await Wait.Seconds(%s);", seconds);
            l->waited++;
            return;
        }
    }
    const value v = lower_expr(l, on);
    if (v.type->kind == K_TASK) put(l, e->at, "await %s;", v.s);
    else if (v.type->kind != K_BAD) {
        SAY(l, e->at, "PUE0002: co_await can't wait for this");
        NOTE(l, "it waits for Match::Wait(Seconds), Match::NextTick(), Match::WaitUntil([this] { return bReady; }), Match::WaitWhile and an FMatchTask");
    }
}

// Whether `s` is a call of a function in the match, UnrealTrace(...) or purrFn_Swap(...), which is a line by itself
static bool stands_alone(const char *s)
{
    if (!isupper((unsigned char)*s) && strncmp(s, "purrFn_", 7) != 0) return false;
    while (isalnum((unsigned char)*s) || *s == '_') s++;
    int deep = 0;
    do deep += (*s == '(') - (*s == ')');
    while (deep > 0 && *++s);
    return *s == ')' && !s[1];
}

static void lower_expr_stmt(lowering *l, const expr *e)
{
    if (e->kind == E_UNARY && op(e, "co_await")) {
        const effect had = begin_effect(l);
        lower_wait(l, e);
        end_effect(l, e, made("", &t_void), had);
        return;
    }
    if (e->kind == E_NAME && str_eq_c(e->name, LEFT_OUT)) {
        l->lost = true;
        return;
    }
    if (e->kind == E_ASSIGN || e->kind == E_POSTFIX || (e->kind == E_UNARY && (op(e, "++") || op(e, "--")))) {
        const effect had = begin_effect(l);
        lower_change(l, e);
        end_effect(l, e, made("", &t_void), had);
        return;
    }
    l->line = e;
    const value v = lower_expr(l, e);
    l->line = NULL;
    int there;
    if (v.type->kind == K_VOID && !v.s[0] && e->kind == E_CALL && lambda_of(l, e->a, &there)) because(l, "it runs a lambda, whose lines are written here");
    if (v.type->kind == K_BAD || !v.s[0] || (e->kind == E_CALL && e->a->kind == E_MEMBER && str_eq_c(e->a->name, "FindOrAdd"))) return; // It's added
    if (e->kind != E_CALL) {
        SAY(l, e->at, "PUE0005: this does nothing");
        return;
    }
    // FMath::Max(Next(), 3); nothing takes what a call of Unreal's gives
    const bool leaves = v.type->kind != K_VOID && !v.fresh && (harmless(l, e) || !stands_alone(v.s)) && !of_the_game(l, e->a->name);
    put(l, e->at, leaves ? "_ = %s;" : "%s;", v.s);
}

static void lower_local(lowering *l, const stmt *s)
{
    if (lambda_local(l, s)) {
        because(l, "it's a lambda, which is written where it's called");
        return;
    }
    if (s->e && is_timers(s->e) && (s->type->kind == K_TIMERS || s->type->kind == K_AUTO)) { // FTimerManager& Timers = GetWorldTimerManager();
        in_world(l, s->e);
        add_local(l, s->name, &t_timers);
        because(l, another_name);
        return;
    }
    value v = {0};
    const bool refers = s->refers && !s->constant;
    const bool finds = s->e && s->e->kind == E_CALL && s->e->a->kind == E_MEMBER && str_eq_c(s->e->a->name, "Find");
    const bool had = l->captures;
    l->captures = refers || finds;
    if (s->e) v = s->type->kind == K_AUTO ? lower_expr(l, s->e) : lower_for(l, s->e, s->type);
    l->captures = had;
    const type *t = s->type;
    if (s->kept) {
        value *is = NEW(value);
        s->kept->of = l->within ? l->within : l->m->owner;
        cpp_parse_decl(&l->prog, s->kept);
        *is = lone_value(l, &(expr){.kind = E_NAME, .at = s->at, .name = s->name}, s->kept);
        local *named = add_local(l, s->name, s->kept->fields.items[0].type);
        named->is = is;
        named->constant = true;
        because(l, "it's a constant, which is written where it's read");
        return;
    }
    if (s->e && (v.type->kind == K_BODY || v.type->kind == K_ANIMATOR) && (t->kind == K_AUTO || t->kind == v.type->kind)) { // Another name of the one there
        value *is = NEW(value);
        *is = v;
        if (v.entity) is->s = is->entity = (char *)(uintptr_t)named_once(l, v, s->at);
        is->simple = true;
        add_local(l, s->name, v.type)->is = is;
        because(l, another_name);
        return;
    }
    if (s->e && v.own && v.type->kind == K_OBJECT && (t->kind == K_AUTO || (t->kind == K_OBJECT && is_a(v.type->of, t->of))) && !is_changed(l, l->slots)) { // AHero* const Me = this;, whose fields are this Actor's own
        value *is = NEW(value);
        *is = v;
        if (t->kind == K_OBJECT) is->type = t;
        add_local(l, s->name, is->type)->is = is;
        because(l, another_name);
        return;
    }
    if (refers && s->e && !v.place && v.gave) {
        can_change(l, s->e, v);
        add_local(l, s->name, v.type);
        return;
    }
    if (s->e && (v.type->kind == K_OBJECT || v.type->kind == K_ASSET) && s->refers && t->kind == K_BAD && t->of && (t->of->simulated || t->of->face || t->of->asset)) t = pointer_to(t->of); // const AHero& Hero = *Other
    if (s->e && ((v.type->kind == K_FOUND) || (refers && (v.place || v.asset)) || (s->refers && v.row) || (is_input(v.type) && (t->kind == K_AUTO || same(t, v.type))))) { // Another name of what is there, and written where it is
        value *is = NEW(value);
        *is = v;
        if (s->constant) is->place = false;
        local *named = add_local(l, s->name, v.type);
        if (v.type->kind == K_FOUND && !v.simple) {
            put(l, s->at, "bool %s = %s;", named->out, v.s);
            is->s = named->out;
            is->simple = true;
        } else if (v.type->kind == K_FOUND) named->out = v.s;
        named->is = is;
        because(l, another_name);
        return;
    }
    if (refers && s->e && v.type->kind != K_BAD && v.type->kind != K_OBJECT && v.type->kind != K_ASSET) {
        SAY(l, s->e->at, "PUE0005: " STR_FMT " is another name of what this gives, which in the match is a copy", STR_ARG(s->name));
        if (s->e->kind == E_COND) NOTE(l, "choose by an if and an else, with the lines that use " STR_FMT " in each, or choose the index and name the item: Items[bFirst ? 0 : 1]", STR_ARG(s->name));
        else NOTE(l, "name the field, the local or the item itself here");
        add_local(l, s->name, v.type);
        return;
    }
    if (t->kind == K_AUTO || (t->kind == K_BAD && str_eq_c(t->name, "auto"))) {
        if (!s->e) SAY(l, s->at, "PUE0005: auto takes its type from a value, and " STR_FMT " has none. Write its type", STR_ARG(s->name));
        if (!s->e || !signed_only(l, v, s->e->at)) return;
        t = v.type->kind == K_NULL ? &bad : v.type;
    }
    if (s->e && t->kind == K_BAD && t->plain && v.type->kind == K_OBJECT && v.type->plain) t = v.type; // ATargetPoint* Next = Points[0];
    if (t->kind == K_VOID) {
        SAY(l, s->at, "PUE0005: it returns nothing to keep");
        t = &bad;
    }
    char *name = t->kind == K_BAD && s->e && v.type->kind == K_BAD ? "int" : type_name(l, t, s->at);
    char *from = !s->e ? default_of(l, t, s->at) : as(l, v, t, s->e->at);
    local *made_local = add_local(l, s->name, t);
    made_local->constant = s->constant;
    made_local->asked = v.asked && t->kind == K_OBJECT;
    made_local->state = v.state;
    made_local->fresh = v.fresh && t->kind == K_OBJECT;
    made_local->made_at = l->waited;
    made_local->chosen = v.chosen;
    made_local->bare = !s->e || (t->kind == K_TIMER && keeps_own(l, v, timers_of(l->m->owner)));
    const int slot = made_local->slot;
    put(l, s->at, "%s%s %s = %s;", s->refers && s->e && same(v.type, t) ? "purr_ref " : is_changed(l, slot) ? "mut " : "", name, made_local->out, from);
    // `FHitResult Hit; return Match::LineTrace(Hit, From, To);`: a trace asks for somewhere to put it, so nobody is told that nothing reads it
    if (l->block && !s->e && (t->kind == K_STRUCT || t->kind == K_LIST) && stmt_has(l->block, s->name, false) && !stmt_has(l->block, s->name, true)) put(l, s->at, "_ = %s;", made_local->out);
}

// Which of the arguments of Match::LineTrace(Hit, ...) and the like is what it gives, -1 for a call with none
static int gives_at(const expr *call)
{
    bool multi, objects;
    if (call->kind != E_CALL || !call->a) return -1;
    const str n = call->a->name;
    if (str_eq_c(n, "GetHitResultUnderCursor")) return 2;
    if (str_eq_c(n, "GetHitResultAtScreenPosition") || str_eq_c(n, "GetHitResultUnderFinger")) return 3;
    return trace_of(n, &multi, &objects) >= 0 || sweep_of(n) || overlap_of(n) >= 0 ? 0 : -1;
}

// Whether `e` names it. `reads`: other than to have a trace or an overlap put what it met there
static bool expr_has(const expr *e, const str name, const bool reads)
{
    if (!e) return false;
    if ((e->kind == E_NAME && str_eq(e->name, name)) || (e->code && stmt_has(e->code->body, name, reads))) return true;
    const int given = reads ? gives_at(e) : -1;
    for (int i = 0; i < e->args.count; i++)
        if (!(i == given && e->args.items[i]->kind == E_NAME) && expr_has(e->args.items[i], name, reads)) return true;
    return expr_has(e->a, name, reads) || expr_has(e->b, name, reads) || expr_has(e->c, name, reads);
}

static bool stmt_has(const stmt *s, const str name, const bool reads)
{
    if (!s) return false;
    for (int i = 0; i < s->list.count; i++)
        if (stmt_has(s->list.items[i], name, reads)) return true;
    return expr_has(s->e, name, reads) || expr_has(s->step, name, reads) || stmt_has(s->init, name, reads) || stmt_has(s->body, name, reads) || stmt_has(s->other, name, reads);
}

static bool expr_names(const expr *e, const str name) { return expr_has(e, name, false); }
static bool stmt_names(const stmt *s, const str name) { return stmt_has(s, name, false); }

// Whether working `e` out changes the match: a method of the game's that does, or a call of Unreal's that may (harmless.inc)
// Whether a method of that name changes something. Many classes have a Health(), and each line that calls one asks
static bool changes_by_name(const lowering *l, const str name)
{
    namesakes *const has = (namesakes *)(uintptr_t)cpp_named(&l->prog, name);
    if (has->changes || !has->methods.count || has->looked == l->prog.gained + 1) return has->changes;
    for (int i = 0; i < has->methods.count && !has->changes; i++) {
        method *const m = has->methods.items[i].m;
        if (m->purr) continue;
        settle_params(m); // (an Actor by reference is the match's pointer, and changes nothing)
        has->changes = sets_self(m) || changes_match(does(l, m));
        for (int k = 0; k < m->params.count; k++) has->changes |= m->params.items[k].changes;
    }
    has->looked = l->prog.gained + 1;
    return has->changes;
}

static bool expr_changes(const lowering *l, const expr *e)
{
    if (!e) return false;
    if (e->code) { // A lambda: one that is more than what it returns may
        const stmt *body = e->code->body;
        return body->list.count && (body->list.count > 1 || body->list.items[0]->kind != S_RETURN || expr_changes(l, body->list.items[0]->e));
    }
    if (e->kind == E_ASSIGN || e->kind == E_POSTFIX || (e->kind == E_UNARY && (op(e, "++") || op(e, "--")))) return true;
    int there;
    const expr *const lambda = e->kind == E_NAME || e->kind == E_CALL ? lambda_of(l, e->kind == E_CALL ? e->a : e, &there) : NULL; // One a local keeps
    if (lambda && lambda != e && expr_changes(l, lambda)) return true;
    if (e->kind == E_CALL && l->m) {
        const str n = e->a->name;
        if (changes_by_name(l, n)) return true;
        if (!lambda && !of_the_game(l, n) && !harmless(l, e)) return true;
    }
    return given_changes(l, e) || expr_changes(l, e->a) || expr_changes(l, e->b) || expr_changes(l, e->c);
}

// ...whether what `call` is given does
static bool given_changes(const lowering *l, const expr *call)
{
    for (int i = 0; i < call->args.count; i++)
        if (expr_changes(l, call->args.items[i])) return true;
    return false;
}

// How much room Reserve, Reset and their like are asked for is nothing to the match, but what working it out changes is
// done. (Any method of the game's may: what one changes is known once a line calls it)
static void room_asked(lowering *l, const expr *call)
{
    for (int i = 0; i < call->args.count; i++) {
        const expr *e = call->args.items[i];
        if (moves_on(l, e)) put(l, e->at, "_ = %s;", lower_expr(l, e).s);
    }
}

static bool one_of(const names *all, const str name)
{
    for (int i = 0; i < all->count; i++)
        if (str_eq(all->items[i], name)) return true;
    return false;
}

static bool names_one(const expr *e, const names *all)
{
    for (int i = 0; i < all->count; i++)
        if (expr_names(e, all->items[i])) return true;
    return false;
}

// The other name `s` gives what `e` names: AMark* Other = Mark; or Other = Mark;
static const expr *renames(const stmt *s, str *other)
{
    const bool sets = s->kind == S_EXPR && s->e->kind == E_ASSIGN && op(s->e, "=") && s->e->a->kind == E_NAME;
    const expr *e = s->kind == S_LOCAL ? s->e : sets ? s->e->b : NULL;
    if (!e || e->kind != E_NAME) return NULL;
    *other = sets ? s->e->a->name : s->name;
    return e;
}

// `s`, a line after an Actor of these names was spawned: whether it sets what the Actor is made with, which it then does
static bool spawn_set(lowering *l, const stmt *s, const names *all, const decl *d, spawn *with)
{
    const expr *e = s->kind == S_EXPR ? s->e : NULL;
    if (e && spawn_tag(l, e, all, with)) return true;
    if (e && e->kind == E_ASSIGN && op(e, "=") && e->a->kind == E_MEMBER && str_eq_c(e->a->name, "Tags") && e->a->a->kind == E_NAME && one_of(all, e->a->a->name)) whole_tags(l, d);
    if (!e || (e->kind == E_ASSIGN ? expr_changes(l, e->a) || expr_changes(l, e->b) : e->kind == E_CALL ? given_changes(l, e) : expr_changes(l, e))) return false;
    if (e->kind == E_ASSIGN && op(e, "=") && e->a->kind == E_MEMBER && e->a->a->kind == E_MEMBER && e->a->a->a->kind == E_NAME
        && one_of(all, e->a->a->a->name)) { // Bullet->Health->Hp = 3
        const field *part = field_of(d, e->a->a->name, NULL);
        const decl *of = NULL;
        const field *f = part && is_part(part) ? field_of(part->type->of, e->a->name, &of) : NULL;
        if (!f || f->constant || is_part(f) || names_one(e->b, all)) return false;
        use(l, part->type->of);
        const struct set one = {of, f->name, lower_as(l, e->b, f->type).s};
        vec_push(with->sets, one);
        return true;
    }
    if (e->kind == E_ASSIGN && op(e, "=") && e->a->kind == E_MEMBER && e->a->a->kind == E_NAME && one_of(all, e->a->a->name)) {
        const decl *of = NULL;
        const field *f = field_of(d, e->a->name, &of);
        if (!f || f->constant || is_part(f) || names_one(e->b, all)) return false;
        const struct set one = {of, f->name, lower_as(l, e->b, f->type).s};
        vec_push(with->sets, one);
        return true;
    }
    if (e->kind != E_CALL || e->a->kind != E_MEMBER || e->a->a->kind != E_NAME || !one_of(all, e->a->a->name) || e->args.count != 1
        || names_one(e->args.items[0], all)) return false;
    const str n = e->a->name;
    if (str_eq_c(n, "GiveOwnership")) with->owner = arg(l, e, 0, &t_player);
    else if (str_eq_c(n, "SetLifeSpan")) { // Counted from when it's in the match (UnrealLifeSpanStarts)
        const struct set one = {l->life_span, str_from("seconds"), arg(l, e, 0, &t_float)};
        vec_push(with->sets, one);
        l->grew |= !l->lives;
        l->lives = true;
    }
    else if (with->whole) return false;
    else if (str_eq_c(n, "SetActorLocation")) with->at = arg(l, e, 0, &t_vec3);
    else if (str_eq_c(n, "SetActorRotation")) with->turn = arg(l, e, 0, &t_quat);
    else if (str_eq_c(n, "SetActorScale3D")) with->scale = arg(l, e, 0, &t_vec3);
    else return false;
    return true;
}

// Bullet->AttachToActor(Gun, FAttachmentTransformRules::SnapToTargetNotIncludingScale) after an Actor of these names was
// spawned: it's spawned where that puts it, as it has no place yet to be put from
static void spawn_snapped(lowering *l, const stmt *s, const names *all, spawn *with)
{
    const expr *e = s->kind == S_EXPR ? s->e : NULL;
    int rules[3] = {0};
    if (!e || e->kind != E_CALL || e->a->kind != E_MEMBER || !str_eq_c(e->a->name, "AttachToActor") || e->a->a->kind != E_NAME || !one_of(all, e->a->a->name) || e->args.count < 2) return;
    const bool said = l->said;
    l->said = false; // Said where the line is lowered
    const bool fine = rules_of(l, e->args.items[1], false, rules) && rules[0] == RULE_SNAP && rules[1] == RULE_SNAP;
    l->said = said;
    if (!fine) return;
    if (with->whole) {
        const char *name = text("purrTo%d", ++l->made);
        put(l, s->at, "Transform %s = %s;", name, with->whole);
        with->scale = text("%s.localScale", name);
        with->whole = NULL;
    }
    if (rules[2] == RULE_SNAP) with->scale = "float3(1, 1, 1)";
    with->keeps_scale = rules[2] == RULE_WORLD;
    l->keeps_scale |= with->keeps_scale;
    with->at = "float3(0, 0, 0)";
    with->turn = "quaternion.identity";
    l->snapped = e;
}

typedef VEC(const stmt *) stmts;

// Drops those of `named` that declare a name which nothing after reads, as what they set is the Actor's already. Whether
// `first`, its name as it's spawned, is read
static bool keep_named(lowering *l, stmts *named, const stmt *block, const int from, const str first)
{
    stmts kept = {0};
    for (int i = named->count - 1; i >= -1; i--) {
        str name = first;
        if (i >= 0) renames(named->items[i], &name);
        bool used = i >= 0 && named->items[i]->kind == S_EXPR;
        for (int k = from; k < block->list.count; k++) used |= stmt_names(block->list.items[k], name);
        for (int k = 0; k < kept.count; k++) used |= stmt_names(kept.items[k], name);
        if (i < 0) {
            named->count = 0;
            while (kept.count) vec_push(*named, kept.items[--kept.count]);
            return used;
        }
        if (used) vec_push(kept, named->items[i]);
        else left_out(l, named->items[i], "it's a name nothing reads", true);
    }
    return false;
}

// AMark* Mark = Match::Spawn<AMark>(...), or Mark = ... for one declared before: the line `i` of `block`, with those after
// it that are part of it. Gives the last of them
static int lower_spawned(lowering *l, const stmt *block, int i)
{
    const stmt *const s = block->list.items[i];
    const bool sets = s->kind == S_EXPR;
    const expr *const e = sets ? s->e->b : s->e;
    spawn with = {0};
    if (!spawn_given(l, e, &with)) {
        lost(l);
        return i;
    }
    decl *d = e->type ? e->type->of : with.of;
    use(l, d);
    const str name = sets ? s->e->a->name : s->name;
    names all = {0};
    vec_push(all, name);
    stmts named = {0}; // The lines among those that give it another name, which come after it
    for (; i + 1 < block->list.count; i++) {
        const stmt *after = block->list.items[i + 1];
        str other;
        const expr *of = renames(after, &other);
        if (of && one_of(&all, of->name) && !one_of(&all, other)) {
            vec_push(all, other);
            vec_push(named, after);
        } else if (!spawn_set(l, after, &all, d, &with)) {
            spawn_snapped(l, after, &all, &with);
            break;
        } else left_out(l, after, in_the_spawn, false);
    }
    const type *t = pointer_to(d);
    if (sets) {
        const value to = lower_expr(l, s->e->a);
        if (!can_change(l, s->e->a, to)) return i;
        put_change(l, s->at, to, "", text(" = %s", as(l, made(marked(l, e, spawn_text(l, &with)), t), to.type, e->at)));
        came(l, s->e);
        name_fresh(l, name, with.chosen != NULL);
        keep_named(l, &named, block, i + 1, name);
        for (int k = 0; k < named.count; k++) lower_stmt(l, named.items[k]);
        return i;
    }
    const bool used = keep_named(l, &named, block, i + 1, name);
    if (s->type->kind != K_AUTO) as(l, made("", t), s->type, e->at);
    char *made_text = marked(l, e, spawn_text(l, &with));
    local *v = add_local(l, s->name, t);
    v->constant = v->fresh = true;
    v->made_at = l->waited;
    v->chosen = with.chosen != NULL;
    if (used) put(l, s->at, "Entity %s = %s;", v->out, made_text);
    else put(l, s->at, "%s;", made_text);
    for (int k = 0; k < named.count; k++) lower_stmt(l, named.items[k]);
    return i;
}

static void lower_list(lowering *l, const stmt *block)
{
    const int had = l->fresh.count, had_chosen = l->chosen.count;
    const stmt *const around = l->block;
    lower_from(l, block, 0);
    l->block = around;
    l->fresh.count = had;
    l->chosen.count = had_chosen;
}

// ...from the one at `i`
static void lower_from(lowering *l, const stmt *block, int i)
{
    for (; i < block->list.count; i++) {
        const stmt *s = block->list.items[i];
        l->block = block;
        if (s->kind == S_LOCAL && lower_named(l, s, block, i)) return; // ...and those after it
        const bool sets = s->kind == S_EXPR && s->e->kind == E_ASSIGN && op(s->e, "=") && s->e->a->kind == E_NAME;
        const expr *e = s->kind == S_LOCAL ? s->e : sets ? s->e->b : NULL;
        if (!e || e->kind != E_CALL || e->a->kind != E_SCOPE || !str_eq_c(e->a->scope, "Match") || !str_eq_c(e->a->name, "Spawn")) {
            lower_stmt(l, s);
            continue;
        }
        const outcome before = begin_stmt(l, s);
        i = lower_spawned(l, block, i);
        end_stmt(l, s, before);
    }
}

// Those of a body, which may not have run: what it spawned and waited for says nothing of the lines after it
static void lower_lines(lowering *l, const stmt *body)
{
    const int fresh = l->fresh.count, chosen = l->chosen.count, waited = l->waited;
    if (body->kind == S_BLOCK) lower_list(l, body);
    else lower_stmt(l, body);
    l->fresh.count = fresh;
    l->chosen.count = chosen;
    l->waited = waited;
}

static void lower_body(lowering *l, const stmt *s)
{
    put(l, (loc){0}, "{");
    l->depth++;
    const int had = l->locals.count, had_linked = l->linked.count;
    lower_lines(l, s);
    l->locals.count = had;
    l->linked.count = had_linked;
    l->depth--;
    put(l, (loc){0}, "}");
}

static bool declares(const stmt *s, const str name)
{
    if (!s) return false;
    for (int i = 0; i < s->list.count; i++)
        if (declares(s->list.items[i], name)) return true;
    return (s->kind == S_LOCAL && (str_eq(s->name, name) || str_eq(s->second, name))) || declares(s->init, name) || declares(s->body, name) || declares(s->other, name);
}

// Whether `s`, in the loop `all`, changes anything but a local from before that, or that too where `all` is NULL
static bool stmt_changes(const lowering *l, const stmt *s, const stmt *all)
{
    if (!s) return false;
    for (int i = 0; i < s->list.count; i++)
        if (stmt_changes(l, s->list.items[i], all)) return true;
    const expr *e = s->e;
    const bool sets = e && (e->kind == E_ASSIGN || e->kind == E_POSTFIX || (e->kind == E_UNARY && (op(e, "++") || op(e, "--"))));
    const local *const to = sets && all && e->a->kind == E_NAME && !declares(all, e->a->name) ? find_local(l, e->a->name) : NULL;
    if (to && !to->is) e = e->b;
    return expr_changes(l, e) || expr_changes(l, s->step) || stmt_changes(l, s->init, all) || stmt_changes(l, s->body, all) || stmt_changes(l, s->other, all);
}

static void each_over(lowering *l, const stmt *s, value v, bool refers);

static void each_there(lowering *l, const value v, const void *of)
{
    const stmt *const s = of;
    if (v.gave && stmt_changes(l, s->body, s)) { // Its function's lines couldn't be written here (can_hand)
        SAY(l, s->e->at, "PUE0005: %s gives a copy in the match, so this loop can't see what is changed in it", said_function(v.gave));
        NOTE(l, "have it return the index, and loop through Items[Index]");
        return;
    }
    each_over(l, s, v, s->init->refers && !s->init->constant && v.place);
}

static void lower_each(lowering *l, const stmt *s)
{
    const int had = l->locals.count;
    const type *t = s->init->type;
    const expr *e = s->e;
    const expr *through = e->kind == E_CALL ? actors_through(l, e->type, e, e->at) : NULL;
    if (through) e = through;
    if (is_find_all(e)) {
        decl *d = found_class(l, e);
        if (!d) return;
        type *item = NEW(type);
        item->kind = K_OBJECT;
        item->of = d;
        item->name = d->name;
        const char *row = text("purrRow%d", ++l->made);
        local *v = add_local(l, s->init->name, t->kind == K_AUTO ? item : t);
        v->row = row;
        v->every = d;
        put(l, s->at, "foreach (var %s in every" STR_FMT ")", row, STR_ARG(d->name));
        put(l, (loc){0}, "{");
        l->depth++;
        if (is_changed(l, v->slot)) put(l, s->at, "mut Entity %s = %s.entity;", v->out, row);
        else v->out = text("%s.entity", row); // Nothing else is needed of it, and an Edit there finds its row at once
        lower_lines(l, s->body);
        l->depth--;
        put(l, (loc){0}, "}");
        l->locals.count = had;
        return;
    }
    // A copy in Purr of a list that is somewhere. One that a function gives is as good where the loop changes nothing
    const expr *const copy = e->kind == E_MAKE ? NULL : copied_in(l, e);
    if (copy && (copy->kind == E_COND || (s->init->refers && !s->init->constant) || stmt_changes(l, s->body, s))) {
        at_place(l, e, each_there, s, false);
        return;
    }
    const bool kept = l->captures;
    l->captures = s->init->refers && !s->init->constant;
    const type *among = NULL; // for (AActor* One : { Left, Right }): a list of what goes through it
    if (e->kind == E_MAKE && !e->type && e->args.count) among = t->kind == K_AUTO ? looked_at(l, e->args.items[0], NULL).type : t;
    value v = among ? lower_for(l, e, list_of(among)) : lower_expr(l, e);
    // `TArray<FItem>(Items)` is written as `Items`, which it's a copy of only where it's kept: the loop may change those
    const bool copied = e->kind == E_MAKE && e->type && e->args.count == 1 && (v.type->kind == K_LIST || v.type->kind == K_SET || v.type->kind == K_MAP);
    if ((among && v.type->kind == K_LIST) || copied) {
        const char *all = text("purrAmong%d", ++l->made);
        put(l, s->at, "%s %s = %s;", type_name(l, v.type, e->at), all, v.s);
        v = (value){.s = (char *)all, .type = v.type, .simple = true};
    }
    const bool refers = l->captures && v.place; // Its items are the list's own, which a write changes there
    l->captures = kept;
    each_over(l, s, v, refers);
}

// A loop through `v`. `refers`: by a T&, which is the item itself and may change it
static void each_over(lowering *l, const stmt *s, const value v, const bool refers)
{
    const int had = l->locals.count;
    const expr *e = s->e;
    const char *const one_of_it = s->init->refers ? "purr_ref " : ""; // The item itself, by another name
    if (v.type->kind == K_MAP) {
        entry *of = NEW(entry);
        *of = (entry){.row = text("purrPair%d", ++l->made), .map = v, .refers = refers};
        const bool parts = s->init->second.len != 0; // auto& [Key, Value]
        value *is = NEW(value);
        if (parts) {
            value *key = NEW(value);
            *key = entry_key(of);
            add_local(l, s->init->name, key->type)->is = key;
        }
        type *pair = NEW(type);
        *pair = (type){.kind = K_PAIR, .key = v.type->key, .item = v.type->item, .name = {"TPair", 5}};
        local *it = add_local(l, parts ? s->init->second : s->init->name, parts ? v.type->item : pair);
        of->slot = it->slot;
        *is = parts ? entry_value(l, of) : (value){.s = of->row, .type = pair, .simple = true, .entry = of};
        it->is = is;
        put(l, s->at, "foreach (%svar %s in %s)", one_of_it, of->row, v.s);
        lower_body(l, s->body);
        l->locals.count = had;
        return;
    }
    if (v.type->kind == K_STRING && !s->init->second.len) { // for (const TCHAR C : Text)
        add_local(l, s->init->name, &t_char)->constant = true;
        put(l, s->at, "foreach (var %s in %s)", l->locals.items[l->locals.count - 1].out, v.s);
        lower_body(l, s->body);
        l->locals.count = had;
        return;
    }
    if ((v.type->kind != K_LIST && v.type->kind != K_SET) || s->init->second.len) {
        if (v.type->kind != K_BAD) SAY(l, e->at, s->init->second.len ? "PUE0005: for (auto& [Key, Value] : ...) goes through a TMap" : "PUE0005: for (... : ...) goes through a TArray, a TMap, a TSet, an FString or Match::FindAll<AClass>()");
        return;
    }
    if (v.asset && each_of_asset(l, s, v)) return;
    local *item = add_local(l, s->init->name, v.type->item);
    if (refers && v.type->kind == K_LIST) {
        value *is = NEW(value);
        *is = (value){.s = item->out, .type = v.type->item, .simple = true, .place = true};
        item->is = is;
        value *const among_it = NEW(value);
        *among_it = v;
        item->among = among_it;
        if (is_changed(l, item->slot)) {
            const char *at = text("purrAt%d", ++l->made);
            *is = map_at(v, at);
            is->place = true;
            put(l, s->at, "for (mut int %s = 0; %s < %s.count; %s++)", at, at, v.s, at);
            lower_body(l, s->body);
            l->locals.count = had;
            return;
        }
    } else item->constant = s->init->constant; // A copy of the item, as C++'s without & is
    if (v.asset) of_asset(s, item, v);
    if (!item->is && is_changed(l, item->slot)) { // for (FItem One : Items) One.Count = 0;, which changes the copy
        const char *const own = item->out, *const one = text("purrOne%d", ++l->made);
        put(l, s->at, "foreach (var %s in %s)", one, v.s);
        put(l, (loc){0}, "{");
        l->depth++;
        put(l, s->at, "mut %s %s = %s;", type_name(l, item->type, s->at), own, one);
        lower_lines(l, s->body);
        l->depth--;
        put(l, (loc){0}, "}");
        l->locals.count = had;
        return;
    }
    put(l, s->at, "foreach (%svar %s in %s)", v.type->kind == K_LIST ? one_of_it : "", item->out, v.s);
    lower_body(l, s->body);
    l->locals.count = had;
}

// A loop's body. `its`: the lines its condition needs, worked out again each round, and `test` what they come to
static void lower_round(lowering *l, const stmt *s, const taken its, const char *test)
{
    if (!*its.out) {
        lower_body(l, s->body);
        return;
    }
    const int had = l->locals.count, had_linked = l->linked.count;
    put(l, (loc){0}, "{");
    put_back(l, its);
    l->depth++;
    put(l, s->e->at, "if (!(%s)) break;", test);
    lower_lines(l, s->body);
    l->depth--;
    put(l, (loc){0}, "}");
    l->locals.count = had;
    l->linked.count = had_linked;
}

static bool enum_sum(lowering *l, const decl *d, const expr *e, long long *is, int deep);

static bool has_call(const expr *e)
{
    if (!e) return false;
    for (int i = 0; i < e->args.count; i++)
        if (has_call(e->args.items[i])) return true;
    return is_effect(e) || has_call(e->a) || has_call(e->b) || has_call(e->c);
}

static bool is_label(const stmt *s) { return s->kind == S_CASE || s->kind == S_DEFAULT; }

// Whether what comes after `s` never runs, as purrc sees it too
static bool never_past(const stmt *s)
{
    if (!s) return false;
    if (s->kind == S_BREAK || s->kind == S_RETURN || s->kind == S_CONTINUE) return true;
    for (int i = 0; s->kind == S_BLOCK && i < s->list.count; i++)
        if (never_past(s->list.items[i])) return true;
    return s->kind == S_IF && never_past(s->body) && never_past(s->other);
}

static void lower_one(lowering *l, const stmt *s);

static void lower_whole(lowering *l, const stmt *s)
{
    const bool rounds = s->kind == S_FOR || s->kind == S_EACH || s->kind == S_WHILE || s->kind == S_DO || s->kind == S_SWITCH;
    if (!rounds || !l->asked || l->asked->blocks || !returns_in(s)) {
        lower_one(l, s);
        return;
    }
    l->asked->loops++; // A return in a lambda's own loop ends that first
    lower_one(l, s);
    l->asked->loops--;
    put(l, s->at, "if (%s) break;", l->asked->left);
}

static void lower_if(lowering *l, const stmt *s)
{
    const int had = l->locals.count;
    if (s->init) {
        put(l, (loc){0}, "{");
        l->depth++;
        lower_local(l, s->init);
    }
    char *test;
    if (s->e) test = condition(l, s->e);
    else {
        const local *v = &l->locals.items[l->locals.count - 1];
        const bool alias = v->is && (v->type->kind == K_BODY || v->type->kind == K_ANIMATOR);
        test = as(l, alias ? *v->is : (value){.s = v->out, .type = v->type, .simple = true, .asked = v->asked}, &t_bool, s->init->at);
    }
    put(l, s->at, "if (%s)", test);
    lower_body(l, s->body);
    if (s->other) {
        put(l, (loc){0}, "else");
        lower_body(l, s->other);
    }
    if (s->init) {
        l->depth--;
        put(l, (loc){0}, "}");
    }
    l->locals.count = had;
}

static void lower_stmt(lowering *l, const stmt *s)
{
    const outcome had = begin_stmt(l, s);
    lower_whole(l, s);
    end_stmt(l, s, had);
}

static void lower_one(lowering *l, const stmt *s)
{
    switch (s->kind) {
    case S_EMPTY: because(l, "it's empty"); return;
    case S_EXPR: lower_expr_stmt(l, s->e); return;
    case S_LOCAL: lower_local(l, s); return;
    case S_BLOCK: lower_body(l, s); return;
    case S_BREAK: put(l, s->at, "break;"); return;
    case S_CONTINUE: put(l, s->at, "continue;"); return;
    case S_RETURN: {
        if (l->asked) {
            lower_answer(l, s);
            return;
        }
        const type *t = l->m->returns;
        if (l->m->makes) { // A constructor's gives what it made
            put(l, s->at, "return self;");
            return;
        }
        const bool co = str_eq_c(s->name, "co_return");
        if (co != waits(l->m) || (co && s->e)) {
            if (co && s->e) SAY(l, s->at, "PUE0002: a method that waits gives nothing back: write co_return; and put what it found in a UPROPERTY");
            else SAY(l, s->at, co ? "PUE0003: co_return is for a method that returns an FMatchTask. Write return" : "PUE0003: a method that waits ends by co_return, not return");
            return;
        }
        if (!s->e) {
            put(l, s->at, "return;");
            return;
        }
        if (gives_itself(l, l->m)) {
            put(l, s->at, "return;");
            return;
        }
        const value v = lower_for(l, s->e, t);
        if (v.type->kind == K_VOID) {
            if (v.s[0]) put(l, s->at, "%s;", v.s); // return Fire();, of one that gives nothing
            put(l, s->at, "return;");
        }
        else put(l, s->at, "return %s;", as(l, v, t, s->e->at));
        return;
    }
    case S_IF: {
        if (!l->links && !s->init && !s->other && only_on_link(l, s->e)) { // The plugin's own
            left_out(l, s, "the match has no link to be on", true);
            l->because = true;
            return;
        }
        if (!s->init || !lower_named(l, s, NULL, 0)) lower_if(l, s);
        return;
    }
    case S_WHILE: {
        l->depth++;
        const since had = put_so_far(l);
        const char *test = condition(l, s->e);
        const taken its = take_back(l, had);
        l->depth--;
        put(l, s->at, "while (%s)", *its.out ? "true" : test);
        lower_round(l, s, its, test);
        return;
    }
    case S_DO: {
        const char *first = text("purrFirst%d", ++l->made);
        put(l, s->at, "mut bool %s = true;", first);
        l->depth += 2;
        const since had = put_so_far(l);
        const char *test = condition(l, s->e);
        const taken its = take_back(l, had);
        l->depth -= 2;
        if (*its.out) put(l, s->at, "while (true)");
        else put(l, s->at, "while (%s || %s)", first, wrap((value){.s = (char *)(uintptr_t)test, .compound = true}));
        put(l, (loc){0}, "{");
        l->depth++;
        if (*its.out) {
            put(l, s->at, "if (!%s)", first);
            put(l, (loc){0}, "{");
            put_back(l, its);
            put(l, s->e->at, "    if (!(%s)) break;", test);
            put(l, (loc){0}, "}");
        }
        put(l, s->at, "%s = false;", first);
        lower_body(l, s->body);
        l->depth--;
        put(l, (loc){0}, "}");
        return;
    }
    case S_FOR: {
        if (lower_walk(l, s)) return;
        const expr *through = s->init && s->init->kind == S_LOCAL ? actors_through(l, s->init->type, s->init->e, s->init->at) : NULL;
        if (through) { // for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
            static const type each = {.kind = K_AUTO, .name = {"auto", 4}};
            stmt one = *s, of = *s->init;
            of.type = &each;
            of.e = NULL;
            one.kind = S_EACH;
            one.init = &of;
            one.e = (expr *)(uintptr_t)through;
            one.step = NULL;
            came(l, s->step);
            lower_each(l, &one);
            return;
        }
        // The step is a statement of any kind, so the line is written as C++ has it only for what Purr's `for` takes
        // Each part may be left out, as in C++ and Purr: for (;;), for (; I < N; I++)
        const int had = l->locals.count;
        if (s->init && s->init->kind != S_LOCAL) {
            SAY(l, s->init->at, "PUE0002: a for's first part declares its counter, or is left out: for (int32 I = 0; I < 3; I++)");
            NOTE(l, "set a counter declared before it on the line above: I = 0; for (; I < 3; I++)");
            return;
        }
        const char *start = "";
        const type *t = NULL;
        if (s->init) {
            const value from = s->init->e ? lower_expr(l, s->init->e) : made("0", &t_int);
            t = s->init->type->kind == K_AUTO ? from.type : s->init->type;
            char *name = type_name(l, t, s->init->at);
            local *v = add_local(l, s->init->name, t);
            start = text("mut %s %s = %s", name, v->out, as(l, from, t, s->init->at));
        }
        l->depth++;
        since had_put = put_so_far(l);
        const char *test = s->e ? condition(l, s->e) : "", *step = "";
        const taken its = take_back(l, had_put);
        l->depth--;
        had_put = put_so_far(l);
        if (s->step) {
            const expr *p = s->step;
            if ((p->kind == E_POSTFIX || (p->kind == E_UNARY && (op(p, "++") || op(p, "--")))) && p->a->kind == E_NAME) {
                const value counter = lower_expr(l, p->a);
                write_to(l, counter); // A counter declared before the for is changed by it
                step = text("%s" STR_FMT "%s", counter.s, STR_ARG(p->name), mark_of(l, p));
            } else if (p->kind == E_ASSIGN && p->a->kind == E_NAME) {
                const value counter = lower_expr(l, p->a);
                write_to(l, counter);
                const char *const by = as(l, lower_expr(l, p->b), t ? t : counter.type, p->at);
                step = text("%s " STR_FMT " %s%s", counter.s, STR_ARG(p->name), by, mark_of(l, p));
            } else {
                SAY(l, p->at, "PUE0002: a for's step changes its counter: I++, I += 2");
                NOTE(l, "leave it out, as in for (; Shots > 0;), and write it at the end of the loop's body and before each continue");
            }
            if (put_any(l, had_put)) {
                SAY(l, p->at, "PUE0002: this step of a for needs lines of its own");
                NOTE(l, "leave it out, as in for (int32 I = 0; I < 3;), and write it at the end of the loop's body and before each continue");
            }
        }
        put(l, s->at, "for (%s; %s; %s)", start, *its.out ? "" : test, step);
        lower_round(l, s, its, test);
        l->locals.count = had;
        return;
    }
    case S_EACH: lower_each(l, s); return;
    case S_SWITCH: {
        const value v = lower_expr(l, s->e);
        if (v.type->kind == K_BAD) return;
        if (!whole(v.type) && v.type->kind != K_ENUM) {
            SAY(l, s->e->at, "PUE0005: a switch takes a whole number or an enum, not " STR_FMT ". Use if and else", STR_ARG(said_name(v.type)));
            return;
        }
        put(l, s->at, "switch (%s)", v.s);
        put(l, (loc){0}, "{");
        VEC(const char *) cases = {0}; // Each as the number it comes to, where that's known, and else as it's written
        const int had = l->locals.count;
        const int all = s->body->list.count;
        for (int i = 0; i < all; i++) {
            const stmt *one = s->body->list.items[i];
            l->depth++;
            if (is_label(one)) {
                const value is = one->kind == S_CASE ? lower_expr(l, one->e) : (value){.s = "", .type = v.type};
                const char *const label = one->kind == S_CASE ? as(l, is, v.type, one->at) : is.s;
                if (is.place || is.local || is.of || (is.type->kind != K_BAD && has_call(one->e)))
                    SAY(l, one->e->at, "PUE0002: the match can't use this as a case. Compare it in an if");
                long long number;
                const char *const comes_to = one->kind == S_CASE && enum_sum(l, NULL, one->e, &number, 0) ? text("%lld", number) : label;
                for (int k = 0; k < cases.count; k++)
                    if (strcmp(cases.items[k], comes_to) == 0) SAY(l, one->at, one->kind == S_CASE ? "PUE0005: this case is already above. Remove one" : "PUE0005: this switch already has a default. Remove one");
                vec_push(cases, comes_to);
                put(l, one->at, one->kind == S_CASE ? "case %s:" : "default:", label);
            }
            l->depth++;
            // Its lines, and where they run into the next case's, those too: Purr's cases each end by themselves
            bool ends = false;
            const int fresh = l->fresh.count, chosen = l->chosen.count, waited = l->waited; // As lower_lines
            for (int k = is_label(one) ? all : i; k < all; k++) {
                const stmt *const line = s->body->list.items[k];
                if (is_label(line)) {
                    if (ends) break;
                    continue;
                }
                if (ends) { // After its break or return
                    if (line->settled != l->writing) left_out(l, line, "it never runs", true);
                    continue;
                }
                lower_stmt(l, line);
                ends = never_past(line);
            }
            if (is_label(one) ? i + 1 == all : !ends) put(l, one->at, "break;");
            while (!is_label(one) && i + 1 < all && !is_label(s->body->list.items[i + 1])) i++;
            l->locals.count = had;
            l->fresh.count = fresh;
            l->chosen.count = chosen;
            l->waited = waited;
            l->depth -= 2;
        }
        l->locals.count = had;
        put(l, (loc){0}, "}");
        return;
    }
    case S_CASE: case S_DEFAULT:
        SAY(l, s->at, "PUE0001: a case is in a switch's own brackets");
        return;
    }
}

// ---------------------------------------------------------------------------
// Methods

// What a method's own lines reach, as the parameters its Purr is given. `of`: a system's, a handler's or a command's, which
// runs for the Actors of that class and whose `purrMe` is `this`. NULL for a function's
static char *needs_of(const lowering *l, const method *m, const decl *of)
{
    const needs *n = &m->needs;
    sb out = {0};
    sb_put(&out, "");
#define ADD(...)                                                               \
    do {                                                                       \
        if (out.len) sb_put(&out, ", ");                                       \
        sb_printf(&out, __VA_ARGS__);                                          \
    } while (0)
    const parts all = parts_of(m);
    for (int i = 0; i < all.count; i++) {
        const decl *d = all.items[i];
        const bool sets = has(n->sets.items, n->sets.count, d);
        if (sets || has(n->reads.items, n->reads.count, d)) ADD("%s%s %s", sets ? "mut " : "", part_name(d), self_of(l, d));
    }
    if (of && !(of == m->owner && out.len && (has(n->sets.items, n->sets.count, of) || has(n->reads.items, n->reads.count, of)))) ADD("with %s", part_name(of));
    if (!of && (n->bits & N_ENTITY)) ADD("Entity purrMe");
    if (n->bits & N_PLACE) ADD("%sTransform purrPlace", n->bits & N_PLACE_SET ? "mut " : "");
    if (n->bits & N_BODY) ADD("%sBox3D.Body purrBody", n->bits & N_BODY_SET ? "mut " : "");
    if (n->bits & N_ANIMATOR) ADD("%s" ANIMATED " purrAnimator", n->bits & N_ANIMATOR_SET ? "mut " : "");
    if (n->bits & N_TIME) ADD("Time purrTime");
    if (n->bits & N_SCALE) ADD("%sTime.Scale purrScale", n->bits & N_SCALE_SET ? "mut " : "");
    if (n->bits & N_PHYSICS) ADD("Box3D.Physics purrPhysics");
    if (n->bits & N_CHUNKS) ADD("%sChunks.Streaming purrChunks", n->bits & N_CHUNKS_SET ? "mut " : "");
    if (n->bits & N_SCENES) ADD("SceneLoads.Scenes purrScenes");
    if (n->bits & N_BOUNDS) ADD("UnrealWorldBounds purrBounds");
    if (n->bits & N_RESULT) ADD("%sUnrealMatchResult purrResult", n->bits & N_RESULT_SET ? "mut " : "");
    if (n->bits & N_DEVICES) ADD("Devices purrDevices");
    if (n->bits & N_ACTIONS || (n->bits & N_INPUT && l->takes_inputs < 2)) ADD("%s purrInput", input_name(l));
    for (int i = 0; of && l->takes_inputs > 1 && i < m->params.count; i++)
        if (is_input(m->params.items[i].type)) ADD(STR_FMT " %s", STR_ARG(m->params.items[i].type->of->name), input_param(l, m->params.items[i].type->of));
    const bool jumps = n->bits & N_JUMP && !has_body((method *)(uintptr_t)m);
    if (n->bits & N_WORLD || jumps) ADD("%sWorld purrWorld", n->bits & N_WORLD_SET || jumps ? "mut " : "");
    for (int i = 0; i < n->queries.count; i++) ADD("%s", query_of(n, n->queries.items[i]));
#undef ADD
    return out.data;
}

// ...of a function, as its clause
static char *given_clause(const lowering *l, const method *m)
{
    char *const all = needs_of(l, m, NULL);
    return *all ? text(" given (%s)", all) : all;
}

// What a system, a handler or a command takes: which Actors it runs for, and what its lines reach where they are its own
// and not a function's it calls
static void put_takes(const lowering *l, sb *out, const method *m, const run_for *one, const bool comma)
{
    sb all = {0};
    sb_put(&all, m->called ? text("with %s", part_name(one->of)) : needs_of(l, m, one->of));
    for (int i = 0; m->called && i < m->params.count; i++) {
        const type *t = m->params.items[i].type;
        bool had = !is_input(t);
        for (int k = 0; k < i; k++) had |= is_input(m->params.items[k].type) && m->params.items[k].type->of == t->of;
        if (!had) sb_printf(&all, ", " STR_FMT " %s", STR_ARG(t->of->name), input_param(l, t->of));
    }
    if (m->with_owner) sb_put(&all, ", with Owner");
    if (m->with_ownership) sb_put(&all, ", with ownership");
    for (int i = 0; i < one->without.count; i++) sb_printf(&all, ", without %s", part_name(one->without.items[i]));
    sb_printf(out, "%s%s", comma ? ", " : "", all.data);
}

// Whether a method, or the base's it overrides, is ordered `After` (or `Before`) `Stages::` `stage`
static bool staged(const method *m, bool after, const char *stage)
{
    for (; m; m = m->over)
        for (int i = 0; i < m->order.count; i++)
            if (m->order.items[i].after == after && str_eq_c(m->order.items[i].scope, "Stages") && str_eq_c(m->order.items[i].name, stage)) return true;
    return false;
}

// `Stages::Physics` and `Stages::Animation`: the step's side, where the match has it. `Stages::Tick` is put_tick's
static void put_stage(lowering *l, const method *m, const order_name *o)
{
    const char *side = o->after ? "After" : "Before";
    if (m->mark != M_SIMULATE) SAY(l, o->at, "PUE0003: a stage orders a SIMULATE method, and this is an ON method");
    else if (str_eq_c(o->name, "Tick")) return;
    else if (str_eq_c(o->name, "Animation") || str_eq_c(o->name, "Physics")) {
        const bool animation = str_eq_c(o->name, "Animation");
        if (animation ? l->animator : l->physics) put(l, o->at, "[%s(%s.Step)]", side, animation ? "Animator.AnimatorStages" : "Box3D.PhysicsStages");
        return;
    } else SAY(l, o->at, "PUE0003: there's no stage '" STR_FMT "'", STR_ARG(o->name));
    NOTE(l, "SIMULATE takes After = or Before = with Stages::Tick, Stages::Animation or Stages::Physics");
}

// A SIMULATE method is a tick of the developer's, `Stages::Tick` first or last of them: which side of the physics and the
// animators' steps it's on, by what it does, is purrc's to say, as for every engine (tick_order.inc)
static void put_tick(lowering *l, const method *m)
{
    if (m->mark != M_SIMULATE || m->times || m->ends) return;
    const bool first = staged(m, false, "Tick"), last = staged(m, true, "Tick");
    if (first && last) {
        SAY(l, m->mark_at, "PUE0003: " STR_FMT " can't run both before and after every other SIMULATE method", STR_ARG(m->name));
        NOTE(l, "keep Before = Stages::Tick or After = Stages::Tick");
    }
    put(l, (loc){0}, "[Tick%s]", first ? "(First)" : last ? "(Last)" : "");
}

static void put_order(lowering *l, const method *m)
{
    if (m->ends == ENDS_FALL) put_fall_order(l);
    else if (m->times || m->ends) put_timers_order(l);
    put_tick(l, m);
    for (int i = 0; i < m->order.count; i++) {
        const order_name *o = &m->order.items[i];
        if (str_eq_c(o->scope, "Stages")) {
            put_stage(l, m, o);
            continue;
        }
        decl *d = o->scope.len ? cpp_find(&l->prog, o->scope) : m->owner;
        if (d && d->simulated) use(l, d);
        const method *other = d ? method_of(d, o->name) : NULL;
        if (!other || other->mark != m->mark) {
            SAY(l, o->at, "PUE0003: " STR_FMT " isn't a %s method", STR_ARG(o->name), m->mark == M_SIMULATE ? "SIMULATE" : "ON");
            if (!o->scope.len) NOTE(l, "name another class's as AClass::Method");
            continue;
        }
        methods all = overriders(l, other, other->owner);
        vec_push(all, (method *)(uintptr_t)other);
        for (int k = all.count - 1; k >= 0; k--) {
            const runs_for runs = all.items[k] == m || all.items[k]->pure ? (runs_for){0} : runs_of(l, all.items[k]);
            for (int n = 0; n < runs.count; n++) put(l, o->at, "[%s(%s)]", o->after ? "After" : "Before", run_name(all.items[k], runs.items[n].of));
        }
    }
}

static void method_body(lowering *l, method *m, const bool own, const char *const *early)
{
    put(l, (loc){0}, "{");
    l->depth++;
    if (m->ends == ENDS_FALL) put_fall_guard(l, m);
    else if (m->times || m->ends) put_timers_guard(l, m);
    l->runs_own = own;
    if (own && (m->needs.bits & N_ENTITY) && !m->no_entity) put(l, (loc){0}, "Entity purrMe = this;");
    const size_t from = l->out.len;
    for (int i = 0; early && early[i]; i++) put(l, (loc){0}, "%s", early[i]);
    if (m->tree) put_tree_body(l, m);
    else if (m->times) put_timers_body(l, m);
    else if (m->ends) put_own_ending(l, m);
    else {
        l->writing = ++l->writings;
        lower_list(l, m->body);
        if (l->said) mark_lost(l, m->body);
    }
    if (m->makes && !(m->body->list.count && m->body->list.items[m->body->list.count - 1]->kind == S_RETURN)) put(l, (loc){0}, "return self;");
    const bool named = l->out.len > from && strstr(l->out.data + from, "purrMe");
    if (own && named == m->no_entity) {
        m->no_entity = !named;
        l->grew = true;
    }
    l->depth--;
    put(l, (loc){0}, "}");
    put(l, (loc){0}, "");
}

typedef VEC(const param *) params;

// A parameter that is the game's input, given whole: read, and never written
static void take_whole(lowering *l, const param *p)
{
    take_input(l, p->type->of);
    if (!p->changes) return;
    SAY(l, p->at, "PUE0011: " STR_FMT " is what the player sent, which simulated code only reads", STR_ARG(p->type->of->name));
    NOTE(l, "write const " STR_FMT "& " STR_FMT, STR_ARG(p->type->of->name), STR_ARG(str_starts_with_c(p->name, CPP_UNUSED) ? str_from("In") : p->name));
}

static void say_input_waits(lowering *l, const param *p)
{
    SAY(l, p->at, "PUE0011: " STR_FMT " is one tick's input, and a method that waits goes on in later ticks", STR_ARG(p->type->of->name));
    NOTE(l, "take the fields it needs as they are when it starts: FMatchTask Charge(float Yaw)");
}

// The inputs a method the match calls takes, which are its system's or its handler's own parameters. The rest of its
// parameters are `left`'s, in their order
static void own_inputs(lowering *l, const method *m, params *left)
{
    for (int i = 0; i < m->params.count; i++) {
        const param *p = &m->params.items[i];
        if (!is_input(p->type)) {
            vec_push(*left, p);
            continue;
        }
        for (int k = 0; k < i; k++) {
            if (!is_input(m->params.items[k].type) || m->params.items[k].type->of != p->type->of) continue;
            SAY(l, p->at, "PUE0011: it takes " STR_FMT " twice. Take one off", STR_ARG(p->type->of->name));
            break;
        }
        if (waits(m)) {
            say_input_waits(l, p);
            continue;
        }
        take_whole(l, p);
        reach(l, N_INPUT);
        local *v = add_local(l, p->name, p->type);
        v->out = input_param(l, p->type->of);
        v->constant = true;
    }
}

// A method as a function, which other code calls
static void lower_function(lowering *l, method *m)
{
    l->locals.count = l->linked.count = l->slots = l->made = 0;
    sb head = {0};
    {
        const char *copies[64] = {NULL};
        int copied = 0;
        // A task is the entity's whose component it's handed to change, whoever starts it
        if (waits(m) && !m->is_static) reach_class(l, m->owner, true);
        settle_params(m);
        char *const name = version_name(m, l->view);
        sb_printf(&head, "%s %s(", waits(m) ? "async void" : gives_itself(l, m) ? "void" : type_name(l, m->returns, m->at), name);
        const bool on = loose(m) && !m->is_static;
        if (on || m->makes) {
            local *v = add_local(l, this_name, self_type(m->owner));
            v->out = "self";
            const char *of = m->owner->is_input ? str_to_cstr(m->owner->name) : type_name(l, v->type, m->at);
            if (m->makes) copies[copied++] = text("mut %s self = %s;", of, default_of(l, v->type, m->at));
            else sb_printf(&head, "%s%s self%s", sets_self(m) ? "mut " : "purr_ref ", of, m->params.count ? ", " : "");
        }
        for (int i = 0; i < m->params.count; i++) {
            const param *p = &m->params.items[i];
            if (waits(m) && p->changes) {
                SAY(l, p->at, "PUE0003: a method that waits is given copies, as what it's called with may be gone when it goes on: take " STR_FMT " " STR_FMT,
                    STR_ARG(said_name(p->type)), STR_ARG(p->name));
            }
            const bool given = is_input(p->type);
            if (given) waits(m) ? say_input_waits(l, p) : take_whole(l, p);
            const char *of = given ? str_to_cstr(p->type->of->name) : type_name(l, p->type, p->at);
            local *v = add_local(l, p->name, p->type);
            v->constant |= given;
            const bool copy = !p->changes && is_changed(l, v->slot) && copied < 63;
            if (copy) copies[copied++] = text("mut %s %s = %s__given;", of, v->out, v->out);
            sb_printf(&head, "%s%s%s %s%s", i ? ", " : "", handed_as(p), of, v->out, copy ? "__given" : "");
        }
        say_method(l, m, name);
        put(l, m->at, "%s)%s%s", head.data, given_clause(l, m), m->refers && !gives_itself(l, m) ? " purr_ref" : "");
        method_body(l, m, false, copies);
    }
}

#include "changed.inc"
#include "trees.inc"

#include "predicts.inc"

#define JOINED_TAKES "ON(PlayerJoined) hears who, and whether they were in this match before: write FPlayerID Player, or FPlayerID Player, bool bRejoined"

// The system, handler or command a marked method is for the Actors of `one`
static void lower_run(lowering *l, method *m, const run_for *one)
{
    l->view = one->of;
    const char *const name = run_name(m, one->of);
    l->locals.count = l->linked.count = l->slots = l->made = 0;
    sb head = {0};
    const str c = m->owner->name, n = m->name;
    say_method(l, m, name);
    if (m->mark == M_PREDICT && !predicts_well(l, m)) return;
    if (m->returns->kind != K_VOID && !waits(m) && m->mark != M_PREDICT) SAY(l, m->at, "PUE0003: a method the match calls returns nothing: make it void");
    if (m->is_static) SAY(l, m->at, "PUE0003: a method the match calls is an Actor's: it can't be static");
    const char *copies[64] = {NULL};
    int copied = 0;
    params takes = {0};
    bool each = false; // Said to the match, it's heard by every Actor of the class, each as if it were said to that one
    if (m->mark != M_COMMAND) own_inputs(l, m, &takes);
    if (m->mark == M_SIMULATE) {
        if (takes.count) {
            SAY(l, takes.items[0]->at, "PUE0003: a SIMULATE method takes the player's input or nothing");
            NOTE(l, "the tick's length is Match::DeltaTime(), and an input is a USTRUCT of your own that derives from FMatchInput");
        }
        sb_printf(&head, "system %s(", name);
        put_takes(l, &head, m, one, false);
    } else if (m->mark == M_COMMAND) {
        int first = 0;
        if (m->secret) sb_put(&head, "[Secret]\n");
        sb_put(&head, m->dev ? "dev command(" : "command(");
        const local *sender = NULL;
        // Any player can send one, so the code says who may, as [Command] does in C# (PCS0036)
        if (!m->with_sender && !m->with_ownership) {
            SAY(l, m->mark_at, "PUE0003: " STR_FMT " doesn't say who may send it", STR_ARG(n));
            NOTE(l, "write COMMAND(WithOwnership) for the Actor's owner alone, or COMMAND(WithSender) void " STR_FMT "(FPlayerID Sender%s) and check Sender before acting", STR_ARG(n), m->params.count ? ", ..." : "");
        }
        if (m->with_sender) {
            if (!m->params.count || m->params.items[0].type->kind != K_PLAYER) SAY(l, m->at, "PUE0003: with WithSender its first parameter is the FPlayerID who sent it");
            else {
                sender = add_local(l, m->params.items[0].name, &t_player);
                first = 1;
            }
        }
        for (int i = first; i < m->params.count; i++) {
            const param *p = &m->params.items[i];
            if (is_input(p->type)) {
                SAY(l, p->at, "PUE0011: a COMMAND isn't a tick's, so it has no " STR_FMT, STR_ARG(p->type->of->name));
                NOTE(l, "take the fields it needs, and give them where you send it: SendCommand<&" STR_FMT "::" STR_FMT ">(Aim.Yaw)", STR_ARG(c), STR_ARG(n));
                lose(l, p->at);
                add_local(l, p->name, lost(l).type); // Said once
                continue;
            }
            if (holds_timer(p->type)) {
                SAY(l, p->at, "PUE0003: a COMMAND can't be sent an FTimerHandle, which names a timer of the match's");
                NOTE(l, "say what's wanted, and have it find the Actor's own handle");
                lose(l, p->at);
                add_local(l, p->name, lost(l).type); // Said once
                continue;
            }
            if (holds_constraint(p->type)) {
                SAY(l, p->at, "PUE0003: a COMMAND can't be sent a Physics Constraint, which its Actor names");
                NOTE(l, "send the Actor, or which of them is meant, and have it take its own: a UPROPERTY of the class's, as Door->Hinge");
                lose(l, p->at);
                add_local(l, p->name, lost(l).type); // Said once
                continue;
            }
            if (holds_placed(p->type)) {
                SAY(l, p->at, "PUE0003: a COMMAND can't be sent a %s, which its Actor names", placed_kind(p->type));
                NOTE(l, "send the Actor, or which of them is meant, and have it take its own: a UPROPERTY of the class's, as Door->Shield");
                lose(l, p->at);
                add_local(l, p->name, lost(l).type); // Said once
                continue;
            }
            if (p->type->kind == K_NATIVE) {
                SAY(l, p->at, "PUE0003: a COMMAND can't be sent " STR_FMT ", which is the match's own to make", STR_ARG(p->type->name));
                NOTE(l, "%s", native_of(p->type)->sent);
                lose(l, p->at);
                add_local(l, p->name, lost(l).type); // Said once
                continue;
            }
            char *of = type_name(l, p->type, p->at);
            const local *v = add_local(l, p->name, p->type);
            const bool copy = is_changed(l, v->slot) && !m->called && copied < 63;
            if (copy) copies[copied++] = text("mut %s %s = %s__given;", of, v->out, v->out);
            sb_printf(&head, "%s%s %s%s", i > first ? ", " : "", of, v->out, copy ? "__given" : "");
        }
        sb_printf(&head, ") %s(", name);
        if (sender) sb_printf(&head, "PlayerID %s", sender->out);
        put_takes(l, &head, m, one, sender != NULL);
    } else if (m->mark == M_PREDICT) {
        put_predicts(l, &head, m, one, name, copies, &copied);
    } else if (m->watches) {
        if (!changed_head(l, m, name, &head, &takes, copies, &copied)) return;
        put_takes(l, &head, m, one, false);
    } else {
        // ON(Damage) hears FDamage
        static const char *const own[] = {"EarlySpawned", "Spawned", "Destroyed"}, *const players[] = {"PlayerJoined", "PlayerLeft"};
        bool entitys = false, players_own = false;
        for (int i = 0; i < 3; i++) entitys |= str_eq_c(m->event, own[i]);
        for (int i = 0; i < 2; i++) players_own |= str_eq_c(m->event, players[i]);
        decl *d = NULL;
        if (!entitys && !players_own) {
            d = cpp_find(&l->prog, m->event);
            if (!d) d = cpp_find(&l->prog, str_from(text("F" STR_FMT, STR_ARG(m->event))));
            if (!d || !d->is_event) {
                if (says_no_event(l, m)) return;
                SAY(l, m->mark_at, "PUE0003: there's no event '" STR_FMT "' to hear", STR_ARG(m->event));
                NOTE(l, "%s", str_eq_c(m->event, "Shown") || str_eq_c(m->event, "Hidden") ? text("what each machine is shown is its own: write ON(" STR_FMT ", Local) UFUNCTION()", STR_ARG(m->event))
                    : "hear Spawned, EarlySpawned, Destroyed, PlayerJoined, PlayerLeft, ChunkLoading, ChunkUnloading, or a USTRUCT of your own that derives from FMatchEvent");
                return;
            }
            use(l, d);
            chunk_heard(l, d, m->mark_at);
            link_heard(l, d, m->owner, m->mark_at);
        }
        const char *event = d ? str_to_cstr(d->name) : str_to_cstr(m->event);
        const param *p = takes.count ? takes.items[0] : NULL;
        const param *before = players_own && takes.count > 1 && str_eq_c(m->event, "PlayerJoined") ? takes.items[1] : NULL; // ON(PlayerJoined)'s bRejoined
        const char *heard = "";
        if (entitys && p) SAY(l, p->at, "PUE0003: ON(%s) has nothing to say: its method takes nothing", event);
        else if (before && (before->type->kind != K_BOOL || p->type->kind != K_PLAYER || takes.count > 2))
            SAY(l, p->type->kind != K_PLAYER ? p->at : before->type->kind != K_BOOL ? before->at : takes.items[2]->at, "PUE0003: " JOINED_TAKES);
        else if (takes.count > 1 && !before) SAY(l, takes.items[1]->at, "PUE0003: a method that hears an event takes the event, and the player's input where it wants it");
        else if (p && d && (p->type->kind != K_STRUCT || p->type->of != d)) SAY(l, p->at, "PUE0003: ON(" STR_FMT ") hears %s: write const %s& %s", STR_ARG(m->event), event, event, "Event");
        else if (p && players_own && p->type->kind != K_PLAYER) SAY(l, p->at, "PUE0003: ON(%s) hears who: write FPlayerID Player", event);
        else if (p && d) {
            const local *v = add_local(l, p->name, p->type);
            heard = text(" %s", v->out);
            l->locals.items[l->locals.count - 1].constant = true;
        } else if (p) {
            heard = " purrHeard";
            local *v = add_local(l, p->name, &t_player);
            if (is_changed(l, v->slot)) copies[copied++] = text("mut PlayerID %s = purrHeard.player;", v->out);
            else v->out = "purrHeard.player";
            if (before) {
                v = add_local(l, before->name, &t_bool);
                if (is_changed(l, v->slot)) copies[copied++] = text("mut bool %s = purrHeard.rejoined;", v->out);
                else v->out = "purrHeard.rejoined";
            }
        }
        // A .purr file's own code may send it either way: [Each] hears both, an Actor's by that Actor alone
        const bool either = d && d->shared && takes.count == m->params.count;
        if (d && !d->shared && d->sent_to_match && d->sent_to_entity) {
            SAY(l, d->sent_at, "PUE0003: %s is sent to the match here and to one Actor elsewhere. Make two events of it", event);
        }
        if (takes.count < m->params.count && (players_own || (d && d->sent_to_match))) {
            int in = 0;
            while (!is_input(m->params.items[in].type)) in++;
            SAY(l, m->at, "PUE0011: " STR_FMT " is said to the whole match, and not to one player's Actor, so there's no one's " STR_FMT " here", STR_ARG(m->event),
                STR_ARG(m->params.items[in].type->of->name));
            NOTE(l, "read it in a SIMULATE(WithOwner) method%s", players_own ? "" : ", or send the event to one Actor: Other->Send(...)");
            return;
        }
        each = players_own || either || (d && d->sent_to_match);
        sb_printf(&head, "%sevent(%s%s) %s(", waits(m) && !m->called ? "async " : "", d ? decl_name(l, d) : event, heard, name);
        put_takes(l, &head, m, one, false);
    }
    put_order(l, m);
    if (each) put(l, m->at, "[Each]");
    put(l, m->at, "%s)", head.data);
    if (!m->called) {
        method_body(l, m, true, copies);
        return;
    }
    put(l, (loc){0}, "{");
    l->depth++;
    for (int i = 0; copies[i]; i++) put(l, (loc){0}, "%s", copies[i]);
    sb call = {0};
    sb_printf(&call, "%s%s(", m->mark == M_PREDICT ? "return " : "", m->mark == M_COMMAND ? any_name(l, m, m->owner) : version(l, m, one->of));
    // In the order it takes them. A local's name may be none, so the input is told by its type
    for (int i = 0; i < m->params.count; i++)
        sb_printf(&call, "%s%s", i ? ", " : "", is_input(m->params.items[i].type) ? input_param(l, m->params.items[i].type->of) : find_local(l, m->params.items[i].name)->out);
    put(l, m->at, "%s);", call.data);
    l->depth--;
    put(l, (loc){0}, "}");
    put(l, (loc){0}, "");
}

static void lower_method(lowering *l, method *m)
{
    cpp_parse_body(&l->prog, m);
    m->acts = NULL;
    m->reads_player = false;
    l->m = m;
    l->within = loose(m) ? m->owner : NULL;
    l->written = m->root ? m->root->owner : NULL;
    if (waits(m) && m->from) {
        bool does = false;
        for (const tok *t = m->from, *end = cpp_past(t); t < end; t++) does |= tok_is(t, "co_await") || tok_is(t, "co_return");
        if (!does) SAY(l, m->at, "PUE0003: " STR_FMT " returns an FMatchTask and never waits: write co_await in it, or make it void", STR_ARG(m->name));
        if (m->mark == M_SIMULATE || m->mark == M_COMMAND) {
            SAY(l, m->at, "PUE0003: a %s method can't wait itself: make it void, and have it start one that does", m->mark == M_SIMULATE ? "SIMULATE" : "COMMAND");
            l->m = NULL;
            return;
        }
    }
    for (int i = 0; (!m->mark || m->called) && i < m->versions.count; i++) {
        l->view = m->versions.items[i];
        l->again = i > 0; // It says the same errors
        lower_function(l, m);
    }
    const runs_for runs = m->mark ? runs_of(l, m) : (runs_for){0};
    if (m->mark == M_COMMAND && runs.count > 1) { // A player sends the one: which class's runs is picked as it comes
        any_name(l, m, m->owner);
        lower_run(l, m, &(run_for){.of = m->owner});
    } else for (int i = 0; i < runs.count; i++) {
        l->again = i > 0;
        lower_run(l, m, &runs.items[i]);
    }
    l->again = false;
    l->m = NULL;
    l->view = l->within = l->written = NULL;
}

// ---------------------------------------------------------------------------
// A program

// What meta = (Precision = 0.001) of an FTrackedTransform is in the Purr
static const char *precision_of(lowering *l, const field *f)
{
    const tok *at = f->precision, *given = tok_is(at + 1, "=") ? at + 2 : NULL;
    const double metres = given && (given->kind == T_NUMBER || given->kind == T_STRING) ? strtod(str_to_cstr(given->s), NULL) : 0.0;
    if (f->type->kind != K_STRUCT || !f->type->of->purr || strcmp(f->type->of->purr, "TrackedTransform") != 0) {
        SAY(l, at->at, "PUE0011: Precision goes on an FTrackedTransform, and " STR_FMT " isn't one", STR_ARG(f->name));
        NOTE(l, "it says how fine one is sent: remove it from " STR_FMT, STR_ARG(f->name));
        return "";
    }
    if (!(metres >= 0.0001 && metres <= 0.1)) {
        SAY(l, at->at, "PUE0011: Precision is a number of metres from 0.0001 to 0.1");
        NOTE(l, "write meta = (Precision = 0.001), which is a millimetre");
        return "";
    }
    return text("[Precision(%.6g)] ", metres);
}

static void put_members(lowering *l, const decl *d)
{
    l->in = d;
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (f->constant || (d->kind == D_CLASS && (unheld(f->type) || is_part(f) || (f->type->kind == K_TIMER && !f->timed) || unasked(f))) || names_bone(l, d, f) || (!l->avoids && of_avoidance(l, f))) continue;
        if (d->kind == D_STRUCT && holds_constraint(f->type)) {
            SAY(l, f->at, "PUE0004: " STR_FMT " can't keep " STR_FMT ": a Physics Constraint is named by the class that has it", STR_ARG(d->name), STR_ARG(f->name));
            NOTE(l, "write UPROPERTY() UPhysicsConstraintComponent* " STR_FMT "; in the ASimulatedActor, and keep that Actor here", STR_ARG(f->name));
            lose(l, f->at);
            return;
        }
        if (d->kind == D_STRUCT && holds_placed(f->type)) {
            SAY(l, f->at, "PUE0004: " STR_FMT " can't keep " STR_FMT ": a %s is named by the class that has it", STR_ARG(d->name), STR_ARG(f->name), placed_kind(f->type));
            NOTE(l, "write UPROPERTY() U%sComponent* " STR_FMT "; in the ASimulatedActor, and keep that Actor here", holds_modifier(f->type) ? "NavModifier" : holds_smart(f->type) ? "NavLinkCustom" : holds_collider(f->type) ? "Primitive" : "Scene", STR_ARG(f->name));
            lose(l, f->at);
            return;
        }
        char *name = type_name(l, f->type, f->at);
        char *value_text = NULL;
        const type *passes = native_in(f->type, true);
        if (passes) {
            SAY(l, f->at, "PUE0004: " STR_FMT " can't keep " STR_FMT ", which is %s", STR_ARG(d->name), STR_ARG(f->type->name), native_of(passes)->passes);
            NOTE(l, "%s", native_of(passes)->instead);
            lose(l, f->at);
            return;
        }
        const type *matrix = matrix_in(f->type);
        if (matrix) {
            SAY(l, f->at, "PUE0004: " STR_FMT " can't keep " STR_FMT ", an " STR_FMT ": simulated code works with one, and keeps an FTransform or an FQuat", STR_ARG(d->name), STR_ARG(f->name), STR_ARG(matrix->name));
            NOTE(l, "write UPROPERTY() FTransform " STR_FMT ";, and " STR_FMT ".ToMatrixWithScale() where you need the matrix", STR_ARG(f->name), STR_ARG(f->name));
            lose(l, f->at);
            return;
        }
        if (f->value) {
            const expr *e = cpp_parse_default(&l->prog, f);
            if (e->kind != E_NULL) value_text = lower_as(l, e, f->type).s;
        } else if (is_mask(f->type)) value_text = strcmp(mask_first(f->type), "0") != 0 ? mask_first(f->type) : NULL;
        else if (f->type->kind == K_QUAT) value_text = "quaternion.identity";
        else if (f->type->kind == K_VEC4) value_text = "float4(0, 0, 0, 1)"; // As Unreal's own
        else if (f->type->kind == K_NATIVE && strcmp(native_of(f->type)->empty, "default") != 0) value_text = (char *)(uintptr_t)native_of(f->type)->empty;
        // What a late player's guessed input does with it, which only the input's own fields say
        if (value_text && strstr(value_text, "Unreal")) { // A default of Purr's calls no function, and a constant's does
            char *const given = text(STR_FMT "_" STR_FMT "_Default", STR_ARG(d->name), STR_ARG(f->name));
            vec_push(l->defaults, ((struct worked_out){text("const %s %s = %s;", name, given, value_text), f->at}));
            value_text = given;
        }
        const char *marks = f->guess ? text("[%s] ", f->guess) : f->smooth ? text("[%s] ", f->smooth) : ""; // cpp_parse_decl and check_specifiers refused them elsewhere
        const char *const guess = f->precision ? text("%s%s", marks, precision_of(l, f)) : marks;
        if (value_text) put(l, f->at, "%s%s %s = %s;", guess, name, safe(f->name), value_text);
        else put(l, f->at, "%s%s %s;", guess, name, safe(f->name));
        const type *item = f->type; // A task and the match's own types are its alone to know: nothing of one is baked or shown
        while (item->kind == K_LIST || item->kind == K_MAP) item = item->item;
        if (l->said && !d->is_event && item->kind != K_TASK && item->kind != K_TIMER && item->kind != K_NATIVE) sb_printf(&l->held, STR_FMT "\t" STR_FMT "\t" STR_FMT "\n", STR_ARG(d->name), STR_ARG(f->name), STR_ARG(f->name));
    }
    if (d->times) put(l, (loc){0}, "UnrealTimers purrTimers;"); // timers.inc
    // Each state machine's own state: which state it last entered, and since when (packages/statemachines)
    for (int i = 0; d->kind == D_CLASS && i < l->machines.count; i++)
        if (l->machines.items[i]->owner == d) put(l, l->machines.items[i]->at, "StateMachines.Machine purrMachine_" STR_FMT ";", STR_ARG(l->machines.items[i]->name));
    // ...and where it is in each behavior tree (packages/behaviortrees)
    for (int i = 0; d->kind == D_CLASS && i < l->trees.count; i++)
        if (l->trees.items[i]->owner == d) put(l, l->trees.items[i]->at, "BehaviorTrees.Mind purrTree_" STR_FMT ";", STR_ARG(l->trees.items[i]->name));
}

static void put_defaults(lowering *l)
{
    for (int i = 0; i < l->defaults.count; i++) put(l, l->defaults.items[i].at, "%s", l->defaults.items[i].line);
    if (l->defaults.count) put(l, (loc){0}, "");
    l->defaults.count = 0;
}

static void put_fields(lowering *l, const decl *d)
{
    put_defaults(l); // An input's
    put(l, (loc){0}, "{");
    l->depth++;
    if (l->relinks && str_eq_c(d->name, "ASimulatedActor")) put(l, (loc){0}, "int Relinked = -1; // The tick in which code last changed what it's attached to and kept its place on it (UnrealRelink)");
    put_members(l, d);
    l->depth--;
    put(l, (loc){0}, "}");
    put(l, (loc){0}, "");
    put_defaults(l);
}

// Whether a constant's list can hold `t`: a text it can't
static bool plain(const type *t)
{
    if (t->kind == K_STRING || t->kind == K_LIST || t->kind == K_MAP || t->kind == K_SET) return false;
    for (int i = 0; t->kind == K_STRUCT && t->of && i < t->of->fields.count; i++)
        if (!t->of->fields.items[i].constant && !plain(t->of->fields.items[i].type)) return false;
    return true;
}

static void put_constant(lowering *l, const field *f, const char *name)
{
    if (!f->value) {
        SAY(l, f->at, "PUE0009: " STR_FMT " has no value in the project's sources", STR_ARG(f->name));
        NOTE(l, "write it here, static constexpr " STR_FMT " " STR_FMT " = ...;, or in a .cpp of the game's Source folder", STR_ARG(said_name(f->type)), STR_ARG(f->name));
        return;
    }
    if (f->type->kind == K_MAP || f->type->kind == K_SET) {
        SAY(l, f->at, "PUE0004: " STR_FMT " is a constant " STR_FMT ", and what the match reads of a constant is a value or a TArray", STR_ARG(f->name), STR_ARG(said_name(f->type)));
        NOTE(l, "make it a UPROPERTY of the Actor that reads it, with this as its default, or a TArray of a USTRUCT with the key in it");
        return;
    }
    const expr *e = cpp_parse_default(&l->prog, f);
    char *of = type_name(l, f->type, f->at), *made_of = lower_as(l, e, f->type).s;
    if (f->type->kind == K_LIST && !plain(f->type->item)) { // Which no constant of the Purr's holds
        const type *item = f->type->item;
        put(l, f->at, "%s %s_All()", of, name);
        put(l, (loc){0}, "{");
        put(l, f->at, "    return %s;", made_of);
        put(l, (loc){0}, "}");
        put(l, (loc){0}, "");
        put(l, f->at, "%s %s_At(int at)", type_name(l, item, f->at), name); // One of them, with no list made
        put(l, (loc){0}, "{");
        put(l, (loc){0}, "    switch (at)");
        put(l, (loc){0}, "    {");
        for (int i = 0; i < e->args.count; i++) put(l, e->args.items[i]->at, "        case %d: return %s;", i, lower_as(l, e->args.items[i], item).s);
        put(l, (loc){0}, "        default: return %s_All()[at]; // Which says it's past the end", name);
        put(l, (loc){0}, "    }");
        put(l, (loc){0}, "}");
        put(l, (loc){0}, "");
        put(l, (loc){0}, "const int %s_Num = %d;", name, e->args.count);
    } else put(l, f->at, "const %s %s = %s;", of, name, made_of);
}

static bool names_value(const expr *e)
{
    return e && (e->kind == E_NAME || e->kind == E_SCOPE || names_value(e->a) || names_value(e->b) || names_value(e->c) || (e->args.count && names_value(e->args.items[0])));
}

static bool enum_value(lowering *l, const decl *d, str name, long long *is, int deep);

// What `e` of `d`, an enum, comes to. False where it's more than numbers and values of an enum
static bool enum_sum(lowering *l, const decl *d, const expr *e, long long *is, const int deep)
{
    long long a = 0, b = 0;
    if (!e) return false;
    if (e->kind == E_NAME) return d && enum_value(l, d, e->name, is, deep);
    if (e->kind == E_SCOPE) {
        decl *const of = cpp_find(&l->prog, e->scope);
        if (!of || of->kind != D_ENUM) return false;
        cpp_parse_decl(&l->prog, of);
        return enum_value(l, of, e->name, is, deep);
    }
    if (e->kind == E_NUMBER || e->kind == E_CHAR) {
        const value v = lower_expr(l, e);
        *is = strtoll(v.s, NULL, 0);
        return v.type->kind == K_INT;
    }
    if (e->kind == E_PAREN) return enum_sum(l, d, e->a, is, deep);
    if (e->kind == E_CAST || e->kind == E_MAKE) { // As much of it as that type holds: uint8(257) is 1
        const type_kind to = e->type ? e->type->kind : K_BAD;
        if ((e->kind == E_MAKE && e->args.count != 1) || !enum_sum(l, d, e->kind == E_CAST ? e->a : e->args.items[0], &a, deep)) return false;
        *is = to == K_BYTE ? (uint8_t)a : to == K_INT ? (int32_t)a : a;
        return to == K_BYTE || to == K_INT || to == K_LONG;
    }
    if (e->kind == E_UNARY && strchr("-~+", e->name.ptr[0]) && enum_sum(l, d, e->a, &a, deep)) {
        *is = op(e, "-") ? -a : op(e, "~") ? ~a : a;
        return true;
    }
    if (e->kind != E_BINARY || !enum_sum(l, d, e->a, &a, deep) || !enum_sum(l, d, e->b, &b, deep)) return false;
    if (op(e, "+")) *is = a + b;
    else if (op(e, "-")) *is = a - b;
    else if (op(e, "*")) *is = a * b;
    else if (op(e, "|")) *is = a | b;
    else if (op(e, "&")) *is = a & b;
    else if (op(e, "^")) *is = a ^ b;
    else if (op(e, "<<")) *is = (long long)((unsigned long long)a << (b & 63));
    else if (op(e, ">>")) *is = a >> (b & 63);
    else return false;
    return true;
}

// What the value `name` of `d` is: what it's written as, or one more than the one before it
static bool enum_value(lowering *l, const decl *d, const str name, long long *is, const int deep)
{
    long long now = -1;
    for (int i = 0; i < d->fields.count && deep < 32; i++) {
        const field *const v = &d->fields.items[i];
        now++;
        if (v->value && !enum_sum(l, d, cpp_parse_value(&l->prog, v->value), &now, deep + 1)) return false;
        *is = now;
        if (str_eq(v->name, name)) return true;
    }
    return false;
}

static void put_types(lowering *l)
{
    l->locals.count = 0; // The last method's
    for (int i = 0; i < l->prog.decls.count; i++) {
        decl *d = l->prog.decls.items[i];
        if (!d->used || d->is_input || d->apart) continue; // put_input writes the input, put_physics a wheel and a constraint, put_obstacles a Nav Modifier and put_links a smart link
        if (d->space) continue;
        l->in = d->kind == D_CONST ? d->of : d;
        if (d->asset && !d->parent) put_rows(l, d);
        if (d->purr) { // The package's: what the plugin finds it by, and its members
            if (l->said) sb_printf(&l->held, "own\t" STR_FMT "\t%s\n", STR_ARG(d->name), d->purr);
            for (int k = 0; l->said && (d->kind == D_STRUCT || d->component) && k < d->fields.count; k++)
                sb_printf(&l->held, STR_FMT "\t" STR_FMT "\t%s\n", STR_ARG(d->name), STR_ARG(d->fields.items[k].name), purr_of(&d->fields.items[k]));
            continue;
        }
        if (d->kind == D_CONST) {
            l->constant = d;
            put_constant(l, &d->fields.items[0], lone_name(l, d));
            l->constant = NULL;
        } else if (d->kind == D_ENUM) {
            sb out = {0};
            for (int k = 0; k < d->fields.count; k++) {
                const field *v = &d->fields.items[k];
                sb_printf(&out, "%s%s", k ? ", " : "", safe(v->name));
                long long is;
                const expr *const said = v->value ? cpp_parse_value(&l->prog, v->value) : NULL;
                if (said && names_value(said) && enum_value(l, d, v->name, &is, 0)) sb_printf(&out, " = %lld", is); // Both = Left | Right
                else if (said) sb_printf(&out, " = %s", lower_as(l, said, &t_int).s);
            }
            put(l, d->at, "enum " STR_FMT " { %s }", STR_ARG(d->name), out.data ? out.data : "");
        } else if (d->kind == D_STRUCT || !d->simulated) { // A class the match hasn't has its constants alone here
            check_made(l, d);
            for (int k = 0; k < d->fields.count; k++)
                if (d->fields.items[k].named && (d->fields.items[k].constant || !d->asset)) put_constant(l, &d->fields.items[k], text(STR_FMT "_" STR_FMT, STR_ARG(d->name), STR_ARG(d->fields.items[k].name)));
            if (d->kind != D_STRUCT || d->plain_purr) continue;
            for (int k = 0; l->said && k < d->left.count; k++) sb_printf(&l->held, "left\t" STR_FMT "\t" STR_FMT "\n", STR_ARG(d->name), STR_ARG(d->left.items[k].name));
            put(l, d->at, "%s " STR_FMT, d->is_event ? "event" : "struct", STR_ARG(d->name));
            put_fields(l, d);
        } else {
            for (int k = 0; k < d->fields.count; k++)
                if (d->fields.items[k].constant && !is_machine_type(d->fields.items[k].type) && !is_tree_type(d->fields.items[k].type) && !is_word(d->fields.items[k].type)) put_constant(l, &d->fields.items[k], text(STR_FMT "_" STR_FMT, STR_ARG(d->name), STR_ARG(d->fields.items[k].name)));
            const char *its = said_class(d);
            if (!str_eq_c(d->name, its)) sb_printf(&l->names, "name\t" STR_FMT "\t%s\t%s\t%d\t%d\n", STR_ARG(d->name), its, diag_source(d->at.file)->path, d->at.line, d->at.col);
            put(l, d->at, "component " STR_FMT, STR_ARG(d->name));
            put_fields(l, d);
        }
    }
}

// A class spawned at another scale than its own has its shapes sized by it, as Unreal sizes a component's collision by
// its Actor's scale: where this says code spawns one at a scale it gives, the editor writes the scale a class's shapes were
// sized by, its root's (Box3D.MadeAt, PurrBuild.cpp), and the package sizes them; and where code gives one another as the
// match runs, that of every Actor's (Box3D.FollowsScale), which the package keeps them at. Its wheels are here, as each is
// an entity under the Actor's with a raise of its own. Before the project's own methods, so what one sets of a wheel as its
// Actor spawns stands
static void put_wheels_rescale(lowering *l)
{
    static const char *const glue[] = {
        "// A wheel as large as its Actor's scale makes it, from the one it was sized by",
        "void UnrealSizeWheel(mut Box3D.Wheel wheel, mut UPurrWheelComponent its, float3 now)",
        "{",
        "    float by = Box3D.Rescaled(now.z, its.Size.z);",
        "    float3 rest = Box3D.RescaledPlace(wheel.center - float3(0, 0, UnrealRaiseOf(wheel)), now, its.Size);",
        "    wheel.radius *= by;",
        "    wheel.suspensionDistance *= by;",
        "    wheel.forceAppPointDistance *= by;",
        "    wheel.center = rest + float3(0, 0, UnrealRaiseOf(wheel));",
        "    its.Scale *= by;",
        "    its.Size = now;",
        "}",
        "",
    };
    static const char *const spawned[] = {
        "event(EarlySpawned) UnrealRescaleWheels(with %s, Transform at, mut World world)",
        "{",
        "    float3 now = Box3D.ScaleOf(world, this, at, true);",
        "    for (var e = world.FirstChild(this); e != default; e = world.NextSibling(e))",
        "    {",
        "        if (!world.TryGet<UPurrWheelComponent>(e, out mut var its) || its.Size == now) continue;",
        "        world.Edit<Box3D.Wheel>(e, wheel) { UnrealSizeWheel(wheel, its, now); }",
        "        world.Edit<UPurrWheelComponent>(e, sized) { sized = its; }",
        "    }",
        "}",
        "",
    };
    static const char *const follows[] = {
        "[Stage(Box3D.PhysicsStages.Step, 0)]",
        "system UnrealResizeWheels(mut Box3D.Wheel wheel, mut UPurrWheelComponent its, Box3D.Part part, World world)",
        "{",
        "    if (!world.TryGet<Transform>(part.of, out var at)) return;",
        "    float3 now = Box3D.ScaleOf(world, part.of, at, true);",
        "    if (!Box3D.SameScale(now, its.Size)) UnrealSizeWheel(wheel, its, now);",
        "}",
        "",
    };
    if (!l->physics || (!l->scales && !l->resizes)) return;
    PUT_LINES(l, glue);
    put(l, (loc){0}, spawned[0], l->resizes ? "Box3D.FollowsScale" : "Box3D.MadeAt");
    for (size_t i = 1; i < sizeof spawned / sizeof *spawned; i++) put(l, (loc){0}, "%s", spawned[i]);
    if (l->resizes) PUT_LINES(l, follows);
}

// Whether a class's own code hears what touches it
static bool hears_touches(const decl *d)
{
    for (int i = 0; i < d->methods.count; i++) {
        const method *m = d->methods.items[i];
        if (m->mark == M_ON && !m->watches && (str_eq_c(m->event, "Touched") || str_eq_c(m->event, "Parted"))) return true;
    }
    return false;
}

// Whether the match's code hears an event of its physics
static bool said_of_touch(lowering *l, const char *event)
{
    const decl *d = cpp_find(&l->prog, str_from(event));
    return d && d->used;
}

// A match with bodies: Box3D in Unreal's centimeters, each Actor's body where its Actor is put, and the Actor where the
// step leaves its body
static void put_physics(lowering *l)
{
    static const char *const twins[] = {
        "// A component that stops some kinds of object and lets others come into it has a sensor beside its shape (PurrBodies.cpp):",
        "// on that sensor",
        "component UnrealTwin { }",
        "",
    };
    static const char *const breaks[] = {
        "// Box3D says it to both of the two. Each that's an Actor hears of it, and of the other where that is one",
        "event(Box3D.JointBroke heard) UnrealBroke(World world, with ASimulatedActor)",
        "{",
        "    this.Send(FConstraintBroken { Other = world.Has<ASimulatedActor>(heard.other) ? heard.other : default, Force = heard.force, Torque = heard.torque });",
        "}",
        "",
    };
    static const char *const always[] = {
        "// Box3D in Unreal's units, a meter 100 of them, told before each step. As the match starts nothing calls C, so that every",
        "// machine of a Consensus room may start the same one",
        "[Before(Box3D.PhysicsStages.Step)]",
        "system UnrealUnits() { Box3D.UseLengthUnits(100); }",
        "",
        "event(EarlySpawned) UnrealPlaceBody(mut Box3D.Body body, Transform at$W) { UnrealPutBody(body, at$V); }",
        "",
        "// The code that spawned it finds it there at once",
        "[Made] void UnrealPutBody(mut Box3D.Body body, Transform at$X)",
        "{",
        "    body.position = at.$P;",
        "|    body.rotation = at.localRotation;",
        "&    body.rotation = UnrealTurnOf(world, me, at);",
        "}",
        "",
        "// One that code moved is put there, and a kinematic one goes there over the step, pushing what's in its way",
        "// Not in a tick the time scale gives no physics step: what code moved goes its whole way in the next that has one",
        "~[After(Animator.AnimatorStages.Step)] // Root motion moved it too",
        "?[Rests, FixedStep, Before(Box3D.PhysicsStages.Step)]", // (Those that stand still are left alone: rest_codegen.inc)
        "$[FixedStep, Before(Box3D.PhysicsStages.Step)]", // (One that asks which tick it is can't be)
        "system UnrealToBody(Box3D.Body body, mut Box3D.Target target, Transform at$W$T)",
        "{",
        "&    quaternion turn = world.Parent(this) == default ? at.localRotation : Math.Normalize(UnrealTurned(world.ParentTurn(this), world.ParentFlips(this), at.localRotation));",
        "$    if ((at.$P != body.position || turn.value != body.rotation.value) && UnrealRelinks(world, this, time)) return;",
        "    if (at.$P != body.position)",
        "    {",
        "        target.position = at.$P;",
        "        target.moves = true;",
        "    }",
        "|    if (at.localRotation.value != body.rotation.value)",
        "&    if (turn.value != body.rotation.value)",
        "    {",
        "|        target.rotation = at.localRotation;",
        "&        target.rotation = turn;",
        "        target.turns = true;",
        "    }",
        "}",
        "",
        "// The step's last system: every method after the step finds its Actor there",
        "?[Rests, FixedStep, Stage(Box3D.PhysicsStages.Step, 1000)]",
        "$[FixedStep, Stage(Box3D.PhysicsStages.Step, 1000)]",
        "system UnrealFromBody(Box3D.Body body, mut Transform at$W$T)",
        "{",
        "$    // Its place is on what it's attached to from the tick's end on already",
        "$    if (world.TryGet<ASimulatedActor>(this, out var its) && its.Relinked == time.tick) return;",
        "&    if (world.Parent(this) != default) return; // Its body goes where it's carried",
        "    if (body.position != at.localPosition) at.localPosition = body.position;",
        "    if (body.rotation.value != at.localRotation.value) at.localRotation = body.rotation;",
        "}",
        "",
        // (By itself: one system that also reads what's above an Actor goes through a whole level in every tick)
        "&// ...but for one that began to simulate in this tick, once what it's on is where its own body is",
        "&[FixedStep, Stage(Box3D.PhysicsStages.Step, 1000)]",
        "&system UnrealFromBodyOn(Box3D.Body body, mut Transform at$W$T)",
        "&{",
        "&    if (body.type != Box3D.BodyType.Dynamic) return;",
        "&    if (world.Parent(this) == default) return;",
        "$    if (world.TryGet<ASimulatedActor>(this, out var its) && its.Relinked == time.tick) return;",
        "&    at.position = body.position;",
        "&    at.localRotation = UnrealTurnedUnder(world.ParentTurn(this), world.ParentFlips(this), body.rotation);",
        "&}",
        "&",
    };
    static const char *const capsule[] = {
        "// Its capsule along `motion`, standing up whatever way its Actor is turned, and the Actor with it. One with none only goes there.",
        "// `across`: the normal of the upright plane it's held to, or none",
        "FCapsuleMove UnrealMoveCapsule(Box3D.Physics physics, World world, Entity e, mut Transform at, float3 motion, float step, float angle, float dt, float3 across = float3(0, 0, 0))",
        "{",
        "    if (!world.TryGet<Box3D.Capsule>(e, out var capsule))",
        "    {",
        "        at.$P += motion;",
        "        return default;",
        "    }",
        "    mut var filter = Box3D.QueryFilter { };",
        "    if (world.TryGet<Box3D.CollisionFilter>(e, out var its)) filter = Box3D.QueryFilter { category = its.category, mask = its.mask };",
        "^    if (world.TryGet<UnrealPiece>(e, out var piece) && piece.enabled % 2 == 0) filter.mask = 0;",
        "    mut var mover = Box3D.CharacterController { slopeLimit = angle, stepOffset = step, skinWidth = 2 };",
        "    if (world.TryGet<Box3D.Body>(e, out var body)) mover.body = body.id;",
        "    at.$P = physics.Move(mover, capsule, at.$P, motion, dt, filter, true, across);",
        "    return FCapsuleMove { bSide = (mover.collisionFlags & 1) != 0, bCeiling = (mover.collisionFlags & 2) != 0, bFloor = (mover.collisionFlags & 4) != 0, bSimulatingPhysics = (mover.collisionFlags & 8) != 0 };",
        "}",
        "",
        "// Where a capsule touches what it stands on: `arm` in that one's own frame, `at` where code had moved that to, and how far it's",
        "// to go `ahead` by a speed of its own",
        "struct UnrealTouched { Entity on; float3 arm; float3 at; float3 ahead; }",
        "",
        "// Where code has moved `e` by now, whose Transform is `there`",
        "$// One that's attached to something else from the tick's end on isn't where its Transform says until then: its body is, or is sent there",
        "float3 UnrealPlaceNow(World world, Entity e, Transform there, Box3D.Body body, Time time, out quaternion turn)",
        "{",
        "$    if (UnrealRelinks(world, e, time))",
        "$    {",
        "$        bool sent = world.TryGet<Box3D.Target>(e, out var to) && to.moves;",
        "$        turn = sent ? to.rotation : body.rotation;",
        "$        return sent ? to.position : body.position;",
        "$    }",
        "|    turn = there.localRotation;",
        "|    return there.localPosition;",
        "&    turn = UnrealTurnOf(world, e, there);",
        "&    return world.LocalToWorld(e).c3.xyz;",
        "}",
        "",
        "// Whether code put it elsewhere since the last step, which queries find it by",
        "bool UnrealJumped(Box3D.Body body) { return body.position != body.stepPosition || body.rotation.value != body.stepRotation.value; }",
        "",
        "// How far what its capsule stands on goes this tick, where it touches it: as code moved it, or else as it's going. One that's put",
        "// elsewhere in this tick goes nowhere yet: whoever stands on it is taken there when the methods are through",
        "-float3 UnrealFloorMotion(Box3D.Physics physics, World world, Entity e, float3 at, Time time, out UnrealTouched touched)",
        "+// `weight`: how heavy it presses down on a body there",
        "+float3 UnrealFloorMotion(Box3D.Physics physics, World world, Entity e, float3 at, Time time, out UnrealTouched touched, float weight = 0)",
        "{",
        "    touched = UnrealTouched { };",
        "    if (!time.stepping || time.dt == 0) return float3(0, 0, 0);",
        "    if (!world.TryGet<Box3D.Capsule>(e, out var capsule)) return float3(0, 0, 0);",
        "    mut var filter = Box3D.QueryFilter { };",
        "    if (world.TryGet<Box3D.CollisionFilter>(e, out var its)) filter = Box3D.QueryFilter { category = its.category, mask = its.mask };",
        "^    if (world.TryGet<UnrealPiece>(e, out var piece) && piece.enabled % 2 == 0) filter.mask = 0;",
        "    mut var ignore = Box3D.Body { };",
        "    if (world.TryGet<Box3D.Body>(e, out var body)) ignore = body;",
        "    // It touches what's within 4 of its round bottom. A rim beside that is further down, or a little too far aside to meet",
        "    // on the way there, and then it's looked for as much wider as UnrealMoveCapsule keeps it from things, and the half that a cast goes in",
        "    float3 low = at + capsule.offset - float3(0, 0, Math.Max(capsule.height * 0.5 - capsule.radius, 0));",
        "    float3 far = float3(0, 0, Math.Sqrt(capsule.radius * 8 + 16));",
        "    mut bool found = physics.Cast(capsule, at, quaternion.identity, at - far, out mut var met, ignore, filter);",
        "    if (!found || Math.Distance(met.point, low) > capsule.radius + 4)",
        "    {",
        "        Box3D.Capsule wide = Box3D.Capsule { radius = capsule.radius + 3, height = capsule.height + 6, offset = capsule.offset, rotation = capsule.rotation };",
        "        found = physics.Cast(wide, at + far, quaternion.identity, at - far, out met, ignore, filter);",
        "        if (!found || Math.Distance(met.point, low) > capsule.radius + 4) return float3(0, 0, 0);",
        "    }",
        "    if (!world.TryGet<Box3D.Body>(met.entity, out var floor) || floor.type == Box3D.BodyType.Static) return float3(0, 0, 0);",
        "+    if (weight > 0 && floor.type == Box3D.BodyType.Dynamic) met.entity.Send(UnrealShoved { push = float3(0, 0, physics.gravity.z * weight * time.dt), at = met.point });",
        "    float3 arm = met.point - floor.stepPosition;",
        "    touched = UnrealTouched { on = met.entity, arm = Math.Rotate(Math.Inverse(floor.stepRotation), arm), at = met.point };",
        "    if (UnrealJumped(floor)) return float3(0, 0, 0);",
        "$    if (UnrealRelinks(world, met.entity, time)) return float3(0, 0, 0);",
        "    if (world.TryGet<Transform>(met.entity, out var there))",
        "    {",
        "        float3 to = UnrealPlaceNow(world, met.entity, there, floor, time, out var turn);",
        "        touched.at = to + Math.Rotate(turn, touched.arm);",
        "        if (to != floor.position || turn.value != floor.rotation.value) return touched.at - met.point;",
        "    }",
        "    touched.ahead = (Box3D.OwnVelocity(floor) + Math.Cross(Box3D.OwnAngularVelocity(floor), arm)) * time.dt;",
        "    return touched.ahead;",
        "}",
        "",
        "float UnrealCapsuleHalfHeight(World world, Entity e)",
        "{",
        "    return world.TryGet<Box3D.Capsule>(e, out var capsule) ? capsule.height * 0.5 : 0.0;",
        "}",
        "",
        "// Its capsule that tall, its feet where they are. Not where something is in the way of what it grows by",
        "bool UnrealSizeCapsule(Box3D.Physics physics, mut World world, Entity e, Transform at, float half)",
        "{",
        "    if (!world.TryGet<Box3D.Capsule>(e, out var capsule)) return false;",
        "    float height = Math.Max(half, capsule.radius) * 2;",
        "    float grows = height - capsule.height;",
        "    if (grows == 0) return true;",
        "    if (grows > 0)",
        "    {",
        "        mut var filter = Box3D.QueryFilter { };",
        "        if (world.TryGet<Box3D.CollisionFilter>(e, out var its)) filter = Box3D.QueryFilter { category = its.category, mask = its.mask };",
        "^        if (world.TryGet<UnrealPiece>(e, out var piece) && piece.enabled % 2 == 0) filter.mask = 0;",
        "        mut var ignore = Box3D.Body { };",
        "        if (world.TryGet<Box3D.Body>(e, out var body)) ignore = body;",
        "        if (physics.Cast(capsule, $A, quaternion.identity, $A + float3(0, 0, grows), out _, ignore, filter)) return false;",
        "    }",
        "    world.Edit<Box3D.Capsule>(e, sized) { sized.height = height; sized.offset.z += grows * 0.5; }",
        "%    UnrealSaidTall(world, e, half);",
        "    return true;",
        "}",
        "",
    };
    static const char *const wheel[] = {
        "// A UPurrWheelComponent, on the entity of its own that is its Actor's child: `Which` of its Actor's it is, how its",
        "// component is turned, and what its lengths and its place are times what Unreal calls them",
        "component UPurrWheelComponent { long Which; quaternion Turn = quaternion.identity; float Scale = 1; float3 Size = float3(1, 1, 1); }",
        "",
        "// How far it goes up from where it rests",
        "float UnrealRaiseOf(Box3D.Wheel wheel) { return wheel.suspensionDistance * (1 - wheel.targetPosition); }",
        "",
    };
    static const char *const wheels[] = {
        "float UnrealWheelSize(World world, Entity e) { return world.Get<UPurrWheelComponent>(e).Scale; }",
        "",
        "float UnrealWheelRaise(World world, Entity e) { return UnrealRaiseOf(world.Get<Box3D.Wheel>(e)) / UnrealWheelSize(world, e); }",
        "",
        "float UnrealWheelDrop(World world, Entity e)",
        "{",
        "    var wheel = world.Get<Box3D.Wheel>(e);",
        "    return wheel.suspensionDistance * wheel.targetPosition / UnrealWheelSize(world, e);",
        "}",
        "",
        "// How far it goes up and down from where it rests, which stays where it is",
        "void UnrealSetWheelTravel(mut Box3D.Wheel wheel, float raise, float drop)",
        "{",
        "    float3 rest = wheel.center - float3(0, 0, UnrealRaiseOf(wheel));",
        "    wheel.suspensionDistance = raise + drop;",
        "    wheel.targetPosition = raise + drop > 0 ? drop / (raise + drop) : 0.5;",
        "    wheel.center = rest + float3(0, 0, raise);",
        "}",
        "",
        "void UnrealSetWheelRaise(mut Box3D.Wheel wheel, float raise)",
        "{",
        "    UnrealSetWheelTravel(wheel, Math.Max(raise, 0), wheel.suspensionDistance * wheel.targetPosition);",
        "}",
        "",
        "void UnrealSetWheelDrop(mut Box3D.Wheel wheel, float drop)",
        "{",
        "    UnrealSetWheelTravel(wheel, UnrealRaiseOf(wheel), Math.Max(drop, 0));",
        "}",
        "",
        "float3 UnrealWheelRest(World world, Entity e)",
        "{",
        "    var wheel = world.Get<Box3D.Wheel>(e);",
        "    float3 rest = wheel.center - float3(0, 0, UnrealRaiseOf(wheel));",
        "    float3 by = world.Get<UPurrWheelComponent>(e).Size;",
        "    return float3(by.x == 0 ? rest.x : rest.x / by.x, by.y == 0 ? rest.y : rest.y / by.y, by.z == 0 ? rest.z : rest.z / by.z);",
        "}",
        "",
        "void UnrealSetWheelRest(mut Box3D.Wheel wheel, float3 rest) { wheel.center = rest + float3(0, 0, UnrealRaiseOf(wheel)); }",
        "",
        "// Its component's place and turn in the level: on its suspension, steered and rolled",
        "float3 UnrealWheelLocation(World world, Entity e)",
        "{",
        "    Entity car = world.Get<Box3D.Part>(e).of;",
        "    if (!world.TryGet<Transform>(car, out var at)) return default;",
        "|    Box3D.WheelPose(world.Get<Box3D.Wheel>(e), at.localPosition, at.localRotation, out var place, out _);",
        "&    Box3D.WheelPose(world.Get<Box3D.Wheel>(e), world.LocalToWorld(car).c3.xyz, UnrealTurnOf(world, car, at), out var place, out _);",
        "    return place;",
        "}",
        "",
        "quaternion UnrealWheelTurn(World world, Entity e)",
        "{",
        "    Entity car = world.Get<Box3D.Part>(e).of;",
        "    if (!world.TryGet<Transform>(car, out var at)) return quaternion.identity;",
        "|    Box3D.WheelPose(world.Get<Box3D.Wheel>(e), at.localPosition, at.localRotation, out _, out var turned);",
        "&    Box3D.WheelPose(world.Get<Box3D.Wheel>(e), world.LocalToWorld(car).c3.xyz, UnrealTurnOf(world, car, at), out _, out var turned);",
        "    return Math.Mul(Math.Mul(turned, quaternion(-0.5, -0.5, -0.5, 0.5)), world.Get<UPurrWheelComponent>(e).Turn);",
        "}",
        "",
        "float3 UnrealWheelAside(World world, Entity e)",
        "{",
        "    var wheel = world.Get<Box3D.Wheel>(e);",
        "    return Math.Cross(wheel.normal, wheel.forward);",
        "}",
        "",
        "Entity UnrealWheelGround(Box3D.Physics physics, World world, Entity e)",
        "{",
        "    if (!physics.GroundOf(world.Get<Box3D.Wheel>(e), out var ground) || !world.Has<ASimulatedActor>(ground.entity)) return default;",
        "    return ground.entity;",
        "}",
        "",
        "// An Actor's wheels, in the order it has them",
        "Entity UnrealWheelOf(World world, Entity car)",
        "{",
        "    for (var e = world.FirstChild(car); e != default; e = world.NextSibling(e))",
        "        if (world.Has<UPurrWheelComponent>(e)) return e;",
        "    return default;",
        "}",
        "",
        "List<Entity> UnrealWheelsOf(World world, Entity car)",
        "{",
        "    mut List<Entity> found = [];",
        "    for (var e = world.FirstChild(car); e != default; e = world.NextSibling(e))",
        "        if (world.Has<UPurrWheelComponent>(e)) found.Add(e);",
        "    return found;",
        "}",
        "",
    };
    static const char *const friction[] = {
        "FPurrWheelFriction UnrealFriction(Box3D.WheelFriction f)",
        "{",
        "    return FPurrWheelFriction { ExtremumSlip = f.extremumSlip, ExtremumValue = f.extremumValue, AsymptoteSlip = f.asymptoteSlip,",
        "        AsymptoteValue = f.asymptoteValue, Stiffness = f.stiffness };",
        "}",
        "",
        "Box3D.WheelFriction UnrealFrictionOf(FPurrWheelFriction f)",
        "{",
        "    return Box3D.WheelFriction { extremumSlip = f.ExtremumSlip, extremumValue = f.ExtremumValue, asymptoteSlip = f.AsymptoteSlip,",
        "        asymptoteValue = f.AsymptoteValue, stiffness = f.Stiffness };",
        "}",
        "",
    };
    if (!l->physics) return;
    if (l->said) sb_put(&l->held, "physics\n");
    // So each class's bodies say their scale, or every Actor's do (PurrBuild.cpp)
    if (l->said && (l->scales || l->resizes)) sb_put(&l->held, l->resizes ? "resizes\n" : "scales\n");
    if (l->said && l->sizes) sb_put(&l->held, "sizes\n"); // ...and each collision component code names its size
    if (l->said && l->asks_kinds) sb_put(&l->held, "kinds\n"); // ...and what is only asked for, which kinds of object it blocks
    if (l->said && l->asks_past && !l->sets_rewind) sb_put(&l->held, "rewinds\n"); // ...and it warns where none keeps its past
    put(l, (loc){0}, "event(EarlySpawned) UnrealPhysics(with Main, mut Box3D.Physics physics)");
    put(l, (loc){0}, "{");
    put(l, (loc){0}, "    physics.gravity = float3(0, 0, %.9g);", (double)l->gravity);
    put(l, (loc){0}, "    physics.contactSpeed = 300;");
    put(l, (loc){0}, "    physics.bounceSpeed = 100;");
    put(l, (loc){0}, "    physics.hitSpeed = 100;");
    put(l, (loc){0}, "    Box3D.SetSpinLimit(physics, %.9g);", (double)(l->top_spin * (3.14159265f / 180)));
    // An Actor hears of another once, as its own begin overlap does, whatever components of the two touch
    if (said_of_touch(l, "FTouched") || said_of_touch(l, "FParted") || said_of_touch(l, "FHit")) put(l, (loc){0}, "    physics.touchesPerBody = true;");
    put(l, (loc){0}, "    physics.dampOnce = true;"); // ...after what the step adds, as Unreal does
    put(l, (loc){0}, "    physics.frictionMix = Box3D.Mix.Average;"); // What two materials come to where neither has another Combine Mode
    put(l, (loc){0}, "    physics.bounceMix = Box3D.Mix.Average;");
    put(l, (loc){0}, "}");
    put(l, (loc){0}, "");
    put_rides(l);
    PUT_LINES(l, always);
    PUT_LINES(l, wheel);
    bool touches = false;
    for (int i = 0; i < 2; i++) {
        const char *name = i ? "Parted" : "Touched";
        if (!said_of_touch(l, text("F%s", name))) continue;
        if (!touches) PUT_LINES(l, twins);
        if (!touches && l->said) sb_put(&l->held, "touches\n");
        touches = true;
        put(l, (loc){0}, "event(Box3D.%s heard) Unreal%s(World world, with ASimulatedActor)", name, name);
        put(l, (loc){0}, "{");
        put(l, (loc){0}, "    this.Send(F%s { Other = world.Has<ASimulatedActor>(heard.other) ? heard.other : default, bSensor = heard.sensor });", name);
        put(l, (loc){0}, "}");
        put(l, (loc){0}, "");
    }
    if (said_of_touch(l, "FHit")) {
        put(l, (loc){0}, "event(Box3D.Hit heard) UnrealHit(World world, with ASimulatedActor)");
        put(l, (loc){0}, "{");
        put(l, (loc){0}, "    this.Send(FHit { Other = world.Has<ASimulatedActor>(heard.other) ? heard.other : default, ImpactPoint = heard.point,");
        put(l, (loc){0}, "        ImpactNormal = heard.normal, Speed = heard.speed });");
        put(l, (loc){0}, "}");
        put(l, (loc){0}, "");
    }
    const decl *broken = cpp_find(&l->prog, str_from("FConstraintBroken"));
    if (broken && broken->used) PUT_LINES(l, breaks);
    put_filters(l, touches);
    put_forces(l);
    put_traces(l);
    if (l->uses_capsule) PUT_LINES(l, capsule);
    if (l->uses_wheel) PUT_LINES(l, wheels);
    const decl *curve = cpp_find(&l->prog, str_from("FPurrWheelFriction"));
    if (l->uses_wheel && curve && curve->used) PUT_LINES(l, friction);
    put_constraints(l);
    put_colliders(l, touches);
}

// Whoever stands on what code moves goes with it, whichever of the two the tick has first
static void put_rides(lowering *l)
{
    static const char *const rides[] = {
        "// What a character stands on, from its own move to the end of the tick's methods",
        "component UnrealFloor { UnrealTouched touched; float3 across; bool lands; }",
        "",
        "event(EarlySpawned) UnrealStands(with UPurrCharacterMovement) { this.Add(UnrealFloor { }); }",
        "",
        "// How far what it stands on goes this tick, as far as that has been moved by now: UnrealCarry has the rest",
        "float3 UnrealRides(Box3D.Physics physics, mut World world, Entity e, Transform at, Time time, float weight, float3 across, bool lands)",
        "{",
        "    float3 goes = UnrealFloorMotion(physics, world, e, $A, time, out var touched, weight);",
        "    if (touched.on != default && world.Has<UnrealFloor>(e)) world.Edit<UnrealFloor>(e, its) { its = UnrealFloor { touched = touched, across = across, lands = lands }; }",
        "    return goes;",
        "}",
        "",
        "// The rest of the way of what it stands on, which a later method moved. One that just landed has it as that one's speed. What",
        "// that's put elsewhere takes it along, and gives it none",
        "void UnrealRide(Box3D.Physics physics, mut World world, Entity e, Time time)",
        "{",
        "    UnrealFloor floor = world.Get<UnrealFloor>(e);",
        "    world.Edit<UnrealFloor>(e, its) { its = UnrealFloor { }; }",
        "    Entity on = floor.touched.on;",
        "    if (!world.TryGet<Transform>(on, out var there) || !world.TryGet<Transform>(e, out var at) || !world.TryGet<Box3D.Body>(on, out var body)) return;",
        "    float3 goes = UnrealPlaceNow(world, on, there, body, time, out var turn) + Math.Rotate(turn, floor.touched.arm) - floor.touched.at;",
        "    bool jumped = UnrealJumped(body);",
        "    if (goes == default) return;",
        "    if (world.TryGet<Box3D.Capsule>(e, out var capsule) && Math.Distance($A, floor.touched.at) > capsule.height) return; // Put elsewhere since",
        "    var its = world.Get<UPurrCharacterMovement>(e);",
        "    mut var rides = goes - floor.touched.ahead;",
        "    rides -= floor.across * Math.Dot(rides, floor.across);",
        "    if (floor.lands && !jumped)",
        "    {",
        "        world.Edit<UPurrCharacterMovement>(e, lands) { lands.FloorVelocity += rides / time.dt; lands.Velocity -= float3(rides.x, rides.y, 0) / time.dt; }",
        "        return;",
        "    }",
        "    world.Edit<Transform>(e, to)",
        "    {",
        "        UnrealMoveCapsule(physics, world, e, to, float3(rides.x, rides.y, Math.Max(rides.z, 0)), 0, its.WalkableFloorAngle, time.delta, floor.across);",
        "        if (rides.z < 0) to.$P += float3(0, 0, rides.z);",
        "    }",
        "    if (jumped) e.Snap();",
        "    else world.Edit<UPurrCharacterMovement>(e, rider) { rider.FloorVelocity += rides / time.dt; }",
        "}",
        "",
        "// Every method has moved what it moves by now. What it stands on goes first, where that's carried too",
        "~[After(Animator.AnimatorStages.Step)]",
        "[FixedStep, Before(Box3D.PhysicsStages.Step)]",
        "system UnrealCarry(with UnrealFloor, Box3D.Physics physics, Time time, mut World world)",
        "{",
        "    while (world.Get<UnrealFloor>(this).touched.on != default)",
        "    {",
        "        mut var next = this;",
        "        for (int under = 0; under < 16; under++)",
        "        {",
        "            Entity on = world.Get<UnrealFloor>(next).touched.on;",
        "            if (!world.TryGet<UnrealFloor>(on, out var its) || its.touched.on == default) break;",
        "            next = on;",
        "        }",
        "        UnrealRide(physics, world, next, time);",
        "    }",
        "}",
        "",
    };
    static const char *const asks[] = {
        "// Where its capsule stood in the tick before, on what code hadn't moved by then",
        "component UnrealAsked { UnrealTouched touched; long tick; }",
        "",
        "// How far what its capsule stands on goes this tick, and went in the last one after it was asked that",
        "float3 UnrealFloorGoes(Box3D.Physics physics, World world, Entity e, Transform at, Time time)",
        "{",
        "    float dt = time.stepping ? time.dt : 0;",
        "    bool stood = world.TryGet<UnrealAsked>(e, out var asked) && asked.tick == time.tick - 1;",
        "    if (stood && dt == 0) e.Add(UnrealAsked { touched = asked.touched, tick = time.tick }); // No step has moved that since",
        "    if (stood && dt != 0 && world.TryGet<Box3D.Body>(asked.touched.on, out var under))",
        "    {",
        "        float3 went = under.position + Math.Rotate(under.rotation, asked.touched.arm) - asked.touched.at;",
        "        if (went != default)",
        "        {",
        "            float3 goes = UnrealFloorMotion(physics, world, e, $A + went, time, out var there);",
        "            if (there.on == asked.touched.on)",
        "            {",
        "                if (goes == default) e.Add(UnrealAsked { touched = there, tick = time.tick });",
        "                return went + goes;",
        "            }",
        "        }",
        "    }",
        "    float3 now = UnrealFloorMotion(physics, world, e, $A, time, out var touched);",
        "    if (now == default && world.TryGet<Box3D.Body>(touched.on, out var floor) && floor.type == Box3D.BodyType.Kinematic) e.Add(UnrealAsked { touched = touched, tick = time.tick });",
        "    return now;",
        "}",
        "",
    };
    if (l->uses_rides) PUT_LINES(l, rides);
    if (l->asks_floor) PUT_LINES(l, asks);
}

// `all`, a line each, which the map of lines counts
static void put_code(lowering *l, const char *all)
{
    for (char *line = text("%s", all); line;) {
        char *end = strchr(line, '\n');
        if (end) *end++ = 0;
        put(l, (loc){0}, "%s", line);
        line = end;
    }
}

static void put_helpers(lowering *l)
{
    static const char *const turns[] = {
        "// Unreal turns what's on one with a scale below zero the other way, as a mirror shows it (FTransform, with a negative Scale3D)",
        "float3 UnrealFlips(float3 scale) { return float3(scale.x < 0 ? -1 : 1, scale.y < 0 ? -1 : 1, scale.z < 0 ? -1 : 1); }",
        "",
        "quaternion UnrealMirrored(float3 signs, quaternion turn)",
        "{",
        "    return quaternion(turn.value.x * signs.y * signs.z, turn.value.y * signs.x * signs.z, turn.value.z * signs.x * signs.y, turn.value.w);",
        "}",
        "",
        "// The turn in the level of what's turned so on one with that turn, whose scale has these signs, and the other way around",
        "quaternion UnrealTurned(quaternion on, float3 signs, quaternion turn) { return Math.Mul(on, UnrealMirrored(signs, turn)); }",
        "",
        "quaternion UnrealTurnedUnder(quaternion on, float3 signs, quaternion turn) { return UnrealMirrored(signs, Math.Mul(Math.Inverse(on), turn)); }",
        "",
    };
    if (l->uses_rotation) PUT_LINES(l, turns);
    static const char *const squares[][2] = {{"float", ""}, {"int", "OfInt"}, {"long", "OfLong"}, {"double", "OfDouble"}};
    for (int i = 0; i < 4; i++)
        if (l->uses_square & 1 << i) put(l, (loc){0}, "%s UnrealSquare%s(%s x) { return x * x; }", squares[i][0], squares[i][1], squares[i][0]);
    if (l->uses_owner) {
        put(l, (loc){0}, "PlayerID UnrealOwnerOf(World world, Entity e)");
        put(l, (loc){0}, "{");
        put(l, (loc){0}, "    Expected(e);");
        put(l, (loc){0}, "    if (world.TryGet<Owner>(e, out var o)) return o.player;");
        put(l, (loc){0}, "    return default;");
        put(l, (loc){0}, "}");
    }
    put_attached(l);
    say_level_parents(l);
    put_defaults(l);
    for (int i = 0; unreal_sum_code(&l->sums, i); i++) put_code(l, unreal_sum_code(&l->sums, i));
    put_timers(l);
    put_life_spans_end(l);
    put_kill_z_end(l);
    put_own(l);
    put_tables(l);
}

// The levels LoadStreamLevel names, each a scene loaded beside the others (SceneLoads, by a number after the levels
// OpenLevel names); the plugin loads in Unreal each one the match shows (UnrealStream), and finds its Actors there
// (PurrStreamActor, level.purr). Opening a level lets them all go, as Scene.Switch unloads every scene
static void put_streams(lowering *l)
{
    if (!l->streams.count) return;
    const char *scene = l->levels.count ? text("%d + ", l->levels.count) : ""; // What each one's number comes after
    put(l, (loc){0}, "");
    put(l, (loc){0}, "component UnrealStream { [Number(\"Unreal.Streams\")] int which; } // A streamed level's scene, by its number in Unreal.Streams");
    for (int i = 0; i < l->streams.count; i++) {
        const char *name = l->streams.items[i]; // A match goes on by it in a build that numbers its levels otherwise (numberings.c)
        put(l, (loc){0}, "[SceneNumber(%d, \"%s\")] [Numbered(\"Unreal.Streams\", %d, \"%s\", \"%s\")] scene UnrealStream%d { }",
            l->levels.count + i + 1, name, i + 1, name, name, i + 1);
        put(l, (loc){0}, "event(EarlySpawned) UnrealStream%dShown(with UnrealStream%d) { this.Add(UnrealStream { which = %d }); }", i + 1, i + 1, i + 1);
        if (l->said) sb_printf(&l->held, "stream\t%d\t%s\n", i + 1, l->streams.items[i]);
    }
    const bool later = l->levels_open && l->levels.count; // An opening's go with the level it opens
    if (later) put(l, (loc){0}, "singleton UnrealStreamsBegin { [Number(\"Unreal.Streams\")] List<int> levels; } // Those its opening says, until the level it says is open");
    put(l, (loc){0}, "namespace Unreal.Streams");
    put(l, (loc){0}, "{");
    put(l, (loc){0}, "    event Stream { int level; bool load; }");
    put(l, (loc){0}, "");
    put(l, (loc){0}, "    void Load(int level)");
    put(l, (loc){0}, "    {");
    put(l, (loc){0}, "        Send(Stream { level = level, load = true });");
    put(l, (loc){0}, "    }");
    put(l, (loc){0}, "");
    put(l, (loc){0}, "    void Unload(int level)");
    put(l, (loc){0}, "    {");
    put(l, (loc){0}, "        Send(Stream { level = level, load = false });");
    put(l, (loc){0}, "    }");
    put(l, (loc){0}, "");
    put(l, (loc){0}, "    bool Loaded(SceneLoads.Scenes scenes, int level) { return scenes.loaded.Has(%slevel); }", scene);
    put(l, (loc){0}, "");
    put(l, (loc){0}, "    // The match opens with it loaded (Unreal.Levels.Begin)");
    put(l, (loc){0}, "    command(int level) Begin(mut SceneLoads.Scenes scenes, %sPlayerID sender)", later ? "mut UnrealStreamsBegin begins, UnrealOpening opening, " : "");
    put(l, (loc){0}, "    {");
    put(l, (loc){0}, "        if (!scenes.Starts(sender) || level < 1 || level > %d) return;", l->streams.count);
    if (later) {
        put(l, (loc){0}, "        if (opening.level > 0)");
        put(l, (loc){0}, "        {");
        put(l, (loc){0}, "            begins.levels.Add(level);");
        put(l, (loc){0}, "            return;");
        put(l, (loc){0}, "        }");
    }
    put(l, (loc){0}, "        Load(level);");
    put(l, (loc){0}, "    }");
    put(l, (loc){0}, "");
    put(l, (loc){0}, "    // As Unreal, which loads a level once, and lets go of none it hasn't");
    put(l, (loc){0}, "    event(Stream stream) Streamed(mut SceneLoads.Scenes scenes)");
    put(l, (loc){0}, "    {");
    put(l, (loc){0}, "        if (stream.load) scenes.Beside(%sstream.level);", scene);
    put(l, (loc){0}, "        else scenes.Unload(%sstream.level);", scene);
    put(l, (loc){0}, "    }");
    if (later) {
        put(l, (loc){0}, "");
        put(l, (loc){0}, "    [After(SceneLoads.Opens)] event(SceneLoads.Open) Begun(mut UnrealStreamsBegin begins)");
        put(l, (loc){0}, "    {");
        put(l, (loc){0}, "        foreach (var level in begins.levels) Load(level);");
        put(l, (loc){0}, "        begins.levels = [];");
        put(l, (loc){0}, "    }");
    }
    put(l, (loc){0}, "}");
}

// "Level2" of "/Game/Maps/Level2"
static const char *short_level(const char *name)
{
    const char *slash = strrchr(name, '/');
    return slash ? slash + 1 : name;
}

// The levels OpenLevel names, each a scene of the match the plugin fills from that level's Actors (level.purr), by its
// number, which SceneLoads opens it by. A level's scene entity says which it is, and the plugin opens the one the match
// shows: a new entity of the same level is that level opened again. A match may open in another than its build begins
// in: a room opened from a match that went on to one starts there (purr_embed_opening). Its commands come before
// anything of the match, from who started it, and later than that only where the room's first tick had no room for them
static void put_levels(lowering *l)
{
    if (l->keeps) {
        put(l, (loc){0}, "");
        put(l, (loc){0}, "// ...and what its body has beside its first shape, its wheels too: entities of their own in the level it was placed in");
        put(l, (loc){0}, "void UnrealKeepShapes()");
        put(l, (loc){0}, "{");
        put(l, (loc){0}, "#if PACKAGE_BOX3D");
        put(l, (loc){0}, "    Box3D.KeepShapes();");
        put(l, (loc){0}, "#endif");
        put(l, (loc){0}, "}");
    }
    if (!l->levels_open) return;
    put(l, (loc){0}, "");
    put(l, (loc){0}, "component UnrealLevel { [Number(\"SceneLoads\")] int which; } // The level a scene of the match is, by its number in SceneLoads");
    if (!l->levels.count) put(l, (loc){0}, "event(EarlySpawned) UnrealLevel0(with Main) { this.Add(UnrealLevel { which = 0 }); }");
    else {
        put(l, (loc){0}, "singleton UnrealOpening");
        put(l, (loc){0}, "{");
        put(l, (loc){0}, "    [Number(\"SceneLoads\")] int level; // The one its opening says, until it's open");
        put(l, (loc){0}, "    bool began;");
        put(l, (loc){0}, "    bool opened;");
        put(l, (loc){0}, "}");
        put(l, (loc){0}, "event(EarlySpawned) UnrealLevel0(with Main, mut UnrealOpening opening)");
        put(l, (loc){0}, "{");
        put(l, (loc){0}, "    opening.began = true;");
        put(l, (loc){0}, "    if (opening.level > 0) SceneLoads.To(opening.level); // In this one's place, whose Actors don't come (PurrLevel)");
        put(l, (loc){0}, "    else this.Add(UnrealLevel { which = 0 });");
        put(l, (loc){0}, "}");
    }
    for (int i = 0; i < l->levels.count; i++) {
        put(l, (loc){0}, "[SceneNumber(%d, \"%s\")] scene UnrealLevel%d { }", i + 1, l->levels.items[i], i + 1);
        put(l, (loc){0}, "event(EarlySpawned) UnrealLevel%dShown(with UnrealLevel%d) { this.Add(UnrealLevel { which = %d }); }", i + 1, i + 1, i + 1);
        if (l->said) sb_printf(&l->held, "level\t%d\t%s\n", i + 1, l->levels.items[i]);
    }
    if (l->names_level) {
        put(l, (loc){0}, "string UnrealLevelName(int level)");
        put(l, (loc){0}, "{");
        for (int i = 0; i < l->levels.count; i++) put(l, (loc){0}, "    if (level == %d) return \"%s\";", i + 1, short_level(l->levels.items[i]));
        put(l, (loc){0}, "    return \"%s\";", l->level);
        put(l, (loc){0}, "}");
    }
    if (!l->levels.count) return;
    put(l, (loc){0}, "event(SceneLoads.Open) UnrealLevelOpened(mut UnrealOpening opening)");
    put(l, (loc){0}, "{");
    put(l, (loc){0}, "    opening.level = 0;");
    put(l, (loc){0}, "    opening.opened = true;");
    put(l, (loc){0}, "}");
    put(l, (loc){0}, "namespace Unreal.Levels");
    put(l, (loc){0}, "{");
    put(l, (loc){0}, "    // The match opens in it, and not in the level it's built from");
    put(l, (loc){0}, "    command(int level) Begin(mut SceneLoads.Scenes scenes, mut UnrealOpening opening, PlayerID sender)");
    put(l, (loc){0}, "    {");
    put(l, (loc){0}, "        if (!scenes.Starts(sender) || opening.opened || level < 1 || level > %d) return;", l->levels.count);
    put(l, (loc){0}, "        if (opening.began) SceneLoads.To(level);");
    put(l, (loc){0}, "        else opening.level = level;");
    put(l, (loc){0}, "    }");
    put(l, (loc){0}, "}");
}

// What this machine's own methods hear. Unreal runs them: the Purr has their events, and `held` says who hears which
// What any of this machine's handlers has to be
static void local_says(lowering *l, const method *m)
{
    if (!m->is_function) {
        SAY(l, m->at, "PUE0003: Unreal finds " STR_FMT " by its name, so it has to be a UFUNCTION", STR_ARG(m->name));
        NOTE(l, "write ON(" STR_FMT ", Local%s) UFUNCTION() void " STR_FMT "(...)", STR_ARG(m->event), m->verified ? ", Verified" : "", STR_ARG(m->name));
    }
    if (m->returns->kind != K_VOID || m->is_static) SAY(l, m->at, "PUE0003: a method that hears an event is an Actor's and returns nothing: make it void, and not static");
    if (m->order.count) SAY(l, m->order.items[0].at, "PUE0003: After and Before are for what the match runs. This machine's handlers run in the order the class has them");
}

static void put_heard(lowering *l, const decl *d, const method *m)
{
    if (m->watches) {
        put_changed(l, d, m);
        return;
    }
    if (heard_as_shown(l, d, m)) {
        local_says(l, m);
        return;
    }
    const bool joined = str_eq_c(m->event, "PlayerJoined"), left = str_eq_c(m->event, "PlayerLeft");
    if (str_eq_c(m->event, "Spawned") || str_eq_c(m->event, "EarlySpawned") || str_eq_c(m->event, "Destroyed")) {
        SAY(l, m->mark_at, "PUE0003: this machine hears " STR_FMT " as Unreal says it: override %s", STR_ARG(m->event),
            str_eq_c(m->event, "Destroyed") ? "EndPlay" : "BeginPlay");
        return;
    }
    decl *e = NULL;
    if (!joined && !left) {
        e = cpp_find(&l->prog, m->event);
        if (!e || !e->is_event) e = cpp_find(&l->prog, str_from(text("F" STR_FMT, STR_ARG(m->event))));
        if (!e || !e->is_event) {
            if (says_no_event(l, m)) return;
            SAY(l, m->mark_at, "PUE0003: there's no event '" STR_FMT "' to hear", STR_ARG(m->event));
            NOTE(l, "this machine hears PlayerJoined, PlayerLeft, Shown, Hidden, or a USTRUCT of your own that derives from FMatchEvent");
            return;
        }
        use(l, e);
        link_heard(l, e, d, m->mark_at);
        for (int i = 0; i < e->fields.count; i++) {
            const field *f = &e->fields.items[i];
            const type *own = f->constant ? NULL : native_in(f->type, false);
            if (!own) continue;
            SAY(l, m->mark_at, "PUE0003: this machine can't hear " STR_FMT ": its " STR_FMT " is " STR_FMT ", which only the match has", STR_ARG(e->name), STR_ARG(f->name), STR_ARG(own->name));
            if (f->type->kind == K_STRUCT && str_eq_c(f->type->of->name, "FMatchChunk"))
                NOTE(l, "spawn an Actor in the chunk from a simulated ON(ChunkLoading), and draw the chunk in that Actor's Tick");
            else NOTE(l, "say what this machine needs in a field of its own, like an FPlayerID, in an event without " STR_FMT, STR_ARG(f->name));
            return;
        }
    }
    local_says(l, m);
    const param *p = m->params.count ? &m->params.items[0] : NULL;
    const param *before = joined && m->params.count > 1 ? &m->params.items[1] : NULL; // bRejoined
    if (before && (before->type->kind != K_BOOL || p->type->kind != K_PLAYER || m->params.count > 2))
        SAY(l, p->type->kind != K_PLAYER ? p->at : before->type->kind != K_BOOL ? before->at : m->params.items[2].at, "PUE0003: " JOINED_TAKES);
    else if (m->params.count > 1 && !before) SAY(l, m->params.items[1].at, "PUE0003: a method that hears an event takes the event alone");
    else if (p && e && (p->type->kind != K_STRUCT || p->type->of != e || p->changes))
        SAY(l, p->at, "PUE0003: ON(" STR_FMT ") hears " STR_FMT ": write const " STR_FMT "& Event", STR_ARG(m->event), STR_ARG(e->name), STR_ARG(e->name));
    else if (p && !e && p->type->kind != K_PLAYER) SAY(l, p->at, "PUE0003: ON(" STR_FMT ") hears who: write FPlayerID Player", STR_ARG(m->event));
    if (!e && !(joined ? l->taps_joined : l->taps_left)) { // Purr's own are heard outside it where they're asked for
        const char *what = joined ? "PlayerJoined" : "PlayerLeft";
        put(l, (loc){0}, "[Embed] local event(%s heard) PurrEmbed_%s() { }", what, what);
        put(l, (loc){0}, "[Embed] local event(verified %s heard) PurrEmbed_%s_Verified() { }", what, what);
        if (joined) l->taps_joined = true;
        else l->taps_left = true;
    }
    if (l->said) sb_printf(&l->held, "on\t" STR_FMT "\t" STR_FMT "\t%s\t%s\t%s\n", STR_ARG(d->name), STR_ARG(m->name), e ? decl_name(l, e) : str_to_cstr(m->event),
        m->verified ? "Verified" : "Predicted", m->with_owner ? "Owned" : "Every");
}

// A VIEW_CALL's event, which a call from simulated code sends (view_call). One that only this machine's code calls has none:
// it's a plain call. Unreal plays the method: `held` says which one plays which event, and an override plays in the place of
// what it overrides
static void put_view_call(lowering *l, const decl *d, method *m)
{
    if (view_call_of(m) != m) return;
    const char *mark = m->verified ? "VIEW_CALL(Verified)" : "VIEW_CALL()";
    if (!m->is_function) {
        SAY(l, m->at, "PUE0003: Unreal finds " STR_FMT " by its name, so it has to be a UFUNCTION", STR_ARG(m->name));
        NOTE(l, "write %s UFUNCTION() %svoid " STR_FMT "(...)", mark, m->is_static ? "static " : "", STR_ARG(m->name));
    }
    if (m->returns->kind != K_VOID) {
        SAY(l, m->at, "PUE0003: a VIEW_CALL plays after the tick, so it gives nothing back: make " STR_FMT " void", STR_ARG(m->name));
        NOTE(l, "what the match needs to know, simulated code works out before the call");
    }
    sb fields = {0};
    sb_put(&fields, "Entity self; int line;");
    for (int i = 0; i < m->params.count; i++) {
        const param *p = &m->params.items[i];
        if (p->changes) {
            SAY(l, p->at, "PUE0003: a VIEW_CALL is given copies, as it plays after the tick: take " STR_FMT " " STR_FMT ", not a reference to change",
                STR_ARG(said_name(p->type)), STR_ARG(p->name));
        } else if (!view_call_carries(p->type)) {
            if (p->type->kind == K_BAD && !p->type->name.len) continue; // What made it has said so
            SAY(l, p->at, "PUE0003: a VIEW_CALL can't be handed " STR_FMT " " STR_FMT, STR_ARG(said_name(p->type)), STR_ARG(p->name));
            NOTE(l, "it takes numbers, bool, enums, FString, FName, vectors, rotators, FLinearColor, FColor, FPlayerID, pointers to simulated Actors and USTRUCTs of those but text. "
                    "For more, send an event (a USTRUCT that derives from FMatchEvent) and hear it in an ON(Event, Local) UFUNCTION() method");
        } else sb_printf(&fields, " %s a%d;", type_name(l, p->type, p->at), i);
    }
    if (!m->sent) return;
    put(l, m->at, "[Shown] event PurrShown_" STR_FMT "_" STR_FMT " { %s }", STR_ARG(d->name), STR_ARG(m->name), fields.data);
    put(l, (loc){0}, "");
    if (l->said) sb_printf(&l->held, "view\t" STR_FMT "\t" STR_FMT "\tPurrShown_" STR_FMT "_" STR_FMT "\t%s\t%s\n", STR_ARG(d->name), STR_ARG(m->name), STR_ARG(d->name),
        STR_ARG(m->name), m->verified ? "Verified" : "Predicted", m->is_static ? "Static" : "Actor");
}

static bool names_part(const str chain, const str name)
{
    const char *at = str_to_cstr(chain);
    const char *one = text(" " STR_FMT " ", STR_ARG(name));
    return strstr(text(" %s ", at), one) != NULL;
}

// Only the plugin needs this allowlist. UFunction reflection supplies the parameter names and types.
static void local_commands(lowering *l, decl *d)
{
    if (d->kind != D_CLASS || !d->body) return;
    if (!d->parsed) {
        // Leave unrelated Unreal classes alone. A regular Actor or component can own a local method too.
        const tok *t = d->body;
        while (t->kind != T_EOF && !tok_is(t, "}") && !tok_is(t, "COMMAND"))
            t = tok_is(t, "{") || tok_is(t, "(") || tok_is(t, "[") ? cpp_past(t) : t + 1;
        if (!tok_is(t, "COMMAND")) return;
        cpp_parse_decl(&l->prog, d);
    }
    for (int k = 0; k < d->methods.count; ++k) {
        const method *m = d->methods.items[k];
        if (m->mark != M_COMMAND || !m->local) continue;
        if (!m->dev || !m->is_function || m->with_sender || m->with_ownership || m->secret || m->returns->kind != K_VOID || m->params.count > 64)
            diag_error_rule(m->at, "PUE0003: use COMMAND(Dev, Local) UFUNCTION() void " STR_FMT "(...) without a sender, ownership or Secret", STR_ARG(m->name));
        for (int j = 0; j < m->params.count; ++j) {
            const param *p = &m->params.items[j];
            const type_kind type = p->type->kind;
            if (p->changes || !((type >= K_BOOL && type <= K_TURN) || type == K_ENUM))
                diag_error_rule(p->at, "PUE0003: a local command takes numbers, bool, FString, FName, vectors, rotations and enums by value or const reference");
        }
        sb_printf(&l->held, "local\t" STR_FMT "\t" STR_FMT "\n", STR_ARG(d->name), STR_ARG(m->name));
    }
}

// A state machine's Run, a `machine` statement of its states
static void put_state_machine(lowering *l, state_machine *sm, const decl *view)
{
    method *run = &sm->run;
    l->view = view;
    l->m = run;
    l->locals.count = l->linked.count = l->slots = l->made = 0;
    reach_class(l, sm->owner, true);
    reach(l, N_TIME);
    const char *self = self_of(l, sm->owner);
    const char *const name = version_name(run, view);
    say_name(l, sm->at, name, sm->owner, text(STR_FMT ".Run", STR_ARG(sm->name)));
    put(l, sm->at, "void %s()%s", name, given_clause(l, run));
    put(l, (loc){0}, "{");
    l->depth++;
    put(l, sm->at, "machine (%s.purrMachine_" STR_FMT ", %s.%s, purrTime.tick)", self, STR_ARG(sm->name), self, str_to_cstr(sm->field));
    put(l, (loc){0}, "{");
    l->depth++;
    for (int i = 0; i < sm->states.count; i++) {
        const state_entry *state = &sm->states.items[i];
        method *const runs[] = {state->enter, state->simulate, state->exit};
        static const char *const words[] = {"enter", "simulate", "exit"};
        sb line = {0};
        sb_printf(&line, "case " STR_FMT "." STR_FMT ":", STR_ARG(sm->of->name), STR_ARG(state->member));
        for (int k = 0; k < 3; k++)
            if (runs[k]) sb_printf(&line, " %s %s;", words[k], state_call(l, runs[k]));
        put(l, state->at, "%s", line.data);
    }
    l->depth--;
    put(l, (loc){0}, "}");
    l->depth--;
    put(l, (loc){0}, "}");
    put(l, (loc){0}, "");
    l->m = NULL;
    l->view = NULL;
}

// Past one argument of a call, at the ',' or ')' after it
static const tok *past_argument(const tok *t)
{
    while (t->kind != T_EOF && !tok_is(t, ",") && !tok_is(t, ")") && !tok_is(t, ";"))
        t = tok_is(t, "(") || tok_is(t, "[") || tok_is(t, "{") ? cpp_past(t) : t + 1;
    return t;
}

// `&AGuard::Patrol` or nullptr, a state's method: the class's own, with no parameters and not virtual
static bool state_method(const state_machine *sm, const expr *e, method **out)
{
    *out = NULL;
    if (e->kind == E_NULL) return true;
    const str c = sm->owner->name;
    if (e->kind != E_UNARY || !str_eq_c(e->name, "&") || e->a->kind != E_SCOPE) {
        diag_error_rule(e->at, "PUE0012: a state's method is one of " STR_FMT "'s, as &" STR_FMT "::Patrol, or nullptr for none", STR_ARG(c), STR_ARG(c));
        return false;
    }
    const str n = e->a->name;
    method *m = str_eq(e->a->scope, c) || str_eq_c(e->a->scope, "ThisClass") ? cpp_method(sm->owner, n) : NULL;
    if (!m) {
        const method *above = sm->owner->parent ? method_of(sm->owner->parent, n) : NULL;
        if (above) {
            diag_error_rule(e->at, "PUE0012: " STR_FMT " is " STR_FMT "'s: declare " STR_FMT " on " STR_FMT ", where " STR_FMT " is declared", STR_ARG(n), STR_ARG(above->owner->name),
                STR_ARG(sm->name), STR_ARG(above->owner->name), STR_ARG(n));
            diag_note("or give " STR_FMT " a method of its own for the state", STR_ARG(c));
        } else diag_error_rule(e->at, "PUE0012: " STR_FMT " has no method " STR_FMT " for a state", STR_ARG(c), STR_ARG(n));
        return false;
    }
    if (m->params.count || m->returns->kind != K_VOID || m->is_static) {
        diag_error_rule(e->at, "PUE0012: " STR_FMT "::" STR_FMT " %s, and a state's method is a void method of " STR_FMT "'s that takes nothing", STR_ARG(c), STR_ARG(n),
            m->is_static ? "is static" : m->params.count ? "takes parameters" : "returns a value", STR_ARG(c));
        diag_note("what it needs is on the Actor already: read it there");
        return false;
    }
    if (m->is_virtual) {
        diag_error_rule(e->at, "PUE0012: " STR_FMT " is virtual, and a state runs " STR_FMT "'s own: an override in a class under it wouldn't run", STR_ARG(n), STR_ARG(c));
        diag_note("make " STR_FMT " non-virtual, or have it call a virtual method", STR_ARG(n));
        return false;
    }
    if (m->mark) {
        diag_error_rule(e->at, "PUE0012: " STR_FMT " is marked already, and a state's method is one only its states run", STR_ARG(n));
        diag_note("move what both need to a method of its own, and call it from both");
        return false;
    }
    if (m->instead) {
        diag_error_rule(e->at, "PUE0007: %s", m->instead);
        return false;
    }
    if (!m->from) {
        diag_error_rule(e->at, "PUE0009: " STR_FMT "::" STR_FMT " has no body in the project's sources", STR_ARG(c), STR_ARG(n));
        return false;
    }
    *out = m;
    return true;
}

// Each TStateMachine a simulated class declares, read once before the passes: what's wrong in one is said here
static void find_state_machines(lowering *l)
{
    for (int i = 0; i < l->prog.decls.count; i++) {
        decl *d = l->prog.decls.items[i];
        if (!d->simulated) continue;
        for (int k = 0; k < d->plain.count; k++)
            if (is_machine_type(d->plain.items[k].type)) {
                diag_error_rule(d->plain.items[k].at, "PUE0012: a state machine is the class's, built once: static inline const " STR_FMT " " STR_FMT " = ...",
                    STR_ARG(d->plain.items[k].type->name), STR_ARG(d->plain.items[k].name));
            }
        for (int k = 0; k < d->fields.count; k++) {
            const field *f = &d->fields.items[k];
            if (!is_machine_type(f->type)) continue;
            if (!f->constant) {
                diag_error_rule(f->at, "PUE0012: a state machine is the class's, built once: static inline const " STR_FMT " " STR_FMT " = ...", STR_ARG(f->type->name),
                    STR_ARG(f->name));
                diag_note("and with no UPROPERTY: its state is in the Actor's component already");
                continue;
            }
            const tok *t = f->value;
            if (!t || !tok_is(t, "TStateMachine")) {
                diag_error_rule(f->at, "PUE0012: give " STR_FMT " its states where it's declared: = TStateMachine(&" STR_FMT "::State).State(...)", STR_ARG(f->name), STR_ARG(d->name));
                continue;
            }
            t++;
            if (tok_is(t, "<")) { // TStateMachine<AGuard, EMode>(...)
                for (int depth = 0; t->kind != T_EOF && !tok_is(t, ";"); t++) {
                    if (tok_is(t, "<")) depth++;
                    if (tok_is(t, ">") && --depth == 0) break;
                }
                t++;
            }
            state_machine *sm = NEW(state_machine);
            *sm = (state_machine){.owner = d, .name = f->name, .at = f->at};
            const expr *of = tok_is(t, "(") ? cpp_parse_value(&l->prog, t + 1) : NULL;
            const tok *end = tok_is(t, "(") ? past_argument(t + 1) : t;
            if (!of || !tok_is(end, ")") || of->kind != E_UNARY || !str_eq_c(of->name, "&") || of->a->kind != E_SCOPE ||
                (!str_eq(of->a->scope, d->name) && !str_eq_c(of->a->scope, "ThisClass"))) {
                diag_error_rule(f->at, "PUE0012: " STR_FMT " runs over an enum UPROPERTY of " STR_FMT "'s: TStateMachine(&" STR_FMT "::State)", STR_ARG(f->name), STR_ARG(d->name),
                    STR_ARG(d->name));
                continue;
            }
            sm->field = of->a->name;
            const decl *declared = NULL;
            const field *state = field_of(d, sm->field, &declared);
            if (state && declared != d) {
                diag_error_rule(f->at, "PUE0012: " STR_FMT " is " STR_FMT "'s: declare " STR_FMT " on " STR_FMT ", where " STR_FMT " is declared", STR_ARG(sm->field),
                    STR_ARG(declared->name), STR_ARG(f->name), STR_ARG(declared->name), STR_ARG(sm->field));
                diag_note("its Run works for the classes under it too");
                continue;
            }
            if (!state || state->constant || state->type->kind != K_ENUM || !state->type->of) {
                diag_error_rule(f->at, "PUE0012: " STR_FMT " isn't an enum UPROPERTY of " STR_FMT "'s, which a state machine's state is", STR_ARG(sm->field), STR_ARG(d->name));
                diag_note("run it over a field such as UPROPERTY() EMode Mode = EMode::First;, with a UENUM() enum class EMode");
                continue;
            }
            sm->of = state->type->of;
            cpp_parse_decl(&l->prog, sm->of);
            const str en = sm->of->name;
            bool ok = true;
            t = end + 1;
            while (ok && !tok_is(t, ";") && t->kind != T_EOF) {
                if (!tok_is(t, ".") || !tok_is(t + 1, "State") || !tok_is(t + 2, "(")) {
                    diag_error_rule(t->at, "PUE0012: after TStateMachine(...) come its states: .State(" STR_FMT "::First, Enter, Simulate, Exit)", STR_ARG(en));
                    ok = false;
                    break;
                }
                const expr *args[5] = {NULL};
                int count = 0;
                const tok *a = t + 3;
                while (!tok_is(a, ")") && a->kind != T_EOF && count < 5) {
                    args[count++] = cpp_parse_value(&l->prog, a);
                    a = past_argument(a);
                    if (tok_is(a, ",")) a++;
                    else if (!tok_is(a, ")")) break;
                }
                const loc at = t[1].at;
                if (!tok_is(a, ")")) {
                    diag_error_rule(a->at, "PUE0012: close .State( with ): .State(" STR_FMT "::First, Enter, Simulate, Exit)", STR_ARG(en));
                    ok = false;
                    break;
                }
                t = a + 1;
                if (count < 1 || count > 4) {
                    diag_error_rule(at, "PUE0012: .State takes the state and up to three methods: .State(" STR_FMT "::First, Enter, Simulate, Exit), nullptr for one it hasn't", STR_ARG(en));
                    ok = false;
                    break;
                }
                const expr *v = args[0];
                int index = -1;
                for (int m = 0; v->kind == E_SCOPE && str_eq(v->scope, en) && m < sm->of->fields.count; m++)
                    if (str_eq(sm->of->fields.items[m].name, v->name)) index = m;
                if (index < 0) {
                    diag_error_rule(v->at, "PUE0012: a state is a value of " STR_FMT ", as " STR_FMT "::" STR_FMT, STR_ARG(en), STR_ARG(en),
                        STR_ARG(sm->of->fields.count ? sm->of->fields.items[0].name : str_from("First")));
                    ok = false;
                    break;
                }
                state_entry entry = {.member = v->name, .at = v->at};
                method **slots[3] = {&entry.enter, &entry.simulate, &entry.exit};
                for (int m = 1; ok && m < count; m++) ok = state_method(sm, args[m], slots[m - 1]);
                if (ok) vec_push(sm->states, entry);
            }
            if (!ok) continue;
            // Its Run is a function of the class's in the match: a method of that name would be written twice
            const str own = str_from(text(STR_FMT "_Run", STR_ARG(f->name)));
            const method *clash = cpp_method(d, own);
            if (clash) diag_error_rule(clash->at, "PUE0012: " STR_FMT "::" STR_FMT " has the name of " STR_FMT "'s own function in the match: rename the method, or the machine",
                STR_ARG(d->name), STR_ARG(own), STR_ARG(f->name));
            sm->run = (method){.name = own, .at = f->at, .owner = d, .returns = &t_void, .parsed = true};
            vec_push(l->machines, sm);
        }
    }
}

// Whether Unreal may have something of `d`'s, or of what it derives from, to call each frame. It's looked for in the text:
// one in an #if WITH_EDITOR isn't among the methods, and a comment that says it costs a call a frame and no more
static bool names_tick(const decl *d)
{
    for (; d && d->body; d = d->parent) {
        const char *const from = d->body[-1].s.ptr, *const end = cpp_past(d->body - 1)[-1].s.ptr;
        for (const char *p = from + 1; p < end; p++) {
            if (*p != 'T' || isalnum((unsigned char)p[-1]) || p[-1] == '_' || p[-1] == ':') continue; // Match::Tick is the match's
            int n = 0;
            while (p + n < end && (isalnum((unsigned char)p[n]) || p[n] == '_')) n++;
            const str word = {p, n};
            if (str_eq_c(word, "Tick") || str_eq_c(word, "TickActor") || str_eq_c(word, "TickComponent")) return true;
        }
    }
    return false;
}

static void pass(lowering *l, const unreal_game *game)
{
    const bool physics = l->physics;
    l->out = l->map = (sb){.line = 1};
    l->names = (sb){0};
    l->mapped = false;
    l->grew = l->taps_joined = l->taps_left = l->names_level = l->keeps = l->taps_shown = l->taps_hidden = false;
    l->host_migration = game->host_migration;
    l->level = game->level;
    l->levels.count = 0;
    l->streams.count = 0;
    l->taps.count = 0;
    l->any_methods.count = 0;
    settle_all_versions(l, false);
    put(l, (loc){0}, "// Generated from the project's simulated C++ by purr. Do not edit: edit the C++.");
    put(l, (loc){0}, "settings { title = \"%s\"; tickRate = %d; maxPlayers = %d; zUp = true; meter = 100;%s%s%s%s%s%s%s%s }", game->title, game->tick_rate, game->max_players,
        game->host_migration ? " hostMigration = true;" : "", game->owners_alone ? " propagateOwnership = false;" : "", game->timeout != 5 ? text(" timeout = %d;", game->timeout) : "",
        game->late_joiners ? text(" lateJoiners = LateJoiners.%s;", game->late_joiners) : game->late_join_limit != 20 ? text(" lateJoinLimit = %d;", game->late_join_limit) : "", game->max_rewind > 0 ? text(" maxRewind = %.6f;", (double)game->max_rewind) : "",
        game->prediction ? text(" prediction = Prediction.%s;", game->prediction) : "", game->prediction_range > 0 ? text(" predictionRange = %.6f;", (double)game->prediction_range) : "",
        game->late_inputs ? " earlyInputs = false;" : "");
    put(l, (loc){0}, "scene Main { }");
    put(l, (loc){0}, "");
    put_types(l);
    put_result(l);
    put_input(l);
    // Before every class: a system that waits for it would else be put after those written between them, which don't
    find_life_spans(l);
    find_falls(l);
    put_life_spans(l);
    put_kill_z(l);
    put_cuts(l);
    put_plains(l);
    put_tags(l);
    put_wheels_rescale(l);
    put_loose(l);
    put_level_loose(l);
    put_functions(l);
    for (int i = 0; i < l->prog.decls.count; i++) {
        const decl *d = l->prog.decls.items[i];
        if (!d->simulated || !d->used) continue;
        for (int k = 0; k < d->methods.count; k++)
            if (d->methods.items[k]->reached) lower_method(l, d->methods.items[k]);
        for (int k = 0; k < l->machines.count; k++)
            for (int n = 0; l->machines.items[k]->owner == d && n < l->machines.items[k]->run.versions.count; n++) put_state_machine(l, l->machines.items[k], l->machines.items[k]->run.versions.items[n]);
        for (int k = 0; k < d->methods.count; k++)
            if (d->methods.items[k]->mark == M_ON && d->methods.items[k]->local) put_heard(l, d, d->methods.items[k]);
        for (int k = 0; k < d->methods.count; k++)
            if (d->methods.items[k]->mark == M_VIEW_CALL) put_view_call(l, d, d->methods.items[k]);
        for (int k = 0; l->said && k < d->methods.count; k++) // For a Blueprint that calls one, which sends it
            if (d->methods.items[k]->mark == M_COMMAND && !d->methods.items[k]->local)
                sb_printf(&l->held, "command\t" STR_FMT "\t" STR_FMT "\t%s\n", STR_ARG(d->name), STR_ARG(d->methods.items[k]->name), d->methods.items[k]->with_sender ? "Sender" : "Nobody");
    }
    put_any_methods(l);
    put_scenes(l);
    put_physics(l);
    put_cars(l);
    put_avoidance(l);
    put_obstacles(l);
    put_links(l);
    put_chunks(l);
    put_animators(l);
    put_helpers(l);
    put_interfaces(l);
    put_cameras(l);
    put_visibility(l);
    put_levels(l);
    put_streams(l);
    for (int i = 0; l->said && i < l->prog.decls.count; i++) {
        const decl *d = l->prog.decls.items[i];
        if (d->meshes) sb_printf(&l->held, "mesh\t" STR_FMT "\n", STR_ARG(d->name));
        if (d->answers) sb_printf(&l->held, "answers\t" STR_FMT "\n", STR_ARG(d->name));
        if (hears_touches(d)) sb_printf(&l->held, "hears\t" STR_FMT "\n", STR_ARG(d->name));
        if (d->centers) sb_printf(&l->held, "centers\t" STR_FMT "\n", STR_ARG(d->name));
        if (d->floats) sb_printf(&l->held, "floats\t" STR_FMT "\n", STR_ARG(d->name));
        if (d->lives) sb_printf(&l->held, "life\t" STR_FMT "\n", STR_ARG(d->name));
        if (!d->made) continue;
        str chain = d->name;
        for (const decl *p = d->parent; p; p = p->parent) chain = str_from(text(STR_FMT " " STR_FMT, STR_ARG(p->name), STR_ARG(chain)));
        for (const decl *p = d; p; p = p->parent)
            for (int k = 0; k < p->fields.count; k++)
                for (const decl *c = is_part(&p->fields.items[k]) ? p->fields.items[k].type->of : NULL; c; c = c->parent)
                    if (!names_part(chain, c->name)) chain = str_from(text(STR_FMT " " STR_FMT, STR_ARG(chain), STR_ARG(c->name)));
        sb_printf(&l->held, "class\t" STR_FMT "\t" STR_FMT "\n", STR_ARG(d->name), STR_ARG(chain));
    }
    settle_all_versions(l, true);
    l->grew |= l->physics && !physics; // What was written before a body was reached may be otherwise with one
    for (int i = 0; l->said && i < l->prog.decls.count; i++) {
        const decl *d = l->prog.decls.items[i];
        if (d->simulated && d->body && !names_tick(d)) sb_printf(&l->held, "idle\t" STR_FMT "\n", STR_ARG(d->name));
    }
}

// Whether `d` derives from one named `root`, which the plugin's headers declare
static bool derives(const program *prog, const decl *d, const char *root)
{
    for (int depth = 0; d && depth < 64; depth++) {
        if (str_eq_c(d->base, root)) return true;
        d = d->base.len ? cpp_find(prog, d->base) : NULL;
    }
    return false;
}

// What a class's UPROPERTYs and UFUNCTIONs say, its fields' types known: Unreal's own replication, which has no part in a match, and which of its
// fields say where something is
static void check_specifiers(const decl *d)
{
    const char *const says = "PUE0020: " STR_FMT " is Unreal's own replication, which carries nothing of a match";
    const field *const lists[] = {d->fields.items, d->plain.items};
    const int counts[] = {d->fields.count, d->plain.count};
    for (int l = 0; l < 2; l++)
        for (int i = 0; i < counts[l]; i++) {
            const field *f = &lists[l][i];
            const tok *r = d->simulated ? f->replicated : NULL;
            if (r) {
                diag_error_rule(r->at, says, STR_ARG(r->s));
                if (str_eq_c(r->s, "Replicated")) diag_note("take it off: every machine has " STR_FMT " by itself, as it's a UPROPERTY of a simulated class", STR_ARG(f->name));
                else diag_note("take it off, and mark the method that hears it: ON_CHANGED(" STR_FMT ", Local, Verified) UFUNCTION() void " STR_FMT "();", STR_ARG(f->name),
                    STR_ARG(tok_is(r + 1, "=") && r[2].kind == T_NAME ? r[2].s : f->name));
            }
            if (!f->smooth) continue;
            if (!d->simulated) {
                diag_error_rule(f->smooth_at, "PUE0011: %s goes on a UPROPERTY of a simulated class, and " STR_FMT " isn't one", f->smooth, STR_ARG(d->name));
                diag_note("it has a wrong guess of where something is eased out on the screen: remove meta = (%s) from " STR_FMT, f->smooth, STR_ARG(f->name));
                continue;
            }
            const type_kind k = f->type->kind;
            const bool turns = f->smooth[0] == 'R';
            if (turns ? k == K_QUAT : k == K_VEC3 || k == K_VEC2 || k == K_FLOAT || k == K_DOUBLE) continue;
            diag_error_rule(f->smooth_at, turns ? "PUE0011: Rotation goes on an FQuat, and " STR_FMT " isn't one" : "PUE0011: Position goes on an FVector, an FVector2D or a float, and " STR_FMT " is none",
                STR_ARG(f->name));
            if (turns) diag_note("keep it as one: UPROPERTY(meta = (Rotation)) FQuat " STR_FMT " = FQuat::Identity;, and " STR_FMT " = FRotator(0, Degrees, 0).Quaternion();", STR_ARG(f->name), STR_ARG(f->name));
            else diag_note("remove meta = (Position) from " STR_FMT, STR_ARG(f->name));
        }
    for (int i = 0; d->simulated && i < d->methods.count; i++) {
        const method *m = d->methods.items[i];
        const tok *r = m->replicated;
        if (!r) continue;
        diag_error_rule(r->at, says, STR_ARG(r->s));
        if (str_eq_c(r->s, "Server")) diag_note("write COMMAND(WithSender) or COMMAND(WithOwnership) in its place, and send it with SendCommand<&" STR_FMT "::" STR_FMT ">(...)", STR_ARG(d->name), STR_ARG(m->name));
        else diag_note("write VIEW_CALL() UFUNCTION() in its place: simulated code calls it, and each machine runs it after the tick");
    }
}

// An entity has one component of a type, so an Actor has one USimulatedComponent of a class, and of what it derives from
static void two_parts(const decl *d)
{
    for (int i = 0; d->simulated && i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (!is_part(f)) continue;
        bool first = true;
        for (const decl *c = d; c; c = c->parent)
            for (int k = 0; k < c->fields.count && (c != d || k < i); k++) {
                const field *o = &c->fields.items[k];
                if (!first || !is_part(o) || (!is_a(f->type->of, o->type->of) && !is_a(o->type->of, f->type->of))) continue;
                first = false;
                diag_error_rule(f->at, "PUE0004: " STR_FMT " has two " STR_FMT " components, " STR_FMT " and " STR_FMT ", and an Actor of the match has one of a class",
                    STR_ARG(d->name), STR_ARG(o->type->of->name), STR_ARG(o->name), STR_ARG(f->name));
                diag_note("keep them in a TArray of a USTRUCT in one component");
            }
    }
}

// ---------------------------------------------------------------------------
// What this machine runs, which the match undoes the writes of

// What the plugin writes a Blueprint's Event Tick and its other events of this machine's as (PurrGraphShown.cpp)
static const char event_graph[] = "PurrEventGraph";

typedef struct shown {
    str name;
    const decl *of; // The simulated class it points at, or a wheel's, NULL for what only hides a field
} shown;
typedef VEC(shown) shown_names;

static bool assigns(const tok *t)
{
    static const char *const with[] = {"=", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>=", "++", "--"};
    for (size_t i = 0; i < sizeof with / sizeof *with; i++)
        if (tok_is(t, with[i])) return true;
    return false;
}

// What Unreal calls on this machine, of an Actor's or a component's, beside what else the class overrides of its own:
// an override the match calls, as an interface's method, is the match's
static bool unreal_runs(const method *m)
{
    static const char *const unreals[] = {"Tick", "TickComponent", "BeginPlay", "SetupPlayerInputComponent", "NotifyActorBeginOverlap", "NotifyHit", event_graph};
    for (size_t i = 0; !m->mark && i < sizeof unreals / sizeof *unreals; i++)
        if (str_eq_c(m->name, unreals[i])) return true;
    return !m->mark && m->overrides && !m->over && !m->reached;
}

// A look at what a helper changes, which says nothing: the first it finds is kept here in place of an error
static struct {
    bool on;
    loc at;
    const char *what; // "Gold", NULL where it's nothing to name
    method *shows;    // The helper that's looked at
    // What it asks that only simulated code can, and changes nothing by: a timer of the match's. In one that has what's this
    // machine's too, that line is what's wrong
    loc asks_at;
    const char *asks;
} probe;

// ...and what it has of this machine's. `bare`: a field with no UPROPERTY. `by`: the helper it calls that does
static void showed(const loc at, const str name, const bool bare, const method *by)
{
    if (!probe.on || probe.shows->shows_at.line) return;
    probe.shows->shows_at = at;
    probe.shows->shows = name;
    probe.shows->shows_bare = bare;
    probe.shows->shows_by = by;
}

static bool probed_ask(const loc at, const char *what)
{
    if (probe.on && !probe.asks_at.line) {
        probe.asks_at = at;
        probe.asks = what;
    }
    return probe.on;
}

static bool probed(const loc at, const char *what)
{
    if (probe.on && !probe.at.line) {
        probe.at = at;
        probe.what = what;
    }
    return probe.on;
}

// Where a change of the match's that `m` can't make goes: `write` is what to write there, and `more` what else to say
static void say_where(const method *m, const char *write, const char *more)
{
    static const struct {
        const char *name, *mark;
    } lives[] = {{"BeginPlay", "Spawned"}, {"PostInitializeComponents", "Spawned"}, {"InitializeComponent", "Spawned"}, {"EndPlay", "Destroyed"}, {"Destroyed", "Destroyed"}, {"BeginDestroy", "Destroyed"}};
    for (size_t i = 0; i < sizeof lives / sizeof *lives; i++) {
        if (!str_eq_c(m->name, lives[i].name)) continue;
        diag_note("write %s in an ON(%s) method%s", write, lives[i].mark, more);
        return;
    }
    diag_note("write %s in a SIMULATE or ON method, or in a COMMAND method this sends with SendCommand%s", write, more);
}

static void say_undone(const loc at, const method *m, const char *what, const str name)
{
    if (probed(at, text(STR_FMT, STR_ARG(name)))) return;
    diag_error_rule(at, "PUE0006: " STR_FMT " is this machine's, and %s the match's, which writes over this", STR_ARG(m->name), text(what, STR_ARG(name)));
    say_where(m, "it", "");
}

static void say_nothing(const method *m, const tok *name, const char *what)
{
    if (probed(name->at, text(strcmp(what, "wheel") == 0 ? "a %s" : "its %s", what))) return;
    diag_error_rule(name->at, "PUE0006: " STR_FMT " changes the match's %s, and " STR_FMT " is this machine's: it does nothing here", STR_ARG(name->s), what, STR_ARG(m->name));
    say_where(m, "it", "");
}

// Body->AddForce(...) or Animator->SetFloat(...) there
static void check_shown_call(const lowering *l, const method *m, const type_kind on, const tok *name)
{
    static const char *const changes[] = {"Set", "Add", "Wake", "Put", "Clear"};
    if (!tok_is(name + 1, "(")) return;
    bool does = false;
    for (size_t i = 0; on == K_BODY && i < sizeof changes / sizeof *changes; i++) does |= str_starts_with_c(name->s, changes[i]);
    decl *const d = on == K_ANIMATOR ? cpp_find(&l->prog, str_from("UPurrAnimatorComponent")) : NULL;
    if (d) cpp_parse_decl((program *)(uintptr_t)&l->prog, d);
    const method *called = d ? cpp_method(d, name->s) : NULL;
    if (does || (called && !called->constant)) say_nothing(m, name, on == K_BODY ? "body" : "animator");
}

// FrontLeft->SetSteerAngle(...) or FrontLeft->WheelRadius = ... there, `name` what's after the arrow
static void check_shown_wheel(const method *m, const tok *name)
{
    const tok *next = name + 1;
    bool changes = false;
    for (size_t i = 0; tok_is(next, "(") && i < sizeof wheel_writes / sizeof *wheel_writes; i++) changes |= str_eq_c(name->s, wheel_writes[i].name);
    for (size_t i = 0; tok_is(next, "(") && i < sizeof wheel_more / sizeof *wheel_more; i++)
        changes |= str_eq_c(name->s, wheel_more[i]) && (wheel_more[i][0] == 'S' || wheel_more[i][0] == 'C');
    if (changes) say_nothing(m, name, "wheel");
    const char *setter = wheel_setter(name->s);
    if (changes || !setter) return;
    while (tok_is(next, ".") && next[1].kind == T_NAME) next += 2; // FrontLeft->ForwardFriction.Stiffness = 2
    if (!assigns(next) && !tok_is(name - 2, "++") && !tok_is(name - 2, "--")) return;
    if (probed(name->at, "a wheel")) return;
    diag_error_rule(name->at, "PUE0006: " STR_FMT " is what the match made its wheel with, and " STR_FMT " is this machine's: this changes nothing", STR_ARG(name->s), STR_ARG(m->name));
    say_where(m, text("%s(...)", setter), "");
}

// Box->bDynamicObstacle = false, Modifier->SetAreaClass(...) there, `name` what's after the arrow: this machine's NavMesh
// alone hears of it, and the match finds its paths over its own
static void check_shown_cut(const lowering *l, const method *m, const tok *name)
{
    const tok *const next = name + 1;
    if (l->navigates && sets_cut(name->s, tok_is(next, "(")) && (tok_is(next, "(") || assigns(next))) say_nothing(m, name, "obstacle");
}

// Gate->SetSmartLinkEnabled(false) there, or Link->SetEnabled(false) of a smart link itself
static void check_shown_link(const lowering *l, const method *m, const type *t, const tok *name)
{
    if (l->links && tok_is(name + 1, "(") && switches_smart(name->s, t && is_proxy(l, t))) say_nothing(m, name, "smart link");
}

// ...of a component that simulated code names nowhere, or of a level's Nav Modifier Volume
static void check_shown_cuts_of(const lowering *l, const method *m, const type *t, const tok *name)
{
    if (is_proxy(l, t) || is_smart(t)) check_shown_link(l, m, t, name);
    if (t->kind == K_OBJECT && (is_collider(t) || is_modifier(t))) check_shown_cut(l, m, name);
    if (!l->navigates || !t->plain || !str_eq_c(t->name, "ANavModifierVolume") || !tok_is(name + 1, "(") || !str_eq_c(name->s, "SetAreaClass") || probed(name->at, "a Nav Modifier Volume")) return;
    diag_error_rule(name->at, "PUE0006: SetAreaClass changes this machine's NavMesh alone, and the match finds its paths over its own: it does nothing there");
    diag_note("%s", volume_instead);
}

// Errors where a method Unreal runs, or one that it calls, changes what is the match's. Its body may be any C++, so it's
// looked at a token at a time, and what can't be told is let be
static void check_shown(const lowering *l, method *m);
static void check_mixed(const lowering *l, method *m);

// Hinge->SetAngularOrientationTarget(...) there: the match's, which this machine only shows. What it reads of one is what
// Unreal's own physics has, which holds none of the match's Actors
static void check_shown_constraint(const method *m, const tok *name)
{
    static const char *const reads[] = {"GetCurrentTwist", "GetCurrentSwing1", "GetCurrentSwing2", "GetConstraintForce", "IsBroken"};
    for (size_t i = 0; tok_is(name + 1, "(") && i < sizeof reads / sizeof *reads; i++) {
        if (!str_eq_c(name->s, reads[i])) continue;
        if (probed_ask(name->at, "what holds it")) return;
        diag_error_rule(name->at, "PUE0006: " STR_FMT " gives this machine nothing in " STR_FMT ": the match holds the two, and Unreal's own physics doesn't", STR_ARG(name->s), STR_ARG(m->name));
        diag_note("keep it in a UPROPERTY in a SIMULATE method, Swung = Hinge->" STR_FMT "(%s);, and read that here", STR_ARG(name->s), i == 3 ? "Force, Torque" : "");
        return;
    }
    if (str_eq_c(name->s, "OnConstraintBroken")) {
        if (probed_ask(name->at, "what holds it")) return;
        diag_error_rule(name->at, "PUE0006: OnConstraintBroken is never called in " STR_FMT ": the match holds the two, and Unreal's own physics doesn't", STR_ARG(m->name));
        diag_note("write a method of the Actor's marked ON(ConstraintBroken, Local), which this machine hears it by, or ON(ConstraintBroken) for the match to");
        return;
    }
    bool changes = false;
    for (size_t i = 0; i < sizeof constraint_writes / sizeof *constraint_writes; i++) changes |= str_eq_c(name->s, constraint_writes[i].name);
    if (tok_is(name + 1, "(") && (changes || str_eq_c(name->s, "SetConstrainedComponents") || str_eq_c(name->s, "BreakConstraint"))) say_nothing(m, name, "Physics Constraint");
}

// A method of a simulated class's that this machine's code calls, or has a timer or a delegate call
// Whether a method changes the match, in any class's own
static bool changes_any(const lowering *l, const method *m)
{
    bool changes = m->reached && changes_match(does(l, m));
    const methods over = overriders(l, m, m->owner);
    for (int i = 0; i < over.count; i++) changes |= over.items[i]->reached && changes_match(does(l, over.items[i]));
    return changes;
}

// What `m`, a helper, changes of the match, itself or by a helper it calls. False for nothing of it
static bool changes_here(const lowering *l, method *m)
{
    if (!m->changes_looked) {
        m->changes_looked = true;
        const bool in = probe.on, shown = m->shown;
        const loc at = probe.at, asks_at = probe.asks_at;
        const char *const what = probe.what, *const asks = probe.asks;
        method *const shows = probe.shows;
        probe.asks_at = (loc){0};
        probe.on = true;
        probe.shows = m;
        probe.at = (loc){0};
        m->shown = false;
        check_shown(l, m);
        m->shown = shown;
        const bool only_asks = !probe.at.line && !m->shows_at.line;
        m->changes_at = only_asks ? probe.asks_at : probe.at;
        m->changes_what = only_asks ? probe.asks : probe.what;
        probe.on = in;
        probe.at = at;
        probe.what = what;
        probe.shows = shows;
        probe.asks_at = asks_at;
        probe.asks = asks;
    }
    return m->changes_at.line;
}

static bool is_helper(const method *m) { return !m->mark && !m->tree && !unreal_runs(m); }

static void check_shown_method(const lowering *l, const method *m, const loc at, method *called)
{
    if (called->mark == M_COMMAND && !called->local) {
        if (m && str_eq_c(m->name, event_graph)) return; // A call of a Blueprint's sends it
        if (probed(at, text("by " STR_FMT, STR_ARG(called->name)))) return;
        diag_error_rule(at, "PUE0006: " STR_FMT " is a COMMAND, which the match runs: called from " STR_FMT " it does nothing that lasts", STR_ARG(called->name), STR_ARG(m->name));
        diag_note("send it: SendCommand<&" STR_FMT "::" STR_FMT ">(...)", STR_ARG(called->owner->name), STR_ARG(called->name));
        return;
    }
    if (called->mark == M_VIEW_CALL) { // A plain call here: it plays now
        if (!probe.on) check_shown(l, called);
        return;
    }
    if (called->local) showed(at, called->name, false, NULL);
    if (called->mark && !called->local && called->mark != M_PREDICT) {
        say_undone(at, m, STR_FMT " is", called->name);
        return;
    }
    // The class the pointer is to may be any of them
    const methods over = overriders(l, called, called->owner);
    bool changes = changes_any(l, called), mixed = false;
    const method *by = NULL;
    for (int i = -1; i < over.count; i++) {
        method *const one = i < 0 ? called : over.items[i];
        if (one->local) continue;
        const bool here = changes_here(l, one);
        if (!here && !changes && one->shows_at.line) showed(at, one->name, false, one);
        if (!here) continue;
        if (!by) by = one;
        changes = true;
        mixed |= !one->reached && is_helper(one) && one->shows_at.line;
    }
    if (changes && probe.on) {
        probed(at, by && by->changes_what ? by->changes_what : text("by " STR_FMT, STR_ARG(called->name)));
        return;
    }
    if (mixed) { // Which is what's wrong, whoever calls it
        for (int i = -1; i < over.count; i++) check_mixed(l, i < 0 ? called : over.items[i]);
        return;
    }
    if (changes) {
        const char *const what = text(by && by->changes_what ? "what " STR_FMT " changes (%s) is" : "what " STR_FMT " changes is", STR_ARG(called->name), by ? by->changes_what : "");
        diag_error_rule(at, "PUE0006: " STR_FMT " is this machine's, and %s the match's, which writes over this", STR_ARG(m->name), what);
        say_where(m, "it", "");
        return;
    }
    for (int i = -1; i < over.count && !probe.on; i++)
        if (!(i < 0 ? called : over.items[i])->reached) check_shown(l, i < 0 ? called : over.items[i]);
}

// A handle of the match's own timers, in this machine's code: Unreal's timer manager there has no timer of its
static void say_match_timer(const loc at, const method *m, const str name)
{
    if (probed_ask(at, text(STR_FMT, STR_ARG(name)))) return;
    diag_error_rule(at, "PUE0006: " STR_FMT " names a timer of the match's, and " STR_FMT " is this machine's, whose own timers it isn't among", STR_ARG(name), STR_ARG(m->name));
    diag_note("to show how long is left, keep it where the match sets it: UPROPERTY() float " STR_FMT "Left = 0, and " STR_FMT "Left = GetWorldTimerManager().GetTimerRemaining(" STR_FMT ") in a "
        "SIMULATE method. For a timer of this machine's own, write an FTimerHandle of its own", STR_ARG(name), STR_ARG(name), STR_ARG(name));
}

// Destroy(), and how long the Actor lasts
static void check_shown_end(const method *m, const tok *name)
{
    if (probe.on && (str_eq_c(name->s, "Destroy") || str_eq_c(name->s, "SetLifeSpan") || str_eq_c(name->s, "GetLifeSpan"))) {
        if (str_eq_c(name->s, "GetLifeSpan")) probed_ask(name->at, "how long it lasts");
        else probed(name->at, "how long it lasts");
        return;
    }
    if (str_eq_c(name->s, "Destroy") || str_eq_c(name->s, "SetLifeSpan")) {
        diag_error_rule(name->at, "PUE0006: when an Actor of the match's ends is the match's to say, and " STR_FMT " is this machine's", STR_ARG(m->name));
        say_where(m, text(STR_FMT "(%s)", STR_ARG(name->s), str_eq_c(name->s, "Destroy") ? "" : "2"), "");
    } else if (str_eq_c(name->s, "GetLifeSpan")) {
        diag_error_rule(name->at, "PUE0006: the match counts how long an Actor lasts, and " STR_FMT " is this machine's: GetLifeSpan is 0 here", STR_ARG(m->name));
        diag_note("to show it, keep it where the match counts it: UPROPERTY() float LifeLeft = 0, and LifeLeft = GetLifeSpan() in a SIMULATE method");
    }
}

// SetActorEnableCollision(false), whose collision is the match's, and what Unreal's own replication would do
static void say_stops(const method *m, const tok *name)
{
    if (str_starts_with_c(name->s, "SetReplicate")) {
        if (probe.on) return;
        diag_error_rule(name->at, "PUE0020: " STR_FMT " is Unreal's own replication, which carries nothing of a match", STR_ARG(name->s));
        diag_note("take it off: every machine has the match by itself");
        return;
    }
    if (probed(name->at, "whether something meets it")) return;
    diag_error_rule(name->at, "PUE0006: whether something meets the Actor is the match's, and " STR_FMT " is this machine's", STR_ARG(m->name));
    say_where(m, text(STR_FMT "(...)", STR_ARG(name->s)), "");
}

// UGameplayStatics::OpenLevel(...) there, or a level streamed: this machine's alone, which Unity and Godot refuse in a view too
static void check_shown_level(const method *m, const tok *name)
{
    static const char *const loads[] = {"OpenLevel", "OpenLevelBySoftObjectPtr", "LoadStreamLevel", "LoadStreamLevelBySoftObjectPtr", "UnloadStreamLevel", "UnloadStreamLevelBySoftObjectPtr"};
    bool is = false;
    for (size_t i = 0; tok_is(name + 1, "(") && i < sizeof loads / sizeof *loads; i++) is |= str_eq_c(name->s, loads[i]);
    if (!is) return;
    if (probed(name->at, "which levels the match is in")) return;
    const bool opens = str_starts_with_c(name->s, "Open");
    diag_error_rule(name->at, "PUE0006: " STR_FMT " is this machine's, and which levels the match is in is the match's: %s", STR_ARG(m->name),
        opens ? "this would take this machine alone out of it" : "this would do it on this machine alone");
    say_where(m, "it",
        opens ? ". To leave the match, as for a menu, call it from what isn't simulated: a widget, the Player Controller or the Game Mode"
              : ". For a level with nothing of the match's in it, call it from an Actor that isn't simulated");
}

// Tags.Add(TEXT("Boss")) there, of a tag the match's code asks for: its bool in the match says what the Actor has. One it
// never asks for is this machine's own
static void check_shown_tag(const lowering *l, const method *m, const tok *name)
{
    if (!str_eq_c(name->s, "Tags") || !tok_is(name + 1, ".") || !changes_container(name[2].s) || !tok_is(name + 3, "(")) return;
    const tok *said = name + 4;
    while (tok_is(said, "TEXT") || tok_is(said, "FName") || tok_is(said, "(")) said++;
    for (int i = 0; said->kind == T_STRING && i < l->tags.count; i++) {
        const char *is = l->tags.items[i].literal + 1;
        const char *asks = in_small(made(text("\"" STR_FMT "\"", STR_ARG(said->s)), &t_name));
        if (strcmp(in_small(made((char *)(uintptr_t)(is - 1), &t_name)), asks) == 0) say_undone(name->at, m, "the tag " STR_FMT ", which simulated code asks for, is", said->s);
    }
}

static void check_shown(const lowering *l, method *m)
{
    static const char *const places[] = {"SetActorLocation", "SetActorRotation", "SetActorLocationAndRotation", "SetActorScale3D", "SetActorTransform", "AddActorWorldOffset",
        "AddActorLocalOffset", "AddActorWorldRotation", "AddActorLocalRotation", "AddActorWorldTransform", "AddActorWorldTransformKeepScale", "AddActorLocalTransform", "SetActorRelativeLocation",
        "SetActorRelativeRotation", "SetActorRelativeTransform", "SetActorRelativeScale3D", "TeleportTo", "AttachToActor", "DetachFromActor"};
    static const char *const stops[] = {"SetActorEnableCollision", "SetReplicates", "SetReplicateMovement"};
    if (m->shown || !m->from) return;
    m->shown = !probe.on;
    const tok *const end = cpp_past(m->from);
    VEC(shown) own = {0};
    for (int i = 0; i < m->params.count; i++) {
        const type *t = m->params.items[i].type;
        vec_push(own, ((shown){m->params.items[i].name, t && t->kind == K_OBJECT && !t->plain && t->of && points_at(t->of) ? t->of : NULL}));
    }
    for (const tok *t = m->from + 1; t < end; t++) { // A local hides the field of its name
        if (t->kind != T_NAME || (t[-1].kind != T_NAME && !tok_is(t - 1, "*") && !tok_is(t - 1, "&") && !tok_is(t - 1, ">"))) continue;
        if (tok_is(t - 1, "return") || tok_is(t - 1, "else") || tok_is(t - 1, "do") || tok_is(t - 1, "case")) continue;
        if (!tok_is(t + 1, "=") && !tok_is(t + 1, ";") && !tok_is(t + 1, ":") && !tok_is(t + 1, "{") && !tok_is(t + 1, "(") && !tok_is(t + 1, ",") && !tok_is(t + 1, ")")) continue;
        const decl *d = tok_is(t - 1, "*") && t[-2].kind == T_NAME ? cpp_find(&l->prog, t[-2].s) : NULL;
        vec_push(own, ((shown){t->s, d && points_at(d) ? d : NULL}));
    }
    for (const tok *t = m->from + 1; t < end; t++) {
        if (tok_is(t, "[") && t[-1].kind != T_NAME && !tok_is(t - 1, "]") && !tok_is(t - 1, ")")) { // A lambda's captures
            const tok *const close = cpp_past(t) - 1;
            for (; t < close; t++) // [List = Bag.Items] is a List of its own
                if (t->kind == T_NAME && tok_is(t + 1, "=")) vec_push(own, ((shown){t->s, NULL}));
            continue;
        }
        if (t->kind != T_NAME) continue;
        if (tok_is(t - 1, "::") && t[-2].kind == T_NAME && tok_is(t - 3, "&") && !tok_is(t - 4, "<")) { // &AGun::Reloaded, for a timer or a delegate. SendCommand<&AGun::Ask> sends it
            const decl *d = str_eq_c(t[-2].s, "ThisClass") ? m->owner : cpp_find(&l->prog, t[-2].s);
            method *called = d && d->simulated ? method_of(d, t->s) : NULL;
            if (called) check_shown_method(l, m, t->at, called);
        }
        if (tok_is(t - 1, "::") && str_eq_c(t[-2].s, "UGameplayStatics")) check_shown_level(m, t);
        if (probe.on && tok_is(t - 1, "::") && tok_is(t + 1, "(")) {
            if ((str_eq_c(t[-2].s, "UGameplayStatics") && (str_starts_with_c(t->s, "Play") || str_starts_with_c(t->s, "Spawn"))) || str_eq_c(t[-2].s, "UNiagaraFunctionLibrary"))
                showed(t[-2].at, str_from(text(STR_FMT "::" STR_FMT, STR_ARG(t[-2].s), STR_ARG(t->s))), false, NULL);
        }
        if (tok_is(t - 1, "::") && t[-2].kind == T_NAME && str_starts_with_c(t->s, "Execute_")) { // IOpens::Execute_Open(Lock)
            const decl *d = cpp_find(&l->prog, t[-2].s);
            method *called = d && d->face ? method_of(d, (str){t->s.ptr + 8, t->s.len - 8}) : NULL;
            if (called) check_shown_method(l, m, t->at, called);
        }
        const bool on_this = tok_is(t - 1, "->") && tok_is(t - 2, "this");
        if (!on_this && (tok_is(t - 1, ".") || tok_is(t - 1, "->") || tok_is(t - 1, "::"))) continue;
        const bool before = !on_this && (tok_is(t - 1, "++") || tok_is(t - 1, "--")) && t[-2].kind != T_NAME && !tok_is(t - 2, "]") && !tok_is(t - 2, ")");
        const decl *in = m->owner; // The class `name` is looked for in
        const tok *name = t;
        bool hidden = false;
        for (int i = own.count - 1; !on_this && i >= 0 && !hidden; i--)
            if (str_eq(own.items[i].name, t->s)) {
                hidden = true;
                in = own.items[i].of && tok_is(t + 1, "->") && t[2].kind == T_NAME ? own.items[i].of : NULL;
                name = t + 2;
            }
        while (in) {
            const tok *next = name + 1;
            if (in->wheel) {
                check_shown_wheel(m, name);
                break;
            }
            if (in->constraint) {
                if (in->used) check_shown_constraint(m, name);
                break;
            }
            if (in->scene) { // One its Tick moves is seen where the match hasn't it
                const struct placing *const p = tok_is(next, "(") ? placing_of(name->s) : NULL;
                if (!p && tok_is(next, "(")) showed(name->at, name->s, false, NULL);
                if (in->used && p && p->how == TAKES && !probed(name->at, "where a component is")) {
                    diag_error_rule(name->at, "PUE0006: " STR_FMT " moves a component on this machine alone, and " STR_FMT " is this machine's: the match asks where that component is, and has it where it was", STR_ARG(name->s), STR_ARG(m->name));
                    say_where(m, "it", ". To move only what's seen, attach another component to this one and move that");
                }
                break;
            }
            if (in->collider) {
                bool known = !tok_is(next, "(") || sizes_one(name->s) || !collider_shows(name->s);
                for (size_t i = 0; i < sizeof collider_calls / sizeof *collider_calls; i++) known |= str_eq_c(name->s, collider_calls[i]);
                known |= is_cutting(name->s);
                if (!known) showed(name->at, name->s, false, NULL);
                if (in->used && (str_starts_with_c(name->s, "SetCollisionEnabled") || (l->sets_overlaps && str_eq_c(name->s, "SetGenerateOverlapEvents")) || (l->sizes && sizes_one(name->s)))) say_nothing(m, name, "collision");
                check_shown_cut(l, m, name);
                break;
            }
            if (in->modifier) {
                check_shown_cut(l, m, name);
                break;
            }
            if (in->smart) {
                check_shown_link(l, m, NULL, name);
                break;
            }
            const field *f = field_of(in, name->s, NULL);
            if (!f) {
                method *called = tok_is(next, "(") ? method_of(in, name->s) : NULL;
                if (called) check_shown_method(l, m, name->at, called);
                for (size_t i = 0; !called && !in->component && tok_is(next, "(") && i < sizeof places / sizeof *places; i++)
                    if (str_eq_c(name->s, places[i])) {
                        if (!probed(name->at, "its place")) say_undone(name->at, m, "the Actor's place (" STR_FMT ") is", name->s);
                    }
                for (size_t i = 0; !called && !in->component && tok_is(next, "(") && i < sizeof stops / sizeof *stops; i++)
                    if (str_eq_c(name->s, stops[i])) say_stops(m, name);
                if (!called && !in->component && tok_is(next, "(")) check_shown_end(m, name);
                if (!in->component) check_shown_tag(l, m, name);
                if (!called && plain_of(in, name->s)) showed(name->at, name->s, true, NULL);
                if (!called && tok_is(next, "(") && (str_eq_c(name->s, "SetActorHiddenInGame") || str_starts_with_c(name->s, "DrawDebug"))) showed(name->at, name->s, false, NULL);
                break;
            }
            if ((f->type->kind == K_BODY || f->type->kind == K_ANIMATOR) && tok_is(next, "->") && next[1].kind == T_NAME) check_shown_call(l, m, f->type->kind, next + 1);
            if (f->type->kind == K_TIMER) {
                if (f->timed) say_match_timer(name->at, m, f->name);
                break;
            }
            if (f->constant || unheld(f->type) || unasked(f) || (f->type->kind == K_OBJECT && (!f->type->of || !points_at(f->type->of)))) {
                if (tok_is(next, "->") && next[1].kind == T_NAME) check_shown_cuts_of(l, m, f->type, next + 1);
                if ((f->type->kind == K_OBJECT || unreals(f->type)) && tok_is(next, "->")) showed(name->at, f->name, false, NULL);
                break;
            }
            const type *is = f->type;
            while (tok_is(next, "[")) {
                next = cpp_past(next);
                is = is->kind == K_LIST || is->kind == K_MAP ? is->item : &bad;
            }
            if (is->kind == K_OBJECT && is->of && points_at(is->of) && tok_is(next, "->") && next[1].kind == T_NAME) {
                if (is_proxy(l, is)) check_shown_link(l, m, is, next + 1);
                in = is->of;
                name = next + 1;
                continue;
            }
            bool changed = tok_is(name - 1, "(") && is->kind == K_LIST && tok_is(name - 3, "::") && tok_is(name - 4, "Algo") // Algo::Sort(Books)
                && (tok_is(name - 2, "Sort") || tok_is(name - 2, "SortBy") || tok_is(name - 2, "StableSort") || tok_is(name - 2, "StableSortBy") || tok_is(name - 2, "Reverse"));
            while (tok_is(next, ".") && next[1].kind == T_NAME) {
                changed |= tok_is(next + 2, "(") && (is->kind == K_LIST || is->kind == K_MAP || is->kind == K_SET) && changes_container(next[1].s);
                if (is->kind == K_STRUCT && is->of) cpp_parse_decl((program *)(uintptr_t)&l->prog, (decl *)(uintptr_t)is->of);
                const method *const does = tok_is(next + 2, "(") && is->kind == K_STRUCT && is->of && is->of->purr ? cpp_method(is->of, next[1].s) : NULL; // Mask.SetGroup(1)
                changed |= does && !does->constant && !does->is_static && !does->instead;
                const field *part = is->kind == K_STRUCT && is->of ? field_of(is->of, next[1].s, NULL) : NULL;
                is = part ? part->type : &bad;
                next += 2;
                while (tok_is(next, "[")) {
                    next = cpp_past(next);
                    is = is->kind == K_LIST || is->kind == K_MAP ? is->item : &bad;
                }
            }
            if (is->kind == K_TIMER) say_match_timer(name->at, m, f->name);
            else if ((changed || before || assigns(next)) && !is_part(f)) say_undone(name->at, m, STR_FMT " is", f->name);
            break;
        }
    }
}

// What the editor runs, or Unreal before there is a match, sets the values the Actor starts with
static bool sets_starts(const method *m)
{
    static const char *const starts[] = {"OnConstruction", "PostInitProperties", "PostLoad", "PostActorCreated", "PostDuplicate", "PostEditImport", "PostEditUndo", "PostEditMove",
        "PostEditChangeProperty", "PostEditChangeChainProperty", "PreSave", "Serialize", "OnRegister", "OnComponentCreated"};
    for (size_t i = 0; i < sizeof starts / sizeof *starts; i++)
        if (str_eq_c(m->name, starts[i])) return true;
    return m->edits;
}

// ...and so does what it calls of `of`'s. `m` is a constructor too, which is no method of its class's
static void pass_starts(const lowering *l, const decl *of, const method *m)
{
    const tok *const end = cpp_past(m->from);
    for (const tok *t = m->sets ? m->sets : m->from + 1; t < end; t++) {
        if (t->kind == T_NAME && tok_is(t - 1, "::") && t[-2].kind == T_NAME && tok_is(t - 3, "&") && !tok_is(t - 4, "<")) { // OnComponentHit.AddDynamic(this, &AGun::Struck)
            const decl *d = str_eq_c(t[-2].s, "ThisClass") ? of : cpp_find(&l->prog, t[-2].s);
            method *heard = d && d->simulated ? method_of(d, t->s) : NULL;
            if (heard && !heard->mark) check_shown_method(l, m, t->at, heard);
            continue;
        }
        if (t->kind != T_NAME || !tok_is(t + 1, "(") || tok_is(t - 1, ".") || tok_is(t - 1, "::") || (tok_is(t - 1, "->") && !tok_is(t - 2, "this"))) continue;
        method *called = method_of(of, t->s);
        if (!called || called->mark || called->reached || called->shown || !called->from) continue;
        called->shown = true;
        pass_starts(l, called->owner, called);
    }
}

static void pass_constructors(const lowering *l, const decl *d)
{
    for (int i = 0; i < d->constructs.count; i++) pass_starts(l, d, d->constructs.items[i]);
    const namesakes *const has = cpp_named(&l->prog, d->name);
    for (int i = 0; i < has->bodies.count; i++) { // AHero::AHero() { ... }
        const method *b = has->bodies.items[i];
        if (str_eq(b->name, d->name)) pass_starts(l, d, b);
    }
}

// One that has what's this machine's and changes the match, which no caller makes right
static void check_mixed(const lowering *l, method *m)
{
    if (!m->said_mixed && !m->shown && m->from && !m->reached && is_helper(m) && changes_here(l, m) && m->shows_at.line) say_mixed(m);
}

// Code of a class that isn't simulated, a widget's or a Player Controller's, from `t` to `end`, which calls a method that
// changes the match. Its types are read off its tokens: the class may be any C++
static void check_outside(const lowering *l, const method *m, const tok *t, const tok *end, shown_names *own)
{
    for (; t < end; t++) {
        if (t->kind != T_NAME) continue;
        const decl *d = cpp_find(&l->prog, t->s);
        const tok *after = t + 1;
        if (tok_is(t - 1, "Cast") || (tok_is(t - 1, "<") && tok_is(t - 2, "Cast"))) after = tok_is(after, ">") && tok_is(after + 1, "(") ? cpp_past(after + 1) : after;
        else {
            while (tok_is(after, "*") || tok_is(after, "&") || tok_is(after, ">") || tok_is(after, "const")) after++;
            // APurse* Purse, TObjectPtr<APurse> Purse, and another's Purse that hides one
            if (after > t && after->kind == T_NAME && !tok_is(t, "return") && (tok_is(after + 1, ";") || tok_is(after + 1, "=") || tok_is(after + 1, ",") || tok_is(after + 1, ")") || tok_is(after + 1, "{") || tok_is(after + 1, ":")) && !tok_is(t, "auto"))
                vec_push(*own, ((shown){after->s, d && d->simulated && after > t + 1 ? d : NULL}));
            if (tok_is(t, "auto") && after->kind == T_NAME && tok_is(after + 1, "=")) { // auto* Purse = Cast<APurse>(Hit)
                const decl *to = tok_is(after + 2, "Cast") && tok_is(after + 3, "<") ? cpp_find(&l->prog, after[4].s) : NULL;
                vec_push(*own, ((shown){after->s, to && to->simulated ? to : NULL}));
            }
            after = t + 1;
            if (tok_is(t - 1, "::") && t[-2].kind == T_NAME && tok_is(t - 3, "&") && !tok_is(t - 4, "<")) { // &APurse::Refill, for a delegate
                const decl *of = cpp_find(&l->prog, t[-2].s);
                method *called = of && of->simulated ? method_of(of, t->s) : NULL;
                if (called && !called->mark) check_shown_method(l, m, t->at, called);
                continue;
            }
            if (tok_is(t - 1, ".") || tok_is(t - 1, "->") || tok_is(t - 1, "::")) continue;
            d = NULL;
            for (int i = own->count - 1; i >= 0; i--)
                if (str_eq(own->items[i].name, t->s)) {
                    d = own->items[i].of;
                    break;
                }
        }
        if (!d || !d->simulated || !tok_is(after, "->") || after[1].kind != T_NAME || !tok_is(after + 2, "(")) continue;
        method *called = method_of(d, after[1].s);
        if (called && !called->mark) check_shown_method(l, m, after[1].at, called);
    }
}

static void check_outsides(const lowering *l, const int first_library)
{
    for (int i = 0; i < l->prog.decls.count; i++) {
        const decl *d = l->prog.decls.items[i];
        if (d->kind != D_CLASS || d->simulated || d->free || d->space || d->unreals || d->shared || d->row_of || !d->body || d->at.file >= first_library) continue;
        const method m = {.name = d->name, .owner = (decl *)(uintptr_t)d};
        shown_names own = {0};
        bool graphs = false; // What Blueprints that aren't simulated do, which only touches what the match has
        for (const tok *t = d->body, *const end = cpp_past(d->body - 1); t < end && !graphs; t++) {
            if (!(graphs = tok_is(t, event_graph) && tok_is(t + 1, "(") && tok_is(t + 2, ")") && tok_is(t + 3, "{"))) continue;
            check_shown(l, &(method){.name = t->s, .owner = (decl *)(uintptr_t)d, .from = t + 3});
        }
        if (graphs) continue;
        check_outside(l, &m, d->body, cpp_past(d->body - 1), &own);
        const int members = own.count;
        const namesakes *const has = cpp_named(&l->prog, d->name);
        for (int k = 0; k < has->bodies.count; k++) {
            const method *b = has->bodies.items[k];
            if (!b->from) continue;
            own.count = members;
            check_outside(l, &m, b->open ? b->open : b->from, cpp_past(b->from), &own);
        }
    }
}

// What Unreal runs here first, with what it calls. Then each method with no mark that nothing
// the match runs calls, which is right as long as it's one thing: the match's or this machine's
static void check_machines(const lowering *l)
{
    for (int step = 0; step < 3; step++)
        for (int i = 0; i < l->prog.decls.count; i++) {
            const decl *d = l->prog.decls.items[i];
            if (d->simulated && step == 1) pass_constructors(l, d);
            for (int k = 0; d->simulated && k < d->methods.count; k++) {
                method *m = d->methods.items[k];
                const bool starts = !m->mark && sets_starts(m);
                if (step == 0 && !starts && (m->local || m->mark == M_VIEW_CALL || unreal_runs(m))) check_shown(l, m);
                else if (step == 1 && starts && !m->shown && m->from) {
                    m->shown = true;
                    pass_starts(l, m->owner, m);
                } else if (step == 2 && !starts && !d->library) check_mixed(l, m);
            }
        }
}

// What each method overrides. One the match calls is the match's in every class under it, as its base says
static void find_overrides(lowering *l)
{
    int left = 1;
    for (int depth = 1; left; depth++) {
        left = 0;
        for (int i = 0; i < l->prog.decls.count; i++) {
            const decl *d = l->prog.decls.items[i];
            if (!d->simulated || !d->parent) continue;
            left += depth_of(d) >= depth;
            for (int k = 0; depth_of(d) == depth && k < d->methods.count; k++) {
                method *m = d->methods.items[k];
                method *base = cpp_same_method(d->parent, m);
                if (!base || !base->is_virtual) continue;
                m->is_virtual = true;
                m->over = base;
                if (base->mark == M_NONE || base->mark == M_COMMAND || base->local) continue;
                if (m->mark && (m->mark != base->mark || m->local || (m->mark == M_ON && (!str_eq(m->event, base->event) || m->watches != base->watches)) || m->verified != base->verified)) {
                    diag_error_rule(m->mark_at, "PUE0003: " STR_FMT "::" STR_FMT " is marked otherwise, and this overrides it. Take its mark off: it runs as its base's does",
                        STR_ARG(base->owner->name), STR_ARG(base->name));
                    continue;
                }
                if (m->mark && (m->order.count || m->with_owner)) continue;
                const int order = m->order.count;
                m->mark = base->mark;
                m->mark_at = base->mark_at;
                m->event = base->event;
                m->watches = base->watches;
                m->verified = base->verified;
                m->with_owner = base->with_owner;
                for (int o = order; o < base->order.count; o++) {
                    order_name one = base->order.items[o];
                    if (!one.scope.len) one.scope = base->owner->name;
                    vec_push(m->order, one);
                }
            }
        }
    }
}

static void find_bodies(lowering *l)
{
    for (int i = 0; i < l->prog.decls.count; i++)
        for (int k = 0; l->prog.decls.items[i]->simulated && k < l->prog.decls.items[i]->methods.count; k++) cpp_body(&l->prog, l->prog.decls.items[i]->methods.items[k]);
}

// What the plugin's headers declare that simulated code holds (Simulated.h), read as the project's own is, with
// mesh_types (geometry.inc), chunk_types (chunks.inc) and animator_types (animator.inc)
static char declared[] =
    "UENUM() enum class EBehaviorStatus : uint8 { Running, Success, Failure };\n"
    "USTRUCT() struct FTouched : public FMatchEvent { GENERATED_BODY() UPROPERTY() ASimulatedActor* Other = nullptr; UPROPERTY() bool bSensor = false; };\n"
    "USTRUCT() struct FParted : public FMatchEvent { GENERATED_BODY() UPROPERTY() ASimulatedActor* Other = nullptr; UPROPERTY() bool bSensor = false; };\n"
    "USTRUCT() struct FHit : public FMatchEvent { GENERATED_BODY() UPROPERTY() ASimulatedActor* Other = nullptr; UPROPERTY() FVector ImpactPoint;\n"
    "UPROPERTY() FVector ImpactNormal; UPROPERTY() float Speed = 0; };\n"
    "USTRUCT() struct FConstraintBroken : public FMatchEvent { GENERATED_BODY() UPROPERTY() ASimulatedActor* Other = nullptr; UPROPERTY() FVector Force;\n"
    "UPROPERTY() FVector Torque; };\n"
    "USTRUCT() struct FHitResult { GENERATED_BODY() UPROPERTY() bool bBlockingHit = false; UPROPERTY() float Time = 1; UPROPERTY() float Distance = 0;\n"
    "UPROPERTY() FVector Location; UPROPERTY() FVector ImpactPoint; UPROPERTY() FVector ImpactNormal; UPROPERTY() ASimulatedActor* HitActor = nullptr;\n"
    "UPROPERTY() FName BoneName; };\n"
    "USTRUCT() struct FCapsuleMove { GENERATED_BODY() UPROPERTY() bool bFloor = false; UPROPERTY() bool bCeiling = false; UPROPERTY() bool bSide = false;\n"
    "UPROPERTY() bool bSimulatingPhysics = false; };\n"
    "USTRUCT() struct FPurrWheelFriction { GENERATED_BODY() UPROPERTY() float ExtremumSlip = 0.4f; UPROPERTY() float ExtremumValue = 1; UPROPERTY() float AsymptoteSlip = 0.8f;\n"
    "UPROPERTY() float AsymptoteValue = 0.5f; UPROPERTY() float Stiffness = 1; };\n"
    "USTRUCT() struct FTimerManagerTimerParameters { GENERATED_BODY() UPROPERTY() bool bLoop = false; UPROPERTY() bool bMaxOncePerFrame = false; UPROPERTY() float FirstDelay = -1; };\n";

// What is marked in a class that isn't simulated, which the match runs nothing of: it would be left out without a word. One
// of the project's that derives from UPurrWheelComponent or UPhysicsConstraintComponent has the settings it's made with, and
// no code of the match's. (An interface of a simulated class's is said where its methods are found: interfaces.inc)
static void say_marked(const decl *d)
{
    if (!d->body || d->simulated || d->face || d->unreals || (d->kind != D_CLASS && d->kind != D_STRUCT)) return;
    const tok *const end = cpp_past(d->body - 1);
    for (const tok *t = d->body; t < end; t = tok_is(t, "{") ? cpp_past(t) : t + 1) {
        if (!cpp_is_mark(t)) continue;
        bool local = false; // COMMAND(Dev, Local) is this machine's console's, of any class (local_commands)
        for (const tok *q = t + 2; tok_is(t, "COMMAND") && q < cpp_past(t + 1); q++) local |= tok_is(q, "Local");
        if (local && d->kind == D_CLASS) continue;
        if (!d->apart) {
            diag_error_rule(t->at, d->kind == D_STRUCT ? "PUE0003: " STR_FMT " is a struct, so " STR_FMT " does nothing in it. Move the method to the Actor or component that has the struct"
                : "PUE0003: " STR_FMT " isn't simulated, so " STR_FMT " does nothing in it. Derive it from ASimulatedActor or USimulatedComponent", STR_ARG(d->name), STR_ARG(t->s));
            continue;
        }
        diag_error_rule(t->at, "PUE0003: " STR_FMT " is a %s, which has no code of its own in the match: " STR_FMT " is for a method of its Actor's", STR_ARG(d->name), d->wheel ? "wheel" : d->constraint ? "Physics Constraint" : d->modifier ? "Nav Modifier" : d->smart ? "smart link" : d->scene ? "component of Unreal's" : "collision component", STR_ARG(t->s));
        if (d->wheel) diag_note("write it in the ASimulatedActor that has the wheel, or in a USimulatedComponent beside it, and call the wheel there: FrontLeft->SetSteerAngle(30)");
        else if (d->modifier) diag_note("write it in the ASimulatedActor that has it, or in a USimulatedComponent beside it, and name the component there: Modifier->SetAreaClass(UNavArea_Null::StaticClass())");
        else if (d->smart) diag_note("the Actor that comes to it hears of it, in a method of that Actor's class: ON(SmartLinkReached) void Jump(const FSmartLinkReached& Link)");
        else if (d->scene) diag_note("write it in the ASimulatedActor that has it, or in a USimulatedComponent beside it, and name the component there: Muzzle->GetComponentLocation(). One with code of the match's derives from USimulatedComponent");
        else if (d->collider) diag_note("write it in the ASimulatedActor that has it, or in a USimulatedComponent beside it, and name the component there: Shield->SetCollisionEnabled(ECollisionEnabled::NoCollision)");
        else diag_note("write it in the ASimulatedActor that has the constraint, or in a USimulatedComponent beside it, and call the constraint there: Hinge->BreakConstraint()");
    }
}

bool unreal_lower(source *sources, const int count, const unreal_game *game, unreal_match *made)
{
    lowering l = {.sources = sources, .source_count = count, .physics = game->physics, .animator = game->animator, .lives = game->life_spans, .uses_center = game->centered, .gravity = game->gravity, .top_spin = game->top_spin, .objects = game->objects,
        .keeps_past = game->max_rewind > 0, .attaches = game->attached, .uses_rotation = game->attached, .level_parents = game->level_parents, .avoids = game->avoids, .obstacles = game->obstacles, .links = game->links};
    const int had = diag_error_count();
    // What every simulated class derives from is a component of each too, so a pointer to it is to any of them
    decl *root = NEW(decl);
    *root = (decl){.kind = D_CLASS, .name = str_from("ASimulatedActor"), .parsed = true};
    cpp_add(&l.prog, root);
    decl *part = NEW(decl);
    *part = (decl){.kind = D_CLASS, .name = str_from("USimulatedComponent"), .parsed = true, .component = true};
    cpp_add(&l.prog, part);
    l.life_span = NEW(decl);
    *l.life_span = (decl){.kind = D_CLASS, .name = str_from("UnrealLifeSpan"), .parsed = true};
    l.wheel = NEW(decl);
    *l.wheel = (decl){.kind = D_CLASS, .name = str_from("UPurrWheelComponent"), .parsed = true, .wheel = true, .apart = true};
    cpp_add(&l.prog, l.wheel);
    l.constraint = NEW(decl);
    *l.constraint = (decl){.kind = D_CLASS, .name = str_from("UPhysicsConstraintComponent"), .parsed = true, .constraint = true, .apart = true};
    cpp_add(&l.prog, l.constraint);
    l.modifier = NEW(decl);
    *l.modifier = (decl){.kind = D_CLASS, .name = str_from("UNavModifierComponent"), .parsed = true, .modifier = true, .apart = true};
    cpp_add(&l.prog, l.modifier);
    l.smart = NEW(decl);
    *l.smart = (decl){.kind = D_CLASS, .name = str_from("UNavLinkCustomComponent"), .parsed = true, .smart = true, .apart = true};
    cpp_add(&l.prog, l.smart);
    l.area = NEW(decl);
    *l.area = (decl){.kind = D_ENUM, .name = str_from("TSubclassOf<UNavArea>"), .parsed = true, .area = true}; // As no code can name it
    cpp_add(&l.prog, l.area);
    for (size_t i = 0; i < sizeof collider_names / sizeof *collider_names; i++) {
        decl *const one = NEW(decl);
        *one = (decl){.kind = D_CLASS, .name = str_from(collider_names[i]), .parsed = true, .collider = true, .apart = true};
        cpp_add(&l.prog, one);
        if (!i) l.collider = one;
    }
    for (size_t i = 0; i < sizeof scene_names / sizeof *scene_names; i++) {
        decl *const one = NEW(decl);
        *one = (decl){.kind = D_CLASS, .name = str_from(scene_names[i]), .parsed = true, .scene = true, .apart = true};
        cpp_add(&l.prog, one);
        if (!i) l.scene = one;
    }
    l.collider->parent = l.scene; // A pointer to a component takes one
    char *const headers[] = {text("%s%s%s%s", transform_fields, transform_ways, transform_sums, matrix_types), text("%s%s%s%s%s", matrix_makers, math_library(), collision_types, obstacle_types, link_types), text("%s%s%s%s%s%s%s", color_fields, color_ways, color_turns, byte_colors, color_gamma, color_linear, color_power), text("%s%s%s%s%s", curve_types, curve_at, curve_kinds, timeline_types, table_types), text("%s%s%s%s%s", mesh_types, baked_types, way_types, mask_types, arc_types), chunk_types, text("%s%s%s", tracked_types, animator_types, animator_poses), declared};
    for (size_t i = 0; i < sizeof headers / sizeof *headers; i++) {
        l.prog.names_purr = i > 3; // The methods of a transform's, a curve's and a Timeline's are lowered, and what the others have is purr's
        source *own = NEW(source);
        *own = (source){.path = "Simulated.h", .text = headers[i], .len = strlen(headers[i])};
        diag_add_source(own);
        cpp_scan(&l.prog, cpp_lex(own));
    }
    l.prog.names_purr = false;
    for (int i = 0; i < l.prog.decls.count; i++) l.prog.decls.items[i]->unreals = true;
    tok **const files = arena_alloc(sizeof(tok *) * (size_t)(count + 1));
    for (int i = 0; i < count; i++) {
        diag_add_source(&sources[i]);
        files[i] = cpp_lex(&sources[i]);
    }
    cpp_name(files, count);
    for (int i = 0; i < count; i++) {
        l.prog.names_purr = l.prog.shares = is_shared_header(&sources[i]);
        cpp_scan(&l.prog, files[i]);
    }
    cpp_scanned(&l.prog);
    l.prog.names_purr = l.prog.shares = false;
    color_is_purrs(&l);
    for (int i = 0; i < l.prog.decls.count; i++) {
        decl *d = l.prog.decls.items[i];
        d->component = d == part || (d->kind == D_CLASS && derives(&l.prog, d, "USimulatedComponent"));
        d->simulated = d == root || d->component || (d->kind == D_CLASS && derives(&l.prog, d, "ASimulatedActor"));
        d->wheel = d == l.wheel || (d->kind == D_CLASS && derives(&l.prog, d, "UPurrWheelComponent"));
        d->constraint = d == l.constraint || (d->kind == D_CLASS && derives(&l.prog, d, "UPhysicsConstraintComponent"));
        d->modifier = d == l.modifier || (d->kind == D_CLASS && derives(&l.prog, d, "UNavModifierComponent"));
        d->smart = d == l.smart || (d->kind == D_CLASS && derives(&l.prog, d, "UNavLinkCustomComponent"));
        for (size_t k = 0; !d->collider && d->kind == D_CLASS && k < sizeof collider_names / sizeof *collider_names; k++) d->collider = derives(&l.prog, d, collider_names[k]);
        for (size_t k = 0; !d->scene && !d->wheel && !d->constraint && !d->collider && d->kind == D_CLASS && k < sizeof scene_names / sizeof *scene_names; k++) d->scene = derives(&l.prog, d, scene_names[k]);
        d->apart = d->wheel || d->constraint || d->collider || d->scene || d->modifier || d->smart;
        d->is_event = d->kind == D_STRUCT && derives(&l.prog, d, "FMatchEvent");
        for (int k = 1; d->kind == D_STRUCT && k < d->bases.count; k++) // One made in the editor that a graph sends is a table's row too
            d->is_event |= str_eq_c(d->bases.items[k], "FMatchEvent");
        d->loose = d->kind == D_STRUCT && derives(&l.prog, d, "FTableRowBase");
        d->asset = d->kind == D_CLASS && (derives(&l.prog, d, "UDataAsset") || derives(&l.prog, d, "UPrimaryDataAsset"));
        d->is_input = d->kind == D_STRUCT && derives(&l.prog, d, "FMatchInput");
        if (d->is_input && !str_eq_c(d->base, "FMatchInput")) {
            diag_error_rule(d->at, "PUE0011: " STR_FMT " derives from " STR_FMT ", and a game's input derives from FMatchInput itself", STR_ARG(d->name), STR_ARG(d->base));
            diag_note("derive it from FMatchInput too, with the fields it adds: a method may take several inputs");
        }
        d->is_result = d->kind == D_STRUCT && derives(&l.prog, d, "FMatchResult");
        for (int k = 1; d->kind == D_STRUCT && k < d->bases.count; k++) // One made in the editor may be a table's row too
            d->is_result |= str_eq_c(d->bases.items[k], "FMatchResult");
        if (d->is_result && l.result && !str_eq(d->name, l.result->name)) {
            diag_error_rule(d->at, "PUE0022: " STR_FMT " and " STR_FMT " both derive from FMatchResult, and a match has one result", STR_ARG(l.result->name), STR_ARG(d->name));
            diag_note("put the fields of both in one");
        } else if (d->is_result && !str_eq_c(d->base, "FMatchResult") && derives(&l.prog, d, "FMatchResult")) {
            diag_error_rule(d->at, "PUE0022: " STR_FMT " derives from " STR_FMT ", and a match's result derives from FMatchResult itself", STR_ARG(d->name), STR_ARG(d->base));
            diag_note("a match has one result: put the fields of both in it");
        } else if (d->is_result && !l.result) l.result = d;
        d->sent_to_match |= str_eq_c(d->name, "FChunkLoading") || str_eq_c(d->name, "FChunkUnloading"); // chunks.inc
        const namesakes *const has = cpp_named(&l.prog, d->name);
        for (int k = 0; has->decls.items[k] != d; k++)
            if (d->simulated || d->is_event || (d->is_input && has->decls.items[k]->is_input) || (d->is_result && has->decls.items[k]->is_result))
                diag_error_rule(d->at, "PUE0003: the project has two " STR_FMT "s", STR_ARG(d->name));
    }
    find_faces(&l);
    for (int i = 0, all = l.prog.decls.count; i < all; i++) {
        decl *const d = l.prog.decls.items[i];
        if (!d->loose) continue;
        d->rows = NEW(decl);
        *d->rows = (decl){.kind = D_CLASS, .name = str_from(text(STR_FMT "_PurrRow", STR_ARG(d->name))), .at = d->at, .body = d->body, .asset = true, .row_of = d};
        cpp_add(&l.prog, d->rows);
    }
    for (int i = 0; i < l.prog.decls.count; i++) {
        decl *d = l.prog.decls.items[i];
        say_marked(d);
        if (d->asset) {
            decl *base = cpp_find(&l.prog, d->row_of ? d->row_of->base : d->base);
            if (d->row_of) base = base ? base->rows : NULL;
            d->parent = base && base->asset ? base : NULL;
        }
        if (!d->simulated) continue;
        decl *parent = cpp_find(&l.prog, d->base);
        d->parent = parent && parent->simulated ? parent : NULL;
        if (d->parent) vec_push(d->parent->under, d);
        d->library = game->own < count && d->at.file >= sources[game->own].file;
        for (int k = 0; k < game->asked_count; k++) d->library &= !str_eq_c(d->name, game->asked[k]);
    }
    for (int i = 0; i < l.prog.decls.count; i++) {
        decl *d = l.prog.decls.items[i];
        if (!d->simulated || d->library) continue; // One of the plugin's own is the match's once its code uses it
        if (d != part) use(&l, d);
        if (d->parent) use(&l, d->parent); // The part is none where the project has no component
        for (int k = 0; k < d->fields.count; k++)
            if (is_part(&d->fields.items[k])) use(&l, d->fields.items[k].type->of);
        for (int k = 0; k < d->fields.count; k++) {
            l.physics |= d->fields.items[k].type->kind == K_BODY;
            l.animator |= d->fields.items[k].type->kind == K_ANIMATOR;
        }
        for (int k = 0; k < d->plain.count; k++) {
            const type *t = d->plain.items[k].type;
            l.physics |= t && (t->kind == K_BODY || is_wheel(t));
            l.animator |= t && t->kind == K_ANIMATOR;
        }
    }
    if (game->constraints) use_constraints(&l);
    take_defaults(&l);
    for (int i = 0; i < l.prog.decls.count; ++i) local_commands(&l, l.prog.decls.items[i]);
    find_overrides(&l);
    for (int i = 0; i < l.prog.decls.count; i++) {
        const decl *d = l.prog.decls.items[i];
        for (int k = 0; d->simulated && k < d->methods.count; k++) {
            method *m = d->methods.items[k];
            if (m->mark == M_NONE) continue;
            if (m->local || m->mark == M_VIEW_CALL) continue; // Unreal's to run (put_heard, put_view_call)
            if (m->mark == M_PREDICT && says_unasked(m, game->prediction)) continue;
            if (m->verified) diag_error_rule(m->mark_at, "PUE0003: Verified is for what this machine hears: %s(" STR_FMT ", Local, Verified)", m->watches ? "ON_CHANGED" : "ON", STR_ARG(m->event));
            else if (m->is_virtual && m->mark == M_COMMAND) {
                diag_error_rule(m->at, "PUE0002: a COMMAND can't be virtual: " STR_FMT " is sent by the class that has it", STR_ARG(m->name));
                diag_note("have it call a virtual method, which each class overrides");
            } else m->reached = !m->pure && (!d->library || d->used);
        }
    }
    for (int i = 0; i < l.prog.decls.count; i++) {
        two_parts(l.prog.decls.items[i]);
        check_specifiers(l.prog.decls.items[i]);
    }
    find_bodies(&l);
    for (int i = 0; i < l.prog.decls.count; i++) {
        const decl *d = l.prog.decls.items[i];
        for (int k = 0; d->simulated && k < d->methods.count; k++) {
            method *m = d->methods.items[k];
            if (!m->reached || m->from) continue;
            m->reached = false;
            diag_error_rule(m->at, "PUE0009: " STR_FMT "::" STR_FMT " has no body in the project's sources", STR_ARG(d->name), STR_ARG(m->name));
        }
    }
    for (int i = 0; i < l.prog.decls.count; i++) // Every body's mistakes of form at once
        for (int k = 0; l.prog.decls.items[i]->simulated && k < l.prog.decls.items[i]->methods.count; k++)
            if (l.prog.decls.items[i]->methods.items[k]->reached) cpp_parse_body(&l.prog, l.prog.decls.items[i]->methods.items[k]);
    find_state_machines(&l);
    find_trees(&l);
    if (diag_error_count() > had) return false;
    do pass(&l, game);
    while (l.grew && diag_error_count() == had);
    if (diag_error_count() == had) {
        find_helpers(&l);
        l.said = true;
        l.lost = false; // What an earlier pass couldn't read yet, this one does or says
        pass(&l, game);
    }
    if (diag_error_count() == had) say_result_unset(&l);
    if (diag_error_count() == had) {
        check_predicts(&l);
        check_machines(&l);
        check_outsides(&l, game->own < count ? sources[game->own].file : INT_MAX);
    }
    effects_lost(&l);
    if (l.lost) put(&l, l.lost_at.line ? l.lost_at : (loc){1, 1, sources[0].file}, DIAG_LOST); // Outside a body: a field's default
    sb map = {0};
    sb_printf(&map, "host\tunreal\n%s%s%s", l.map.data ? l.map.data : "", l.names.data ? l.names.data : "", l.reasons.data ? l.reasons.data : "");
    *made = (unreal_match){.purr = l.out, .map = map, .fields = l.held, .asks = l.asks};
    return diag_error_count() == had;
}
