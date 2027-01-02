// An animator's controllers and clips as packages/animator's rows, the names the game's code uses held to them, and the
// system that sends the game its clips' events (bake_animators.h).

#include "bake_animators.h"

#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define COUNT(a) ((int)(sizeof(a) / sizeof(a)[0]))

// How many weights an ease has: the package's EASE_POINTS
enum { EASE_POINTS = 33 };

static const char *const kind_names[] = {"Float", "Int", "Bool", "Trigger", "Flag"}; // (Flag: BAKE_FLAG)

// ---------------------------------------------------------------------------
// A row's fields

typedef enum field_kind {
    NUMBER,    // A float
    WHOLE,     // An int
    FLAG,
    CHOICE,    // An enum's: `of` is its type and its names
    PLACE,     // A place in a table (`table`), -1 for none
    PARAMETER, // A parameter, by its name or its place
    CLIP,      // A clip, by its row's name
    PAIR,      // float2
    TRIPLE,    // float3
    TURN,      // quaternion
    OWN,       // Written by the row's own code
} field_kind;

typedef struct field {
    const char *key;
    field_kind kind;
    double fallback; // The package's default, which isn't written: a CHOICE's is its place among the names
    const char *of;
    int table;
} field;

// A list of rows as it's written
typedef struct rows {
    sb text;
    int count;
} rows;

// The row's text up to its fields
static sb *row(rows *list, const char *type)
{
    if (list->count++) sb_put(&list->text, ", ");
    sb_put(&list->text, type);
    sb_put(&list->text, " {");
    return &list->text;
}

static void row_end(sb *out)
{
    sb_put(out, " }");
}

// `key = ` in the row `out` ends in
static void field_name(sb *out, const char *key)
{
    sb_put(out, out->len && out->data[out->len - 1] == '{' ? " " : ", ");
    sb_put(out, key);
    sb_put(out, " = ");
}

static void int_field(sb *out, const char *key, const int value, const int fallback)
{
    if (value == fallback) return;
    field_name(out, key);
    bake_put_int(out, value);
}

static int parameter_of(const bake_controller *c, const str name)
{
    for (int i = 0; i < c->parameters.count; i++) {
        if (bake_name_is(c->parameters.items[i], name, c->folds)) return i;
    }
    return -1;
}

static bool whole_number(const graph_json *is)
{
    return is->kind == GJ_NUMBER && is->number == floor(is->number) && is->number >= INT_MIN && is->number <= INT_MAX;
}

// How many numbers `is`, a list, holds, into `out`; a fault where it isn't `wanted` of them
static bool numbers(baker *b, const graph_json *is, const char *key, double *out, const int wanted)
{
    bool good = is->kind == GJ_ARRAY && is->count == wanted;
    for (int i = 0; good && i < wanted; i++) {
        good = is->items[i]->kind == GJ_NUMBER;
        out[i] = is->items[i]->number;
    }
    if (!good) bake_fault(b, is, "'%s' must be a list of %d numbers", key, wanted);
    return good;
}

// A controller's own `key`, a vector of `count` numbers, where it has one
static bool put_vector(baker *b, const graph_json *is, const char *key, const char *type, const int count, sb *out)
{
    const graph_json *value = graph_json_get(is, key);
    double n[4];
    if (!value || !numbers(b, value, key, n, count)) return false;
    sb_printf(out, "    %s = %s(", key, type);
    for (int i = 0; i < count; i++) {
        if (i) sb_put(out, ", ");
        bake_put_float(out, n[i]);
    }
    sb_put(out, "),\n");
    return true;
}

static void write_field(baker *b, const bake_controller *c, const graph_json *is, const field *f, sb *out)
{
    double n[4];
    switch (f->kind) {
    case OWN: return;
    case NUMBER:
        if (is->kind != GJ_NUMBER) {
            bake_fault(b, is, "'%s' must be a number", f->key);
        } else if ((float)is->number != (float)f->fallback) {
            field_name(out, f->key);
            bake_put_float(out, is->number);
        }
        return;
    case WHOLE:
        if (!whole_number(is)) bake_fault(b, is, "'%s' must be a whole number", f->key);
        else int_field(out, f->key, (int)is->number, (int)f->fallback);
        return;
    case FLAG:
        if (is->kind != GJ_BOOL) {
            bake_fault(b, is, "'%s' must be true or false", f->key);
        } else if (is->boolean != (f->fallback != 0)) {
            field_name(out, f->key);
            sb_put(out, is->boolean ? "true" : "false");
        }
        return;
    case CHOICE: {
        const size_t type = strcspn(f->of, " ");
        int at = 0;
        for (const char *p = f->of + type; *p && is->kind == GJ_STRING; at++) {
            p++;
            const size_t name = strcspn(p, " ");
            if ((size_t)is->text.len == name && memcmp(is->text.ptr, p, name) == 0) {
                if (at == (int)f->fallback) return;
                field_name(out, f->key);
                sb_printf(out, "%.*s.%.*s", (int)type, f->of, (int)name, p);
                return;
            }
            p += name;
        }
        bake_fault(b, is, "'%s' must be one of:%s", f->key, f->of + type);
        return;
    }
    case PLACE:
        if (!whole_number(is) || is->number < -1 || is->number >= c->counts[f->table])
            bake_fault(b, is, "'%s' must be a place in its list of %d, or -1", f->key, c->counts[f->table]);
        else int_field(out, f->key, (int)is->number, (int)f->fallback);
        return;
    case PARAMETER: {
        int at = is->kind == GJ_STRING ? parameter_of(c, is->text) : whole_number(is) ? (int)is->number : -1;
        if (at >= c->parameters.count) at = -1;
        if (at < 0) bake_fault(b, is, "'%s' must be one of the controller's parameters, by its name or its place", f->key);
        else int_field(out, f->key, at, (int)f->fallback);
        return;
    }
    case CLIP:
        if (is->kind != GJ_STRING || !is->text.len) {
            bake_fault(b, is, "'%s' must be a clip's name", f->key);
            return;
        }
        field_name(out, f->key);
        sb_printf(out, "Animator.Clip." STR_FMT, STR_ARG(is->text));
        return;
    case PAIR:
    case TRIPLE:
    case TURN: {
        const int count = f->kind == PAIR ? 2 : f->kind == TRIPLE ? 3 : 4;
        if (!numbers(b, is, f->key, n, count)) return;
        // At its default (the same number in each, a quaternion's its identity)
        bool same = true;
        for (int i = 0; i < count; i++) same &= (float)n[i] == (f->kind == TURN ? (float)(i == 3) : (float)f->fallback);
        if (same) return;
        field_name(out, f->key);
        sb_put(out, f->kind == PAIR ? "float2(" : f->kind == TRIPLE ? "float3(" : "quaternion(");
        for (int i = 0; i < count; i++) {
            if (i) sb_put(out, ", ");
            bake_put_float(out, n[i]);
        }
        sb_put(out, ")");
        return;
    }
    }
}

// The row's fields that `is` gives, in the table's order; a key it hasn't is a fault
static void write_fields(baker *b, const bake_controller *c, const graph_json *is, const char *what, const field *all, const int count, sb *out)
{
    if (is->kind != GJ_OBJECT) {
        bake_fault(b, is, "%s must be an object", what);
        return;
    }
    for (int i = 0; i < count; i++) {
        const graph_json *value = graph_json_get(is, all[i].key);
        if (value) write_field(b, c, value, &all[i], out);
    }
    for (int k = 0; k < is->count; k++) {
        bool known = false;
        for (int i = 0; i < count && !known; i++) known = str_eq_c(is->keys[k], all[i].key);
        if (!known) bake_fault(b, is->items[k], "%s has no '" STR_FMT "'", what, STR_ARG(is->keys[k]));
    }
}

// ---------------------------------------------------------------------------
// The rows' tables, as packages/animator/animator.purr has them

static const field parameter_fields[] = {
    {.key = "name", .kind = OWN},
    {.key = "kind", .kind = OWN},
    {.key = "value", .kind = NUMBER},
};

static const field condition_fields[] = {
    {.key = "mode", .kind = CHOICE, .of = "Animator.ConditionMode If IfNot Greater Less Equals NotEqual GreaterOrEqual LessOrEqual"},
    {.key = "parameter", .kind = PARAMETER},
    {.key = "threshold", .kind = NUMBER},
    {.key = "of", .kind = CHOICE, .of = "Animator.Measure Parameter Seconds Part Left PartLeft Ending InState Ends"},
    {.key = "against", .kind = PARAMETER, .fallback = -1},
};

static const field transition_fields[] = {
    {.key = "destination", .kind = PLACE, .fallback = -1, .table = BAKE_STATES},
    {.key = "destinationMachine", .kind = PLACE, .fallback = -1, .table = BAKE_MACHINES},
    {.key = "exit", .kind = FLAG},
    {.key = "conditions", .kind = OWN},
    {.key = "hasExitTime", .kind = FLAG},
    {.key = "exitTime", .kind = NUMBER},
    {.key = "fixedDuration", .kind = FLAG, .fallback = 1},
    {.key = "duration", .kind = NUMBER},
    {.key = "offset", .kind = NUMBER},
    {.key = "interruption", .kind = CHOICE, .of = "Animator.Interruption None Source Destination SourceThenDestination DestinationThenSource"},
    {.key = "orderedInterruption", .kind = FLAG, .fallback = 1},
    {.key = "canTransitionToSelf", .kind = FLAG, .fallback = 1},
    {.key = "name", .kind = OWN},
    {.key = "ease", .kind = PLACE, .fallback = -1, .table = BAKE_EASES},
    {.key = "takes", .kind = CHOICE, .of = "Animator.Takes Part Whole Cubic"},
    {.key = "early", .kind = FLAG},
    {.key = "stops", .kind = FLAG},
    {.key = "onlyActive", .kind = FLAG},
    {.key = "again", .kind = FLAG},
};

static const field machine_fields[] = {
    {.key = "parent", .kind = PLACE, .fallback = -1, .table = BAKE_MACHINES},
    {.key = "defaultState", .kind = PLACE, .fallback = -1, .table = BAKE_STATES},
    {.key = "entries", .kind = OWN},
    {.key = "outs", .kind = OWN},
    {.key = "startsOver", .kind = FLAG},
    {.key = "waits", .kind = FLAG},
    {.key = "jumps", .kind = FLAG},
};

static const field state_fields[] = {
    {.key = "name", .kind = OWN},
    {.key = "path", .kind = OWN},
    {.key = "tag", .kind = OWN},
    {.key = "machine", .kind = PLACE, .table = BAKE_MACHINES},
    {.key = "motion", .kind = PLACE, .fallback = -1, .table = BAKE_MOTIONS},
    {.key = "speed", .kind = NUMBER, .fallback = 1},
    {.key = "speedParameter", .kind = PARAMETER, .fallback = -1},
    {.key = "cycleOffset", .kind = NUMBER},
    {.key = "cycleOffsetParameter", .kind = PARAMETER, .fallback = -1},
    {.key = "mirror", .kind = FLAG},
    {.key = "mirrorParameter", .kind = PARAMETER, .fallback = -1},
    {.key = "timeParameter", .kind = PARAMETER, .fallback = -1},
    {.key = "timeScale", .kind = NUMBER, .fallback = 1},
    {.key = "transitions", .kind = OWN},
    {.key = "entered", .kind = OWN},
    {.key = "left", .kind = OWN},
    {.key = "added", .kind = PLACE, .fallback = -1, .table = BAKE_MOTIONS},
    {.key = "addedOnMesh", .kind = FLAG},
    {.key = "group", .kind = WHOLE, .fallback = -1},
    {.key = "leads", .kind = CHOICE, .of = "Animator.Leads ByWeight Always Never Alone"},
    {.key = "joinsLate", .kind = FLAG},
    {.key = "startsOver", .kind = FLAG},
    {.key = "waits", .kind = FLAG},
    {.key = "way", .kind = CHOICE, .of = "Animator.Way Straight None Nearest Forwards"},
    {.key = "startsFrom", .kind = NUMBER, .fallback = -1},
    {.key = "leaves", .kind = OWN},
};

static const field layer_fields[] = {
    {.key = "name", .kind = OWN},
    {.key = "weight", .kind = NUMBER, .fallback = 1},
    {.key = "blending", .kind = CHOICE, .of = "Animator.LayerBlending Override Additive AdditiveOnParent AdditiveOnMesh OverrideOnMesh"},
    {.key = "machine", .kind = PLACE, .table = BAKE_MACHINES},
    {.key = "anys", .kind = OWN},
    {.key = "mask", .kind = OWN},
    {.key = "shares", .kind = OWN},
    {.key = "synced", .kind = PLACE, .fallback = -1, .table = BAKE_LAYERS},
    {.key = "syncedTiming", .kind = FLAG},
    {.key = "motions", .kind = OWN},
    {.key = "weightParameter", .kind = PARAMETER, .fallback = -1},
    {.key = "quiet", .kind = FLAG},
    {.key = "steps", .kind = WHOLE, .fallback = 3},
    {.key = "startsOver", .kind = FLAG},
    {.key = "ticks", .kind = FLAG},
    {.key = "hides", .kind = PLACE, .fallback = -1, .table = BAKE_LAYERS},
};

static const field motion_fields[] = {
    {.key = "kind", .kind = CHOICE, .of = "Animator.MotionKind Clip Blend1D SimpleDirectional2D FreeformDirectional2D "
                                          "FreeformCartesian2D Direct Triangles2D Nearest"},
    {.key = "clip", .kind = CLIP},
    {.key = "parameterX", .kind = PARAMETER, .fallback = -1},
    {.key = "parameterY", .kind = PARAMETER, .fallback = -1},
    {.key = "children", .kind = OWN},
    {.key = "normalized", .kind = FLAG},
    {.key = "plane", .kind = OWN},
    {.key = "marks", .kind = OWN},
    {.key = "round", .kind = WHOLE},
    {.key = "led", .kind = FLAG},
    {.key = "paces", .kind = FLAG},
    {.key = "tells", .kind = CHOICE, .of = "Animator.Tells Each All Most None"},
    {.key = "goes", .kind = CHOICE, .of = "Animator.Goes Together Shown Between All"},
    {.key = "carries", .kind = CHOICE, .of = "Animator.Carries None Place Seconds"},
    {.key = "cycle", .kind = NUMBER},
    {.key = "reads", .kind = CHOICE, .of = "Animator.Reads All Last First"},
};

static const field child_fields[] = {
    {.key = "motion", .kind = PLACE, .table = BAKE_MOTIONS},
    {.key = "position", .kind = PAIR},
    {.key = "timeScale", .kind = NUMBER, .fallback = 1},
    {.key = "cycleOffset", .kind = NUMBER},
    {.key = "directParameter", .kind = PARAMETER, .fallback = -1},
    {.key = "mirror", .kind = FLAG},
};

static const field plane_fields[] = {
    {.key = "low", .kind = PAIR},
    {.key = "high", .kind = PAIR, .fallback = 1},
    {.key = "wrapX", .kind = FLAG},
    {.key = "wrapY", .kind = FLAG},
    {.key = "triangles", .kind = OWN},
};

static const field mark_fields[] = {
    {.key = "time", .kind = NUMBER},
    {.key = "own", .kind = NUMBER},
};

static const field bone_fields[] = {
    {.key = "name", .kind = OWN},
    {.key = "parent", .kind = PLACE, .fallback = -1, .table = BAKE_BONES},
    {.key = "position", .kind = TRIPLE},
    {.key = "rotation", .kind = TURN},
    {.key = "scale", .kind = TRIPLE, .fallback = 1},
    {.key = "mirror", .kind = PLACE, .fallback = -1, .table = BAKE_BONES},
    {.key = "mirrorFix", .kind = TURN},
};

#define CONTROLLER_KEYS "name called at parameters machines layers states motions eases bones human boneHashes goesOn startsInDefault unityStates " \
                        "groups tellsClips lookSets mixesLooks curves curveSets curveNames curveNodes curveRoots deterministic blendClocks stacked tellsShares forward rigPosition rigRotation rigScale"
#define CLIP_KEYS "name called file length loop frames tracks trackOf rooted events curves"

// ---------------------------------------------------------------------------
// Reading

static int counted(baker *b, const graph_json *is, const char *key)
{
    const graph_json *list = bake_list(b, is, key);
    return list ? list->count : 0;
}

static int place_of(const graph_json *is, const char *key, const int fallback)
{
    const graph_json *at = graph_json_get(is, key);
    return at && whole_number(at) ? (int)at->number : fallback;
}

// Two names with one hash, which code finds one of them by
static void check_hashes(baker *b, const bake_controller *c, const str *names, const int count, const char *what)
{
    for (int i = 0; i < count; i++) {
        const int hash = bake_name_hash(names[i], c->folds);
        for (int k = 0; k < i; k++) {
            if (bake_name_hash(names[k], c->folds) != hash || bake_name_is(names[k], names[i], c->folds)) continue;
            diag_error_rule(bake_place(b, c->is), "the %s \"" STR_FMT "\" and \"" STR_FMT "\" of " STR_FMT " have the same hash, "
                       "which the code finds them by. Rename one of them", what, STR_ARG(names[k]), STR_ARG(names[i]), STR_ARG(c->called));
            b->failed = true;
        }
    }
}

static bake_look read_look(baker *b, const graph_json *one, const char *what)
{
    bake_known(b, one, what, "clip set swaps");
    const bake_look look = {bake_text(b, one, "clip", ""), place_of(one, "set", -1), bake_flag(b, one, "swaps", false)};
    if (look.set < 0) bake_fault(b, one, "'set' must be a number from 0");
    return look;
}

bake_controller *bake_controller_read(baker *b, const graph_json *is, const bool folds)
{
    const bool failed = b->failed;
    b->failed = false;
    bake_known(b, is, "a controller", CONTROLLER_KEYS);
    bake_controller *c = NEW(bake_controller);
    c->is = is;
    c->folds = folds;
    c->name = bake_text(b, is, "name", "");
    c->called = bake_text(b, is, "called", "");
    if (!c->name.len) bake_fault(b, is, "a controller must have a 'name', its row's");
    if (!c->called.len) c->called = c->name;
    c->counts[BAKE_MACHINES] = counted(b, is, "machines");
    c->counts[BAKE_STATES] = counted(b, is, "states");
    c->counts[BAKE_MOTIONS] = counted(b, is, "motions");
    c->counts[BAKE_LAYERS] = counted(b, is, "layers");
    c->counts[BAKE_BONES] = counted(b, is, "bones");
    c->counts[BAKE_EASES] = counted(b, is, "eases");
    const int parameters = counted(b, is, "parameters");
    if (b->failed) return NULL;
    for (int i = 0; i < parameters; i++) {
        const graph_json *one = graph_json_get(is, "parameters")->items[i];
        const str kind = bake_text(b, one, "kind", "Float");
        int at = BAKE_FLAG;
        while (at >= 0 && !str_eq_c(kind, kind_names[at])) at--;
        if (at < 0) bake_fault(b, graph_json_get(one, "kind"), "'kind' must be one of: Float Int Bool Trigger Flag");
        vec_push(c->parameters, bake_text(b, one, "name", ""));
        vec_push(c->kinds, at);
    }
    const graph_json *machines = graph_json_get(is, "machines");
    for (int i = 0; i < c->counts[BAKE_LAYERS]; i++) {
        const graph_json *one = graph_json_get(is, "layers")->items[i];
        vec_push(c->layers, bake_text(b, one, "name", ""));
        vec_push(c->layer_machines, place_of(one, "machine", 0));
    }
    for (int i = 0; i < c->counts[BAKE_STATES]; i++) {
        const graph_json *one = graph_json_get(is, "states")->items[i];
        int root = place_of(one, "machine", 0);
        for (int depth = 0; depth < c->counts[BAKE_MACHINES] && root >= 0 && root < c->counts[BAKE_MACHINES]; depth++) {
            const int parent = place_of(machines->items[root], "parent", -1);
            if (parent < 0) break;
            root = parent;
        }
        const str name = bake_text(b, one, "name", "");
        vec_push(c->states, name);
        vec_push(c->roots, root);
        str path = bake_text(b, one, "path", "");
        if (!path.len) { // Its layer's name and its own
            sb whole = {0};
            for (int k = 0; k < c->layers.count && !whole.len; k++) {
                if (c->layer_machines.items[k] == root) sb_printf(&whole, STR_FMT ".", STR_ARG(c->layers.items[k]));
            }
            sb_putn(&whole, name.ptr, (size_t)name.len);
            path = (str){whole.data ? whole.data : "", (int)whole.len};
        }
        vec_push(c->paths, path);
    }
    for (int i = 0; i < c->counts[BAKE_BONES]; i++) {
        const graph_json *one = graph_json_get(is, "bones")->items[i];
        vec_push(c->bones, bake_text(b, one, "name", ""));
        if (place_of(one, "parent", -1) >= i) bake_fault(b, one, "a bone must come after its parent");
    }
    for (int i = 0; i < c->counts[BAKE_MOTIONS]; i++) {
        const graph_json *one = graph_json_get(is, "motions")->items[i];
        const str clip = bake_text(b, one, "clip", "");
        bool had = !clip.len;
        for (int k = 0; k < c->clips.count && !had; k++) had = str_eq(c->clips.items[k], clip);
        if (!had) vec_push(c->clips, clip);
    }
    const graph_json *looks = bake_list(b, is, "lookSets"), *curves = bake_list(b, is, "curves"), *sets = bake_list(b, is, "curveSets");
    for (int i = 0; looks && i < looks->count; i++) vec_push(c->looks, read_look(b, looks->items[i], "a clip's looks"));
    for (int i = 0; sets && i < sets->count; i++) vec_push(c->curve_looks, read_look(b, sets->items[i], "a clip's curves"));
    for (int i = 0; curves && i < curves->count; i++) {
        const graph_json *one = curves->items[i];
        bake_known(b, one, "a controller's curve", "name set mixes");
        const bake_curve curve = {bake_text(b, one, "name", ""), place_of(one, "set", sets && sets->count ? -1 : 0), bake_text(b, one, "mixes", "Evenly")};
        static const char *const mixes[] = {"Evenly", "Whole", "Any", "Half", "Most", "Angle", "Keys"}; // Animator.Mixes's
        int how = COUNT(mixes) - 1;
        while (how >= 0 && !str_eq_c(curve.mixes, mixes[how])) how--;
        if (how < 0) bake_fault(b, one, "'mixes' must be one of: Evenly Whole Any Half Most Angle Keys");
        if (curve.set < 0) bake_fault(b, one, "'set' must be a number from 0");
        vec_push(c->curves, curve);
    }
    const graph_json *names = bake_list(b, is, "curveNames");
    for (int i = 0; names && i < names->count; i++) {
        if (names->items[i]->kind == GJ_STRING) vec_push(c->curve_names, names->items[i]->text);
        else bake_fault(b, names->items[i], "'curveNames' must be names");
    }
    c->tells = bake_flag(b, is, "tellsClips", false);
    c->mixes = bake_flag(b, is, "mixesLooks", false);
    const graph_json *eases = graph_json_get(is, "eases");
    for (int i = 0; i < c->counts[BAKE_EASES]; i++) {
        double points[EASE_POINTS];
        numbers(b, eases->items[i], "eases", points, EASE_POINTS);
    }
    const bool good = !b->failed;
    b->failed |= failed;
    return good ? c : NULL;
}

bake_clip *bake_clip_read(baker *b, const graph_json *is)
{
    const bool failed = b->failed;
    b->failed = false;
    bake_known(b, is, "a clip", CLIP_KEYS);
    bake_clip *clip = NEW(bake_clip);
    clip->is = is;
    clip->name = bake_text(b, is, "name", "");
    if (!clip->name.len) bake_fault(b, is, "a clip must have a 'name', its row's");
    const graph_json *events = bake_list(b, is, "events");
    for (int i = 0; events && i < events->count; i++) {
        bake_known(b, events->items[i], "a clip's event", "time function float int string least follows lastsUntil ends lasting");
        vec_push(clip->functions, bake_text(b, events->items[i], "function", ""));
    }
    const graph_json *curves = bake_list(b, is, "curves");
    for (int i = 0; curves && i < curves->count; i++) {
        bake_known(b, curves->items[i], "a clip's curve", "name keys");
        bake_clip_curve of = {.name = bake_text(b, curves->items[i], "name", "")};
        const graph_json *keys = bake_list(b, curves->items[i], "keys");
        for (int k = 0; keys && k < keys->count; k++) {
            const graph_json *key = keys->items[k];
            if (key->kind != GJ_ARRAY || key->count != 3 || key->items[0]->kind != GJ_NUMBER || key->items[1]->kind != GJ_NUMBER || key->items[2]->kind != GJ_BOOL) {
                bake_fault(b, key, "a key is its time, its value and whether it holds that until the next");
                continue;
            }
            vec_push(of.keys, ((bake_curve_key){key->items[0]->number, key->items[1]->number, key->items[2]->boolean}));
        }
        vec_push(clip->curves, of);
    }
    const bool good = !b->failed;
    b->failed |= failed;
    return good ? clip : NULL;
}

// ---------------------------------------------------------------------------
// Writing

typedef struct controller_rows {
    rows parameters, layers, machines, states, transitions, conditions, motions, children, planes, marks, bones;
    rows triangles, eases, synced, masks, shares, human; // Of numbers and bools
    int own_motions; // Where each state's own motion is in `synced`, -1 where it isn't yet
    int clocks; // How many values the blends whose animations go on by themselves have
} controller_rows;

static void comma(rows *list)
{
    if (list->count++) sb_put(&list->text, ", ");
}

// The transitions `key` lists, one after the other, their first and how many in the owner's row, which `out` ends in
static void write_transitions(baker *b, const bake_controller *c, controller_rows *r, const graph_json *is, const char *key,
                              const char *first, const char *count, sb *out)
{
    const graph_json *all = bake_list(b, is, key);
    if (!all || !all->count) return;
    int_field(out, first, r->transitions.count, 0);
    int_field(out, count, all->count, 0);
    for (int i = 0; i < all->count; i++) {
        const graph_json *one = all->items[i];
        sb *t = row(&r->transitions, "Animator.Transition");
        write_fields(b, c, one, "a transition", transition_fields, COUNT(transition_fields), t);
        const graph_json *conditions = bake_list(b, one, "conditions");
        if (conditions && conditions->count) {
            int_field(t, "firstCondition", r->conditions.count, 0);
            int_field(t, "conditions", conditions->count, 0);
            for (int k = 0; k < conditions->count; k++) {
                sb *w = row(&r->conditions, "Animator.Condition");
                write_fields(b, c, conditions->items[k], "a condition", condition_fields, COUNT(condition_fields), w);
                row_end(w);
            }
        }
        const str name = bake_text(b, one, "name", "");
        if (name.len) int_field(t, "hash", bake_name_hash(name, c->folds), 0);
        row_end(t);
    }
}

// A tree's children, a 1D one's in their thresholds' order, those of one threshold in the order they're given
static void write_children(baker *b, const bake_controller *c, controller_rows *r, const graph_json *is, sb *out)
{
    const graph_json *all = bake_list(b, is, "children");
    if (!all || !all->count) return;
    int *order = arena_alloc(sizeof *order * (size_t)all->count);
    double *at = arena_alloc(sizeof *at * (size_t)all->count);
    const bool sorted = str_eq_c(bake_text(b, is, "kind", "Clip"), "Blend1D");
    for (int i = 0; i < all->count; i++) {
        const graph_json *position = graph_json_get(all->items[i], "position");
        at[i] = position && position->kind == GJ_ARRAY && position->count ? position->items[0]->number : 0;
        int k = i;
        for (; sorted && k > 0 && at[order[k - 1]] > at[i]; k--) order[k] = order[k - 1];
        order[k] = i;
    }
    int_field(out, "firstChild", r->children.count, 0);
    int_field(out, "children", all->count, 0);
    for (int i = 0; i < all->count; i++) {
        sb *t = row(&r->children, "Animator.Child");
        write_fields(b, c, all->items[order[i]], "a blend's child", child_fields, COUNT(child_fields), t);
        row_end(t);
    }
}

static void write_motion(baker *b, const bake_controller *c, controller_rows *r, const graph_json *is)
{
    sb *out = row(&r->motions, "Animator.MotionNode");
    write_fields(b, c, is, "a motion", motion_fields, COUNT(motion_fields), out);
    write_children(b, c, r, is, out);
    if (graph_json_get(is, "goes") || graph_json_get(is, "cycle") || graph_json_get(is, "reads") || str_eq_c(bake_text(b, is, "kind", "Clip"), "Nearest")) {
        if (!bake_flag(b, c->is, "blendClocks", false)) bake_fault(b, is, "a motion that goes on by itself needs its controller's 'blendClocks'");
        if (!str_eq_c(bake_text(b, is, "goes", "Together"), "Together")) { // (packages/animator/blend_times.purr)
            int_field(out, "clock", r->clocks, -1);
            r->clocks += 1 + 3 * counted(b, is, "children");
        }
    }
    const graph_json *plane = graph_json_get(is, "plane");
    if (plane) {
        int_field(out, "plane", r->planes.count, -1);
        sb *t = row(&r->planes, "Animator.Plane");
        write_fields(b, c, plane, "a plane", plane_fields, COUNT(plane_fields), t);
        const graph_json *triangles = bake_list(b, plane, "triangles");
        if (triangles && triangles->count) {
            const int children = counted(b, is, "children");
            if (triangles->count % 3) bake_fault(b, triangles, "'triangles' must have three children for each");
            int_field(t, "firstTriangle", r->triangles.count, 0);
            int_field(t, "triangles", triangles->count / 3, 0);
            for (int i = 0; i < triangles->count; i++) {
                const graph_json *corner = triangles->items[i];
                if (!whole_number(corner) || corner->number < 0 || corner->number >= children)
                    bake_fault(b, corner, "a triangle's corner must be the place of one of the blend's %d children", children);
                comma(&r->triangles);
                bake_put_int(&r->triangles.text, whole_number(corner) ? (int)corner->number : 0);
            }
        }
        row_end(t);
    }
    const graph_json *marks = bake_list(b, is, "marks");
    if (marks && marks->count) { // One round of them, and its first again
        int_field(out, "firstMark", r->marks.count, -1);
        int_field(out, "marks", marks->count - 1, 0);
        for (int i = 0; i < marks->count; i++) {
            sb *t = row(&r->marks, "Animator.Mark");
            write_fields(b, c, marks->items[i], "a mark", mark_fields, COUNT(mark_fields), t);
            row_end(t);
        }
    }
    row_end(out);
}

// What a synced layer plays in each of the controller's states: its own list, or the states' own motions
static void write_synced(baker *b, const bake_controller *c, controller_rows *r, const graph_json *is, sb *out)
{
    const graph_json *motions = bake_list(b, is, "motions");
    if (!motions && r->own_motions >= 0) {
        int_field(out, "firstSyncedMotion", r->own_motions, 0);
        return;
    }
    int_field(out, "firstSyncedMotion", r->synced.count, 0);
    if (!motions) r->own_motions = r->synced.count;
    if (motions && motions->count != c->counts[BAKE_STATES]) {
        bake_fault(b, motions, "'motions' must have one for each of the controller's %d states", c->counts[BAKE_STATES]);
        return;
    }
    for (int i = 0; i < c->counts[BAKE_STATES]; i++) {
        const graph_json *own = graph_json_get(graph_json_get(c->is, "states")->items[i], "motion");
        const graph_json *one = motions ? motions->items[i] : own;
        const int at = one && whole_number(one) ? (int)one->number : -1;
        if (at < -1 || at >= c->counts[BAKE_MOTIONS]) bake_fault(b, one, "a synced layer's motion must be a place in 'motions', or -1");
        comma(&r->synced);
        bake_put_int(&r->synced.text, at);
    }
}

static void write_layer(baker *b, const bake_controller *c, controller_rows *r, const graph_json *is, const str name)
{
    sb *out = row(&r->layers, "Animator.Layer");
    write_fields(b, c, is, "a layer", layer_fields, COUNT(layer_fields), out);
    write_transitions(b, c, r, is, "anys", "firstAny", "anys", out);
    const graph_json *mask = bake_list(b, is, "mask"), *shares = bake_list(b, is, "shares");
    if (mask) {
        if (mask->count != c->counts[BAKE_BONES]) bake_fault(b, mask, "'mask' must have one for each of the controller's %d bones", c->counts[BAKE_BONES]);
        int_field(out, "firstMask", r->masks.count, -1);
        for (int i = 0; i < mask->count; i++) {
            if (mask->items[i]->kind != GJ_BOOL) bake_fault(b, mask->items[i], "a mask is of true and false");
            comma(&r->masks);
            sb_put(&r->masks.text, mask->items[i]->boolean ? "true" : "false");
        }
    }
    if (shares) {
        if (shares->count != c->counts[BAKE_BONES]) bake_fault(b, shares, "'shares' must have one for each of the controller's %d bones", c->counts[BAKE_BONES]);
        int_field(out, "firstShare", r->shares.count, -1);
        for (int i = 0; i < shares->count; i++) {
            if (shares->items[i]->kind != GJ_NUMBER) bake_fault(b, shares->items[i], "shares are numbers");
            comma(&r->shares);
            bake_put_float(&r->shares.text, shares->items[i]->number);
        }
    }
    if (place_of(is, "synced", -1) >= 0) write_synced(b, c, r, is, out);
    int_field(out, "hash", bake_name_hash(name, c->folds), 0);
    row_end(out);
}

// Whether a motion always sets one of the sets of the looks, or with `match` of the curves: a tree does where all of its clips do
static bool sets_look(const bake_controller *c, const bool match, const int motion, const int set, const int depth)
{
    if (motion < 0 || motion >= c->counts[BAKE_MOTIONS] || depth > 16) return false;
    const graph_json *is = graph_json_get(c->is, "motions")->items[motion], *children = graph_json_get(is, "children"), *clip = graph_json_get(is, "clip");
    if (clip && clip->kind == GJ_STRING && clip->text.len) {
        const int count = match ? c->curve_looks.count : c->looks.count;
        const bake_look *all = match ? c->curve_looks.items : c->looks.items;
        for (int i = 0; i < count; i++) {
            if (all[i].set == set && str_eq(all[i].clip, clip->text)) return true;
        }
        return false;
    }
    for (int i = 0; children && i < children->count; i++) {
        if (!sets_look(c, match, place_of(children->items[i], "motion", -1), set, depth + 1)) return false;
    }
    return children && children->count;
}

static int curve_sets(const bake_controller *c)
{
    int sets = 0;
    for (int i = 0; i < c->curves.count; i++) {
        if (c->curves.items[i].set >= sets) sets = c->curves.items[i].set + 1;
    }
    return sets;
}

static int look_sets(const bake_controller *c)
{
    int sets = 0;
    for (int i = 0; i < c->looks.count; i++) {
        if (c->looks.items[i].set >= sets) sets = c->looks.items[i].set + 1;
    }
    return sets;
}

static bool state_leaves(const graph_json *state)
{
    const graph_json *leaves = graph_json_get(state, "leaves");
    return leaves && leaves->kind == GJ_BOOL && leaves->boolean;
}

static bool leaves_some(const bake_controller *c, const bool match)
{
    const int sets = match ? curve_sets(c) : look_sets(c);
    const graph_json *layers = graph_json_get(c->is, "layers"), *states = graph_json_get(c->is, "states");
    for (int i = 0; sets && i < c->counts[BAKE_LAYERS]; i++) {
        const int synced = place_of(layers->items[i], "synced", -1);
        const graph_json *motions = synced >= 0 ? graph_json_get(layers->items[i], "motions") : NULL;
        const int machine = synced >= 0 && synced < c->layer_machines.count ? c->layer_machines.items[synced] : c->layer_machines.items[i];
        for (int k = 0; k < c->counts[BAKE_STATES]; k++) {
            if (c->roots.items[k] != machine || !state_leaves(states->items[k])) continue;
            const graph_json *own = motions && k < motions->count ? motions->items[k] : graph_json_get(states->items[k], "motion");
            const int motion = own && whole_number(own) ? (int)own->number : -1;
            for (int set = 0; set < sets; set++) {
                if (!sets_look(c, match, motion, set, 0)) return true;
            }
        }
    }
    return false;
}

bool bake_controller_leaves(const bake_controller *c) { return leaves_some(c, false); }

bool bake_controller_keeps(const bake_controller *c) { return leaves_some(c, true); }

// ...and how fast a motion plays a clip, a tree by its fastest child that has it
static double motion_speed(const bake_controller *c, const int motion, const str name, const int depth)
{
    if (motion < 0 || motion >= c->counts[BAKE_MOTIONS] || depth > 16) return 0;
    const graph_json *is = graph_json_get(c->is, "motions")->items[motion], *children = graph_json_get(is, "children"), *clip = graph_json_get(is, "clip");
    if (clip && clip->kind == GJ_STRING && clip->text.len) return str_eq(clip->text, name);
    double fastest = 0;
    for (int i = 0; children && i < children->count; i++) {
        const graph_json *scale = graph_json_get(children->items[i], "timeScale");
        const double speed = motion_speed(c, place_of(children->items[i], "motion", -1), name, depth + 1) * (scale ? fabs(scale->number) : 1);
        if (speed > fastest) fastest = speed;
    }
    return fastest;
}

double bake_clip_speed(const bake_controller *c, const str clip)
{
    const graph_json *states = graph_json_get(c->is, "states"), *layers = graph_json_get(c->is, "layers"), *parameters = graph_json_get(c->is, "parameters");
    double fastest = 0;
    for (int i = 0; i < c->counts[BAKE_STATES]; i++) {
        const graph_json *state = states->items[i], *speed = graph_json_get(state, "speed"), *by = graph_json_get(state, "speedParameter");
        double own = motion_speed(c, place_of(state, "motion", -1), clip, 0);
        for (int k = 0; k < c->counts[BAKE_LAYERS]; k++) { // (a synced layer plays motions of its own by the states of another)
            const graph_json *motions = graph_json_get(layers->items[k], "motions");
            if (!motions || i >= motions->count || motions->items[i]->kind != GJ_NUMBER) continue;
            const double its = motion_speed(c, (int)motions->items[i]->number, clip, 0);
            if (its > own) own = its;
        }
        if (speed) own *= fabs(speed->number);
        for (int k = 0; by && by->kind == GJ_STRING && parameters && k < parameters->count; k++) {
            const graph_json *name = graph_json_get(parameters->items[k], "name"), *value = graph_json_get(parameters->items[k], "value");
            if (name && name->kind == GJ_STRING && str_eq(name->text, by->text) && value && value->number != 0) own *= fabs(value->number);
        }
        if (own > fastest) fastest = own;
    }
    return fastest;
}

double bake_curve_on(const bake_clip *clip, const bake_clip_curve *curve)
{
    const graph_json *length = graph_json_get(clip->is, "length"), *loop = graph_json_get(clip->is, "loop");
    const double ends = length ? length->number : 0;
    const bool loops = loop && loop->kind == GJ_BOOL && loop->boolean;
    const int count = curve->keys.count;
    double shortest = 0, since = -1, first = -1;
    for (int i = 0; i < count; i++) {
        const bake_curve_key *key = &curve->keys.items[i];
        const bool on = key->value != 0 || (!key->holds && i + 1 < count && curve->keys.items[i + 1].value != 0);
        if (on && since < 0) since = i ? key->time : 0;
        if (on || since < 0) continue;
        // (one that a loop starts with goes on from its end)
        if (loops && since == 0) first = key->time;
        else if (shortest == 0 || key->time - since < shortest) shortest = key->time - since;
        since = -1;
    }
    if (loops && (since >= 0 || first >= 0) && !(since == 0 && first < 0)) { // (on all the way around has no end)
        const double around = (since >= 0 ? ends - since : 0) + (first >= 0 ? first : 0);
        if (around > 0 && (shortest == 0 || around < shortest)) shortest = around;
    }
    return shortest;
}

// `    key = [ ... ]` of the row being written: nothing for an empty list, the package's default
static void put_list(sb *out, const char *key, const rows *list)
{
    if (list->count) sb_printf(out, "    %s = [%s],\n", key, list->text.data);
}

static void put_names(sb *out, const char *key, const str *names, const int count)
{
    if (!count) return;
    sb_printf(out, "    %s = [", key);
    for (int i = 0; i < count; i++) {
        if (i) sb_put(out, ", ");
        bake_put_string(out, names[i]);
    }
    sb_put(out, "],\n");
}

static void write_look(const bake_look *look, const int from, rows *into)
{
    sb *t = row(into, "Animator.LookSet");
    sb_printf(t, " clip = Animator.Clip." STR_FMT, STR_ARG(look->clip));
    int_field(t, "set", from + look->set, 0);
    if (look->swaps) {
        field_name(t, "swaps");
        sb_put(t, "true");
    }
    row_end(t);
}

// How the curves of its layers' clips go together, where code asks for one
static void write_curve_nodes(baker *b, const bake_controller *c, sb *out)
{
    static const char *const mixed[] = {"Under", "Layer", "Blend", "Adds", "Override", "DoNotOverride", "ByWeight", "Normalized", "Greatest", "Least", "Base"}; // Animator.Mixed's
    const graph_json *nodes = bake_list(b, c->is, "curveNodes"), *roots = bake_list(b, c->is, "curveRoots");
    rows all = {0}, others = {0};
    for (int i = 0; nodes && i < nodes->count; i++) {
        const graph_json *one = nodes->items[i];
        bake_known(b, one, "a curve's node", "mixed layer first count only weight weighs fades off");
        const str how = bake_text(b, one, "mixed", "Under");
        int is = COUNT(mixed) - 1;
        while (is > 0 && !str_eq_c(how, mixed[is])) is--;
        const int layer = place_of(one, "layer", -1), first = place_of(one, "first", 0), count = place_of(one, "count", 0), only = place_of(one, "only", 0), weighs = place_of(one, "weighs", -1), fades = place_of(one, "fades", -1), off = place_of(one, "off", 0);
        if ((is == 1 && (layer < 0 || layer >= c->counts[BAKE_LAYERS])) || weighs >= c->counts[BAKE_LAYERS] || fades >= c->counts[BAKE_LAYERS] || off < 0 || off >= c->counts[BAKE_STATES])
            bake_fault(b, one, "'layer', 'weighs' and 'fades' must be the places of 'layers', and 'off' of 'states'");
        if (is > 1 && (count < 1 || first <= i || first + count > nodes->count)) // So that none is in itself
            bake_fault(b, one, "'first' and 'count' must be the places of nodes after this one");
        if (only && (only < 0 || only >= count)) bake_fault(b, one, "'only' must be one of its 'count'");
        sb *t = row(&all, "Animator.CurveNode");
        if (is) sb_printf(t, " mixed = Animator.Mixed.%s", mixed[is]);
        int_field(t, "layer", layer, -1);
        int_field(t, "first", first, 0);
        int_field(t, "count", count, 0);
        int_field(t, "only", only, 0);
        const double weight = bake_number(b, one, "weight", 1);
        if (weight != 1) {
            field_name(t, "weight");
            bake_put_float(t, weight);
        }
        int_field(t, "weighs", weighs, -1);
        int_field(t, "fades", fades, -1);
        int_field(t, "off", off, 0);
        row_end(t);
    }
    for (int i = 0; roots && i < roots->count; i++) {
        bake_known(b, roots->items[i], "a curve's root", "name node");
        const int node = place_of(roots->items[i], "node", 0);
        if (!nodes || node < 0 || node >= nodes->count) bake_fault(b, roots->items[i], "'node' must be one of 'curveNodes'");
        sb *t = row(&others, "Animator.CurveRoot");
        int_field(t, "hash", bake_name_hash(bake_text(b, roots->items[i], "name", ""), c->folds), 0);
        int_field(t, "node", node, 0);
        row_end(t);
    }
    put_list(out, "curveNodes", &all);
    put_list(out, "curveRoots", &others);
}

void bake_controller_write(baker *b, const bake_controller *c)
{
    controller_rows r = {.own_motions = -1};
    const graph_json *is = c->is;
    check_hashes(b, c, c->parameters.items, c->parameters.count, "parameters");
    check_hashes(b, c, c->states.items, c->states.count, "states");
    check_hashes(b, c, c->paths.items, c->paths.count, "states");
    for (int i = 0; i < c->parameters.count; i++) {
        sb *t = row(&r.parameters, "Animator.Parameter");
        const int kind = c->kinds.items[i] == BAKE_FLAG ? 2 : c->kinds.items[i];
        if (kind) sb_printf(t, " kind = Animator.ParameterKind.%s", kind_names[kind]);
        write_fields(b, c, graph_json_get(is, "parameters")->items[i], "a parameter", parameter_fields, COUNT(parameter_fields), t);
        if (c->parameters.items[i].len) int_field(t, "hash", bake_name_hash(c->parameters.items[i], c->folds), 0);
        row_end(t);
    }
    for (int i = 0; i < c->counts[BAKE_MACHINES]; i++) {
        const graph_json *one = graph_json_get(is, "machines")->items[i];
        sb *t = row(&r.machines, "Animator.Machine");
        write_fields(b, c, one, "a state machine", machine_fields, COUNT(machine_fields), t);
        write_transitions(b, c, &r, one, "entries", "firstEntry", "entries", t);
        write_transitions(b, c, &r, one, "outs", "firstOut", "outs", t);
        row_end(t);
    }
    VEC(str) tags = {0};
    const bool leaves = bake_controller_leaves(c);
    for (int i = 0; i < c->counts[BAKE_STATES]; i++) {
        const graph_json *one = graph_json_get(is, "states")->items[i];
        sb *t = row(&r.states, "Animator.State");
        write_fields(b, c, one, "a state", state_fields, COUNT(state_fields), t);
        write_transitions(b, c, &r, one, "transitions", "firstTransition", "transitions", t);
        const str tag = bake_text(b, one, "tag", "");
        int_field(t, "hash", bake_name_hash(c->states.items[i], c->folds), 0);
        int_field(t, "pathHash", bake_name_hash(c->paths.items[i], c->folds), 0);
        if (tag.len) int_field(t, "tagHash", bake_name_hash(tag, c->folds), 0);
        if ((leaves || c->curves.count) && state_leaves(one)) {
            field_name(t, "leaves");
            sb_put(t, "true");
        }
        row_end(t);
        vec_push(tags, tag);
    }
    for (int i = 0; i < c->counts[BAKE_LAYERS]; i++)
        write_layer(b, c, &r, graph_json_get(is, "layers")->items[i], c->layers.items[i]);
    for (int i = 0; i < c->counts[BAKE_MOTIONS]; i++) write_motion(b, c, &r, graph_json_get(is, "motions")->items[i]);
    for (int i = 0; i < c->counts[BAKE_EASES]; i++) {
        const graph_json *points = graph_json_get(is, "eases")->items[i];
        for (int k = 0; k < points->count; k++) {
            comma(&r.eases);
            bake_put_float(&r.eases.text, points->items[k]->number);
        }
    }
    for (int i = 0; i < c->counts[BAKE_BONES]; i++) {
        sb *t = row(&r.bones, "Animator.Bone");
        write_fields(b, c, graph_json_get(is, "bones")->items[i], "a bone", bone_fields, COUNT(bone_fields), t);
        row_end(t);
    }
    const graph_json *human = bake_list(b, is, "human");
    for (int i = 0; human && i < human->count; i++) {
        const graph_json *bone = human->items[i];
        if (!whole_number(bone) || bone->number < -1 || bone->number >= c->counts[BAKE_BONES])
            bake_fault(b, bone, "'human' must have places in 'bones', or -1");
        comma(&r.human);
        bake_put_int(&r.human.text, whole_number(bone) ? (int)bone->number : -1);
    }

    sb *out = &b->out;
    sb_printf(out, "data Animator.Controller " STR_FMT "\n{\n", STR_ARG(c->name));
    put_list(out, "parameters", &r.parameters);
    put_names(out, "parameterNames", c->parameters.items, c->parameters.count);
    put_list(out, "layers", &r.layers);
    put_names(out, "layerNames", c->layers.items, c->layers.count);
    put_list(out, "machines", &r.machines);
    put_list(out, "states", &r.states);
    put_names(out, "stateNames", c->states.items, c->states.count);
    put_names(out, "statePaths", c->paths.items, c->paths.count);
    put_names(out, "stateTags", tags.items, tags.count);
    put_list(out, "transitions", &r.transitions);
    put_list(out, "conditions", &r.conditions);
    put_list(out, "motions", &r.motions);
    put_list(out, "children", &r.children);
    put_list(out, "planes", &r.planes);
    put_list(out, "triangles", &r.triangles);
    put_list(out, "eases", &r.eases);
    put_list(out, "marks", &r.marks);
    if (bake_flag(b, is, "blendClocks", false)) sb_printf(out, "    blendClocks = %d,\n", r.clocks);
    if (bake_flag(b, is, "goesOn", false)) sb_put(out, "    goesOn = true,\n");
    if (bake_flag(b, is, "startsInDefault", false)) sb_put(out, "    startsInDefault = true,\n");
    if (bake_flag(b, is, "unityStates", false)) sb_put(out, "    unityStates = true,\n");
    const int groups = place_of(is, "groups", 0);
    if (groups > 0) sb_printf(out, "    groups = %d,\n", groups);
    put_list(out, "syncedMotions", &r.synced);
    put_list(out, "bones", &r.bones);
    put_names(out, "boneNames", c->bones.items, c->bones.count);
    put_list(out, "masks", &r.masks);
    put_list(out, "shares", &r.shares);
    put_list(out, "human", &r.human);
    if (bake_flag(b, is, "boneHashes", false) && c->bones.count) {
        check_hashes(b, c, c->bones.items, c->bones.count, "bones");
        sb_put(out, "    boneHashes = [");
        for (int i = 0; i < c->bones.count; i++) {
            if (i) sb_put(out, ", ");
            bake_put_int(out, c->bones.items[i].len ? bake_name_hash(c->bones.items[i], c->folds) : 0);
        }
        sb_put(out, "],\n");
    }
    if (c->tells) {
        sb_put(out, "    tellsClips = true,\n    hash = ");
        bake_put_int(out, bake_name_hash(c->name, false));
        sb_put(out, ",\n");
    }
    if (leaves || c->curves.count) {
        const int before = leaves ? look_sets(c) : 0;
        rows looks = {0};
        for (int i = 0; leaves && i < c->looks.count; i++) write_look(&c->looks.items[i], 0, &looks);
        for (int i = 0; i < c->curve_looks.count; i++) write_look(&c->curve_looks.items[i], before, &looks);
        put_list(out, "looks", &looks);
        sb_printf(out, "    lookSets = %d,\n%s", before, c->mixes ? "    mixesLooks = true,\n" : "");
        rows curves = {0};
        for (int i = 0; i < c->curves.count; i++) {
            const bake_curve *curve = &c->curves.items[i];
            sb *t = row(&curves, "Animator.ClipCurve");
            int_field(t, "hash", bake_name_hash(curve->name, false), 0);
            int_field(t, "set", before + curve->set, 0);
            if (!str_eq_c(curve->mixes, "Evenly")) {
                field_name(t, "mixes");
                sb_printf(t, "Animator.Mixes." STR_FMT, STR_ARG(curve->mixes));
            }
            row_end(t);
        }
        put_list(out, "clipCurves", &curves);
        if (c->curves.count) {
            sb_printf(out, "    curveSets = %d,\n", curve_sets(c));
            if (!c->curve_looks.count) sb_printf(out, "%s", bake_flag(b, is, "deterministic", false) ? "    deterministic = true,\n" : "");
            else if (bake_controller_keeps(c)) sb_put(out, "    curvesKeep = true,\n");
        }
    }
    write_curve_nodes(b, c, out);
    if (bake_flag(b, is, "stacked", false)) sb_put(out, "    stacked = true,\n");
    if (bake_flag(b, is, "tellsShares", false)) sb_put(out, "    tellsShares = true,\n");
    put_vector(b, is, "forward", "float3", 3, out);
    const bool placed = put_vector(b, is, "rigPosition", "float3", 3, out);
    const bool turned = put_vector(b, is, "rigRotation", "quaternion", 4, out);
    const bool sized = put_vector(b, is, "rigScale", "float3", 3, out);
    if (placed || turned || sized) sb_put(out, "    rigged = true,\n");
    sb_put(out, "}\n\n");
}

void bake_clip_write(baker *b, const bake_clip *clip, const bool folds)
{
    const graph_json *is = clip->is;
    sb *out = &b->out;
    const str file = bake_text(b, is, "file", "");
    if (file.len) {
        sb_printf(out, "asset List<byte> S_" STR_FMT " = ", STR_ARG(clip->name));
        bake_put_string(out, file);
        sb_put(out, ";\n");
    }
    const float length = (float)bake_number(b, is, "length", 1);
    const int frames = place_of(is, "frames", 0);
    sb_printf(out, "data Animator.Clip " STR_FMT "\n{\n    length = ", STR_ARG(clip->name));
    bake_put_float(out, length);
    if (bake_flag(b, is, "loop", false)) sb_put(out, ", loop = true");
    // The last sample is at the clip's end, however long it is: a rate that isn't theirs would leave the last pose out
    if (frames > 1 && length > 0) {
        sb_put(out, ", rate = ");
        bake_put_float(out, (frames - 1) / (double)length);
    }
    sb_printf(out, ", frames = %d, tracks = %d,\n", frames, place_of(is, "tracks", 0));
    const graph_json *tracks = bake_list(b, is, "trackOf");
    if (tracks && tracks->count) {
        sb_put(out, "    trackOf = [");
        for (int i = 0; i < tracks->count; i++) {
            if (!whole_number(tracks->items[i])) bake_fault(b, tracks->items[i], "'trackOf' must have whole numbers");
            sb_printf(out, "%s%d", i ? ", " : "", whole_number(tracks->items[i]) ? (int)tracks->items[i]->number : -1);
        }
        sb_put(out, "],\n");
    }
    if (file.len) sb_printf(out, "    samples = S_" STR_FMT ",\n", STR_ARG(clip->name));
    if (bake_flag(b, is, "rooted", false)) sb_put(out, "    rooted = true,\n");
    const graph_json *events = bake_list(b, is, "events");
    if (events && events->count) {
        // In their times' order, those of one time in the order they're given
        int *order = arena_alloc(sizeof *order * (size_t)events->count);
        for (int i = 0; i < events->count; i++) {
            const double time = bake_number(b, events->items[i], "time", 0);
            int k = i;
            for (; k > 0 && bake_number(b, events->items[order[k - 1]], "time", 0) > time; k--) order[k] = order[k - 1];
            order[k] = i;
        }
        rows all = {0};
        VEC(str) functions = {0};
        VEC(str) texts = {0};
        for (int i = 0; i < events->count; i++) {
            const graph_json *one = events->items[order[i]];
            const str function = clip->functions.items[order[i]];
            sb *t = row(&all, "Animator.ClipEvent");
            const double time = bake_number(b, one, "time", 0), number = bake_number(b, one, "float", 0);
            if (time != 0) {
                field_name(t, "time");
                bake_put_float(t, time);
            }
            int_field(t, "kind", bake_name_hash(function, folds), 0);
            if (number != 0) {
                field_name(t, "floatParameter");
                bake_put_float(t, number);
            }
            int_field(t, "intParameter", place_of(one, "int", 0), 0);
            const double least = bake_number(b, one, "least", 0);
            if (least != 0) {
                field_name(t, "least");
                bake_put_float(t, least);
            }
            if (bake_flag(b, one, "follows", false)) {
                field_name(t, "follows");
                sb_put(t, "true");
            }
            if (graph_json_get(one, "lastsUntil")) {
                field_name(t, "lastsUntil");
                bake_put_float(t, bake_number(b, one, "lastsUntil", 0));
                if (bake_flag(b, one, "ends", false)) {
                    field_name(t, "ends");
                    sb_put(t, "true");
                }
                int_field(t, "lasting", place_of(one, "lasting", 0), 0);
            }
            row_end(t);
            vec_push(functions, function);
            vec_push(texts, bake_text(b, one, "string", ""));
        }
        put_list(out, "events", &all);
        put_names(out, "eventFunctions", functions.items, functions.count);
        put_names(out, "eventStrings", texts.items, texts.count);
    }
    if (clip->curves.count) {
        rows curves = {0}, all = {0};
        for (int i = 0; i < clip->curves.count; i++) {
            const bake_clip_curve *one = &clip->curves.items[i];
            sb *t = row(&curves, "Animator.Curve");
            int_field(t, "hash", bake_name_hash(one->name, folds), 0);
            int_field(t, "firstKey", all.count, 0);
            int_field(t, "keys", one->keys.count, 0);
            row_end(t);
            for (int k = 0; k < one->keys.count; k++) {
                const bake_curve_key *key = &one->keys.items[k];
                t = row(&all, "Animator.Key");
                if (key->time != 0) {
                    field_name(t, "time");
                    bake_put_float(t, key->time);
                }
                if (key->value != 0) {
                    field_name(t, "value");
                    bake_put_float(t, key->value);
                }
                if (key->holds) {
                    field_name(t, "holds");
                    sb_put(t, "true");
                }
                row_end(t);
            }
        }
        put_list(out, "curves", &curves);
        put_list(out, "keys", &all);
    }
    const str called = bake_text(b, is, "called", "");
    if (called.len) {
        sb_put(out, "    hash = ");
        bake_put_int(out, bake_name_hash(called, folds));
        sb_put(out, "\n");
    }
    sb_put(out, "}\n\n");
}

static const bake_event *event_of(const bake_events *events, const str function, const bool folds)
{
    for (int i = 0; i < events->count; i++) {
        if (bake_name_is(events->items[i].function, function, folds)) return &events->items[i];
    }
    return NULL;
}

// The events the controller's states send as they're `when` ("entered" or "left")
static void write_changes(baker *b, const bake_controller *c, const char *when, const bake_events *events, sb *out)
{
    const graph_json *states = graph_json_get(c->is, "states");
    for (int i = 0; i < c->counts[BAKE_STATES]; i++) {
        const graph_json *sends = bake_list(b, states->items[i], when);
        for (int k = 0; sends && k < sends->count; k++) {
            const graph_json *is = sends->items[k];
            const bake_event *event = is->kind == GJ_STRING ? event_of(events, is->text, c->folds) : NULL;
            if (!event) {
                bake_fault(b, is, "'%s' must be the 'function' of one of 'clipEvents'", when);
                continue;
            }
            sb_printf(out, "        if (a.controller == Animator.Controller." STR_FMT " && c.state == %d && %sc.entered) this.Send(" STR_FMT " { });\n",
                      STR_ARG(c->name), i, strcmp(when, "entered") == 0 ? "" : "!", STR_ARG(event->type));
        }
    }
}

void bake_events_write(baker *b, const bake_clips *clips, const bake_controllers *controllers, const bake_events *events, const bool folds,
                       const char *system, void (*say)(void *user, const bake_clip *clip, const char *problem), void *user)
{
    VEC(int) kinds = {0};
    VEC(str) functions = {0};
    sb cases = {0}, changes = {0};
    for (int i = 0; i < controllers->count; i++) {
        write_changes(b, controllers->items[i], "entered", events, &changes);
        write_changes(b, controllers->items[i], "left", events, &changes);
    }
    for (int i = 0; i < clips->count; i++) {
        const bake_clip *clip = clips->items[i];
        for (int k = 0; k < clip->functions.count; k++) {
            const str function = clip->functions.items[k];
            const bake_event *event = event_of(events, function, folds);
            if (!event) continue; // Not the match's
            bool before = false;
            for (int e = 0; e < k && !before; e++) before = bake_name_is(clip->functions.items[e], function, folds);
            if (before) continue;
            if (event->refused.len) {
                sb why = {0};
                sb_printf(&why, "a clip has the event \"" STR_FMT "\". " STR_FMT, STR_ARG(function), STR_ARG(event->refused));
                say(user, clip, why.data);
                continue;
            }
            const int kind = bake_name_hash(function, folds);
            int had = 0;
            while (had < kinds.count && kinds.items[had] != kind) had++;
            if (had < kinds.count) {
                if (bake_name_is(functions.items[had], function, folds)) continue;
                sb why = {0};
                sb_printf(&why, "the clip events \"" STR_FMT "\" and \"" STR_FMT "\" have the same hash, which says which of the game's "
                                "events a clip sends. Rename one of them", STR_ARG(functions.items[had]), STR_ARG(function));
                say(user, clip, why.data);
                continue;
            }
            vec_push(kinds, kind);
            vec_push(functions, function);
            sb_put(&cases, "            case ");
            bake_put_int(&cases, kind);
            sb_printf(&cases, ": this.Send(" STR_FMT " {", STR_ARG(event->type));
            const struct { str field; const char *from; } fields[] = {
                {event->number, "e.floatParameter"}, {event->whole, "e.intParameter"}, {event->text, "e.clip.eventStrings[e.index]"},
            };
            const char *between = " ";
            for (int f = 0; f < COUNT(fields); f++) {
                if (!fields[f].field.len) continue;
                sb_printf(&cases, "%s" STR_FMT " = %s", between, STR_ARG(fields[f].field), fields[f].from);
                between = ", ";
            }
            sb_put(&cases, " }); break;\n");
        }
    }
    if (!cases.len && !changes.len) return;
    sb_printf(&b->out, "// Each event a clip passed in this tick's step%s, sent to its animator's entity as the game's event of its name\n"
                       "[After(Animator.AnimatorStages.Step)]\nsystem %s(Animator.Animated a)\n{\n",
              changes.len ? ", and those of the states entered and left in it" : "", system);
    if (cases.len) sb_printf(&b->out, "    foreach (var e in a.fired)\n    {\n        switch (e.kind)\n        {\n%s        }\n    }\n", cases.data);
    if (changes.len) sb_printf(&b->out, "    foreach (var c in a.changes)\n    {\n%s    }\n", changes.data);
    sb_put(&b->out, "}\n");
}

// ---------------------------------------------------------------------------
// The names the game's code uses

typedef struct host_animator {
    const char *code;        // What a name that isn't there is said under
    const char *parameter;   // What a parameter is called
    const char *setters[4];  // For each kind
    const char *add_parameter, *add_state, *add_layer, *retype; // What to do in the editor, after "or "
    // What a parameter is set by: its own kind's call alone, or by either number's and by a bool's and a trigger's; a
    // float by an int's too, but no int by a float's
    enum { EXACT, EITHER, WIDENS } takes;
} host_animator;

static const host_animator host_animators[DIAG_HOST_COUNT] = {
    [DIAG_HOST_PURR] = {"", "parameter", {"SetValue", "SetValue", "SetValue", "SetTrigger"}, "add it to the controller",
                        "add it to the controller", "add it to the controller", "change it in the controller", EITHER},
    [DIAG_HOST_UNITY] = {"", "parameter", {"SetFloat", "SetInteger", "SetBool", "SetTrigger"}, "add it in Unity's Animator window",
                         "add the state in Unity's Animator window", "add the layer in Unity's Animator window",
                         "change it in Unity's Animator window", EXACT},
    [DIAG_HOST_GODOT] = {"PGD0201: ", "parameter", {"set_float", "set_integer", "set_bool", "set_trigger"},
                         "name it in a transition's Advance Condition or Advance Expression, or in the PurrAnimator's Blend Parameters",
                         "add the state to the AnimationTree's state machine", "", "compare it so in the AnimationTree's transitions", EITHER},
    [DIAG_HOST_GODOT_CSHARP] = {"PGC0092: ", "parameter", {"SetFloat", "SetInteger", "SetBool", "SetTrigger"},
                                "name it in a transition's Advance Condition or Advance Expression, or in the PurrAnimator's Blend Parameters",
                                "add the state to the AnimationTree's state machine", "", "compare it so in the AnimationTree's transitions", EITHER},
    [DIAG_HOST_WEB] = {"PTS0096: ", "parameter", {"setFloat", "setInteger", "setBool", "setTrigger"}, "add it to the controller's `params`",
                       "add the state to the controller's `states`", "add the layer to the controller's `layers`",
                       "change its type in the controller's `params`", EITHER},
    [DIAG_HOST_UNREAL] = {"PUE0018: ", "variable", {"SetFloat", "SetInteger", "SetBool", "SetBool"}, "add it to the Animation Blueprint's Variables",
                          "add the state to its state machine", "", "change its type in the Animation Blueprint", WIDENS},
};

// The names, but one that is none (a number a graph has in a parameter's place)
static void put_said(sb *out, const str *names, const int count, const bool *only)
{
    int total = 0, said = 0;
    for (int i = 0; i < count; i++) total += names[i].len && (!only || only[i]);
    for (int i = 0; i < count; i++) {
        if (!names[i].len || (only && !only[i])) continue;
        sb_printf(out, "%s\"" STR_FMT "\"", said == 0 ? "" : said == total - 1 ? " and " : ", ", STR_ARG(names[i]));
        said++;
    }
    if (!total) sb_put(out, "none");
}

static const char *an(const char *word)
{
    return strchr("AEIOU", word[0]) ? "an" : "a";
}

// The last name of a path (Armature/Hips/Spine)
static str last_name(const str path)
{
    int at = path.len;
    while (at > 0 && path.ptr[at - 1] != '/') at--;
    return (str){path.ptr + at, path.len - at};
}

bool bake_controller_lacks(const diag_host host, const bake_controller *c, const bake_use *use, sb *problem, sb *fix)
{
    const host_animator *words = &host_animators[host];
    if (str_eq_c(use->kind, "parameter")) {
        const int found = parameter_of(c, use->name);
        if (found < 0) {
            sb_printf(problem, "uses the %s \"" STR_FMT "\", which isn't in the controller. It has ", words->parameter, STR_ARG(use->name));
            put_said(problem, c->parameters.items, c->parameters.count, NULL);
            if (c->parameters.count) sb_printf(fix, "Use one of those, or %s", words->add_parameter);
            else sb_printf(fix, "%c%s", toupper((unsigned char)words->add_parameter[0]), words->add_parameter + 1);
            return true;
        }
        int wanted = -1;
        for (int k = 0; k < BAKE_FLAG; k++) {
            if (str_eq_c(use->type, kind_names[k])) wanted = k;
        }
        const int has = c->kinds.items[found] == BAKE_FLAG ? 2 : c->kinds.items[found];
        if (wanted < 0 || wanted == has) return false;
        if (words->takes != EXACT && (has < 2) == (wanted < 2) && !(words->takes == WIDENS && has == 1)) return false;
        sb_printf(problem, "uses the %s \"" STR_FMT "\" as %s %s, but in the controller it's %s %s", words->parameter, STR_ARG(use->name),
                  an(kind_names[wanted]), kind_names[wanted], an(kind_names[has]), kind_names[has]);
        sb_printf(fix, "Use %s, or %s", words->setters[has], words->retype);
        return true;
    }
    if (str_eq_c(use->kind, "state")) {
        const bool any = use->layer < 0 || use->layer >= c->layers.count;
        bool *in = arena_alloc(sizeof *in * (size_t)(c->states.count + 1));
        for (int k = 0; k < c->states.count; k++) {
            in[k] = any || c->roots.items[k] == c->layer_machines.items[use->layer];
            if (in[k] && (bake_name_is(c->states.items[k], use->name, c->folds) || bake_name_is(c->paths.items[k], use->name, c->folds)))
                return false;
        }
        sb_printf(problem, "uses the state \"" STR_FMT "\", which isn't in the controller", STR_ARG(use->name));
        if (!any) sb_printf(problem, " in layer %d (\"" STR_FMT "\")", use->layer, STR_ARG(c->layers.items[use->layer]));
        sb_put(problem, any ? ". It has " : ". That layer has ");
        put_said(problem, c->states.items, c->states.count, in);
        sb_put(fix, "Use one of those (by name");
        if (c->paths.count) sb_printf(fix, ", or by path like \"" STR_FMT "\"", STR_ARG(c->paths.items[0]));
        sb_printf(fix, "), or %s", words->add_state);
        return true;
    }
    if (str_eq_c(use->kind, "layer")) {
        for (int k = 0; k < c->layers.count; k++) {
            if (bake_name_is(c->layers.items[k], use->name, c->folds)) return false;
        }
        sb_printf(problem, "uses the layer \"" STR_FMT "\", which isn't in the controller. It has ", STR_ARG(use->name));
        put_said(problem, c->layers.items, c->layers.count, NULL);
        sb_put(fix, "Use one of those");
        if (words->add_layer[0]) sb_printf(fix, ", or %s", words->add_layer);
        return true;
    }
    if (str_eq_c(use->kind, "curve")) {
        for (int k = 0; k < c->curve_names.count; k++) {
            if (bake_name_is(c->curve_names.items[k], use->name, c->folds)) return false;
        }
        sb_printf(problem, "uses the curve \"" STR_FMT "\", which none of its animations has", STR_ARG(use->name));
        if (c->curve_names.count) {
            sb_put(problem, ". They have ");
            put_said(problem, c->curve_names.items, c->curve_names.count, NULL);
        }
        sb_put(fix, c->curve_names.count ? "Use one of those, or add it to an animation" : "Add it to one");
        return true;
    }
    if (str_eq_c(use->kind, "bone")) {
        // One whose last name is the one asked is offered
        const str *like = NULL;
        for (int k = 0; k < c->bones.count; k++) {
            if (bake_name_is(c->bones.items[k], use->name, c->folds)) return false;
            if (!like && bake_name_is(last_name(c->bones.items[k]), last_name(use->name), true)) like = &c->bones.items[k];
        }
        sb_printf(problem, "uses the bone \"" STR_FMT "\", which isn't in the controller's %s", STR_ARG(use->name), host == DIAG_HOST_UNITY ? "avatar" : "skeleton");
        if (host == DIAG_HOST_UNITY) sb_put(problem, ". Write a bone as its path under the PurrAnimator's object, with \"/\" between names");
        if (like) {
            sb_printf(fix, "Use \"" STR_FMT "\"", STR_ARG(*like));
        } else if (host == DIAG_HOST_UNITY) {
            if (c->bones.count) sb_printf(fix, "Use a path from the Hierarchy, like \"" STR_FMT "\"", STR_ARG(c->bones.items[c->bones.count - 1]));
            else sb_put(fix, "Give the PurrAnimator an avatar with that bone, or use an AvatarIKGoal for a humanoid's limb");
        } else {
            sb_put(fix, c->bones.count ? "Use one of its bones, like " : "Give the model a skeleton with that bone");
            if (c->bones.count) sb_printf(fix, "\"" STR_FMT "\"", STR_ARG(c->bones.items[c->bones.count - 1]));
        }
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// The file's

typedef struct player {
    const bake_controller *plays;
    const graph_json *classes;
} player;

typedef struct animators {
    baker *b;
    bake_controllers controllers;
    bake_clips clips;
    VEC(player) players;
} animators;

static const bake_controller *controller_named(const animators *a, const str name)
{
    for (int i = 0; i < a->controllers.count; i++) {
        if (str_eq(a->controllers.items[i]->name, name)) return a->controllers.items[i];
    }
    return NULL;
}

static bool plays_as(const player *p, const str of)
{
    for (int i = 0; p->classes && i < p->classes->count; i++) {
        if (p->classes->items[i]->kind == GJ_STRING && str_eq(p->classes->items[i]->text, of)) return true;
    }
    return false;
}

static void say_lack(animators *a, const graph_json *is, const str of, const sb *problem, const sb *fix, const char *which)
{
    baker *b = a->b;
    diag_error_rule(bake_place(b, is), "%s" STR_FMT " %s (%s). %s.", host_animators[b->host].code,
               STR_ARG(of.len ? of : str_from("the code")), problem->data, which, fix->data);
    b->failed = true;
}

// A name the code of a class uses is held to each controller an object of that class plays (code that runs on none is
// purrc's to say). One of an animator only the running game knows (a system's, another object's) is to be in one of the
// match's
static void check_use(animators *a, const graph_json *is)
{
    baker *b = a->b;
    bake_known(b, is, "a use", "class kind name type layer on at");
    const bake_use use = {bake_text(b, is, "kind", ""), bake_text(b, is, "name", ""), bake_text(b, is, "type", ""), place_of(is, "layer", -1)};
    const str of = bake_text(b, is, "class", "");
    const bool own = !bake_text(b, is, "on", "").len; // (else another object's animator)
    // (a curve is 0 where no animation has it, so one that another of the class's controllers has is fine)
    bool had = false;
    for (int i = 0; str_eq_c(use.kind, "curve") && own && i < a->players.count; i++) {
        sb problem = {0}, fix = {0};
        had |= plays_as(&a->players.items[i], of) && !bake_controller_lacks(b->host, a->players.items[i].plays, &use, &problem, &fix);
    }
    for (int i = 0; own && of.len && !had && i < a->players.count; i++) {
        const player *p = &a->players.items[i];
        if (!plays_as(p, of)) continue;
        bool before = false;
        for (int k = 0; k < i && !before; k++) before = a->players.items[k].plays == p->plays && plays_as(&a->players.items[k], of);
        sb problem = {0}, fix = {0};
        if (before || !bake_controller_lacks(b->host, p->plays, &use, &problem, &fix)) continue;
        sb which = {0};
        sb_printf(&which, "controller " STR_FMT, STR_ARG(p->plays->called));
        say_lack(a, is, of, &problem, &fix, which.data);
    }
    if ((own && of.len) || !a->controllers.count) return;
    sb problem = {0}, fix = {0};
    for (int i = 0; i < a->controllers.count; i++) {
        problem = fix = (sb){0};
        if (!bake_controller_lacks(b->host, a->controllers.items[i], &use, &problem, &fix)) return;
    }
    sb which = {0};
    if (a->controllers.count == 1) sb_printf(&which, "controller " STR_FMT, STR_ARG(a->controllers.items[0]->called));
    else sb_printf(&which, "controller " STR_FMT ", and none of the match's %d has it", STR_ARG(a->controllers.items[a->controllers.count - 1]->called),
                   a->controllers.count);
    say_lack(a, is, of, &problem, &fix, which.data);
}

// What's wrong with a clip's event, said at the first controller that plays the clip
static void say_event(void *user, const bake_clip *clip, const char *problem)
{
    animators *a = user;
    const graph_json *at = NULL;
    for (int i = 0; i < a->controllers.count && !at; i++) {
        const bake_controller *c = a->controllers.items[i];
        for (int k = 0; k < c->clips.count && !at; k++) {
            if (str_eq(c->clips.items[k], clip->name)) at = c->is;
        }
    }
    static const char *const codes[DIAG_HOST_COUNT] = {
        [DIAG_HOST_GODOT] = "PGD0202: ", [DIAG_HOST_GODOT_CSHARP] = "PGC0093: ", [DIAG_HOST_WEB] = "PTS0097: ", [DIAG_HOST_UNREAL] = "PUE0018: ",
    };
    const char *code = codes[a->b->host];
    diag_error_rule(bake_place(a->b, at ? at : clip->is), "%s%s", code ? code : "", problem);
    a->b->failed = true;
}

// One of the game's events, its fields the given ones or what purr-cs found of them: a clip's event has one float, one
// int and one string, which an event's one field of each takes
static bake_event read_event(baker *b, const graph_json *is)
{
    bake_known(b, is, "a clip's event", "function type float int string refused fields");
    bake_event event = {bake_text(b, is, "function", ""), bake_text(b, is, "type", ""), bake_text(b, is, "float", ""),
                        bake_text(b, is, "int", ""), bake_text(b, is, "string", ""), bake_text(b, is, "refused", "")};
    const graph_json *fields = bake_list(b, is, "fields");
    for (int i = 0; fields && i < fields->count; i++) {
        bake_known(b, fields->items[i], "a field", "name type");
        const str name = bake_text(b, fields->items[i], "name", ""), type = bake_text(b, fields->items[i], "type", "");
        str *to = str_eq_c(type, "float") ? &event.number : str_eq_c(type, "int") ? &event.whole : str_eq_c(type, "string") ? &event.text : NULL;
        sb why = {0};
        if (to && !to->len) {
            *to = name;
            continue;
        }
        if (to) sb_printf(&why, "`" STR_FMT "` has two " STR_FMT "s, `" STR_FMT "` and `" STR_FMT "`, and a clip's event carries one. Keep one, "
                                "and send the other in a second event", STR_ARG(event.function), STR_ARG(type), STR_ARG(*to), STR_ARG(name));
        else sb_printf(&why, "`" STR_FMT "` of `" STR_FMT "` isn't a float, an int or a string, which is all a clip's event carries. Use one of "
                             "those, or send `" STR_FMT "` from code", STR_ARG(name), STR_ARG(event.function), STR_ARG(event.function));
        if (!event.refused.len) event.refused = (str){why.data, (int)why.len};
    }
    return event;
}

void bake_animators(baker *b, const graph_json *is)
{
    bake_known(b, is, "'animators'", "foldsCase controllers clips clipEvents players uses");
    if (b->failed) return;
    animators a = {.b = b};
    const bool folds = bake_flag(b, is, "foldsCase", false);
    const graph_json *clips = bake_list(b, is, "clips"), *controllers = bake_list(b, is, "controllers"), *uses = bake_list(b, is, "uses");
    for (int i = 0; clips && i < clips->count; i++) {
        bake_clip *clip = bake_clip_read(b, clips->items[i]);
        if (!clip) continue;
        for (int k = 0; k < a.clips.count; k++) {
            if (str_eq(a.clips.items[k]->name, clip->name)) bake_fault(b, clip->is, "two clips are named '" STR_FMT "'", STR_ARG(clip->name));
        }
        vec_push(a.clips, clip);
        bake_clip_write(b, clip, folds);
    }
    for (int i = 0; controllers && i < controllers->count; i++) {
        bake_controller *c = bake_controller_read(b, controllers->items[i], folds);
        if (!c) continue;
        if (controller_named(&a, c->name)) bake_fault(b, c->is, "two controllers are named '" STR_FMT "'", STR_ARG(c->name));
        for (int k = 0; k < c->clips.count; k++) {
            bool found = false;
            for (int n = 0; n < a.clips.count && !found; n++) found = str_eq(a.clips.items[n]->name, c->clips.items[k]);
            if (!found) bake_fault(b, c->is, "the controller plays the clip '" STR_FMT "', which isn't in 'clips'", STR_ARG(c->clips.items[k]));
        }
        vec_push(a.controllers, c);
        for (int k = 0; uses && k < uses->count; k++) { // A flag the code sets as a trigger is one
            const int at = str_eq_c(bake_text(b, uses->items[k], "type", ""), "Trigger") ? parameter_of(c, bake_text(b, uses->items[k], "name", "")) : -1;
            if (at >= 0 && c->kinds.items[at] == BAKE_FLAG) c->kinds.items[at] = 3;
        }
        bake_controller_write(b, c);
    }
    const bool whole = !b->failed; // Every controller was read
    const graph_json *events = bake_list(b, is, "clipEvents");
    bake_events sent = {0};
    for (int i = 0; events && i < events->count; i++) vec_push(sent, read_event(b, events->items[i]));
    bake_events_write(b, &a.clips, &a.controllers, &sent, folds, "PurrAnimator_SendClipEvents", say_event, &a);
    const graph_json *players = bake_list(b, is, "players");
    for (int i = 0; players && i < players->count; i++) {
        const graph_json *one = players->items[i];
        bake_known(b, one, "a player", "controller classes");
        const player p = {controller_named(&a, bake_text(b, one, "controller", "")), bake_list(b, one, "classes")};
        if (p.plays) vec_push(a.players, p);
        else if (whole) bake_fault(b, one, "a player's 'controller' must be one of 'controllers'");
    }
    if (!whole) return; // A name may be one of a controller that wasn't read
    for (int i = 0; uses && i < uses->count; i++) check_use(&a, uses->items[i]);
}
