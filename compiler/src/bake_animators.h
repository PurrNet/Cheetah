#pragma once

// An animator's controller and clips, as an engine's editor hands them over (bake.h, "animators"), as the rows of
// packages/animator (Animator.Controller, Animator.Clip). purr unity reads its exports with this too: it bakes the
// prefabs and scenes itself, so it knows which object plays which controller and says so in its own messages.
//
//   "animators": {
//     "controllers": [{ "name": "K_guard", "called": "guard.tres", "at": 1,
//       "parameters": [{ "name": "Speed", "kind": "Float", "value": 0 }],
//       "machines": [{ "defaultState": 0, "entries": [<transition>...], "outs": [...] }],
//       "layers": [{ "name": "Base", "machine": 0, "anys": [<transition>...], "mask": [true, ...] }],
//       "states": [{ "name": "Walk", "motion": 0, "transitions": [{ "destination": 1, "duration": 0.2,
//                    "conditions": [{ "mode": "Greater", "parameter": "Speed", "threshold": 1 }] }] }],
//       "motions": [{ "clip": "C_walk" }, { "kind": "Blend1D", "parameterX": "Speed",
//                    "children": [{ "motion": 0, "position": [0, 0] }] }],
//       "bones": [{ "name": "Hips", "parent": -1, "position": [0, 1, 0] }] }],
//     "clips": [{ "name": "C_walk", "called": "Walk", "file": "clips/C_walk.clip", "length": 1.2, "loop": true,
//       "frames": 73, "tracks": 1, "trackOf": [0], "events": [{ "time": 0.5, "function": "Footstep", "float": 1 }] }],
//     "clipEvents": [{ "function": "Footstep", "type": "Footstep", "fields": [{ "name": "volume", "type": "float" }] }],
//     "players": [{ "controller": "K_guard", "classes": ["Guard"] }],
//     "uses": [{ "class": "Guard", "kind": "parameter", "name": "Speed", "type": "Float", "at": 2 }]
//   }
//
// `uses` and `clipEvents` are also as purr-cs writes them beside a game's C# ("animator" and "clipEvents" of its
// identities: Lowerer.Unity.Animator), so a host of C# hands those on.
//
// A row's fields are named as the package's, and one that's left out is the package's default. A part names a machine,
// a state, a motion, a layer, a bone or an ease by its place in its list, a parameter by its name (or its place, for one
// that has none) and a clip by its name; what a part has more of (a state's transitions, a transition's conditions, a
// tree's children) is in it. A state's `entered` and `left` list the `clipEvents` it sends as it is, by their functions.
//
// Where a state `leaves` what its clips don't set of the looks as it was, `lookSets` says which clip has which, by sets of
// values that the clips always have together: [{ "clip": "C_walk", "set": 0, "swaps": true }] (packages/animator/looks.purr).
// That word, here and in the row made of it, is what turns the package's part on: no file says it where no state leaves any.
//
// A blend's animations are all as far through, unless it says how each `goes` by itself (packages/animator/blend_times.purr).
// One that holds such a blend then says it too, and the controller `"blendClocks": true`, which turns the package's part on.
//
// What clips set of the match beside bones (packages/animator/curves.purr) a clip has as `"curves": [{ "name": "Fist.on",
// "keys": [[0, 0, true], [0.25, 1, true]] }]`, a key its time, its value and whether it holds that until the next, and the
// controller as `"curves": [{ "name": "Fist.on", "set": 0, "mixes": "Any" }]`, with `curveSets` as `lookSets` are. An
// entity's Animator.SetByClips has a curve by its place in the controller's. Where `curveSets` is empty, what plays is all that
// says what it is (Animator.PlayedCurve, for Godot's), and `"deterministic": true` that it goes back where nothing has it.
//
// Code that asks for a clip's curve by its name (Animator.CurveValue, for Unreal's GetCurveValue) has the clips' `curves`, and
// of the controller how those of its layers go together: `"curveNodes": [{ "mixed": "Blend", "first": 1, "count": 2 },
// { "mixed": "Layer", "layer": 0 }, { "mixed": "Layer", "layer": 1, "weighs": 1 }]`, `"curveRoots": [{ "name": "Fist", "node": 3 }]`
// for one that goes another way than the first node's (a node that a bool fades in `"fades"` as one of its layers does, whose state `"off"` is out), and `"curveNames"` of all there are, for `uses` of the kind "curve".
// An event of a clip with `"lastsUntil"` goes on to that time, and is sent as it begins, or as it `"ends"`. Two clips' of the same
// `"lasting"` go on once.

#include "bake.h"

enum { BAKE_FLAG = 4 };
enum { BAKE_MACHINES, BAKE_STATES, BAKE_MOTIONS, BAKE_LAYERS, BAKE_BONES, BAKE_EASES, BAKE_TABLES };

// A clip that has a set of the looks' values, as Animator.LookSet
typedef struct bake_look {
    str clip;
    int set;
    bool swaps;
} bake_look;

// Something of the match that a controller's clips set, as Animator.ClipCurve
typedef struct bake_curve {
    str name;
    int set;
    str mixes; // Animator.Mixes's
} bake_curve;

typedef struct bake_curve_key {
    double time, value;
    bool holds;
} bake_curve_key;

// A clip's keys of one
typedef struct bake_clip_curve {
    str name;
    VEC(bake_curve_key) keys;
} bake_clip_curve;

typedef struct bake_controller {
    const graph_json *is;
    str name;   // Its row's: Animator.Controller.<name>
    str called; // ...and a message's
    bool folds; // A name is the same in any case
    int counts[BAKE_TABLES];
    VEC(str) parameters;
    VEC(int) kinds; // Each parameter's ParameterKind: 0 Float, 1 Int, 2 Bool, 3 Trigger. A "Flag" (BAKE_FLAG) is a Bool,
                    // or a Trigger where the code sets it as one: Godot's conditions, which don't say which they are
    VEC(str) states;
    VEC(str) paths;
    VEC(int) roots; // Each state's layer's root machine
    VEC(str) layers;
    VEC(int) layer_machines;
    VEC(str) bones;
    VEC(str) clips; // The rows of the clips it plays
    VEC(bake_look) looks;
    bool tells, mixes; // tellsClips, mixesLooks
    VEC(bake_curve) curves;
    VEC(bake_look) curve_looks; // Which clip has which of the curves' sets
    VEC(str) curve_names;       // Of all that its clips have, where code asks for one
} bake_controller;
typedef VEC(bake_controller *) bake_controllers;

typedef struct bake_clip {
    const graph_json *is;
    str name;
    VEC(str) functions; // Each event's, in their order
    VEC(bake_clip_curve) curves;
} bake_clip;
typedef VEC(bake_clip *) bake_clips;

// A name the game's code uses of an animator
typedef struct bake_use {
    str kind; // "parameter", "state", "layer", "bone" or "curve"
    str name;
    str type;  // A parameter's kind as the code has it, "" for any
    int layer; // The layer a state is asked of, -1 for any
} bake_use;

// One of the game's events a clip's can be, and its fields that take what the clip's says
typedef struct bake_event {
    str function; // The clip event's
    str type;     // The game's, as Purr names it
    str number, whole, text; // Its float, int and string fields; "" for none
    str refused;  // Why it can't be a clip's, "" for one that can
} bake_event;
typedef VEC(bake_event) bake_events;

// NULL after saying what's wrong with what's written
bake_controller *bake_controller_read(baker *b, const graph_json *is, bool folds);
bake_clip *bake_clip_read(baker *b, const graph_json *is);
// Whether one of its states leaves something its other clips set of the looks: else no row says anything of them
bool bake_controller_leaves(const bake_controller *c);
// ...or of what they set of the match
bool bake_controller_keeps(const bake_controller *c);
// How fast the fastest of the controller's states plays a clip, which a parameter's own default is in: 0 for one that none
// does, or that stands still
double bake_clip_speed(const bake_controller *c, str clip);
// The shortest a clip has something on for, in its seconds. 0 for never, and for one that's on as long as its state is left
// there
double bake_curve_on(const bake_clip *clip, const bake_clip_curve *curve);
// Their rows, added to b->out
void bake_controller_write(baker *b, const bake_controller *c);
void bake_clip_write(baker *b, const bake_clip *clip, bool folds);
// The system that sends the game each event a clip passed in this tick's step, and those of the states that were entered
// and left, called `system`: nothing where none of `clips` and `controllers` has one of `events`. `say` is told what's
// wrong: two functions with one hash, an event that can't be a clip's
void bake_events_write(baker *b, const bake_clips *clips, const bake_controllers *controllers, const bake_events *events, bool folds,
                       const char *system, void (*say)(void *user, const bake_clip *clip, const char *problem), void *user);
// Whether the controller hasn't what the code uses: what's wrong ("uses the parameter "Sped", which isn't in the
// controller. It has "Speed"") and what to do about it, in the words of `host`, each with no full stop
bool bake_controller_lacks(diag_host host, const bake_controller *c, const bake_use *use, sb *problem, sb *fix);
