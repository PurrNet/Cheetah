#pragma once

// The C++ unreal.h reads, as its parser hands it to its lowering.

#include "../src/common.h"

typedef enum tok_kind { T_EOF, T_NAME, T_NUMBER, T_STRING, T_CHAR, T_PUNCT } tok_kind;

// An #if whose answer isn't the same for the whole match, or isn't known (lex.c)
typedef enum cond_why { COND_UNKNOWN, COND_BUILD, COND_MACHINE } cond_why;

typedef struct if_line {
    str said; // "if PLATFORM_WINDOWS"
    loc at;
    cond_why why;
} if_line;

typedef struct tok {
    tok_kind kind;
    str s; // A string's is what is between its quotes
    loc at;
    const if_line *under; // The #if it's written under, where both its sides are kept. NULL for none
    bool stood; // Written there for a name of the project's own (cpp_name)
} tok;

typedef enum type_kind {
    K_BAD, // Not a type simulated code holds
    K_VOID, K_BOOL, K_BYTE, K_CHAR, K_INT, K_LONG, K_FLOAT, K_DOUBLE,
    K_STRING, K_VEC2, K_VEC3, K_VEC4,
    K_INT2, K_INT3, // FIntPoint, FIntVector
    K_QUAT,
    K_TURN, // FRotator: its pitch, yaw and roll, in degrees
    K_PLAYER, K_ENUM, K_STRUCT,
    K_OBJECT, // A pointer to a simulated class: an entity
    K_CLASS, // TSubclassOf a simulated class: a prefab that has it, or none
    K_ASSET, // A pointer to a data asset of the game's: a row of the build's, or none (assets.inc)
    K_LIST, K_MAP, K_SET, K_NULL,
    K_PAIR,  // A TMap's entry, as its loop gives it
    K_FOUND, // What TMap::Find gives: a pointer at a value in a map, or none
    K_BODY, // A UPurrBodyComponent: the Box3D.Body of the Actor that has it
    K_ANIMATOR, // A UPurrAnimatorComponent: the Animator.Animated of the Actor that has it
    K_NAME, // An FName that a method of purr's own takes (animator.inc)
    K_TASK, // FMatchTask: what a method that waits gives whoever starts it
    K_TIMER, // FTimerHandle: which of an Actor's timers (timers.inc)
    K_TIMERS, // FTimerManager, which is only called
    K_NATIVE, // A type of the match's own, by its name: natives in lower.c
    K_AUTO,
} type_kind;

struct decl;
typedef struct type {
    type_kind kind;
    struct decl *of;         // An enum's, a struct's, an object's
    const struct type *item; // A list's, a set's, a map's values'
    const struct type *key;  // A map's
    str name;                // As written, for K_BAD's message. K_STRING's is a text's, or FName
    bool plain;              // A pointer to an Actor of a class that isn't simulated: AActor*, ATargetPoint* (plain.inc)
} type;

extern const type cpp_name_key; // An FName as a map's key or a set's item, in small letters (texts.inc)

typedef enum expr_kind {
    E_NUMBER, E_STRING, E_CHAR, E_BOOL, E_NULL, E_THIS, E_NAME,
    E_SCOPE,  // Match::Spawn: `scope`, `name`
    E_MEMBER, // a.name, a->name
    E_CALL, E_INDEX, E_UNARY, E_POSTFIX, E_BINARY, E_ASSIGN, E_COND, E_PAREN,
    E_CAST,   // (T)a, static_cast<T>(a)
    E_MAKE,   // T(a, b), T{a, b}
    E_LAMBDA,
} expr_kind;

struct method;
typedef struct expr {
    expr_kind kind;
    loc at;
    str name, scope; // A name, a number's or a string's text, an operator
    struct expr *a, *b, *c;
    VEC(struct expr *) args;
    VEC(str) names; // A made struct's: {.Amount = 1}, one for each of args, or none
    const type *type; // A cast's, a made value's, and the <T> of a call
    const type *asked_of; // A call's: what it's asked of was, once its line was read. NULL for one that's asked of nothing
    struct method *code; // A lambda's parameters, what it says it returns and its body. NULL for TLess<>() and TGreater<>(), its name
    bool braces;         // A made value's: T{a}, {a} and not T(a)
    bool placed;         // ...whose type is its place's, with none written: TArray<float> At = {1, 2}
    bool points;         // A member's: of what a pointer points at, Other->Hp
    bool copies;         // ...and that it keeps a copy of something around it: [=], [Count]
} expr;

typedef enum stmt_kind {
    S_EXPR, S_LOCAL, S_BLOCK, S_IF, S_FOR, S_EACH, S_WHILE, S_DO, S_SWITCH, S_CASE, S_DEFAULT, S_BREAK, S_CONTINUE, S_RETURN,
    S_EMPTY,
} stmt_kind;

typedef struct stmt {
    stmt_kind kind;
    loc at;
    str name, second; // A local's. `second`: of auto& [Key, Value], the other
    const type *type;
    bool constant;    // A local's that nothing may change
    bool refers;      // T& Name: another name of what it's made of
    struct decl *kept; // static constexpr T Name = ...: the constant it is
    expr *e, *step;   // A local's value, a condition, what is returned; a for's step
    struct stmt *init, *body, *other;
    VEC(struct stmt *) list;
    int settled; // Which writing of its lines had what came of it settled last (settle)
    int left, excused; // ...which left it out for a reason with all that's in it, and which it was lost in (mark_lost)
} stmt;

#define CPP_UNUSED "purrUnused" // What the parser names a parameter that has no name, before a number

typedef struct param {
    str name;
    const type *type;
    bool changes; // T&, not const T&
    bool refers;  // T& or const T&
    bool reads;   // ...and it's read first: UPARAM(ref)
    bool fixed;   // const T, const T& or const T*
    const tok *value; // Where its default starts, NULL for none
    loc at;
} param;

typedef enum mark { M_NONE, M_SIMULATE, M_ON, M_COMMAND, M_VIEW_CALL, M_PREDICT } mark;

typedef struct order_name {
    bool after;
    str scope, name;
    loc at;
} order_name;

// What a method's own lines reach beside its own parameters: what its Purr is given
enum {
    N_ENTITY = 1, N_PLACE = 2, N_PLACE_SET = 4, N_TIME = 8, N_DEVICES = 16, N_WORLD = 32, N_WORLD_SET = 64, N_ACTIONS = 128,
    N_BODY = 256, N_BODY_SET = 512, N_PHYSICS = 1024, N_SCALE = 2048, N_SCALE_SET = 4096, N_CHUNKS = 8192, N_CHUNKS_SET = 16384,
    N_ANIMATOR = 1 << 15, N_ANIMATOR_SET = 1 << 16,
    N_SCENES = 1 << 17, N_RESULT = 1 << 18, N_RESULT_SET = 1 << 19, N_INPUT = 1 << 20,
    N_JUMP = 1 << 21, // It moves its Actor's body through the World, where a later line or call of it hasn't the body itself (put_jump)
    N_BOUNDS = 1 << 22,
};

// What a FindAll loop reads at its own row: a component of the entity it's at
typedef struct row_read {
    struct decl *every;     // The class it goes through
    const struct decl *of;  // Whose component, that class's or a base's. NULL for the entity's Transform
    bool only_has;          // Only a method called there may read it: a `with` of the query, which purrc binds for the call
} row_read;

typedef struct needs {
    unsigned bits;
    VEC(struct decl *) reads;   // Classes of this entity whose fields it reads
    VEC(struct decl *) sets;    // ...and writes
    VEC(struct decl *) queries; // Classes it goes through every entity of
    VEC(row_read) rows;         // ...and what it reads of them there
} needs;

// A call in a method: of `to`, on its own Actor or another's, as that one's own class has it or `to` itself
typedef struct call_made {
    struct method *to;
    bool here, by_class;
    loc at; // The first of them
} call_made;

// ...and one with no mark, whether or not it's the match's in the end
typedef struct helped {
    struct method *to;
    loc at;
} helped;

typedef struct behavior_tree behavior_tree; // trees.inc

typedef struct method {
    str name;
    loc at;
    VEC(loc) also; // Where else it's declared
    bool alone;    // A static one of no class: its own file's
    struct decl *owner;
    const type *returns;
    VEC(param) params;
    bool is_virtual, is_static;
    bool pure;             // = 0
    bool absent;           // ...an interface's, which its class says nothing of: in C++ what derives from it does, in Blueprint nothing (interfaces.inc)
    bool called;           // The match's, and other code calls it: its code is a function of its own too
    bool sent;             // A VIEW_CALL that simulated code calls, which has an event
    struct method *over;   // The base's virtual method it overrides
    bool is_function; // A UFUNCTION, which Unreal finds by its name
    bool overrides;   // It says so: override
    bool edits;       // A UFUNCTION(CallInEditor), a button in Details
    const tok *replicated; // Its UFUNCTION's Server, Client or NetMulticast, NULL for none of them
    bool constant;    // It changes nothing of what it's called on
    bool executes;    // A UFUNCTION(BlueprintNativeEvent) or (BlueprintImplementableEvent): an interface's is called by Execute_
    const struct tok *given; // An interface's: its body, which a class with none of its own has (interfaces.inc)
    bool refers;      // It returns a T& or a const T& (functions.inc)
    char itself;      // ...and that's *this whatever its lines do: 'y', 'n', or 0 where nothing has asked
    bool makes;       // A USTRUCT's constructor, of values
    bool asked;       // ...marked explicit: only where the code names what it makes
    const tok *sets;  // ...and the first field its list after the ':' sets, NULL for none
    const tok *head, *open; // Of program.bodies, where its line starts, and its parameters' '('
    int again;        // How many of its class's before it have its name
    struct method *root; // Of a USTRUCT that derives from another: the method of that one's this is, NULL for its own
    bool hidden;      // ...which one of its own hides: only the other's code, and FBase::Name(), call it
    const char *purr; // What a call of one of decl.purr's is: "$s.Weld($0)"
    const char *instead; // Of a shared library's that C++ can't have: why, and what to write (shared.inc)
    mark mark;
    loc mark_at;
    str event; // ON's first word, or the field ON_CHANGED names
    bool watches; // ON_CHANGED: it hears a field change (changed.inc)
    bool local, verified, with_owner, with_sender, with_ownership, dev, secret;
    VEC(order_name) order;
    const tok *from; // Its body's '{', NULL for none found
    stmt *body;
    bool reached, parsed;
    const char *acts;  // What its own lines do first that one marked SHOULD_PREDICT can't, NULL for nothing (predicts.inc)
    loc acts_at;
    bool reads_player; // ...and that's to read a player's input
    bool shown;       // Its writes were looked for (mark_shown)
    // Of one with no mark (find_helpers)
    bool helper;               // Simulated code calls it
    bool sims;                 // ...and it changes the match
    bool said_mixed;           // Its error is said: it does both
    bool changes_looked;       // Whether it changes the match was looked for (changes_here)
    bool shows_bare;           // `shows` is a field with no UPROPERTY
    loc changes_at, shows_at;  // Where it first changes the match, and has what's this machine's. No line for neither
    const char *changes_what;  // "Gold"
    str shows;                 // "Shine"
    const struct method *shows_by; // The helper it calls that has it, NULL where its own line does
    VEC(helped) helped;        // What its lines call that has no mark
    bool no_entity;   // Its Purr names its entity's components alone, never the entity
    needs needs;
    VEC(call_made) calls;       // What its lines call
    VEC(const struct decl *) versions, wanted; // The classes its function is written for, and those this pass's calls run
    unsigned seen;              // Which look through the calls came by last
    struct any_method *any;     // The functions that call it as an Actor's own class has it (versions.inc)
    const behavior_tree *tree; // A behavior tree's Run or Reset, which has no body of its own, NULL for any other
    int times; // The system that calls its class's timers (timers.inc): which class's, from 1. 0 for any other
    enum { ENDS_NOT, ENDS_LIFE, ENDS_FALL } ends; // The system that calls its class's LifeSpanExpired (lifespans.inc) or FellOutOfWorld (killz.inc)
    VEC(bool) changed; // Each of its parameters, then its locals in order: whether something writes it
    VEC(bool) any_timer; // ...and whether an FTimerHandle may name a timer that isn't its own entity's (timers.inc)
} method;

typedef struct field {
    str name;
    const type *type;
    const tok *value; // Where its default starts, NULL for none
    bool built;       // ...at the ( or { of what its type is made with: FVector Aim{0, 0, 1};
    loc at;
    bool constant;    // static constexpr
    bool named;       // ...that simulated code reads
    const char *guess; // UPROPERTY(meta = (Absolute)), (DontExtrapolate) or (Accumulate): that word, NULL for none
    loc guess_at;
    const tok *precision; // UPROPERTY(meta = (Precision = 0.001)), of an FTrackedTransform: how many metres a step of what's sent is, NULL for none
    const char *smooth; // UPROPERTY(meta = (Position)) or (Rotation), which a correction is eased out of, NULL for neither
    loc smooth_at;
    const tok *replicated; // Its UPROPERTY's Replicated or ReplicatedUsing, NULL for neither
    const char *purr; // Its name in the Purr, of one of decl.purr's, NULL for its own
    bool timed;       // An FTimerHandle the match's code names: one it doesn't is this machine's own
    bool asked;       // A component's of Unreal's, or a plain Actor's (type.plain), the match's code names: one it doesn't is this machine's own (scenes.inc, plain.inc)
    bool any_timer;   // An FTimerHandle that may name a timer that isn't its own entity's (timers.inc)
} field;

// Where a function of no class's starts, or a line that declares one
typedef struct head {
    const tok *at;
    str name;
    bool read;
} head;

typedef enum decl_kind { D_ENUM, D_STRUCT, D_CLASS, D_CONST } decl_kind;

typedef struct decl {
    int nth; // Which of program.decls it is, from 1. 0 for none
    decl_kind kind;
    str name, base;
    str within; // The namespace a D_CONST, or what is `free`, is in, "Combat" or "Combat::Swords", and none
    loc at;
    const tok *body; // After its '{'
    const tok *named; // A D_CONST's name where another of its type comes before it: B of int32 A = 1, B = 2;
    bool parsed, used, simulated, is_event;
    bool is_input; // A player's input, which plain code sets: a USTRUCT that derives from FMatchInput
    bool taken;    // ...and simulated code takes it
    bool is_result; // What the match came to: a USTRUCT that derives from FMatchResult (result.inc)
    bool loose; // A USTRUCT a Data Table's rows are of, or made in the editor: the match has what it can hold of one
    bool sent_to_match, sent_to_entity;
    bool component; // A simulated class that is a part of an Actor's entity: a USimulatedComponent
    bool asset; // A class of data assets: it derives from UDataAsset (assets.inc)
    bool asks_name, asks_class; // ...the first of its family: the code asks an asset's name, or which of its classes it's of
    struct decl *rows;          // A `loose` one a table's rows are of: the class of assets a pointer to one is to (tables.inc)
    struct decl *row_of;        // ...and that class's: the USTRUCT
    bool whole;                 // ...whose rows the code takes whole: *Row
    bool rows_asked, row_found; // ...a table is asked for them, for one by its name
    bool named_row;             // ...a curve's: the code names the class, so each asset of it is in the match (curves.inc)
    int first, last; // ...which it is of them, from 1, and the last of those that derive from it. 0 till the match has one
    bool wheel;      // UPurrWheelComponent, which simulated code points at: an entity of its own, a part of its Actor's body
    bool constraint; // UPhysicsConstraintComponent, one too (constraints.inc)
    bool collider;   // A collision component of Unreal's, or one that derives from one, and one too (colliders.inc)
    bool scene;      // A component of Unreal's that only has a place, or one that derives from one, and one too (scenes.inc)
    bool modifier;   // UNavModifierComponent, or one that derives from it, and one too (obstacles.inc)
    bool smart;      // UNavLinkCustomComponent, or one that derives from it, and one too (links.inc)
    bool apart;      // Any of the six
    bool area;       // What a TSubclassOf<UNavArea> is of, a number in the match (obstacles.inc)
    unsigned hides; // What Visibility sets of it (visibility.inc)
    unsigned shown; // ...and of an Actor of it, whole
    bool hidden;    // ...or of a class it shares its fields with
    bool library; // The plugin's own, which the match has once its code uses it
    bool unreals; // A type of Unreal's, which the lowering has the code of
    const char *plain_purr; // ...that is one of Purr's own there, "Color", whose fields are that one's and whose methods are Unreal's (colors.inc)
    bool made; // A class whose prefab the code names: spawned, or what a TSubclassOf is of
    const char *purr; // The type of a package's it is, "Geometry.Mesh", NULL for the project's own (geometry.inc)
    bool declared;    // The plugin's headers have it, and its methods say what each is there
    bool shared;      // A header purr wrote of the project's .purr files has it (shared.inc)
    bool global;      // A D_CONST's name with nothing constant in it: a global variable, which the match hasn't
    bool kept;        // ...a function's own static one, which only its line names
    const struct decl *before; // ...the one its function has before it, whose name its value may say
    const struct decl *of;     // ...and what its function is of
    bool free;        // No class: the functions the project's code has in a namespace, or in none (functions.inc)
    const tok *empty; // A USTRUCT's constructor of no values has code of its own, here
    bool space;       // ...a namespace of them, or the class that has its functions as nodes: its methods are the functions
    bool finds;  // An array of these is searched by their own == (functions.inc)
    method *same; // The == of a USTRUCT's that has none, by its fields
    bool meshes; // Its code gives an Actor's body a mesh (Body->SetMesh)
    bool answers; // Code changes what a body of its meets (filters.inc)
    bool centers; // ...and where its weight is centered (forces.inc)
    bool floats;  // ...and turns its gravity off and on
    loc sent_at;
    VEC(struct decl *) under; // The classes that derive from it themselves
    struct decl *parent;
    VEC(str) bases;          // Every class it says it derives from, `base` the first
    VEC(struct decl *) faces; // ...and those of them that are interfaces (interfaces.inc)
    bool is_face, face;      // IDamageable, of a UINTERFACE; ...that a simulated class implements, so the match reaches Actors by it
    unsigned asked;          // ...the functions that say what does
    bool firsts_known;       // ...and which classes do, not those they derive from
    VEC(struct decl *) firsts;
    VEC(field) fields; // An enum's values too, and a constant's one
    VEC(field) plain;  // Members with no UPROPERTY: this machine's
    VEC(field) left;   // ...and of a `loose` one, those of a type only Unreal has
    VEC(method *) methods;
    VEC(const method *) constructs; // A simulated class's constructors written in it: their code alone (program.bodies has one of a .cpp)
    VEC(head) heads; // Of what is `free`, each read once its name is asked for
    VEC(method *) timed; // Those a timer calls (timers.inc)
    bool lives;   // Simulated code sets or asks how long one of it lasts (lifespans.inc)
    bool expires; // It has a LifeSpanExpired of its own, and none it derives from does
    bool falls;   // ...and a FellOutOfWorld
    int times;           // The first class of an Actor's, whose component has its timers: which, from 1. 0 for none
} decl;

// const TArray<int32> AShop::Costs = { 1, 2 };, of a constant its class declares
typedef struct outside {
    str owner, name;
    const tok *type;
} outside;

// A method, and where it is: which of program.decls has it, and which of that one's methods it is
typedef struct placed_method {
    int d, k;
    method *m;
} placed_method;

// All the project has by one name. A game has thousands of classes, and each line names some
typedef struct namesakes {
    str name;
    VEC(decl *) decls;           // In the order of program.decls
    VEC(placed_method) methods;  // ...then of decl.methods
    bool refers;                 // One of them gives a T&
    bool changes;                // ...or changes something, which it does from then on (changes_by_name)
    int looked;                  // How much was `gained` when none was found to
    VEC(const method *) bodies;  // Those of program.bodies whose class has this name
    VEC(int) values;             // ...and of program.values
} namesakes;

typedef struct program {
    VEC(decl *) decls; // cpp_add puts one there, and cpp_add_method a method in it, for `names` to have both
    namesakes **names; // By a hash of the name, with room for twice as many
    int names_count, names_room;
    VEC(decl *) free;  // Those of decls that are
    int gained;        // How often a method was found to do one more thing, or was added. Nothing it does is ever taken back
    VEC(method *) bodies; // Every X::Y(...) { ... }
    VEC(str) templates;   // The names of its function templates
    VEC(outside) values;    // ...and const T X::Y = ...;
    bool names_purr;      // What is scanned is purr's own, whose meta = (Purr = "...") says what each type and member is
    bool shares;          // ...of the project's .purr files
} program;

tok *cpp_lex(source *src);
void cpp_name(tok **files, int count);            // Each type the project gives a name (using, typedef), written where it's named
void cpp_scan(program *prog, const tok *toks);    // A file's declarations and bodies
bool cpp_same(const method *a, const method *b);   // Whether two have one name and the same parameters
method *cpp_same_method(const decl *d, const method *m); // The nearest of `d` or what it derives from with its name and parameters
void cpp_scanned(program *prog);                  // Every file is
bool cpp_body(program *prog, method *m);          // Whether the project's code has its body, found in another file's too
bool cpp_in_header(loc at);
void cpp_parse_functions(program *prog, decl *d, str name); // Those of a decl.free by this name, once
void cpp_parse_decl(program *prog, decl *d);      // Its members, once
void cpp_parse_body(program *prog, method *m);    // Its statements, once
expr *cpp_parse_value(program *prog, const tok *at); // A default
expr *cpp_parse_default(program *prog, const field *f); // ...of a field or a constant
void cpp_add(program *prog, decl *d);
void cpp_add_method(program *prog, decl *d, method *m);
const namesakes *cpp_named(const program *prog, str name);
method *cpp_next(const program *prog, str name, int *d, int *k); // The next method of that name from the `*k`th of the `*d`th class on, which they are past then. NULL after the last
decl *cpp_find(const program *prog, str name);
bool cpp_names_area(const program *prog, str name); // Whether it's a class of a NavMesh's areas: UNavArea_Null, or one of the project's
bool cpp_names_proxy(const program *prog, str name); // ...or of its Nav Link Proxies
method *cpp_method(const decl *d, str name);      // The class's own
const tok *cpp_past(const tok *t);                // Past the ')', ']' or '}' that closes the one at `t`
bool cpp_is_mark(const tok *t); // SIMULATE(, and the rest that say what runs a method
bool tok_is(const tok *t, const char *text);
