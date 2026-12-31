#include "builtins.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "types.h"
#include "say.h"

// Every built-in math function maps to a purr/math.h function named
// purr_<lowercase name>_<type suffix>, for example Math.Dot on float3 is
// purr_dot_f3. Formulas and semantics follow Unity.Mathematics.

static const type T_F = {TY_FLOAT, NULL};
static const type T_D = {TY_DOUBLE, NULL};
static const type T_WHOLE = {TY_INT, NULL};
static const type T_F2 = {TY_FLOAT2, NULL};
static const type T_F3 = {TY_FLOAT3, NULL};
static const type T_COLOR = {TY_COLOR, NULL};
static const type T_STR = {TY_STRING, NULL};
static const type T_CHR = {TY_CHAR, NULL};
static const type T_Q = {TY_QUATERNION, NULL};
static const type T_F4X4 = {TY_FLOAT4X4, NULL};
static const type T_NONE = {TY_VOID, NULL};
static const type T_BOOL = {TY_BOOL, NULL};
static const type T_RECT = {TY_RECT, NULL};

// List<byte> and List<string> in signatures. The table outlives programs, so it can't hold a program's list
// types: these stand for them, and calls match them against the program's own.
static const decl *bytes_decl, *paths_decl;
static decl io_bytes, io_paths;
static const type T_BYTES = {TY_LIST, &io_bytes};
static const type T_PATHS = {TY_LIST, &io_paths};

void builtins_use_io(const decl *bytes, const decl *paths)
{
    bytes_decl = bytes;
    paths_decl = paths;
}

// A signature's type as a program sees it.
static type real_type(const type t)
{
    if (t.decl == &io_bytes && bytes_decl) return (type){TY_LIST, (decl *)bytes_decl};
    if (t.decl == &io_paths && paths_decl) return (type){TY_LIST, (decl *)paths_decl};
    return t;
}

static const char *signature_type_name(const type t)
{
    if (t.decl == &io_bytes) return "List<byte>";
    if (t.decl == &io_paths) return "List<string>";
    return type_name(t);
}

// ---------------------------------------------------------------------------
// Component-wise functions: take float or int scalars and vectors, mixed
// freely as long as the vectors have one size; scalars widen to that size.

static const struct {
    const char *name;
    int argc;
    bool ints; // Works on ints too; otherwise ints convert to float.
} componentwise[] = {
    {"Abs", 1, true}, {"Sign", 1, true}, {"Min", 2, true}, {"Max", 2, true}, {"Clamp", 3, true},
    {"Floor", 1, false}, {"Ceil", 1, false}, {"Round", 1, false}, {"Trunc", 1, false}, {"Frac", 1, false},
    {"Sqrt", 1, false}, {"Rsqrt", 1, false}, {"Saturate", 1, false}, {"Radians", 1, false}, {"Degrees", 1, false},
    {"Sin", 1, false}, {"Cos", 1, false}, {"Tan", 1, false}, {"Asin", 1, false}, {"Acos", 1, false},
    {"Atan", 1, false}, {"Atan2", 2, false}, {"Exp", 1, false}, {"Exp2", 1, false}, {"Log", 1, false},
    {"Log2", 1, false}, {"Log10", 1, false}, {"Pow", 2, false}, {"Step", 2, false},
    {"Lerp", 3, false}, {"Unlerp", 3, false}, {"SmoothStep", 3, false},
};

#define COMPONENTWISE_COUNT (sizeof componentwise / sizeof componentwise[0])

// ---------------------------------------------------------------------------
// Fixed signatures, tried in order; the first whose parameters accept the
// arguments (with implicit int -> float widening) wins.
//
// The table is built once and kept for the whole process, so its strings are
// malloc'd rather than taken from the arena, which the language server resets.

#define MAX_PARAMS 8

typedef struct signature {
    const char *owner;
    const char *name;
    type result;
    int argc;
    type params[MAX_PARAMS];
    const char *c_name;
    const char *param_names; // "center, radius, color", or NULL
    const char *doc;         // One line for editors, or NULL
    unsigned mut;            // A bit per parameter the call changes: the argument's variable itself
    const char *pack;        // The function that makes the one value c_name takes of the arguments, or NULL
    // The parameters a call can leave out, its last `optional`: each one's
    // default as Purr writes it ("false"), which its C function is passed then
    int optional;
    const char *defaults[MAX_PARAMS];
    unsigned out;            // A bit per `out` parameter, which the call makes: its bit in `mut` is set too
} signature;

#define MAX_SIGNATURES 512

static signature signatures[MAX_SIGNATURES];
static int signature_count;

static const char *permanent(const char *s)
{
    const size_t n = strlen(s) + 1;
    char *out = malloc(n);
    if (!out) {
        say_fatal("out of memory");
    }
    memcpy(out, s, n);
    return out;
}

// purr_<lowercase name>_<suffix>, from the arena.
static const char *c_function(const char *name, const type t)
{
    char buf[128];
    int n = snprintf(buf, sizeof buf, "purr_");
    for (const char *p = name; *p && n < (int)sizeof buf - 1; p++) buf[n++] = (char)tolower((unsigned char)*p);
    snprintf(buf + n, sizeof buf - (size_t)n, "_%s", type_suffix(t));
    char *out = arena_alloc(strlen(buf) + 1);
    memcpy(out, buf, strlen(buf));
    return out;
}

static signature *add(const char *owner, const char *name, const type result, const char *c_name,
                      const int argc, const type p0, const type p1, const type p2)
{
    if (signature_count == MAX_SIGNATURES) {
        say_fatal("too many built-in signatures (raise MAX_SIGNATURES)");
    }
    signature *s = &signatures[signature_count++];
    *s = (signature){owner, name, result, argc, {p0, p1, p2, T_NONE, T_NONE, T_NONE}, permanent(c_name), NULL, NULL, 0, NULL, 0, {NULL}, 0};
    return s;
}

// The last parameter of `s` is one a call can leave out, for the value
// `text`, as Purr writes it: `bool overwrite = false`.
static signature *defaulted(signature *s, const char *text)
{
    s->optional = 1;
    s->defaults[s->argc - 1] = text;
    return s;
}

// A function from its parameters as Purr writes them: "string text, mut float value", or with one the call
// makes, "string text, out int value".
static void add_written(const char *owner, const char *name, const type result, const char *c_name, const char *params,
                        const char *doc)
{
    signature *s = add(owner, name, result, c_name, 0, T_NONE, T_NONE, T_NONE);
    s->doc = doc;
    sb names = {0};
    for (const char *p = params; *p;) {
        const char *end = strchr(p, ',');
        const size_t n = end ? (size_t)(end - p) : strlen(p);
        char buf[64];
        snprintf(buf, sizeof buf, "%.*s", (int)n, p);
        const bool out = strncmp(buf, "out ", 4) == 0;
        const bool mut = out || strncmp(buf, "mut ", 4) == 0; // An out one goes by address too
        char *type_text = buf + (mut ? 4 : 0);
        char *space = strchr(type_text, ' ');
        *space = '\0';
        type t = {TY_ERROR, NULL};
        if (strcmp(type_text, "string") == 0) t = T_STR;
        else builtin_type_named(str_from(type_text), &t);
        if (out) s->out |= 1u << s->argc;
        if (mut) s->mut |= 1u << s->argc;
        s->params[s->argc++] = t;
        sb_printf(&names, "%s%s", names.len ? ", " : "", space + 1);
        p = end ? end + 2 : p + n;
    }
    s->param_names = permanent(names.data ? names.data : "");
}

// What Math's functions on vectors, rotations and matrices do, one for every size. An editor shows a text that several
// overloads share once, by its address.
static const char *math_doc(const char *name, const char *param_names)
{
    static const struct {
        const char *name;
        const char *param_names; // NULL for any
        const char *doc;
    } docs[] = {
        {"Dot", NULL, "The dot product: above 0 where both point the same way, 0 at a right angle, below 0 where they "
         "point apart."},
        {"Length", NULL, "The vector's length."},
        {"LengthSq", NULL, "The vector's length squared. It is cheaper than `Length` when you only compare lengths."},
        {"Distance", NULL, "The distance between two points."},
        {"DistanceSq", NULL, "The distance between two points, squared. It is cheaper than `Distance` when you only "
         "compare distances."},
        {"Reflect", NULL, "The direction after bouncing off a surface. `normal` is the way the surface faces, with "
         "length 1."},
        {"Csum", NULL, "The sum of the vector's components."},
        {"Cmin", NULL, "The vector's smallest component."},
        {"Cmax", NULL, "The vector's largest component."},
        {"Cross", NULL, "The cross product: a vector at a right angle to both."},
        {"Mul", "a, b", "Combines both: the result applies `b`, then `a`."},
        {"Mul", "rotation, vector", "The vector turned by the rotation."},
        {"Mul", "matrix, vector", "The vector multiplied by the matrix."},
        {"Rotate", "rotation, vector", "The vector turned by the rotation."},
        {"Rotate", "matrix, vector", "A direction through the matrix: turned and scaled, but not moved."},
        {"Transform", NULL, "A point through the matrix: scaled, turned and moved."},
        {"Inverse", "rotation", "The rotation that undoes this one."},
        {"Inverse", "matrix", "The matrix that undoes this one. A matrix whose determinant is 0 has none."},
        {"Conjugate", NULL, "The rotation that undoes this one, if its length is 1. It is cheaper than `Inverse`."},
        {"Slerp", NULL, "Turns from `a` to `b` by `t`, the shortest way and at an even speed."},
        {"Nlerp", NULL, "Turns from `a` to `b` by `t`, the shortest way. It is cheaper than `Slerp`, but its speed "
         "isn't quite even."},
        {"Forward", NULL, "The way +z points after the rotation."},
        {"Up", NULL, "The way +y points after the rotation."},
        {"Right", NULL, "The way +x points after the rotation."},
        {"Angle", NULL, "The angle between two rotations, in radians."},
        {"Transpose", NULL, "The matrix with its rows and columns swapped."},
        {"Determinant", NULL, "How much the matrix scales area or volume. It can't be inverted if this is 0."},
    };
    for (size_t i = 0; i < sizeof docs / sizeof docs[0]; i++) {
        if (strcmp(docs[i].name, name) == 0 && (!docs[i].param_names || strcmp(docs[i].param_names, param_names) == 0)) return docs[i].doc;
    }
    return NULL;
}

// Its parameters' names, as calls and editors show them: "a, b"
static signature *named(signature *s, const char *param_names)
{
    s->param_names = param_names;
    s->doc = math_doc(s->name, param_names);
    return s;
}

static void describe(signature *s, const char *param_names, const char *doc)
{
    s->param_names = param_names;
    s->doc = doc;
}

static void build_signatures(void)
{
    if (signature_count > 0) return;

    const type transfer_types[] = {T_F, T_F3, T_COLOR};
    for (int i = 0; i < 3; i++) {
        const type t = transfer_types[i];
        describe(add("Math", "ToLinear", t, c_function("tolinear", t), 1, t, T_NONE, T_NONE), "value",
                 "Converts sRGB to linear light. RGB is clamped to 0 to 1 and NaN gives 0. A color keeps its alpha.");
        describe(add("Math", "ToDisplay", t, c_function("todisplay", t), 1, t, T_NONE, T_NONE), "value",
                 "Converts linear light to sRGB. RGB is clamped to 0 to 1 and NaN gives 0. A color keeps its alpha.");
    }

    for (int n = 2; n <= 4; n++) {
        const type v = vector_type(true, n);
        named(add("Math", "Dot", T_F, c_function("dot", v), 2, v, v, T_NONE), "a, b");
        named(add("Math", "Length", T_F, c_function("length", v), 1, v, T_NONE, T_NONE), "vector");
        named(add("Math", "LengthSq", T_F, c_function("lengthsq", v), 1, v, T_NONE, T_NONE), "vector");
        named(add("Math", "Distance", T_F, c_function("distance", v), 2, v, v, T_NONE), "a, b");
        named(add("Math", "DistanceSq", T_F, c_function("distancesq", v), 2, v, v, T_NONE), "a, b");
        describe(add("Math", "Normalize", v, c_function("normalize", v), 1, v, T_NONE, T_NONE), "vector",
                 "The vector scaled to length 1, or zero if it is too short to have a direction.");
        named(add("Math", "Reflect", v, c_function("reflect", v), 2, v, v, T_NONE), "direction, normal");
        named(add("Math", "Csum", T_F, c_function("csum", v), 1, v, T_NONE, T_NONE), "vector");
        named(add("Math", "Cmin", T_F, c_function("cmin", v), 1, v, T_NONE, T_NONE), "vector");
        named(add("Math", "Cmax", T_F, c_function("cmax", v), 1, v, T_NONE, T_NONE), "vector");
    }
    named(add("Math", "Cross", T_F3, "purr_cross_f3", 2, T_F3, T_F3, T_NONE), "a, b");
    for (int n = 1; n <= 4; n++) {
        const type v = vector_type(false, n);
        const type f = vector_type(true, n);
        describe(add("Math", "AsInt", v, c_function("asint", f), 1, f, T_NONE, T_NONE), "value",
                 "The same 32 bits read as an int. `Math.AsFloat` reverses it.");
        describe(add("Math", "AsFloat", f, c_function("asfloat", v), 1, v, T_NONE, T_NONE), "bits",
                 "The same 32 bits read as a float. `Math.AsInt` reverses it.");
        describe(add("Math", "Hash", (type){TY_INT, NULL}, c_function("hash", v), 1, v, T_NONE, T_NONE), "value",
                 "A random-looking int from 0 to 2147483647. The same value always gives the same number: "
                 "`Math.Hash(int3(x, y, seed)) % 6`.");
    }
    describe(add("Math", "Hash", (type){TY_INT, NULL}, "purr_hash_l", 1, (type){TY_LONG, NULL}, T_NONE, T_NONE), "value",
             "A random-looking int from 0 to 2147483647. The same value always gives the same number.");
    for (int n = 1; n <= 4; n++) {
        const type f = vector_type(true, n);
        describe(add("Math", "Hash", (type){TY_INT, NULL}, c_function("hash", f), 1, f, T_NONE, T_NONE), "value",
                 "A random-looking int from 0 to 2147483647. The same value always gives the same number. 0 and -0 "
                 "give different ones.");
    }

    // Noise (engine/src/noise.c): a point, and a seed a call can leave out.
    for (int n = 2; n <= 3; n++) {
        const type v = vector_type(true, n);
        describe(defaulted(add("Math", "Perlin", T_F, c_function("perlin", v), 2, v, T_WHOLE, T_NONE), "0"), "point, seed",
                 "Smooth Perlin noise from -1 to 1, with features about one unit across. Scale the point to change "
                 "their size. Another seed gives different noise.");
        describe(defaulted(add("Math", "Simplex", T_F, c_function("simplex", v), 2, v, T_WHOLE, T_NONE), "0"), "point, seed",
                 "Smooth simplex noise from about -1 to 1, with features about one unit across. It shows no grid and "
                 "is cheaper than Perlin in 3D. Another seed gives different noise.");
        describe(defaulted(add("Math", "Cellular", T_F2, c_function("cellular", v), 2, v, T_WHOLE, T_NONE), "0"), "point, seed",
                 "Cellular (Worley) noise: the distance to the nearest point (x) and the second nearest (y), from 0 "
                 "to about 1.4. `y - x` is 0 on cell borders. Another seed gives different noise.");
    }

    // A Random's methods: purr/random.h, with the generator first, by address,
    // as each steps it. Formulas follow Unity.Mathematics' Random.
    const type r_int = {TY_INT, NULL};
    describe(add("Random", "NextInt", r_int, "purr_random_next_int", 0, T_NONE, T_NONE, T_NONE), NULL,
             "A random int from 0 to 2147483647.");
    describe(add("Random", "NextInt", r_int, "purr_random_next_int_below", 1, r_int, T_NONE, T_NONE), "max",
             "A random int from 0 up to, but not including, `max`: `NextInt(6)` gives 0 to 5. Gives 0 if `max` is 0 "
             "or less.");
    describe(add("Random", "NextInt", r_int, "purr_random_next_int_between", 2, r_int, r_int, T_NONE), "min, max",
             "A random int from `min` up to, but not including, `max`: `NextInt(1, 7)` rolls a die. Gives `min` if "
             "`max` isn't greater.");
    describe(add("Random", "NextFloat", T_F, "purr_random_next_float", 0, T_NONE, T_NONE, T_NONE), NULL,
             "A random float from 0 up to, but not including, 1.");
    describe(add("Random", "NextFloat", T_F, "purr_random_next_float_below", 1, T_F, T_NONE, T_NONE), "max",
             "A random float from 0 up to, but not including, `max`. Gives 0 if `max` is 0 or less.");
    describe(add("Random", "NextFloat", T_F, "purr_random_next_float_between", 2, T_F, T_F, T_NONE), "min, max",
             "A random float from `min` up to, but not including, `max`. Gives `min` if `max` isn't greater.");
    describe(add("Random", "NextBool", T_BOOL, "purr_random_next_bool", 0, T_NONE, T_NONE, T_NONE), NULL,
             "Randomly true or false.");
    describe(add("Random", "NextFloat2", T_F2, "purr_random_next_float2", 0, T_NONE, T_NONE, T_NONE), NULL,
             "A random point in the unit square, with components from 0 up to 1.");
    describe(add("Random", "NextFloat2", T_F2, "purr_random_next_float2_between", 2, T_F2, T_F2, T_NONE), "min, max",
             "A random point in the rectangle from `min` to `max`.");
    describe(add("Random", "NextFloat3", T_F3, "purr_random_next_float3", 0, T_NONE, T_NONE, T_NONE), NULL,
             "A random point in the unit cube, with components from 0 up to 1.");
    describe(add("Random", "NextFloat3", T_F3, "purr_random_next_float3_between", 2, T_F3, T_F3, T_NONE), "min, max",
             "A random point in the box from `min` to `max`.");
    describe(add("Random", "NextFloat2Direction", T_F2, "purr_random_next_float2_direction", 0, T_NONE, T_NONE, T_NONE), NULL,
             "A random 2D direction of length 1.");
    describe(add("Random", "NextFloat3Direction", T_F3, "purr_random_next_float3_direction", 0, T_NONE, T_NONE, T_NONE), NULL,
             "A random 3D direction of length 1.");
    describe(add("Random", "NextQuaternionRotation", T_Q, "purr_random_next_quaternion_rotation", 0, T_NONE, T_NONE, T_NONE), NULL,
             "A random rotation.");

    // Double hashes and vector geometry
    for (int n = 1; n <= 4; n++) {
        const type v = double_vector_type(n);
        describe(add("Math", "Hash", (type){TY_INT, NULL}, c_function("hash", v), 1, v, T_NONE, T_NONE), "value",
                 "A random-looking int from 0 to 2147483647. The same value always gives the same number. 0 and -0 "
                 "give different ones.");
    }
    for (int n = 2; n <= 4; n++) {
        const type v = double_vector_type(n);
        const type scalar = {TY_DOUBLE, NULL};
        named(add("Math", "Dot", scalar, c_function("dot", v), 2, v, v, T_NONE), "a, b");
        named(add("Math", "Length", scalar, c_function("length", v), 1, v, T_NONE, T_NONE), "vector");
        named(add("Math", "LengthSq", scalar, c_function("lengthsq", v), 1, v, T_NONE, T_NONE), "vector");
        named(add("Math", "Distance", scalar, c_function("distance", v), 2, v, v, T_NONE), "a, b");
        named(add("Math", "DistanceSq", scalar, c_function("distancesq", v), 2, v, v, T_NONE), "a, b");
        describe(add("Math", "Normalize", v, c_function("normalize", v), 1, v, T_NONE, T_NONE), "vector",
                 "The vector scaled to length 1, or zero if it is too short to have a direction.");
        named(add("Math", "Reflect", v, c_function("reflect", v), 2, v, v, T_NONE), "direction, normal");
        named(add("Math", "Csum", scalar, c_function("csum", v), 1, v, T_NONE, T_NONE), "vector");
        named(add("Math", "Cmin", scalar, c_function("cmin", v), 1, v, T_NONE, T_NONE), "vector");
        named(add("Math", "Cmax", scalar, c_function("cmax", v), 1, v, T_NONE, T_NONE), "vector");
    }
    named(add("Math", "Cross", double_vector_type(3), "purr_cross_d3", 2, double_vector_type(3), double_vector_type(3), T_NONE), "a, b");

    // Quaternions
    named(add("Math", "Dot", T_F, "purr_dot_q", 2, T_Q, T_Q, T_NONE), "a, b");
    describe(add("Math", "Normalize", T_Q, "purr_normalize_q", 1, T_Q, T_NONE, T_NONE), "rotation",
             "The quaternion scaled to length 1, or the identity if it is too short, like one that was never set.");
    named(add("Math", "Mul", T_Q, "purr_mul_q", 2, T_Q, T_Q, T_NONE), "a, b");
    named(add("Math", "Mul", T_F3, "purr_rotate_q", 2, T_Q, T_F3, T_NONE), "rotation, vector");
    named(add("Math", "Rotate", T_F3, "purr_rotate_q", 2, T_Q, T_F3, T_NONE), "rotation, vector");
    named(add("Math", "Inverse", T_Q, "purr_inverse_q", 1, T_Q, T_NONE, T_NONE), "rotation");
    named(add("Math", "Conjugate", T_Q, "purr_conjugate_q", 1, T_Q, T_NONE, T_NONE), "rotation");
    named(add("Math", "Slerp", T_Q, "purr_slerp_q", 3, T_Q, T_Q, T_F), "a, b, t");
    named(add("Math", "Nlerp", T_Q, "purr_nlerp_q", 3, T_Q, T_Q, T_F), "a, b, t");
    named(add("Math", "Forward", T_F3, "purr_forward_q", 1, T_Q, T_NONE, T_NONE), "rotation");
    named(add("Math", "Up", T_F3, "purr_up_q", 1, T_Q, T_NONE, T_NONE), "rotation");
    named(add("Math", "Right", T_F3, "purr_right_q", 1, T_Q, T_NONE, T_NONE), "rotation");
    named(add("Math", "Angle", T_F, "purr_angle_q", 2, T_Q, T_Q, T_NONE), "a, b");

    // Matrices
    for (int n = 2; n <= 4; n++) {
        const type m = matrix_type(n);
        const type v = vector_type(true, n);
        char mul_vec[64];
        snprintf(mul_vec, sizeof mul_vec, "purr_mul_%s_%s", type_suffix(m), type_suffix(v));
        named(add("Math", "Mul", m, c_function("mul", m), 2, m, m, T_NONE), "a, b");
        named(add("Math", "Mul", v, mul_vec, 2, m, v, T_NONE), "matrix, vector");
        named(add("Math", "Transpose", m, c_function("transpose", m), 1, m, T_NONE, T_NONE), "matrix");
        named(add("Math", "Inverse", m, c_function("inverse", m), 1, m, T_NONE, T_NONE), "matrix");
        named(add("Math", "Determinant", T_F, c_function("determinant", m), 1, m, T_NONE, T_NONE), "matrix");
    }
    named(add("Math", "Transform", T_F3, "purr_transform_f4x4", 2, T_F4X4, T_F3, T_NONE), "matrix, point");
    named(add("Math", "Rotate", T_F3, "purr_rotate_f4x4", 2, T_F4X4, T_F3, T_NONE), "matrix, vector");

    // Double matrices
    for (int n = 2; n <= 4; n++) {
        const type m = double_matrix_type(n);
        const type v = double_vector_type(n);
        char mul_vec[64];
        snprintf(mul_vec, sizeof mul_vec, "purr_mul_%s_%s", type_suffix(m), type_suffix(v));
        named(add("Math", "Mul", m, c_function("mul", m), 2, m, m, T_NONE), "a, b");
        named(add("Math", "Mul", v, mul_vec, 2, m, v, T_NONE), "matrix, vector");
        named(add("Math", "Transpose", m, c_function("transpose", m), 1, m, T_NONE, T_NONE), "matrix");
        named(add("Math", "Inverse", m, c_function("inverse", m), 1, m, T_NONE, T_NONE), "matrix");
        named(add("Math", "Determinant", T_D, c_function("determinant", m), 1, m, T_NONE, T_NONE), "matrix");
    }
    named(add("Math", "Transform", double_vector_type(3), "purr_transform_d4x4", 2, double_matrix_type(4), double_vector_type(3), T_NONE), "matrix, point");
    named(add("Math", "Rotate", double_vector_type(3), "purr_rotate_d4x4", 2, double_matrix_type(4), double_vector_type(3), T_NONE), "matrix, vector");

    // Ways to build quaternions and matrices
    describe(add("quaternion", "AxisAngle", T_Q, "purr_axisangle_q", 2, T_F3, T_F, T_NONE),
             "axis, angle", "A rotation of `angle` radians around `axis`.");
    describe(add("quaternion", "Euler", T_Q, "purr_euler_q", 1, T_F3, T_NONE, T_NONE),
             "radians", "A rotation from Euler angles in radians: Z first, then X, then Y.");
    signature *euler = add("quaternion", "Euler", T_Q, "purr_euler_q", 3, T_F, T_F, T_F);
    euler->pack = "purr_f3";
    describe(euler, "x, y, z", "A rotation from Euler angles in radians: Z first, then X, then Y.");
    describe(add("quaternion", "LookRotation", T_Q, "purr_lookrotation_q", 2, T_F3, T_F3, T_NONE),
             "forward, up", "A rotation that looks along `forward`, with `up` pointing up.");
    describe(add("quaternion", "FromToRotation", T_Q, "purr_fromto_q", 2, T_F3, T_F3, T_NONE),
             "from, to", "The shortest rotation from one direction to another. Their lengths don't matter. A zero or "
                         "invalid direction gives the identity.");
    describe(add("float4x4", "TRS", T_F4X4, "purr_trs_f4x4", 3, T_F3, T_Q, T_F3),
             "translation, rotation, scale", "A transform: scale, then rotate, then translate.");
    describe(add("float4x4", "Translate", T_F4X4, "purr_translate_f4x4", 1, T_F3, T_NONE, T_NONE),
             "translation", "A translation matrix.");
    describe(add("float4x4", "Scale", T_F4X4, "purr_scaling_f4x4", 1, T_F3, T_NONE, T_NONE),
             "scale", "A scale matrix, without rotation or translation.");
    signature *perspective = add("float4x4", "PerspectiveFov", T_F4X4, "purr_perspectivefov_f4x4", 3, T_F, T_F, T_F);
    perspective->argc = 4;
    perspective->params[3] = T_F;
    describe(perspective, "verticalFov, aspect, near, far",
             "A perspective projection from `near` to `far`. `verticalFov` is in radians and `aspect` is the screen's "
             "width divided by its height. The camera looks down -z.");
    signature *ortho = add("float4x4", "Ortho", T_F4X4, "purr_ortho_f4x4", 3, T_F, T_F, T_F);
    ortho->argc = 4;
    ortho->params[3] = T_F;
    describe(ortho, "width, height, near, far",
             "An orthographic projection: a box of `width` by `height` from `near` to `far`, without perspective.");

    describe(add("double4x4", "TRS", double_matrix_type(4), "purr_trsq_d4x4", 3, double_vector_type(3), T_Q, double_vector_type(3)),
             "translation, rotation, scale", "A transform: scale, then rotate, then translate.");
    describe(add("double4x4", "TRS", double_matrix_type(4), "purr_trs_d4x4", 3, double_vector_type(3), double_matrix_type(3), double_vector_type(3)),
             "translation, rotation, scale", "A transform: scale, then rotate, then translate.");
    describe(add("double4x4", "Translate", double_matrix_type(4), "purr_translate_d4x4", 1, double_vector_type(3), T_NONE, T_NONE),
             "translation", "A translation matrix.");
    describe(add("double4x4", "Scale", double_matrix_type(4), "purr_scaling_d4x4", 1, double_vector_type(3), T_NONE, T_NONE),
             "scale", "A scale matrix, without rotation or translation.");
    signature *double_perspective = add("double4x4", "PerspectiveFov", double_matrix_type(4), "purr_perspectivefov_d4x4", 3, T_D, T_D, T_D);
    double_perspective->argc = 4;
    double_perspective->params[3] = T_D;
    describe(double_perspective, "verticalFov, aspect, near, far",
             "A perspective projection in double precision, from `near` to `far`. `verticalFov` is in radians and "
             "`aspect` is the screen's width divided by its height. The camera looks down -z.");
    signature *double_ortho = add("double4x4", "Ortho", double_matrix_type(4), "purr_ortho_d4x4", 3, T_D, T_D, T_D);
    double_ortho->argc = 4;
    double_ortho->params[3] = T_D;
    describe(double_ortho, "width, height, near, far",
             "An orthographic projection in double precision: a box of `width` by `height` from `near` to `far`, "
             "without perspective.");

    // Text's methods: purr/text.h, with the text first. Positions and lengths
    // count characters, and are clamped to the text, never out of range.
    const type t_int = {TY_INT, NULL};
    // Shards: what a sharded game's code can ask about the border
    describe(add("Shards", "Owns", T_BOOL, "purr_shard_owns_now", 1, (type){TY_ENTITY, NULL}, T_NONE, T_NONE), "entity",
             "Whether this shard owns the entity now, so code here can change it without waiting. Always true if the "
             "match isn't sharded.");
    describe(add("Shards", "Together", T_NONE, "purr_shard_together", 2, (type){TY_ENTITY, NULL}, (type){TY_ENTITY, NULL}, T_NONE),
             "a, b",
             "For libraries: keeps two entities that affect each other on the same shard until `Shards.Apart(a, b)` "
             "is called as many times. Does nothing in a game that isn't sharded.");
    {
        const type kinds[4] = {{TY_FLOAT3, NULL}, {TY_DOUBLE3, NULL}, {TY_FLOAT2, NULL}, {TY_DOUBLE2, NULL}};
        for (int i = 0; i < 4; i++) {
            describe(add("Shards", "Spans", T_NONE, "purr_shard_spans", 3, (type){TY_ENTITY, NULL}, kinds[i], kinds[i]),
                     "entity, center, size",
                     "For libraries: says which box the entity covers this tick, so every shard near it gets a copy. "
                     "Call it each tick. Does nothing in a game that isn't sharded; check `Shards.on` before you "
                     "compute the box.");
        }
    }
    describe(add("Shards", "Apart", T_NONE, "purr_shard_apart", 2, (type){TY_ENTITY, NULL}, (type){TY_ENTITY, NULL}, T_NONE),
             "a, b",
             "For libraries: undoes one `Shards.Together(a, b)`. Does nothing in a game that isn't sharded.");
    describe(add("Shards", "Of", t_int, "purr_shard_of", 1, (type){TY_ENTITY, NULL}, T_NONE, T_NONE), "entity",
             "The number of the shard that owns the entity, from 0, or -1 if this machine doesn't follow it. Use it "
             "in views and local handlers. Always 0 in a game that isn't sharded.");
    // Debug: output for whoever runs the game, which changes nothing in the match
    describe(add("Debug", "Log", T_NONE, "purr_debug_log", 1, T_STR, T_NONE, T_NONE), "text",
             "Logs a line. A tick that runs again after a rollback logs again, so include `Time.tick` when you log "
             "match state.");
    describe(defaulted(add("Debug", "Assert", T_NONE, "purr_debug_assert", 2, T_BOOL, T_STR, T_NONE), "\"\""), "condition, message",
             "Stops the program if the condition is false, and prints the file, the line and the message.");
    describe(add("string", "Contains", T_BOOL, "purr_str_contains", 1, T_STR, T_NONE, T_NONE),
             "value", "Whether the text contains `value`.");
    describe(add("string", "StartsWith", T_BOOL, "purr_str_starts_with", 1, T_STR, T_NONE, T_NONE),
             "value", "Whether the text starts with `value`.");
    describe(add("string", "EndsWith", T_BOOL, "purr_str_ends_with", 1, T_STR, T_NONE, T_NONE),
             "value", "Whether the text ends with `value`.");
    describe(add("string", "IndexOf", t_int, "purr_str_index_of", 1, T_STR, T_NONE, T_NONE),
             "value", "The index of the first `value` in the text, or -1 if there is none.");
    describe(add("string", "IndexOf", t_int, "purr_str_index_of_from", 2, T_STR, t_int, T_NONE),
             "value, start", "The index of the first `value` from index `start` on, or -1 if there is none.");
    describe(add("string", "LastIndexOf", t_int, "purr_str_last_index_of", 1, T_STR, T_NONE, T_NONE),
             "value", "The index of the last `value` in the text, or -1 if there is none.");
    // An order of text, the same on every machine
    describe(add("string", "CompareTo", t_int, "purr_str_compare", 1, T_STR, T_NONE, T_NONE),
             "other", "Compares two texts for sorting: below 0 if this one comes first, 0 if they are equal, above 0 "
                      "if `other` does. Upper case comes before lower case: `\"Zebra\"` before `\"apple\"`.");
    describe(add("string", "Substring", T_STR, "purr_str_substring_from", 1, t_int, T_NONE, T_NONE),
             "start", "The text from index `start` to the end.");
    describe(add("string", "Substring", T_STR, "purr_str_substring", 2, t_int, t_int, T_NONE),
             "start, length", "`length` characters of the text, from index `start`.");
    // Methods of a Color and a Rect, called as text's are, with the value first
    // Easing curves: a progress from 0 to 1 shaped, as an animation's is
    describe(add("Math", "EaseIn", T_F, "purr_ease_in_f", 1, T_F, T_NONE, T_NONE), "t",
             "Eases `t` from 0 to 1, starting slowly. Values outside 0 to 1 are clamped, and NaN gives 0.");
    describe(add("Math", "EaseOut", T_F, "purr_ease_out_f", 1, T_F, T_NONE, T_NONE), "t",
             "Eases `t` from 0 to 1, ending slowly. Good for UI that moves into place.");
    describe(add("Math", "EaseInOut", T_F, "purr_ease_in_out_f", 1, T_F, T_NONE, T_NONE), "t",
             "Eases `t` from 0 to 1, slow at both ends. Good for moving from one place to another.");
    describe(add("Math", "EaseInBack", T_F, "purr_ease_in_back_f", 1, T_F, T_NONE, T_NONE), "t",
             "Eases `t` from 0 to 1, moving back a little below 0 before it starts.");
    describe(add("Math", "EaseOutBack", T_F, "purr_ease_out_back_f", 1, T_F, T_NONE, T_NONE), "t",
             "Eases `t` from 0 to 1, going about 10% past 1 before it settles.");
    // A value on its way to another: by a step at the most, and by a share of what's left that's the same
    // however the seconds are cut into frames or ticks
    const type towards_types[] = {T_F, T_F2, T_F3};
    for (int i = 0; i < 3; i++) {
        const type t = towards_types[i];
        describe(add("Math", "MoveTowards", t, c_function("movetowards", t), 3, t, t, T_F), "current, target, step",
                 "Moves `current` towards `target` by at most `step`, without passing it: `speed = "
                 "Math.MoveTowards(speed, wanted, 20 * time.dt)`.");
        signature *damp = add("Math", "Damp", t, c_function("damp", t), 4, t, t, T_F);
        damp->params[3] = T_F;
        describe(damp, "current, target, rate, dt",
                 "Eases `current` towards `target` at the same speed for any frame rate. Higher `rate` is faster: at "
                 "10, it covers about two thirds of the way in a tenth of a second.");
    }
    describe(add("Math", "DeltaAngle", T_F, "purr_deltaangle_f", 2, T_F, T_F, T_NONE), "from, to",
             "The shortest turn from one angle to another, in radians, from -PI to PI.");
    describe(add("Math", "WrapAngle", T_F, "purr_wrapangle_f", 1, T_F, T_NONE, T_NONE), "angle",
             "The same angle, wrapped to between -PI and PI.");
    describe(add("Math", "MoveTowardsAngle", T_F, "purr_movetowardsangle_f", 3, T_F, T_F, T_F), "current, target, step",
             "Turns `current` towards `target` the short way by at most `step` radians: `yaw = "
             "Math.MoveTowardsAngle(yaw, wanted, turnSpeed * time.dt)`. Use `Math.WrapAngle` to wrap the result.");
    describe(add("Rect", "Contains", T_BOOL, "purr_rect_contains", 1, T_F2, T_NONE, T_NONE),
             "point", "Whether the point is in the rect. The left and top edges are included, the right and bottom "
                      "ones aren't.");
    describe(add("Rect", "Inset", T_RECT, "purr_rect_inset", 1, T_F, T_NONE, T_NONE),
             "amount", "The rect with every edge moved in by `amount`, or out if it is negative: `slot.Inset(1)`.");
    describe(add("Color", "WithAlpha", T_COLOR, "purr_color_with_alpha", 1, T_F, T_NONE, T_NONE),
             "alpha", "The color with a different alpha: `glow.WithAlpha(0.5 * fade)`.");
    describe(add("Rect", "MoveInside", T_RECT, "purr_rect_move_inside", 1, T_RECT, T_NONE, T_NONE),
             "bounds", "The rect moved just enough to fit inside `bounds`, like a tooltip on the screen: "
                       "`tip.MoveInside(screen)`. If it is too large, its left or top edge is aligned.");
    describe(add("string", "ToUpper", T_STR, "purr_str_to_upper", 0, T_NONE, T_NONE, T_NONE),
             NULL, "The text in upper case. ASCII letters only.");
    describe(add("string", "ToLower", T_STR, "purr_str_to_lower", 0, T_NONE, T_NONE, T_NONE),
             NULL, "The text in lower case. ASCII letters only.");
    describe(add("string", "Trim", T_STR, "purr_str_trim", 0, T_NONE, T_NONE, T_NONE),
             NULL, "The text without spaces, tabs and new lines at either end.");
    describe(add("string", "TrimStart", T_STR, "purr_str_trim_start", 0, T_NONE, T_NONE, T_NONE),
             NULL, "The text without spaces, tabs and new lines at its start.");
    describe(add("string", "TrimEnd", T_STR, "purr_str_trim_end", 0, T_NONE, T_NONE, T_NONE),
             NULL, "The text without spaces, tabs and new lines at its end.");
    describe(defaulted(add("string", "PadLeft", T_STR, "purr_str_pad_left", 2, t_int, T_CHR, T_NONE), "' '"), "width, fill",
             "The text with as many `fill` characters before it as it needs to have `width` characters. Text that has "
             "them stays as it is.");
    describe(defaulted(add("string", "PadRight", T_STR, "purr_str_pad_right", 2, t_int, T_CHR, T_NONE), "' '"), "width, fill",
             "The text with as many `fill` characters after it as it needs to have `width` characters. Text that has "
             "them stays as it is.");
    describe(add("string", "Repeat", T_STR, "purr_str_repeat", 1, t_int, T_NONE, T_NONE),
             "count", "The text `count` times over: `\"-\".Repeat(20)`.");
    describe(add("string", "Insert", T_STR, "purr_str_insert", 2, t_int, T_STR, T_NONE),
             "at, piece", "The text with `piece` put in before the character at `at`.");
    describe(add("string", "Replace", T_STR, "purr_str_replace", 2, T_STR, T_STR, T_NONE),
             "from, to", "The text with every `from` replaced by `to`.");
    // The same of one character, a char: after the text ones, which a call with text picks
    describe(add("string", "Contains", T_BOOL, "purr_str_contains_char", 1, T_CHR, T_NONE, T_NONE),
             "character", "Whether the text contains the character.");
    describe(add("string", "StartsWith", T_BOOL, "purr_str_starts_with_char", 1, T_CHR, T_NONE, T_NONE),
             "character", "Whether the text starts with the character.");
    describe(add("string", "EndsWith", T_BOOL, "purr_str_ends_with_char", 1, T_CHR, T_NONE, T_NONE),
             "character", "Whether the text ends with the character.");
    describe(add("string", "IndexOf", t_int, "purr_str_index_of_char", 1, T_CHR, T_NONE, T_NONE),
             "character", "The index of the first such character in the text, or -1 if there is none.");
    describe(add("string", "LastIndexOf", t_int, "purr_str_last_index_of_char", 1, T_CHR, T_NONE, T_NONE),
             "character", "The index of the last such character in the text, or -1 if there is none.");
    describe(add("string", "Replace", T_STR, "purr_str_replace_char", 2, T_CHR, T_CHR, T_NONE),
             "from, to", "The text with every character `from` replaced by `to`. Use `'\\0'` as `to` to remove them.");

    // Text as bytes and in pieces (purr/list.h), and numbers out of text (purr/text.h): the same on every
    // platform, so the match can use them
    describe(add("string", "ToBytes", T_BYTES, "purr_str_to_bytes", 0, T_NONE, T_NONE, T_NONE),
             NULL, "The text's bytes, as UTF-8: what `string.FromBytes` reads back.");
    describe(add("string", "Split", T_PATHS, "purr_str_split", 1, T_STR, T_NONE, T_NONE),
             "separator", "Splits the text at each `separator`, keeping empty pieces. Gives the whole text if the "
                          "separator is empty or not found.");
    describe(add("string", "Split", T_PATHS, "purr_str_split_char", 1, T_CHR, T_NONE, T_NONE),
             "separator", "Splits the text at each such character, keeping empty pieces.");
    describe(add("string", "Split", T_PATHS, "purr_str_split_kept", 2, T_STR, T_BOOL, T_NONE),
             "separator, empties", "Splits the text at each `separator`, without the empty pieces where `empties` is false.");
    describe(add("string", "Split", T_PATHS, "purr_str_split_char_kept", 2, T_CHR, T_BOOL, T_NONE),
             "separator, empties", "Splits the text at each such character, without the empty pieces where `empties` is "
                                   "false.");
    add_written("int", "TryParse", T_BOOL, "purr_str_parse_int", "string text, out int value",
                "Reads the whole text as an int: digits, with an optional `-`. If it can't, returns false and sets "
                "`value` to 0.");
    add_written("long", "TryParse", T_BOOL, "purr_str_parse_long", "string text, out long value",
                "Reads the whole text as a long: digits, with an optional `-`. If it can't, returns false and sets "
                "`value` to 0.");
    add_written("float", "TryParse", T_BOOL, "purr_str_parse_float", "string text, out float value",
                "Reads the whole text as a float, like `-12.5`, `.5` or `1e-3`. If it can't, returns false and sets "
                "`value` to 0. Spaces and `+` aren't allowed.");
    add_written("double", "TryParse", T_BOOL, "purr_str_parse_double", "string text, out double value",
                "Reads the whole text as a double. If it can't, returns false and sets `value` to 0.");

    describe(add("File", "Exists", T_BOOL, "purr_file_exists", 1, T_STR, T_NONE, T_NONE), "path",
             "Whether a file exists on this machine. False if the path can't be accessed.");
    describe(add("File", "Create", T_NONE, "purr_file_create", 1, T_STR, T_NONE, T_NONE), "path", "Creates or replaces an empty file. Fails with IOError.");
    describe(add("File", "ReadAllText", T_STR, "purr_file_read_all_text", 1, T_STR, T_NONE, T_NONE), "path", "Reads the whole file as UTF-8 text. Fails with IOError.");
    describe(add("File", "WriteAllText", T_NONE, "purr_file_write_all_text", 2, T_STR, T_STR, T_NONE), "path, contents", "Writes "
                                                                                                                         "text "
                                                                                                                         "to "
                                                                                                                         "a "
                                                                                                                         "file "
                                                                                                                         "as "
                                                                                                                         "UTF-8, "
                                                                                                                         "creating "
                                                                                                                         "or "
                                                                                                                         "replacing "
                                                                                                                         "it. "
                                                                                                                         "Fails "
                                                                                                                         "with "
                                                                                                                         "IOError.");
    describe(add("File", "AppendAllText", T_NONE, "purr_file_append_all_text", 2, T_STR, T_STR, T_NONE), "path, contents", "Adds "
                                                                                                                           "text "
                                                                                                                           "to "
                                                                                                                           "the "
                                                                                                                           "end "
                                                                                                                           "of "
                                                                                                                           "a "
                                                                                                                           "file "
                                                                                                                           "as "
                                                                                                                           "UTF-8, "
                                                                                                                           "creating "
                                                                                                                           "it "
                                                                                                                           "if "
                                                                                                                           "needed. "
                                                                                                                           "Fails "
                                                                                                                           "with "
                                                                                                                           "IOError.");
    describe(add("File", "ReadAllBytes", T_BYTES, "purr_file_read_all_bytes", 1, T_STR, T_NONE, T_NONE), "path", "Reads "
                                                                                                                 "the "
                                                                                                                 "whole "
                                                                                                                 "file "
                                                                                                                 "as "
                                                                                                                 "bytes. "
                                                                                                                 "Fails "
                                                                                                                 "with "
                                                                                                                 "IOError.");
    describe(add("File", "WriteAllBytes", T_NONE, "purr_file_write_all_bytes", 2, T_STR, T_BYTES, T_NONE), "path, contents", "Writes "
                                                                                                                             "bytes "
                                                                                                                             "to "
                                                                                                                             "a "
                                                                                                                             "file, "
                                                                                                                             "creating "
                                                                                                                             "or "
                                                                                                                             "replacing "
                                                                                                                             "it. "
                                                                                                                             "Fails "
                                                                                                                             "with "
                                                                                                                             "IOError.");
    describe(defaulted(add("File", "Copy", T_NONE, "purr_file_copy", 3, T_STR, T_STR, T_BOOL), "false"), "source, destination, overwrite",
             "Copies a file. Replaces an existing one only if `overwrite` is true. Fails with IOError.");
    describe(defaulted(add("File", "Move", T_NONE, "purr_file_move", 3, T_STR, T_STR, T_BOOL), "false"), "source, destination, overwrite",
             "Moves a file. Replaces an existing one only if `overwrite` is true. Fails with IOError.");
    describe(add("File", "Delete", T_NONE, "purr_file_delete", 1, T_STR, T_NONE, T_NONE), "path", "Deletes a file. "
                                                                                                  "Does nothing if it "
                                                                                                  "doesn't exist. "
                                                                                                  "Fails with IOError.");
    describe(add("Directory", "Exists", T_BOOL, "purr_directory_exists", 1, T_STR, T_NONE, T_NONE), "path", "Whether a directory exists on this machine.");
    describe(add("Directory", "CreateDirectory", T_NONE, "purr_directory_create_directory", 1, T_STR, T_NONE, T_NONE), "path", "Creates "
                                                                                                                               "a "
                                                                                                                               "directory "
                                                                                                                               "and "
                                                                                                                               "its "
                                                                                                                               "parents. "
                                                                                                                               "Does "
                                                                                                                               "nothing "
                                                                                                                               "if "
                                                                                                                               "it "
                                                                                                                               "exists. "
                                                                                                                               "Fails "
                                                                                                                               "with "
                                                                                                                               "IOError.");
    describe(defaulted(add("Directory", "GetFiles", T_PATHS, "purr_directory_get_files", 2, T_STR, T_BOOL, T_NONE), "false"), "path, recursive",
             "Lists the files in a directory, sorted by name. With `recursive`, includes subfolders. Fails with "
             "IOError.");
    describe(defaulted(add("Directory", "GetDirectories", T_PATHS, "purr_directory_get_directories", 2, T_STR, T_BOOL, T_NONE), "false"),
             "path, recursive", "Lists the directories in a directory, sorted by name. With `recursive`, includes "
                                "subfolders. Fails with IOError.");
    describe(defaulted(add("Directory", "Delete", T_NONE, "purr_directory_delete", 2, T_STR, T_BOOL, T_NONE), "false"), "path, recursive",
             "Deletes an empty directory, or with `recursive`, everything in it. Fails with IOError.");
    describe(add("Directory", "Move", T_NONE, "purr_directory_move", 2, T_STR, T_STR, T_NONE), "source, destination", "Moves "
                                                                                                                      "a "
                                                                                                                      "directory. "
                                                                                                                      "The "
                                                                                                                      "destination "
                                                                                                                      "must "
                                                                                                                      "not "
                                                                                                                      "exist. "
                                                                                                                      "Fails "
                                                                                                                      "with "
                                                                                                                      "IOError.");
    describe(add("Path", "Combine", T_STR, "purr_path_combine", 2, T_STR, T_STR, T_NONE), "first, second", "Joins two "
                                                                                                           "paths.");
    describe(add("Path", "GetFileName", T_STR, "purr_path_get_file_name", 1, T_STR, T_NONE, T_NONE), "path", "The "
                                                                                                             "last "
                                                                                                             "part of "
                                                                                                             "a path.");
    describe(add("Path", "GetDirectoryName", T_STR, "purr_path_get_directory_name", 1, T_STR, T_NONE, T_NONE), "path", "The "
                                                                                                                       "parent "
                                                                                                                       "of "
                                                                                                                       "a "
                                                                                                                       "path, "
                                                                                                                       "or "
                                                                                                                       "an "
                                                                                                                       "empty "
                                                                                                                       "string.");
    describe(add("Path", "GetExtension", T_STR, "purr_path_get_extension", 1, T_STR, T_NONE, T_NONE), "path", "The "
                                                                                                              "path's "
                                                                                                              "extension "
                                                                                                              "with "
                                                                                                              "its "
                                                                                                              "dot, "
                                                                                                              "or an "
                                                                                                              "empty "
                                                                                                              "string.");
    describe(add("Storage", "Flush", T_NONE, "purr_storage_flush_begin", 0, T_NONE, T_NONE, T_NONE), NULL, "Waits "
                                                                                                           "until "
                                                                                                           "file "
                                                                                                           "changes "
                                                                                                           "are saved "
                                                                                                           "to disk. "
                                                                                                           "Fails "
                                                                                                           "with "
                                                                                                           "IOError.");
    // Web.Request(url) is in no table: it's a call of Purr's own code (see web_prelude in builtins.h)
    describe(add("Web", "Fetch", T_BYTES, "purr_web_fetch_begin", 1, T_STR, T_NONE, T_NONE), "url",
             "Downloads a URL's bytes: `var bytes = await Web.Fetch(url)`. Local code only. Fails with IOError: "
             "NotFound for a 404, InvalidPath if it isn't an http or https URL, Failed for anything else.");
}

// ---------------------------------------------------------------------------
// Static members: constants reached through a type or Math.

static const struct {
    const char *owner;
    const char *member;
    type_kind kind;
    const char *c_constant;
} members[] = {
    {"Application", "title", TY_STRING, "purr_str_from_cstr(purr_game_title)"},
    {"Shards", "delay", TY_INT, "purr_shard_delay_now"},
    {"Shards", "on", TY_BOOL, "PURR_SHARDS_ON"}, // Whether the game is sharded: false compiles a library's shard work away
    {"Application", "persistentDataPath", TY_STRING, "purr_application_persistent_data_path(purr_l->purr_io)"},
    {"Application", "temporaryCachePath", TY_STRING, "purr_application_temporary_cache_path(purr_l->purr_io)"},
    {"Math", "PI", TY_FLOAT, "PURR_PI_F"},
    {"Math", "TAU", TY_FLOAT, "PURR_TAU_F"},
    {"Math", "E", TY_FLOAT, "PURR_E_F"},
    {"double", "PI", TY_DOUBLE, "0x1.921fb54442d18p+1"},
    {"double", "TAU", TY_DOUBLE, "0x1.921fb54442d18p+2"},
    {"double", "E", TY_DOUBLE, "0x1.5bf0a8b145769p+1"},
    {"quaternion", "identity", TY_QUATERNION, "purr_identity_q()"},
    {"double2x2", "identity", TY_DOUBLE2X2, "purr_identity_d2x2()"},
    {"double3x3", "identity", TY_DOUBLE3X3, "purr_identity_d3x3()"},
    {"double4x4", "identity", TY_DOUBLE4X4, "purr_identity_d4x4()"},
    {"float2x2", "identity", TY_FLOAT2X2, "purr_identity_f2x2()"},
    {"float3x3", "identity", TY_FLOAT3X3, "purr_identity_f3x3()"},
    {"float4x4", "identity", TY_FLOAT4X4, "purr_identity_f4x4()"},
    {"Color", "white", TY_COLOR, "PURR_COLOR_WHITE"},
    {"Color", "black", TY_COLOR, "PURR_COLOR_BLACK"},
    {"Color", "red", TY_COLOR, "PURR_COLOR_RED"},
    {"Color", "green", TY_COLOR, "PURR_COLOR_GREEN"},
    {"Color", "blue", TY_COLOR, "PURR_COLOR_BLUE"},
    {"Color", "yellow", TY_COLOR, "PURR_COLOR_YELLOW"},
    {"Color", "cyan", TY_COLOR, "PURR_COLOR_CYAN"},
    {"Color", "magenta", TY_COLOR, "PURR_COLOR_MAGENTA"},
    {"Color", "gray", TY_COLOR, "PURR_COLOR_GRAY"},
    {"Color", "clear", TY_COLOR, "PURR_COLOR_CLEAR"},
    {"Color", "none", TY_COLOR, "PURR_COLOR_NONE"},
    // In local code and the functions it calls: what the host said of this frame (purr_local_frame_time)
    {"Frame", "dt", TY_FLOAT, "purr_l->purr_frame_seconds"},
};

#define MEMBER_COUNT (sizeof members / sizeof members[0])

// What editors say of members[i], for the ones a type and a name don't explain; else NULL.
static const char *member_doc(const size_t i)
{
    static const struct {
        const char *owner; // NULL for any
        const char *member;
        const char *doc;
    } docs[] = {
        {"Color", "none", "No color. Use it where a color is optional. Its alpha is negative."},
        {"Frame", "dt", "Seconds since this machine's last frame. Use it to move things outside the match, like particles and "
                        "menus. Local code only. In match code, use `Time.dt`."},
        {NULL, "PI", "Half a turn in radians, about 3.14159."},
        {NULL, "TAU", "A full turn in radians, about 6.28319."},
        {NULL, "E", "The base of natural logarithms, about 2.71828."},
        {"Application", "title", "The game's title, from its settings."},
        {"Application", "persistentDataPath", "The folder for files to keep, like options and saves. Local code only."},
        {"Application", "temporaryCachePath", "The folder for files the game can make again. The system may delete them. "
                                              "Local code only."},
        {"Shards", "on", "Whether the game is sharded."},
        {"Shards", "delay", "How many ticks the code running now waited to cross a border between shards. 0 if it didn't."},
    };
    for (size_t k = 0; k < sizeof docs / sizeof docs[0]; k++) {
        if ((!docs[k].owner || strcmp(docs[k].owner, members[i].owner) == 0) && strcmp(docs[k].member, members[i].member) == 0) {
            return docs[k].doc;
        }
    }
    return NULL;
}

// ---------------------------------------------------------------------------

bool builtin_frame_clock(const str name)
{
    // In lower case: a clock is asked for as a field ('time') and as a function ('Time()')
    static const char *const clocks[] = {
        "t", "time", "now", "clock", "seconds", "elapsed", "elapsedtime", "elapsedseconds", "totaltime", "totalseconds",
        "sincestart", "timesincestart", "timesincestartup", "realtimesincestartup", "realtime", "unscaledtime",
        "timeasdouble", "timestamp", "uptime", "runtime",
    };
    for (size_t i = 0; i < sizeof clocks / sizeof clocks[0]; i++) {
        if (strlen(clocks[i]) != (size_t)name.len) continue;
        bool same = true;
        for (int k = 0; k < name.len && same; k++) same = tolower((unsigned char)name.ptr[k]) == clocks[i][k];
        if (same) return true;
    }
    return false;
}

bool builtin_owner(const str name)
{
    type ignored;
    return str_eq_c(name, "Math") || str_eq_c(name, "Frame") || str_eq_c(name, "Debug")
        || str_eq_c(name, "File") || str_eq_c(name, "Directory") || str_eq_c(name, "Path")
        || str_eq_c(name, "Application") || str_eq_c(name, "Storage") || str_eq_c(name, "Web")
        || str_eq_c(name, "Json") || str_eq_c(name, "Audience") || str_eq_c(name, "Shards")
        || builtin_type_named(name, &ignored);
}

// Widest type of a component-wise call's arguments, or false if they don't fit
// together. `default` takes whatever type the others give.
static bool unify(const expr *e, const bool ints_ok, type *out)
{
    int dim = 1;
    bool is_float = !ints_ok;
    bool is_double = false;
    bool color = false;
    for (int i = 0; i < e->args.count; i++) {
        if (e->args.items[i]->kind == E_DEFAULT) continue;
        const type t = e->args.items[i]->type;
        if (t.kind == TY_COLOR) { // Channel by channel, alpha too: with colors and numbers, never a vector
            color = true;
            continue;
        }
        if (t.kind == TY_CHAR) continue; // Its code point, an int, as a char is wherever an int goes
        if (t.kind == TY_LONG) { is_double = true; continue; }
        if (!type_is_numeric(t)) return false;
        const int d = type_dim(t);
        if (d > 1) {
            if (dim > 1 && d != dim) return false;
            dim = d;
        }
        if (type_is_float_based(t)) is_float = true;
        if (type_is_double_based(t)) is_double = true;
    }
    if (is_double) {
        bool actual_double = false;
        for (int i = 0; i < e->args.count; i++) actual_double |= type_is_double_based(e->args.items[i]->type);
        if (!actual_double || color) return false;
    }
    if (color && dim > 1) return false;
    *out = color ? T_COLOR : is_double ? double_vector_type(dim) : vector_type(is_float, dim);
    return true;
}

// Whether the arguments are ints and longs, with a long among them: then the
// call is the long version, and the ints widen.
static bool unify_long(const expr *e, type *out)
{
    bool any_long = false;
    for (int i = 0; i < e->args.count; i++) {
        if (e->args.items[i]->kind == E_DEFAULT) continue;
        const type t = e->args.items[i]->type;
        if (!type_is_integer(t)) return false;
        any_long |= t.kind == TY_LONG;
    }
    *out = (type){TY_LONG, NULL};
    return any_long;
}

// Whether an argument written `out var entered` or `out _` waits for its
// parameter to say its type.
static bool out_untyped(const expr *arg)
{
    return arg->is_out && arg->out_local && arg->out_local->type_name.len == 0;
}

static void arg_list(const expr *e, char *buf, const size_t size)
{
    size_t len = 0;
    buf[0] = '\0';
    for (int i = 0; i < e->args.count && len + 1 < size; i++) {
        const expr *arg = e->args.items[i];
        const char *what = arg->kind == E_DEFAULT ? "default" : !out_untyped(arg) ? type_name(arg->type)
                         : arg->out_local->discard ? "_" : "var";
        const int n = snprintf(buf + len, size - len, "%s%s%s", i ? ", " : "", arg->is_out ? "out " : "", what);
        if (n > 0) len += (size_t)n;
    }
}

// "Math.Dot(float3 a, float3 b)", plus " -> float" for results.
static void format_signature(const signature *s, sb *out)
{
    sb_printf(out, "%s.%s(", s->owner, s->name);
    const char *names = s->param_names;
    for (int a = 0; a < s->argc; a++) {
        sb_printf(out, "%s%s%s", a ? ", " : "", s->out & (1u << a) ? "out " : s->mut & (1u << a) ? "mut " : "",
                  signature_type_name(s->params[a]));
        if (names) {
            const char *end = strchr(names, ',');
            const size_t n = end ? (size_t)(end - names) : strlen(names);
            sb_put(out, " ");
            sb_putn(out, names, n);
            names = end ? end + 2 : NULL;
        }
        if (s->defaults[a]) sb_printf(out, " = %s", s->defaults[a]); // One a call can leave out
    }
    sb_put(out, ")");
    if (s->result.kind != TY_VOID) sb_printf(out, " -> %s", signature_type_name(s->result));
    if ((strcmp(s->owner, "File") == 0 || strcmp(s->owner, "Directory") == 0) && strcmp(s->name, "Exists") != 0)
        sb_put(out, " fails IOError");
    if (strcmp(s->owner, "Storage") == 0 || strcmp(s->owner, "Web") == 0) sb_put(out, " fails IOError");
}

// The parameter of `s` named `name`, or -1.
static int param_named(const signature *s, const str name)
{
    int index = 0;
    for (const char *p = s->param_names; p && *p; index++) {
        const char *end = strchr(p, ',');
        const size_t n = end ? (size_t)(end - p) : strlen(p);
        if ((size_t)name.len == n && memcmp(name.ptr, p, n) == 0) return index < s->argc ? index : -1;
        p = end ? end + 2 : NULL;
    }
    return -1;
}

// Whether a call writes names on its arguments.
static bool names_args(const expr *e)
{
    return e->arg_names.count > 0;
}

// Which parameter of `s` each argument of a call is for, as in C#: in order,
// then by the names written. The parameters a call leaves out are the last
// ones. False when the arguments can't be `s`'s.
static bool bind(const signature *s, const expr *e, int *param_of)
{
    const int written = e->args.count;
    if (written > s->argc || written < s->argc - s->optional) return false;
    bool given[MAX_PARAMS] = {false};
    bool named = false;
    for (int i = 0; i < written; i++) {
        const str name = names_args(e) ? e->arg_names.items[i] : (str){"", 0};
        int at = i;
        if (name.len > 0) {
            named = true;
            at = param_named(s, name);
            if (at < 0) return false;
        } else if (named) {
            return false; // After a named one, each is named
        }
        if (given[at]) return false;
        given[at] = true;
        param_of[i] = at;
    }
    for (int k = 0; k < written; k++) {
        if (!given[k]) return false;
    }
    return true;
}

// Whether signature `s` takes the call's arguments. `default`, unchecked yet,
// fits any parameter but a mut one, which changes a variable. An argument
// written `out` goes where it's written, whatever the parameter there is and
// whatever type it declares: what's wrong with it is said once the version is
// picked, as for a function of the game's (check_out_param).
static bool fits(const signature *s, const expr *e)
{
    int param_of[MAX_PARAMS];
    if (!bind(s, e, param_of)) return false;
    for (int i = 0; i < e->args.count; i++) {
        const int a = param_of[i];
        const type want = real_type(s->params[a]);
        const expr *arg = e->args.items[i];
        const bool mut = s->mut & (1u << a);
        if (arg->enum_shorthand) {
            if (mut || want.kind != TY_ENUM) return false;
            continue;
        }
        if (arg->is_out && (out_untyped(arg) || (s->out & (1u << a)))) continue;
        if (arg->kind == E_DEFAULT) {
            if (mut) return false;
            continue;
        }
        // A mut argument is the variable itself, so its type matches exactly.
        if (mut ? want.kind != arg->type.kind || want.decl != arg->type.decl : !type_assignable(want, arg->type)) {
            return false;
        }
    }
    return true;
}

// Whether a later version of signatures[first]'s function fits the call too,
// with another type where a `default` is: then nothing says which one it
// means. Reports it.
static bool default_ambiguous(const int first, const expr *e)
{
    const signature *s = &signatures[first];
    for (int j = first + 1; j < signature_count; j++) {
        const signature *other = &signatures[j];
        if (strcmp(other->owner, s->owner) != 0 || strcmp(other->name, s->name) != 0 || !fits(other, e)) continue;
        int mine[MAX_PARAMS];
        int theirs[MAX_PARAMS];
        bind(s, e, mine);
        bind(other, e, theirs);
        // Concrete operands still determine precision beside a default. In
        // Dot(default, float3(...)), widening both operands to double3 is a
        // worse fit than retaining float3, rather than a new ambiguity.
        bool better = false, no_worse = true;
        for (int i = 0; i < e->args.count; i++) {
            const expr *arg = e->args.items[i];
            if (arg->kind == E_DEFAULT || arg->enum_shorthand || out_untyped(arg)) continue;
            const type t = real_type(s->params[mine[i]]);
            const type u = real_type(other->params[theirs[i]]);
            if (t.kind == u.kind && t.decl == u.decl) continue;
            if (!type_assignable(u, t)) no_worse = false;
            else if (!type_assignable(t, u)) better = true;
        }
        if (better && no_worse) continue;
        for (int i = 0; i < e->args.count; i++) {
            const type t = real_type(s->params[mine[i]]);
            const type u = real_type(other->params[theirs[i]]);
            if ((e->args.items[i]->kind != E_DEFAULT && !e->args.items[i]->enum_shorthand)
                || (t.kind == u.kind && t.decl == u.decl)) continue;
            diag_error_purr(e->args.items[i]->at, "'%s' could be %s or %s here: %s.%s has a version for each",
                       e->args.items[i]->enum_shorthand ? "enum shorthand" : "default",
                       signature_type_name(s->params[mine[i]]), signature_type_name(other->params[theirs[i]]), s->owner, s->name);
            diag_note("write the value itself instead");
            return true;
        }
    }
    return false;
}

bool builtin_list_param(const str owner, const str name, const int index, const expr *list, type *out)
{
    build_signatures();
    // The type its first element names, if it names one
    const expr *first = list && list->args.count > 0 ? list->args.items[0] : NULL;
    const bool named = first && first->kind == E_LITERAL;
    bool found = false, several = false, picked = false;
    for (int i = 0; i < signature_count; i++) {
        const signature *s = &signatures[i];
        if (!str_eq_c(owner, s->owner) || !str_eq_c(name, s->name) || s->argc <= index) continue;
        const type t = real_type(s->params[index]);
        if (t.kind != TY_LIST) return false;
        const type element = t.decl->fields.items[0].type;
        if (named && element.kind == TY_STRUCT && str_eq(element.decl->name, first->name)) {
            *out = t;
            picked = true;
        }
        if (picked) continue;
        if (found && t.decl != out->decl) several = true;
        *out = t;
        found = true;
    }
    return picked || (found && !several);
}

type resolve_builtin_call(const str owner, expr *e)
{
    int defaults = 0; // `default` arguments take the type of the version the others pick
    for (int i = 0; i < e->args.count; i++) {
        const expr *arg = e->args.items[i];
        if (arg->kind == E_DEFAULT || arg->enum_shorthand) defaults++;
        // `out var entered` takes its parameter's type, where a version has an `out` parameter
        else if (out_untyped(arg) && builtin_takes_out(owner, e->name)) continue;
        else if (arg->type.kind == TY_ERROR) return (type){TY_ERROR, NULL};
    }
    e->call = CALL_BUILTIN;
    e->arg_want.count = 0;

    if (str_eq_c(owner, "Math")) {
        for (size_t i = 0; i < COMPONENTWISE_COUNT; i++) {
            if (!str_eq_c(e->name, componentwise[i].name)) continue;
            if (e->args.count != componentwise[i].argc) {
                diag_error_purr(e->at, "Math.%s takes %d argument%s, not %d", componentwise[i].name, componentwise[i].argc,
                           componentwise[i].argc == 1 ? "" : "s", e->args.count);
                return (type){TY_ERROR, NULL};
            }
            if (defaults == e->args.count) {
                diag_error_purr(e->args.items[0]->at, "Math.%s takes numbers and vectors of any size, so 'default' could be any of them",
                           componentwise[i].name);
                diag_note("write the value itself instead, like '0' or 'float3(0)'");
                return (type){TY_ERROR, NULL};
            }
            type target;
            if (componentwise[i].ints && unify_long(e, &target)) { // Longs, with ints: the long version
                for (int a = 0; a < e->args.count; a++) vec_push(e->arg_want, target);
                e->c_callee = c_function(componentwise[i].name, target);
                return target;
            }
            if (!unify(e, componentwise[i].ints, &target)) {
                char args[256];
                arg_list(e, args, sizeof args);
                diag_error_purr(e->at, "Math.%s can't take (%s)", componentwise[i].name, args);
                diag_note("it takes numbers, vectors and colors; vectors must be the same size, and colors mix only with numbers");
                return (type){TY_ERROR, NULL};
            }
            for (int a = 0; a < e->args.count; a++) vec_push(e->arg_want, target);
            e->c_callee = c_function(componentwise[i].name, target);
            return target;
        }
    }

    build_signatures();
    bool known = false;
    for (int i = 0; i < signature_count; i++) {
        const signature *s = &signatures[i];
        if (!str_eq_c(owner, s->owner) || !str_eq_c(e->name, s->name)) continue;
        known = true;
        if (!fits(s, e)) continue;
        if (defaults > 0 && default_ambiguous(i, e)) return (type){TY_ERROR, NULL};
        for (int a = 0; a < s->argc; a++) vec_push(e->arg_want, real_type(s->params[a]));
        // Arguments written with names go in the parameters' order: what was
        // written stays in `written`, and is worked out in that order
        if (names_args(e)) {
            int param_of[MAX_PARAMS];
            bind(s, e, param_of);
            bool in_order = true;
            for (int k = 1; k < e->args.count; k++) in_order &= param_of[k - 1] < param_of[k];
            if (!in_order) {
                expr **ordered = arena_alloc(sizeof(expr *) * (size_t)e->args.count);
                for (int k = 0; k < e->args.count; k++) {
                    ordered[param_of[k]] = e->args.items[k];
                    vec_push(e->arg_order, param_of[k]);
                }
                e->settled = true;
                e->written.items = e->args.items;
                e->written.count = e->written.cap = e->args.count;
                e->args.items = ordered;
                e->args.cap = e->args.count;
            }
            e->names_taken = true;
        }
        e->c_callee = s->c_name;
        e->c_pack = s->pack;
        e->arg_mut = s->mut;
        e->arg_out = s->out;
        return real_type(s->result);
    }

    if (!known) {
        if (str_eq_c(owner, "Math") && str_eq_c(e->name, "NormalizeSafe")) {
            diag_error_purr(e->at, "Math.NormalizeSafe is gone; write Math.Normalize, which gives zero for a vector too short "
                             "to normalize");
            suggest_replacement(e->name, "Normalize");
            return (type){TY_ERROR, NULL};
        }
        diag_error_purr(e->at, STR_FMT " has no %s '" STR_FMT "'", STR_ARG(owner), str_eq_c(owner, "Random") ? "method" : "function",
                   STR_ARG(e->name));
        suggestion s = suggest_start(e->name);
        for (size_t i = 0; i < COMPONENTWISE_COUNT && str_eq_c(owner, "Math"); i++) {
            suggest_consider_c(&s, componentwise[i].name);
        }
        for (int i = 0; i < signature_count; i++) {
            if (str_eq_c(owner, signatures[i].owner)) suggest_consider_c(&s, signatures[i].name);
        }
        suggest_note(&s);
        return (type){TY_ERROR, NULL};
    }
    char args[256];
    arg_list(e, args, sizeof args);
    diag_error_purr(e->at, "no version of " STR_FMT "." STR_FMT " takes (%s)", STR_ARG(owner), STR_ARG(e->name), args);
    bool changes = false;
    for (int i = 0; i < signature_count; i++) {
        const signature *s = &signatures[i];
        if (!str_eq_c(owner, s->owner) || !str_eq_c(e->name, s->name)) continue;
        sb line = {0};
        format_signature(s, &line);
        diag_note("%s", line.data);
        changes |= s->mut != 0;
    }
    if (changes) diag_note("a 'mut' argument's type must be exactly the parameter's");
    return (type){TY_ERROR, NULL};
}

type resolve_builtin_member(const str owner, expr *e)
{
    for (size_t i = 0; i < MEMBER_COUNT; i++) {
        if (str_eq_c(owner, members[i].owner) && str_eq_c(e->member, members[i].member)) {
            e->c_constant = members[i].c_constant;
            return (type){members[i].kind, NULL};
        }
    }
    diag_error_purr(e->at, STR_FMT " has no member '" STR_FMT "'", STR_ARG(owner), STR_ARG(e->member));
    suggestion s = suggest_start(e->member);
    for (size_t i = 0; i < MEMBER_COUNT; i++) {
        if (str_eq_c(owner, members[i].owner)) suggest_consider_c(&s, members[i].member);
    }
    suggest_note(&s);
    return (type){TY_ERROR, NULL};
}

bool builtin_takes_out(const str owner, const str name)
{
    build_signatures();
    for (int i = 0; i < signature_count; i++) {
        const signature *s = &signatures[i];
        if (s->out && str_eq_c(owner, s->owner) && str_eq_c(name, s->name)) return true;
    }
    return false;
}

str builtin_param_name(const expr *e, const int index)
{
    for (int i = 0; i < signature_count; i++) {
        const signature *s = &signatures[i];
        if (s->c_name != e->c_callee) continue; // Each version has its own
        const char *p = s->param_names;
        for (int k = 0; p && *p; k++) {
            const char *end = strchr(p, ',');
            if (k == index) return (str){p, (int)(end ? (size_t)(end - p) : strlen(p))};
            p = end ? end + 2 : NULL;
        }
    }
    return str_from("value");
}

const char *builtin_function_owner(const str name)
{
    build_signatures();
    for (size_t i = 0; i < COMPONENTWISE_COUNT; i++) {
        if (str_eq_c(name, componentwise[i].name)) return "Math";
    }
    for (int i = 0; i < signature_count; i++) {
        if (str_eq_c(name, signatures[i].name)) return signatures[i].owner;
    }
    return NULL;
}

// ---------------------------------------------------------------------------
// For editors

static const char *componentwise_doc(const char *name)
{
    static const struct {
        const char *name;
        const char *doc;
    } docs[] = {
        {"Clamp", "Limits `x` to between `a` and `b`. NaN gives `a`."},
        {"Min", "The smaller of `a` and `b`. If one is NaN, gives the other."},
        {"Max", "The larger of `a` and `b`. If one is NaN, gives the other."},
        {"Lerp", "Blends from `a` to `b` by `t`: `a + (b - a) * t`."},
        {"Unlerp", "The `t` for which Lerp(a, b, t) gives `x`."},
        {"SmoothStep", "Blends smoothly from 0 to 1 as `x` goes from `a` to `b`."},
        {"Step", "1 where `x >= edge`, 0 elsewhere."},
        {"Saturate", "Clamps between 0 and 1. NaN gives 0."},
        {"Round", "Rounds to the nearest whole number. Halves round to the even one."},
        {"Frac", "The fractional part: `x - Floor(x)`."},
        {"Rsqrt", "1 / Sqrt(x)."},
        {"Radians", "Converts degrees to radians."},
        {"Degrees", "Converts radians to degrees."},
        {"Atan2", "The angle of the point (x, y) in radians. Pass y first."},
    };
    for (size_t i = 0; i < sizeof docs / sizeof docs[0]; i++) {
        if (strcmp(docs[i].name, name) == 0) return docs[i].doc;
    }
    return "Works on numbers, and on each component of vectors and colors.";
}

static const char *componentwise_params(const int argc, const char *name)
{
    if (strcmp(name, "Clamp") == 0) return "x, a, b";
    if (strcmp(name, "Lerp") == 0) return "a, b, t";
    if (strcmp(name, "Unlerp") == 0 || strcmp(name, "SmoothStep") == 0) return "a, b, x";
    if (strcmp(name, "Step") == 0) return "edge, x";
    if (strcmp(name, "Atan2") == 0) return "y, x";
    if (strcmp(name, "Pow") == 0) return "x, y";
    return argc == 1 ? "x" : argc == 2 ? "a, b" : "a, b, c";
}

// "Circle(${1:center}, ${2:radius}, ${3:color})" from "center, radius, color":
// the first `count` parameters, the ones every call writes.
static void format_snippet(const char *name, const char *param_names, const int count, sb *out)
{
    sb_printf(out, "%s(", name);
    int index = 1;
    for (const char *p = param_names; p && *p && index <= count;) {
        const char *end = strchr(p, ',');
        const size_t n = end ? (size_t)(end - p) : strlen(p);
        sb_printf(out, "%s${%d:", index > 1 ? ", " : "", index);
        sb_putn(out, p, n);
        sb_put(out, "}");
        index++;
        p = end ? end + 2 : NULL;
    }
    sb_put(out, ")");
}

void builtin_list_members(const str owner, void (*visit)(void *user, const builtin_member *m), void *user)
{
    build_signatures();

    if (str_eq_c(owner, "Math")) {
        for (size_t i = 0; i < COMPONENTWISE_COUNT; i++) {
            const char *params = componentwise_params(componentwise[i].argc, componentwise[i].name);
            sb detail = {0};
            sb_printf(&detail, "Math.%s(%s)", componentwise[i].name, params);
            sb snippet = {0};
            format_snippet(componentwise[i].name, params, componentwise[i].argc, &snippet);
            const builtin_member m = {componentwise[i].name, true, detail.data, componentwise_doc(componentwise[i].name),
                                      snippet.data};
            visit(user, &m);
        }
    }

    for (int i = 0; i < signature_count; i++) {
        const signature *s = &signatures[i];
        if (!str_eq_c(owner, s->owner)) continue;
        bool seen = false; // Overloads appear once, under their first signature.
        for (int j = 0; j < i; j++) {
            if (strcmp(signatures[j].owner, s->owner) == 0 && strcmp(signatures[j].name, s->name) == 0) seen = true;
        }
        if (seen) continue;
        sb detail = {0};
        format_signature(s, &detail);
        // Its other versions: how many, after the first one's signature, and each under the first one's doc,
        // with what it says of its own
        sb doc = {0};
        const char *said[MAX_SIGNATURES];
        int said_count = 0;
        int others = 0;
        for (int j = i + 1; j < signature_count; j++) {
            const signature *o = &signatures[j];
            if (strcmp(o->owner, s->owner) != 0 || strcmp(o->name, s->name) != 0) continue;
            if (others++ == 0 && s->doc) {
                sb_put(&doc, s->doc);
                said[said_count++] = s->doc;
            }
            sb_put(&doc, "\n\n```purr\n");
            format_signature(o, &doc);
            sb_put(&doc, "\n```");
            bool repeats = !o->doc;
            for (int k = 0; k < said_count && !repeats; k++) repeats = strcmp(said[k], o->doc) == 0;
            if (repeats) continue;
            sb_printf(&doc, "\n%s", o->doc);
            said[said_count++] = o->doc;
        }
        if (others) sb_printf(&detail, " (+%d version%s)", others, others == 1 ? "" : "s");
        sb snippet = {0};
        if (s->param_names) format_snippet(s->name, s->param_names, s->argc - s->optional, &snippet);
        else sb_printf(&snippet, "%s($1)", s->name);
        const builtin_member m = {s->name, true, detail.data, others ? doc.data : s->doc, snippet.data};
        visit(user, &m);
    }

    for (size_t i = 0; i < MEMBER_COUNT; i++) {
        if (!str_eq_c(owner, members[i].owner)) continue;
        sb detail = {0};
        sb_printf(&detail, "%s.%s: %s", members[i].owner, members[i].member, type_name((type){members[i].kind, NULL}));
        const builtin_member m = {members[i].member, false, detail.data, member_doc(i), NULL};
        visit(user, &m);
    }
}

void builtin_signatures(const str owner, const str name, void (*visit)(void *user, const char *label, const char *doc),
                        void *user)
{
    build_signatures();
    for (size_t i = 0; i < COMPONENTWISE_COUNT && str_eq_c(owner, "Math"); i++) {
        if (!str_eq_c(name, componentwise[i].name)) continue;
        sb label = {0};
        sb_printf(&label, "Math.%s(%s)", componentwise[i].name,
                  componentwise_params(componentwise[i].argc, componentwise[i].name));
        visit(user, label.data, componentwise_doc(componentwise[i].name));
        return;
    }
    for (int i = 0; i < signature_count; i++) {
        const signature *s = &signatures[i];
        if (!str_eq_c(owner, s->owner) || !str_eq_c(name, s->name)) continue;
        sb label = {0};
        format_signature(s, &label);
        visit(user, label.data, s->doc);
    }
}

bool builtin_describe(const str owner, const str name, sb *out)
{
    build_signatures();
    bool found = false;

    for (size_t i = 0; i < COMPONENTWISE_COUNT && str_eq_c(owner, "Math"); i++) {
        if (!str_eq_c(name, componentwise[i].name)) continue;
        sb_printf(out, "Math.%s(%s)\n", componentwise[i].name,
                  componentwise_params(componentwise[i].argc, componentwise[i].name));
        sb_printf(out, "\n%s", componentwise_doc(componentwise[i].name));
        return true;
    }

    // Each version's doc once, as versions share them
    const char *docs[MAX_SIGNATURES];
    int doc_count = 0;
    for (int i = 0; i < signature_count; i++) {
        const signature *s = &signatures[i];
        if (!str_eq_c(owner, s->owner) || !str_eq_c(name, s->name)) continue;
        format_signature(s, out);
        sb_put(out, "\n");
        bool seen = !s->doc;
        for (int j = 0; j < doc_count && !seen; j++) seen = docs[j] == s->doc;
        if (!seen) docs[doc_count++] = s->doc;
        found = true;
    }
    if (found) {
        for (int j = 0; j < doc_count; j++) sb_printf(out, "\n%s\n", docs[j]);
        return true;
    }

    for (size_t i = 0; i < MEMBER_COUNT; i++) {
        if (str_eq_c(owner, members[i].owner) && str_eq_c(name, members[i].member)) {
            sb_printf(out, "%s.%s: %s", members[i].owner, members[i].member, type_name((type){members[i].kind, NULL}));
            if (member_doc(i)) sb_printf(out, "\n\n%s", member_doc(i));
            return true;
        }
    }
    return false;
}

// What the checker takes by its name (check_method), which has no signature here
static const struct {
    const char *owner, *names[16];
} spoken[] = {
    {"Task", {"Count", "CancelAll"}},
    {"Scene", {"Load", "Switch", "Unload", "IsPrepared", "Finish", "JoinAgain", "Keep", "Of"}},
    {"Session", {"Start", "Open", "Close", "Kick", "KickAll", "Ban", "Unban", "End", "Join", "Connect", "Leave", "Watch", "Unwatch"}},
    {"Wait", {"Ticks", "Frames", "Seconds", "UnscaledSeconds", "Steps"}},
    {"Random", {"seed"}},
    {"Clipboard", {"Copy"}},
    {"PurrPlayerCamera", {"Of"}},
    {"Json", {"Read", "Write"}},
    {"Audience", {"All", "None", "Only", "From"}},
    {"Visibility", {"CreateGroup", "Set", "DestroyGroup", "IsClientHidden"}},
    {"Web", {"Request"}},
    {"Storage", {"Save", "Load", "Delete", "List"}},
    {"Application", {"Quit"}},
    {"Grid2", {"FromBytes"}},
    {"Grid3", {"FromBytes"}},
    {"string", {"FromBytes"}},
};

bool builtin_spoken(const str owner)
{
    for (size_t i = 0; i < sizeof spoken / sizeof spoken[0]; i++) {
        if (str_eq_c(owner, spoken[i].owner)) return true;
    }
    return false;
}

bool builtin_has(const str owner, const str name)
{
    for (size_t i = 0; i < sizeof spoken / sizeof spoken[0]; i++) {
        if (!str_eq_c(owner, spoken[i].owner)) continue;
        for (int k = 0; k < 16 && spoken[i].names[k]; k++) {
            if (str_eq_c(name, spoken[i].names[k])) return true;
        }
    }
    sb said = {0};
    return builtin_describe(owner, name, &said);
}

void builtin_each_signature(void (*visit)(void *user, const builtin_signature_info *s), void *user)
{
    build_signatures();
    for (int i = 0; i < signature_count; i++) {
        const signature *s = &signatures[i];
        builtin_signature_info info = {0};
        info.owner = s->owner;
        info.name = s->name;
        info.result = signature_type_name(s->result);
        info.argc = s->argc;
        for (int k = 0; k < s->argc; k++) info.params[k] = signature_type_name(s->params[k]);
        info.param_names = s->param_names;
        info.doc = s->doc;
        info.c_name = s->c_name;
        info.mut = s->mut;
        info.out = s->out;
        info.optional = s->optional;
        info.defaults = s->defaults;
        visit(user, &info);
    }
}

void builtin_each_componentwise(void (*visit)(void *user, const char *name, int argc, bool ints, const char *param_names,
                                              const char *doc),
                                void *user)
{
    for (size_t i = 0; i < COMPONENTWISE_COUNT; i++) {
        const char *name = componentwise[i].name;
        visit(user, name, componentwise[i].argc, componentwise[i].ints, componentwise_params(componentwise[i].argc, name),
              componentwise_doc(name));
    }
}

void builtin_each_member(void (*visit)(void *user, const char *owner, const char *name, const char *type, const char *doc),
                         void *user)
{
    for (size_t i = 0; i < MEMBER_COUNT; i++) {
        visit(user, members[i].owner, members[i].member, type_name((type){members[i].kind, NULL}), member_doc(i));
    }
}

// ---------------------------------------------------------------------------
// Settings

static const setting settings[] = {
    {"startScene", TY_VOID, "Main", "The prefab or scene the game starts in, like Levels.Start. `--scene` overrides "
                                    "it."},
    {"maxRewind", TY_FLOAT, "0", "How many seconds back physics queries can look, for lag compensation. 0 turns it "
                                 "off and keeps no collider history."},
    {"title", TY_STRING, "the game's name",
     "The game's title, also in `Application.title`. `--title` and CMake's `TITLE` override it."},
    {"tickRate", TY_INT, "60",
     "Ticks per second, from 1 to 1000. The host's value is used for every player. A change takes effect in the next "
     "match."},
    {"maxPlayers", TY_INT, "16",
     "The most players in a match, from 1 to 65536. Network traffic grows with the square of it. Players need builds "
     "with the same value to play together."},
    {"timeout", TY_INT, "5",
     "How many seconds a player's machine can go silent before it's dropped from the match, and how long players wait "
     "for a silent host, from 2 to 3600. Doesn't apply on a network that reports lost connections itself, like "
     "PurrNet's transports: their own timeout does. Each machine uses its own value."},
    {"lateJoiners", TY_ENUM, "LateJoiners.Checked",
     "How a player who joins a Consensus match under way gets its state. With `LateJoiners.Checked` their machine plays "
     "every tick since the start itself, so a cheater can't give them a false one. If that would take longer than "
     "`lateJoinLimit`, they take a player's copy instead. `LateJoiners.AlwaysChecked` never takes a copy, however long "
     "the join takes. `LateJoiners.NeverChecked` takes one right away, for the fastest joins. Each machine uses its own "
     "value."},
    {"lateJoinLimit", TY_INT, "20",
     "With `LateJoiners.Checked`, how many seconds a joining player's machine may take to play the match from its start, "
     "from 1 to 3600. If it would take longer, they take a player's copy of the match instead."},
    {"appId", TY_STRING, "dev.purrnet.<the game's name>",
     "The app ID for Android and iOS, like `com.studio.game`. Keep it the same for every version. Android release "
     "builds need one."},
    {"version", TY_STRING, "1.0",
     "The version players see, like `1.2.0`: one to three numbers separated by dots. The version code for app stores "
     "goes up by itself."},
    {"hostMigration", TY_BOOL, "false",
     "When the host leaves or stops responding, another player's machine takes over the match. It can only restore "
     "what that player could see, so don't use it in games that hide state from players."},
    {"propagateOwnership", TY_BOOL, "true",
     "Whether giving an entity an owner, or taking it away, does the same for its children. Set it to false to give "
     "each child its own."},
    {"prediction", TY_ENUM, "Prediction.Rollback",
     "How clients keep up with the match. `Prediction.Rollback` has little or no input delay: clients guess other "
     "players' inputs and run ticks again when a guess was wrong. `Prediction.Delay` never guesses, but delays input "
     "until it can reach the server in time."},
    {"predictionRange", TY_FLOAT, "none",
     "With `Prediction.Rollback`, how far from this player's entities a client predicts, in world units. Entities "
     "farther away show their last confirmed state. Needs a `[Position]` field or a `Transform`. Without it, "
     "everything is predicted."},
    {"earlyInputs", TY_BOOL, "true",
     "With `Prediction.Rollback`, players hear each other's inputs as they reach the host or the relay, a little before "
     "the tick they're for. Clients then guess less and other players look more up to date. Set it to false in a game "
     "where a changed client that sees an input a moment early would be unfair."},
    {"stats", TY_BOOL, "false",
     "Asks the host program to show stats, like the frame rate and ping. The standard host shows none."},
    {"shards", TY_BOOL, "false",
     "Splits the world between several servers by position, for worlds too big for one. Game code stays the same. "
     "Needs `reach`, and a `[Position]` field or `Transform` on entities."},
    {"reach", TY_FLOAT, "none",
     "With `shards`, how far anything in the game can see or act, in world units. Regions are at least twice this "
     "wide."},
    {"zUp", TY_BOOL, "false",
     "The world's up is +z and forward is +x, as Unreal's are, where every other host's up is +y. It's what a player's "
     "camera is turned by."},
    {"meter", TY_FLOAT, "1",
     "How many of the game's units a meter is, like 100 in Unreal's centimeters. A player's camera is sent in tenths "
     "of a millimeter by it."},
    {"rightHanded", TY_BOOL, "false",
     "The world's z goes the other way than Unity's, as Godot's and Three.js's do. A replay of the match is shown by it: "
     "without it, one of a right-handed game is seen as in a mirror."},
    {"yDown", TY_BOOL, "false",
     "The world's y goes down, as a screen's and Godot's 2D do. A replay of the match is shown by it."},
    {"debugViews", TY_BOOL, "false",
     "Asks the host program to show its debug views. The standard host shows none."},
    {"ticksAlongsideViews", TY_BOOL, "false",
     "Runs the host's ticks on job threads while views run, so frames take less time. Views then show the match one "
     "frame later. C code that both the match and views call must be thread safe. `--ticks-alongside` also turns it "
     "on."},
};

#define SETTING_COUNT (sizeof settings / sizeof settings[0])

const setting *setting_named(const str name)
{
    for (size_t i = 0; i < SETTING_COUNT; i++) {
        if (str_eq_c(name, settings[i].name)) return &settings[i];
    }
    return NULL;
}

bool setting_of_host(const setting *s)
{
    static const char *const names[] = {"zUp", "meter", "rightHanded", "yDown"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        if (strcmp(s->name, names[i]) == 0) return true;
    }
    return false;
}

const setting *settings_list(int *count)
{
    *count = (int)SETTING_COUNT;
    return settings;
}

static const char web_prelude_text[] =
    "// A web request. Create one with Web.Request(url).\n"
    "// Each method returns a changed copy, so you can chain them:\n"
    "// 'await Web.Request(url).SetMethod(\"POST\").SetBody(bytes).Send()'.\n"
    "struct WebRequest\n"
    "{\n"
    "    string url;\n"
    "    string method = \"GET\";\n"
    "    string headers; // A line each: \"Name: value\"\n"
    "    List<byte> body;\n"
    "    float timeout;  // Seconds to wait for the response; 0 or less is no limit\n"
    "\n"
    "    // Sets the method, like \"POST\" or \"DELETE\".\n"
    "    WebRequest SetMethod(string value)\n"
    "    {\n"
    "        return WebRequest { url = url, method = value, headers = headers, body = body, timeout = timeout };\n"
    "    }\n"
    "\n"
    "    // Adds a header, like SetHeader(\"Content-Type\", \"text/plain\").\n"
    "    WebRequest SetHeader(string name, string value)\n"
    "    {\n"
    "        var line = $\"{name.Replace(\"\\n\", \" \")}: {value.Replace(\"\\n\", \" \")}\\n\";\n"
    "        return WebRequest { url = url, method = method, headers = $\"{headers}{line}\", body = body, timeout = timeout };\n"
    "    }\n"
    "\n"
    "    // Sets the body.\n"
    "    WebRequest SetBody(List<byte> bytes)\n"
    "    {\n"
    "        return WebRequest { url = url, method = method, headers = headers, body = bytes, timeout = timeout };\n"
    "    }\n"
    "\n"
    "    // Sets a time limit in seconds; 0 or less is no limit. Send fails with\n"
    "    // IOError.TimedOut if the whole response hasn't arrived by then.\n"
    "    WebRequest SetTimeout(float seconds)\n"
    "    {\n"
    "        return WebRequest { url = url, method = method, headers = headers, body = body, timeout = seconds };\n"
    "    }\n"
    "}\n"
    "\n"
    "// The response to a web request: its status, like 200 or 404, and its body.\n"
    "struct WebResponse\n"
    "{\n"
    "    int status;\n"
    "    List<byte> body;\n"
    "}\n"
    "\n"
    "WebRequest " WEB_REQUEST_MAKER "(string url)\n"
    "{\n"
    "    return WebRequest { url = url };\n"
    "}\n";

const char *web_prelude(size_t *len)
{
    *len = sizeof web_prelude_text - 1;
    return web_prelude_text;
}

// A prelude's lines as one text, each ended by a newline: made once.
static const char *joined(const char *const *lines, const size_t count, char **text, size_t *length)
{
    if (!*text) {
        size_t n = 0;
        for (size_t i = 0; i < count; i++) n += strlen(lines[i]) + 1;
        *text = malloc(n + 1);
        if (!*text) {
            say_fatal("out of memory");
        }
        size_t at = 0;
        for (size_t i = 0; i < count; i++) {
            const size_t k = strlen(lines[i]);
            memcpy(*text + at, lines[i], k);
            (*text)[at + k] = '\n';
            at += k + 1;
        }
        (*text)[at] = '\0';
        *length = n;
    }
    return *text;
}

// Every byte of every source is looked through for each optional built-in, a big Unity project's baked prefabs too
// (hundreds of MB): memchr goes many bytes at a time where a loop goes one
bool text_has(const char *text, const size_t len, const char *word)
{
    const size_t n = strlen(word);
    for (const char *at = text, *end = text + len; (size_t)(end - at) >= n; at++) {
        at = memchr(at, word[0], (size_t)(end - at) - n + 1);
        if (!at) return false;
        if (memcmp(at, word, n) == 0) return true;
    }
    return false;
}

bool web_prelude_wanted(const char *text, const size_t len)
{
    // IOError.TimedOut is a request's own error, which only a program with this code has (add_builtins in check.c)
    return text_has(text, len, "Web.Request") || text_has(text, len, "WebRequest") || text_has(text, len, "WebResponse")
        || text_has(text, len, "IOError.TimedOut");
}

// What a load of the server's store comes back as, and a listing of its keys, as an event and as what an awaited
// listing gives (STORAGE_PRELUDE_PATH)
#define STORAGE_LOADED_TEXT                                                                                            \
    "// The answer to Storage.Load, sent in a later tick to the entity you named or\n"                                 \
    "// to the match. `found` is false if nothing is saved under the key. `failed`\n"                                  \
    "// is true if it could not be read: something may still be saved, so do not\n"                                    \
    "// overwrite it.\n"                                                                                               \
    "event Loaded\n"                                                                                                  \
    "{\n"                                                                                                             \
    "    string key;\n"                                                                                               \
    "    List<byte> bytes;\n"                                                                                         \
    "    bool found;\n"                                                                                               \
    "    bool failed;\n"                                                                                              \
    "}\n"
#define STORAGE_LISTED_TEXT                                                                                            \
    "// The answer to Storage.List, sent in a later tick to the entity you named or\n"                                 \
    "// to the match. `keys` has up to 1,024 sorted keys that start with `prefix`.\n"                                  \
    "// If `more` is true, list again after the last one. If `failed` is true, the\n"                                  \
    "// storage could not be listed.\n"                                                                                \
    "event Listed\n"                                                                                                  \
    "{\n"                                                                                                             \
    "    string prefix;\n"                                                                                            \
    "    string after;\n"                                                                                             \
    "    List<string> keys;\n"                                                                                        \
    "    bool more;\n"                                                                                                \
    "    bool failed;\n"                                                                                              \
    "}\n"                                                                                                             \
    "\n"                                                                                                              \
    "// The keys from `await Storage.List(prefix)`. If `more` is true, go on with\n"                                   \
    "// `await Storage.List(prefix, keys[keys.count - 1])`.\n"                                                         \
    "struct StorageKeys\n"                                                                                            \
    "{\n"                                                                                                             \
    "    List<string> keys;\n"                                                                                        \
    "    bool more;\n"                                                                                                \
    "}\n"

static const char storage_loaded_text[] = STORAGE_LOADED_TEXT;
static const char storage_listed_text[] = STORAGE_LISTED_TEXT;
static const char storage_both_text[] = STORAGE_LOADED_TEXT "\n" STORAGE_LISTED_TEXT;

const char *storage_prelude(const unsigned wanted, size_t *len)
{
    if ((wanted & STORAGE_PRELUDE_LOADED) && (wanted & STORAGE_PRELUDE_LISTED)) {
        *len = sizeof storage_both_text - 1;
        return storage_both_text;
    }
    if (wanted & STORAGE_PRELUDE_LISTED) {
        *len = sizeof storage_listed_text - 1;
        return storage_listed_text;
    }
    *len = sizeof storage_loaded_text - 1;
    return storage_loaded_text;
}

static bool word_char(const char ch)
{
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_';
}

// Which of the words `Load` and `List` follow `Storage` and `.` in code, with
// spaces or line breaks between them if any, and not in a comment
unsigned storage_prelude_wanted(const char *text, const size_t len)
{
    unsigned wanted = 0;
    if (!text_has(text, len, "Storage")) return 0;
    for (size_t i = 0; i < len; i++) {
        if (text[i] == '/' && i + 1 < len && text[i + 1] == '/') {
            while (i < len && text[i] != '\n') i++;
            continue;
        }
        if (text[i] == '/' && i + 1 < len && text[i + 1] == '*') {
            for (i += 2; i + 1 < len && !(text[i] == '*' && text[i + 1] == '/'); i++) {}
            i++;
            continue;
        }
        if (text[i] != 'S' || (i > 0 && word_char(text[i - 1])) || len - i < 7 || memcmp(text + i, "Storage", 7) != 0) continue;
        size_t at = i + 7;
        while (at < len && (text[at] == ' ' || text[at] == '\t' || text[at] == '\r' || text[at] == '\n')) at++;
        if (at >= len || text[at] != '.') continue;
        at++;
        while (at < len && (text[at] == ' ' || text[at] == '\t' || text[at] == '\r' || text[at] == '\n')) at++;
        if (len - at < 4 || (len - at > 4 && word_char(text[at + 4]))) continue;
        if (memcmp(text + at, "Load", 4) == 0) wanted |= STORAGE_PRELUDE_LOADED;
        if (memcmp(text + at, "List", 4) == 0) wanted |= STORAGE_PRELUDE_LISTED;
    }
    return wanted;
}

// The match's own time scale (TIME_PRELUDE_PATH). What each tick makes of the state here is Time's (add_builtins in
// check.c, and gen_time in codegen.c, which works both out). The state is what the match has lost to its scale, and not
// what it has had: a build that adds a scale to a match under way (hot reload) goes on from the match's own time.
static const char time_scaled_text[] =
    "namespace Time;\n"
    "\n"
    "// How fast the match runs: 0 pauses it, 1 is its own speed. Change it with Time.SetScale\n"
    "singleton Scale\n"
    "{\n"
    "    [Snap] float value = 1;\n"
    "    [Snap] float owed; // Of the next fixed step, under one\n"
    "    double lost; // The ticks the scale has taken from the match's time, up to this tick\n"
    "    int missed; // The ticks before this one that had no fixed step\n"
    "}\n"
    "\n"
    "// Changes the match's scale from the next tick on. `said` is what the game's own language calls it\n"
    "void SetScale(mut Scale scale, float wanted, string said)\n"
    "{\n"
    "    if (!(wanted >= 0 && wanted <= 100))\n"
    "    {\n"
    "        Debug.Log($\"{said} can't be {wanted}, so it stays {scale.value}. Use 0 to pause the match, 1 for normal speed, or a number between to slow it down.\");\n"
    "        return;\n"
    "    }\n"
    "    scale.value = wanted > 1 ? 1.0 : wanted + 0.0; // (-0 is 0)\n"
    "}\n";
static const char time_unscaled_text[] =
    "namespace Time;\n"
    "\n"
    "// Nothing in this program changes the match's scale\n"
    "using Scale = Time;\n";

const char *time_prelude(const unsigned wanted, size_t *len)
{
    const bool set = (wanted & TIME_PRELUDE_SET) != 0;
    *len = set ? sizeof time_scaled_text - 1 : sizeof time_unscaled_text - 1;
    return set ? time_scaled_text : time_unscaled_text;
}

// Whether a line's text before `at` starts a comment
static bool in_line_comment(const char *text, const char *at)
{
    for (const char *p = at; p > text && p[-1] != '\n'; p--) {
        if (p - text >= 2 && p[-1] == '/' && p[-2] == '/') return true;
    }
    return false;
}

unsigned time_prelude_wanted(const char *text, const size_t len)
{
    static const char name[] = "Time.Scale";
    const size_t n = sizeof name - 1;
    unsigned wanted = 0;
    for (const char *at = text, *end = text + len; (size_t)(end - at) >= n; at++) {
        at = memchr(at, name[0], (size_t)(end - at) - n + 1);
        if (!at) break;
        if (memcmp(at, name, n) != 0 || (at > text && (word_char(at[-1]) || at[-1] == '.')) || (at + n < end && word_char(at[n]))
            || in_line_comment(text, at)) continue;
        wanted |= TIME_PRELUDE_READ;
        const char *before = at;
        while (before > text && (before[-1] == ' ' || before[-1] == '\t' || before[-1] == '\r' || before[-1] == '\n')) before--;
        if (before - text >= 3 && memcmp(before - 3, "mut", 3) == 0 && (before - text == 3 || !word_char(before[-4]))) {
            return wanted | TIME_PRELUDE_SET;
        }
    }
    return wanted;
}

// Baked poses' own Purr code: a crowd's animation, posed once, and the rows
// each instance shows (BAKED_PRELUDE_PATH). A line each, as one
// string literal would be longer than C promises to hold.
static const char *const baked_prelude_lines[] = {
    "// Baked poses: animation poses computed once and stored as rows, so a crowd",
    "// can be drawn from them cheaply. A row holds three float4s for each bone.",
    "",
    "// What one instance shows of a BakedPoses: its current rows, and the rows it",
    "// fades from.",
    "struct BakedFrame",
    "{",
    "    int4 rows;      // x: the current row, y: the next row; z and w: the same for the rows it fades from",
    "    float4 blend;   // x: blend from x to y; y: blend from z to w; z: how much of x and y shows over z and w; w: 1 if each vertex follows only its heaviest bone",
    "",
    "    // This frame blended over `from`, where `shown` goes from 0 to 1.",
    "    BakedFrame FadedFrom(BakedFrame from, float shown)",
    "    {",
    "        return BakedFrame { rows = int4(rows.x, rows.y, from.rows.x, from.rows.y),",
    "                            blend = float4(blend.x, from.blend.x, Math.Saturate(shown), blend.w) };",
    "    }",
    "",
    "    // Whether each vertex follows only its heaviest bone. Use it for distant",
    "    // instances: it is cheaper and looks the same.",
    "    BakedFrame HeaviestBone(bool alone)",
    "    {",
    "        return BakedFrame { rows = rows, blend = float4(blend.x, blend.y, blend.z, alone ? 1 : 0) };",
    "    }",
    "}",
    "",
    "namespace BakedFrame",
    "{",
    "    // A frame that shows one row.",
    "    BakedFrame Row(int row)",
    "    {",
    "        return BakedFrame { rows = int4(row, row, row, row), blend = float4(0, 0, 1, 0) };",
    "    }",
    "",
    "    // A frame between two rows, where `t` goes from 0 to 1.",
    "    BakedFrame Between(int row, int next, float t)",
    "    {",
    "        return BakedFrame { rows = int4(row, next, row, next), blend = float4(Math.Saturate(t), 0, 1, 0) };",
    "    }",
    "}",
    "",
    "// The rows of one clip: `count` rows starting at `first`, spread evenly over",
    "// `duration`.",
    "struct BakedClip",
    "{",
    "    int first;",
    "    int count;",
    "    float duration;",
    "    bool loops;",
    "",
    "    // The frame at `seconds`. Past the end it starts over if the clip loops,",
    "    // and otherwise stays on the last row.",
    "    BakedFrame At(float seconds)",
    "    {",
    "        if (count <= 1 || !(duration > 0)) return BakedFrame.Row(first);",
    "        int steps = loops ? count : count - 1;",
    "        mut float along = seconds / duration;",
    "        if (loops) along = along - Math.Floor(along);",
    "        along = Math.Clamp(along, 0, 1) * steps;",
    "        int whole = Math.Min(int(Math.Floor(along)), steps);",
    "        int row = loops ? whole % steps : whole;",
    "        int next = loops ? (row + 1) % steps : Math.Min(row + 1, steps);",
    "        return BakedFrame.Between(first + row, first + next, along - whole);",
    "    }",
    "}",
    "",
    "// The skinning matrix of one bone in a row: its top three rows. The fourth",
    "// is 0, 0, 0, 1.",
    "struct BakedBone",
    "{",
    "    float4 x;",
    "    float4 y;",
    "    float4 z;",
    "",
    "    float4x4 Matrix()",
    "    {",
    "        return float4x4(float4(x.x, y.x, z.x, 0), float4(x.y, y.y, z.y, 0), float4(x.z, y.z, z.z, 0), float4(x.w, y.w, z.w, 1));",
    "    }",
    "",
    "    BakedBone Times(float w)",
    "    {",
    "        return BakedBone { x = x * w, y = y * w, z = z * w };",
    "    }",
    "",
    "    BakedBone Plus(BakedBone b)",
    "    {",
    "        return BakedBone { x = x + b.x, y = y + b.y, z = z + b.z };",
    "    }",
    "",
    "    // Transforms a point or a direction by this matrix",
    "    float3 Point(float3 p)",
    "    {",
    "        var q = float4(p, 1);",
    "        return float3(Math.Dot(x, q), Math.Dot(y, q), Math.Dot(z, q));",
    "    }",
    "",
    "    float3 Direction(float3 d)",
    "    {",
    "        var q = float4(d, 0);",
    "        return float3(Math.Dot(x, q), Math.Dot(y, q), Math.Dot(z, q));",
    "    }",
    "",
    "    BakedBone Toward(BakedBone b, float t)",
    "    {",
    "        return BakedBone { x = Math.Lerp(x, b.x, t), y = Math.Lerp(y, b.y, t), z = Math.Lerp(z, b.z, t) };",
    "    }",
    "}",
    "",
    "namespace BakedBone",
    "{",
    "    BakedBone Of(float4x4 m)",
    "    {",
    "        return BakedBone { x = float4(m.c0.x, m.c1.x, m.c2.x, m.c3.x), y = float4(m.c0.y, m.c1.y, m.c2.y, m.c3.y),",
    "                           z = float4(m.c0.z, m.c1.z, m.c2.z, m.c3.z) };",
    "    }",
    "}",
    "",
    "// A point attached to a bone. Made by BakedPoses.AddSocket.",
    "struct BakedSocket",
    "{",
    "    int bone;",
    "    BakedBone at;           // Where it is in the rest pose",
    "}",
    "",
    "// The baked poses of a model. Create it with",
    "// `BakedPoses.Of(model.defaultPose)`, then add clips with `AddClip` or poses",
    "// with `Add`.",
    "struct BakedPoses",
    "{",
    "    int bones;              // Bones in each row",
    "    int rows;               // How many rows there are",
    "    List<BakedBone> skins;  // The bones of every row, row by row",
    "    List<BakedSocket> sockets;",
    "    List<float4x4> unbind;  // Each bone's inverse rest matrix",
    "    List<float4x4> restAt;  // Each bone's rest matrix",
    "    Pose rest;",
    "",
    "    // Adds a pose and returns its row. Returns -1 if it is for another",
    "    // skeleton, or if there is no room: the limit is 699,050 bones in all",
    "    // rows.",
    "    mut int Add(Pose pose)",
    "    {",
    "        if (pose.skeleton.bones.count != bones || bones <= 0) return -1;",
    "        if ((rows + 1) * bones > 699050) return -1;",
    "        var models = pose.Models();",
    "        if (models.count != bones) return -1;",
    "        for (int b = 0; b < bones; b++) skins.Add(BakedBone.Of(Math.Mul(models[b], unbind[b])));",
    "        rows++;",
    "        return rows - 1;",
    "    }",
    "",
    "    // Adds a clip, sampled about `rate` times per second. A clip from",
    "    // another file is matched by bone names. Stops at the limit of `Add`.",
    "    mut BakedClip AddClip(Animation clip, float rate, Playback playback)",
    "    {",
    "        float duration = Math.Max(clip.duration, 0);",
    "        bool loops = playback == Playback.Loop;",
    "        mut int steps = 1;",
    "        if (duration > 0 && rate > 0) steps = Math.Max(1, int(Math.Ceil(duration * rate - 0.0001)));",
    "        int count = duration > 0 ? (loops ? steps : steps + 1) : 1;",
    "        mut var made = BakedClip { first = rows, duration = duration, loops = loops && duration > 0 };",
    "        mut var pose = rest;",
    "        for (int k = 0; k < count; k++)",
    "        {",
    "            pose.Sample(clip, duration * k / steps, Playback.Clamp);",
    "            if (Add(pose) < 0) break;",
    "            made.count++;",
    "        }",
    "        return made;",
    "    }",
    "",
    "    mut BakedClip AddClip(Animation clip, float rate)",
    "    {",
    "        return AddClip(clip, rate, Playback.Clamp);",
    "    }",
    "",
    "    // Adds a point at `offset` from a bone, like a prop in a hand. Returns",
    "    // its number for `Socket`, or -1 if the bone isn't in the skeleton.",
    "    mut int AddSocket(Bone bone, float4x4 offset)",
    "    {",
    "        if (bone.index < 0 || bone.index >= bones) return -1;",
    "        sockets.Add(BakedSocket { bone = bone.index, at = BakedBone.Of(Math.Mul(restAt[bone.index], offset)) });",
    "        return sockets.count - 1;",
    "    }",
    "",
    "    mut int AddSocket(Bone bone)",
    "    {",
    "        return AddSocket(bone, float4x4.identity);",
    "    }",
    "",
    "    // The skinning matrix of a bone in `frame`. Identity if the skeleton",
    "    // doesn't have the bone.",
    "    BakedBone BoneRows(BakedFrame frame, int bone)",
    "    {",
    "        if (bone < 0 || bone >= bones) return BakedBone { x = float4(1, 0, 0, 0), y = float4(0, 1, 0, 0), z = float4(0, 0, 1, 0) };",
    "        mut var a = skins[frame.rows.x * bones + bone].Toward(skins[frame.rows.y * bones + bone], frame.blend.x);",
    "        if (frame.blend.z < 1)",
    "        {",
    "            var b = skins[frame.rows.z * bones + bone].Toward(skins[frame.rows.w * bones + bone], frame.blend.y);",
    "            a = b.Toward(a, Math.Saturate(frame.blend.z));",
    "        }",
    "        return a;",
    "    }",
    "",
    "    // The skinning matrix of a bone in `frame`: its model matrix times its",
    "    // inverse rest matrix.",
    "    float4x4 BoneSkin(BakedFrame frame, int bone)",
    "    {",
    "        return BoneRows(frame, bone).Matrix();",
    "    }",
    "",
    "    // Four bones blended between two rows by `t` and summed by weight.",
    "    // `from` and `to` are the first bones of the rows.",
    "    BakedBone Weighed(int from, int to, float t, int4 joints, float4 weights)",
    "    {",
    "        var a = skins[from + joints.x].Toward(skins[to + joints.x], t);",
    "        var b = skins[from + joints.y].Toward(skins[to + joints.y], t);",
    "        var c = skins[from + joints.z].Toward(skins[to + joints.z], t);",
    "        var d = skins[from + joints.w].Toward(skins[to + joints.w], t);",
    "        return BakedBone { x = a.x * weights.x + b.x * weights.y + c.x * weights.z + d.x * weights.w,",
    "                           y = a.y * weights.x + b.y * weights.y + c.y * weights.z + d.y * weights.w,",
    "                           z = a.z * weights.x + b.z * weights.y + c.z * weights.z + d.z * weights.w };",
    "    }",
    "",
    "    // The skinning of a vertex in `frame`, from its bones and their weights,",
    "    // which must sum to 1.",
    "    BakedBone SkinRows(BakedFrame frame, int4 joints, float4 weights)",
    "    {",
    "        int now = frame.rows.x * bones;",
    "        int next = frame.rows.y * bones;",
    "        if (frame.blend.w > 0.5) // Each instance's corners all go one way here, so this costs no corner the other's work",
    "        {",
    "            mut var one = skins[now + joints.x].Toward(skins[next + joints.x], frame.blend.x);",
    "            if (frame.blend.z < 1)",
    "            {",
    "                var from = skins[frame.rows.z * bones + joints.x].Toward(skins[frame.rows.w * bones + joints.x], frame.blend.y);",
    "                one = from.Toward(one, Math.Saturate(frame.blend.z));",
    "            }",
    "            return one;",
    "        }",
    "        mut var m = Weighed(now, next, frame.blend.x, joints, weights);",
    "        if (frame.blend.z < 1)",
    "            m = Weighed(frame.rows.z * bones, frame.rows.w * bones, frame.blend.y, joints, weights).Toward(m, Math.Saturate(frame.blend.z));",
    "        return m;",
    "    }",
    "",
    "    // The skinning of a vertex in `frame`, as a matrix.",
    "    float4x4 Skin(BakedFrame frame, int4 joints, float4 weights)",
    "    {",
    "        return SkinRows(frame, joints, weights).Matrix();",
    "    }",
    "",
    "    // The matrix of a socket in `frame`, in model space. Identity if there",
    "    // is no such socket.",
    "    float4x4 Socket(BakedFrame frame, int socket)",
    "    {",
    "        if (socket < 0 || socket >= sockets.count) return float4x4.identity;",
    "        var s = sockets[socket];",
    "        return Math.Mul(BoneSkin(frame, s.bone), s.at.Matrix());",
    "    }",
    "}",
    "",
    "namespace BakedPoses",
    "{",
    "    // Creates baked poses for a model. Pass `model.defaultPose`.",
    "    BakedPoses Of(Pose rest)",
    "    {",
    "        mut var poses = BakedPoses { bones = rest.skeleton.bones.count, rest = rest };",
    "        var models = rest.Models();",
    "        for (int b = 0; b < models.count; b++)",
    "        {",
    "            poses.restAt.Add(models[b]);",
    "            poses.unbind.Add(Math.Inverse(models[b]));",
    "        }",
    "        return poses;",
    "    }",
    "}",
    "",
    "// Fades an instance from one clip to another over `fadeSeconds`. Keep it in",
    "// a local field of its entity.",
    "struct BakedFader",
    "{",
    "    float fadeSeconds = 0.2;",
    "    BakedFrame shown;       // The last frame, without its fade",
    "    BakedFrame from;        // The frame it fades from",
    "    int motion;             // What it shows: a clip's first row, or your own number",
    "    bool showing;           // Whether it has shown anything",
    "    float faded = 1;        // How far the fade is, from 0 to 1.",
    "",
    "    // Shows `clip` at `seconds`. `dt` is the time since the last frame.",
    "    mut BakedFrame Play(BakedClip clip, float seconds, float dt)",
    "    {",
    "        return Show(clip.At(seconds), clip.first, dt);",
    "    }",
    "",
    "    // Shows `frame`. Fades when `kind`, a number you choose for what it",
    "    // shows, changes. `dt` is the time since the last frame.",
    "    mut BakedFrame Show(BakedFrame frame, int kind, float dt)",
    "    {",
    "        if (showing && kind != motion)",
    "        {",
    "            if (faded >= 0.5) from = shown;",
    "            faded = 0;",
    "        }",
    "        if (!showing) faded = 1;",
    "        motion = kind;",
    "        showing = true;",
    "        shown = frame;",
    "        faded = Math.Saturate(faded + Math.Max(dt, 0) / Math.Max(fadeSeconds, 0.000001));",
    "        if (faded >= 1) return frame;",
    "        return frame.FadedFrom(from, Math.SmoothStep(0, 1, faded));",
    "    }",
    "",
    "    // Shows the next frame without a fade. Use it when the instance wasn't",
    "    // visible.",
    "    mut void Cut()",
    "    {",
    "        showing = false;",
    "    }",
    "}",
    "",
    "// A vertex of a mesh with bones, for an `asset Mesh<BakedVertex>` of a",
    "// skinned model's file.",
    "struct BakedVertex",
    "{",
    "    float3 position;",
    "    float3 normal;",
    "    float2 uv;",
    "    int4 joints;",
    "    float4 weights;",
    "}",
    "",
    "// One instance to draw: its transform, its frame and a tint.",
    "struct BakedInstance",
    "{",
    "    float4x4 transform = float4x4.identity;",
    "    BakedFrame frame;",
    "    Color tint = Color.white;",
    "}",
};

const char *baked_prelude(size_t *len)
{
    static char *text;
    static size_t length;
    joined(baked_prelude_lines, sizeof baked_prelude_lines / sizeof baked_prelude_lines[0], &text, &length);
    *len = length;
    return text;
}

bool baked_prelude_wanted(const char *const *texts, const size_t *lens, const int count)
{
    // Its types' names: a game that bakes poses names BakedPoses, and one that shows them a BakedFrame
    static const char *const names[] = {"BakedPoses", "BakedFrame", "BakedClip", "BakedFader", "BakedInstance", "BakedVertex"};
    for (int f = 0; f < count; f++) {
        for (size_t k = 0; k < sizeof names / sizeof names[0]; k++) {
            if (text_has(texts[f], lens[f], names[k])) return true;
        }
    }
    return false;
}
